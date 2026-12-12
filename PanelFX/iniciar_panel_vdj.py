#!/usr/bin/env python3
"""
Puente local + lanzador de PADMASTER (Panel FX 4 Decks + Sampler 8×8 AKAI Force + Motor .vdjstems)
para VirtualDJ corriendo en Linux (Wine) vía PanelFXBridge / Network Control.

Funciones:
  1. Sirve panel_efectos_dj.html en http://127.0.0.1:8765 (100% offline y sin CORS).
  2. Reenvía comandos /query y /execute a VirtualDJ (127.0.0.1:8088).
  3. Escanea plugins .dll/.ini en Plugins64/SoundEffect y Plugins/SoundEffect.
  4. Escanea y decodifica samples (.vdjsample, .wav, .mp3, .opus, .zip) Y archivos .vdjstems
     multipista reales de VirtualDJ (extrayendo Voz, Melodía, Bajo, Batería, Kick o HiHat con ffmpeg).
  5. Permite subir/arrastrar archivos de audio, .vdjsample y .vdjstems directamente.
"""

from __future__ import annotations

import argparse
import array
import base64
import hashlib
import json
import math
import mimetypes
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
import xml.etree.ElementTree as ET
import zipfile
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

def _detect_default_vdj_dir() -> str:
    if sys.platform == "win32":
        local_app = os.environ.get("LOCALAPPDATA", "")
        candidates = [
            Path(local_app) / "VirtualDJ" if local_app else None,
            Path.home() / "Documents" / "VirtualDJ",
            Path.home() / "Documentos" / "VirtualDJ",
        ]
        for c in candidates:
            if c and c.is_dir():
                return str(c)
        return str(Path(local_app) / "VirtualDJ") if local_app else str(Path.home() / "Documents" / "VirtualDJ")

    user = os.environ.get("USER") or Path.home().name
    candidates = [
        Path.home() / ".wine" / "drive_c" / "users" / user / "AppData" / "Local" / "VirtualDJ",
        Path("/home/aroonvaldes/.wine/drive_c/users/aroonvaldes/AppData/Local/VirtualDJ"),
        Path("/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ"),
    ]
    for c in candidates:
        if c.is_dir():
            return str(c)
    return str(candidates[0])


DEFAULT_VDJ_DIR = _detect_default_vdj_dir()
DEFAULT_PANEL_PORT = 8765
DEFAULT_VDJ_URL = "http://127.0.0.1:8088"

EXTRA_SAMPLES_DIR = Path.home() / ("Desktop" if sys.platform == "win32" else "Escritorio") / "drumps samples"
MUSICA_DIRS = [
    p for p in (
        Path.home() / "Música" / "VDJ",
        Path.home() / "Música",
        Path.home() / "Music" / "VDJ",
        Path.home() / "Music",
    )
    if p.is_dir()
]
STEM_CACHE_DIR = Path(tempfile.gettempdir()) / "padmaster_vdjstems_cache"

SCRIPT_DIR = Path(__file__).resolve().parent
HTML_FILE = SCRIPT_DIR / "panel_efectos_dj.html"
PHONE_HTML_FILE = SCRIPT_DIR / "phone_live.html"

PHONE_MIDI_LOCK = threading.Lock()
PHONE_MIDI_EVENTS: deque[dict] = deque(maxlen=256)
PHONE_MIDI_SEQ = 0


def _get_lan_ip() -> str:
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "127.0.0.1"

AUDIO_EXTENSIONS = {".wav", ".mp3", ".ogg", ".opus", ".flac", ".m4a", ".aac", ".vdjsample"}
STEM_CONTAINER_EXTENSIONS = {".vdjstems", ".mka"}

# Mapa estándar de pistas internas en un archivo .vdjstems de VirtualDJ (Matroska 5 pistas AAC):
# Stream 0: vocal | Stream 1: hihat | Stream 2: bass | Stream 3: instruments | Stream 4: kick
VDJSTEM_STREAMS = {
    "vocal": 0,
    "hihat": 1,
    "bass": 2,
    "instruments": 3,
    "kick": 4,
}


def _clean_stem_display_name(filename: str) -> str:
    name = filename
    for suffix in (".vdjsample.vdjstems", ".mp3.vdjstems", ".wav.vdjstems", ".flac.vdjstems", ".m4a.vdjstems", ".vdjstems"):
        if name.lower().endswith(suffix):
            name = name[: -len(suffix)]
            break
    return name.strip() or "Stem Track"


def _parse_ini_controls(ini_path: Path) -> tuple[list[str], list[str]]:
    sliders: list[str] = []
    buttons: list[str] = []
    if not ini_path.is_file():
        return sliders, buttons
    try:
        for raw_line in ini_path.read_text(encoding="utf-8", errors="replace").splitlines():
            line = raw_line.strip()
            if line.startswith("Slider ") and "=" in line:
                left = line[7:].split("=", 1)[0].strip()
                label = left.rsplit(" ", 1)[0].strip() if " " in left else left
                if label and label not in sliders:
                    sliders.append(label)
            elif (line.startswith("Switch ") or line.startswith("Radio ")) and "=" in line:
                prefix_len = 7 if line.startswith("Switch ") else 6
                left = line[prefix_len:].split("=", 1)[0].strip()
                label = left.rsplit(" ", 1)[0].strip() if " " in left else left
                if label and label not in buttons:
                    buttons.append(label)
    except Exception:
        pass
    return sliders, buttons


def _resolve_vst_fx_folders(vdj_dir: Path) -> list[Path]:
    folders: list[Path] = []
    seen: set[str] = set()

    def _add(p: Path | None) -> None:
        if not p:
            return
        try:
            key = str(p.resolve()).lower()
        except Exception:
            key = str(p).lower()
        if key not in seen and p.is_dir():
            seen.add(key)
            folders.append(p)

    drive_c: Path | None = None
    for parent in [vdj_dir, *vdj_dir.parents]:
        if parent.name.lower() == "drive_c":
            drive_c = parent
            break

    settings_xml = vdj_dir / "settings.xml"
    if settings_xml.is_file():
        try:
            root = ET.fromstring(settings_xml.read_bytes())
            el = root.find(".//vstFxFolder")
            raw_val = (el.text or "").strip() if el is not None else ""
            if raw_val:
                for part in raw_val.split(";"):
                    item = part.strip()
                    if not item:
                        continue
                    if sys.platform == "win32":
                        _add(Path(item))
                    else:
                        m = re.match(r"^[cC]:[\\/](.+)$", item)
                        if m and drive_c is not None:
                            rel = m.group(1).replace("\\", "/")
                            _add(drive_c / rel)
                        else:
                            _add(Path(item))
        except Exception:
            pass

    if sys.platform == "win32":
        _add(Path("C:/Program Files/Common Files/VST3"))
    elif drive_c is not None:
        _add(drive_c / "Program Files" / "Common Files" / "VST3")

    return folders


def _scan_vst3_plugins(vdj_dir: Path) -> set[str]:
    vst3_names: set[str] = set()
    ignored_dirs = {"ignore", "__macosx", "x86-win", "win32", "resources"}
    roots = [
        vdj_dir / "Plugins64" / "SoundEffect",
        vdj_dir / "Plugins" / "SoundEffect",
        *_resolve_vst_fx_folders(vdj_dir),
    ]
    for folder in roots:
        if not folder.is_dir():
            continue
        for root, dirs, files in os.walk(folder):
            keep_dirs: list[str] = []
            for d in dirs:
                d_low = d.lower()
                if d_low in ignored_dirs or d_low.endswith(" data"):
                    continue
                if d_low.endswith(".vst3"):
                    stem = Path(d).stem.strip()
                    if stem:
                        vst3_names.add(stem)
                    continue
                keep_dirs.append(d)
            dirs[:] = keep_dirs
            for fname in files:
                if fname.lower().endswith(".vst3"):
                    stem = Path(fname).stem.strip()
                    if stem:
                        vst3_names.add(stem)
    return vst3_names


def scan_vdj_sound_effects(vdj_dir: Path) -> list[str]:
    effects: set[str] = set()
    candidates = [
        vdj_dir / "Plugins64" / "SoundEffect",
        vdj_dir / "Plugins" / "SoundEffect",
        vdj_dir / "Plugins64" / "SoundEffects",
        vdj_dir / "Plugins" / "SoundEffects",
        *_resolve_vst_fx_folders(vdj_dir),
    ]
    ignored_dirs = {"ignore", "__macosx", "x86-win", "win32", "resources"}
    ignored_stems = {
        "networkcontrol",
        "network control",
        "deckbridge",
        "panelfxbridge",
        "panelefectos4decks",
        "panelefectos4decks64",
    }

    for folder in candidates:
        if not folder.is_dir():
            continue
        for root, dirs, files in os.walk(folder):
            keep_dirs: list[str] = []
            for d in dirs:
                d_low = d.lower()
                if d_low in ignored_dirs or d_low.endswith(" data"):
                    continue
                if d_low.endswith(".vst3"):
                    stem = Path(d).stem.strip()
                    if stem and stem.lower() not in ignored_stems:
                        effects.add(stem)
                    continue
                keep_dirs.append(d)
            dirs[:] = keep_dirs
            for fname in files:
                lower = fname.lower()
                if lower.endswith((".dll", ".vst", ".vst3", ".bundle", ".so")):
                    stem = Path(fname).stem.strip()
                    if stem and stem.lower() not in ignored_stems:
                        effects.add(stem)

    return sorted(effects, key=lambda s: s.lower())


def scan_vdj_full_catalog(vdj_dir: Path, dll_plugins: list[str]) -> list[dict]:
    catalog: list[dict] = []
    seen: set[str] = set()
    ignored_native = {"ableton link", "text", "visuals", "flippin double"}
    vst3_lower = {name.lower() for name in _scan_vst3_plugins(vdj_dir)}

    p64 = vdj_dir / "Plugins64"
    if p64.is_dir():
        for ini_path in sorted(p64.glob("native_*.ini"), key=lambda p: p.name.lower()):
            raw_name = ini_path.stem[len("native_"):].strip()
            if "_" in raw_name and raw_name.rsplit("_", 1)[-1].isdigit():
                continue
            if not raw_name or raw_name.lower() in ignored_native:
                continue
            key = raw_name.lower()
            if key in seen:
                continue
            sliders, buttons = _parse_ini_controls(ini_path)
            params = sliders[:9] if sliders else ["Dry/Wet", "Param 2", "Param 3"]
            seen.add(key)
            catalog.append(
                {
                    "category": "VDJ Nativo",
                    "name": raw_name[:18],
                    "vdjName": raw_name,
                    "params": [p[:12] for p in params],
                    "realKnobCount": len(sliders),
                    "buttons": buttons[:8],
                }
            )

    se_dirs = [
        vdj_dir / "Plugins64" / "SoundEffect",
        vdj_dir / "Plugins" / "SoundEffect",
        vdj_dir / "Plugins64",
    ]
    for plug in dll_plugins:
        key = plug.lower()
        if key in seen or key in {"lyriccast"}:
            continue
        sliders = []
        buttons = []
        for sdir in se_dirs:
            cand = sdir / f"{plug}.ini"
            if cand.is_file():
                sliders, buttons = _parse_ini_controls(cand)
                break
        if len(sliders) == 1 and buttons:
            params = [sliders[0], f"Beat ({buttons[0]}..)"]
        elif sliders:
            params = sliders[:9]
        else:
            params = ["Dry/Wet", "Param 2", "Param 3"]
        is_vst3 = key in vst3_lower
        seen.add(key)
        catalog.append(
            {
                "category": "Plugin VST3" if is_vst3 else "Plugin DLL",
                "name": plug[:24] if is_vst3 else plug[:18],
                "vdjName": plug,
                "params": [p[:12] for p in params],
                "realKnobCount": len(sliders),
                "buttons": buttons[:8],
            }
        )

    return catalog


def scan_vdj_samples(vdj_dir: Path) -> dict:
    """Escanea bancos (.bank), packs .zip y TODOS los archivos .vdjstems en VirtualDJ y Música."""
    sampler_root = vdj_dir / "Sampler"
    samples: list[dict] = []
    stems_catalog: list[dict] = []
    banks: list[str] = []
    seen_stem_names: set[str] = set()

    if sampler_root.is_dir():
        padmaster_bank = sampler_root / "PADMASTER.bank"
        try:
            padmaster_bank.mkdir(parents=True, exist_ok=True)
        except Exception:
            pass

        # 1. Carpetas *.bank (Bancos nativos de VirtualDJ + sus .vdjstems si existen)
        for entry in sorted(sampler_root.iterdir(), key=lambda p: p.name.lower()):
            if entry.is_dir() and entry.name.lower().endswith(".bank"):
                bank_name = entry.name[:-5]
                banks.append(bank_name)
                slot_idx = 0
                for f in sorted(entry.iterdir(), key=lambda p: p.name.lower()):
                    if not f.is_file():
                        continue
                    fname_low = f.name.lower()
                    rel = f.relative_to(sampler_root).as_posix()

                    if fname_low.endswith(".vdjstems"):
                        disp = _clean_stem_display_name(f.name)
                        src_token = f"vstem_sampler::{rel}"
                        stems_catalog.append(
                            {
                                "id": src_token,
                                "name": disp,
                                "bank": f"{bank_name} (Stems)",
                                "ext": "vdjstems",
                                "sourceType": "vdjstems",
                                "baseUrl": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                            }
                        )
                        seen_stem_names.add(disp.lower())
                        continue

                    ext = f.suffix.lower()
                    if ext in AUDIO_EXTENSIONS:
                        slot_idx += 1
                        src_token = f"file::{rel}"
                        has_sidecar_stems = (f.parent / f"{f.name}.vdjstems").is_file()
                        samples.append(
                            {
                                "id": src_token,
                                "name": f.stem,
                                "bank": bank_name,
                                "vdjBank": bank_name,
                                "vdjSlot": slot_idx,
                                "ext": ext.lstrip("."),
                                "sourceType": "bank",
                                "hasStems": has_sidecar_stems,
                                "stemId": f"vstem_sampler::{rel}.vdjstems" if has_sidecar_stems else "",
                                "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                            }
                        )

        # 2. Subcarpetas normales dentro de Sampler (Instruments, Recordings, etc.)
        for entry in sorted(sampler_root.iterdir(), key=lambda p: p.name.lower()):
            if entry.is_dir() and not entry.name.lower().endswith(".bank"):
                folder_label = entry.name
                slot_idx = 0
                for root, _, files in os.walk(entry):
                    for fname in sorted(files, key=lambda s: s.lower()):
                        fpath = Path(root) / fname
                        rel = fpath.relative_to(sampler_root).as_posix()
                        if fname.lower().endswith(".vdjstems"):
                            disp = _clean_stem_display_name(fname)
                            src_token = f"vstem_sampler::{rel}"
                            stems_catalog.append(
                                {
                                    "id": src_token,
                                    "name": disp,
                                    "bank": f"{folder_label} (Stems)",
                                    "ext": "vdjstems",
                                    "sourceType": "vdjstems",
                                    "baseUrl": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                                }
                            )
                            continue
                        ext = fpath.suffix.lower()
                        if ext in AUDIO_EXTENSIONS:
                            slot_idx += 1
                            src_token = f"file::{rel}"
                            samples.append(
                                {
                                    "id": src_token,
                                    "name": fpath.stem,
                                    "bank": folder_label,
                                    "vdjBank": "",
                                    "vdjSlot": slot_idx,
                                    "ext": ext.lstrip("."),
                                    "sourceType": "folder",
                                    "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                                }
                            )

        # 3. Archivos sueltos y paquetes .zip en Sampler/
        for entry in sorted(sampler_root.iterdir(), key=lambda p: p.name.lower()):
            if not entry.is_file():
                continue
            ext = entry.suffix.lower()
            if entry.name.lower().endswith(".vdjstems"):
                rel = entry.relative_to(sampler_root).as_posix()
                disp = _clean_stem_display_name(entry.name)
                src_token = f"vstem_sampler::{rel}"
                stems_catalog.append(
                    {
                        "id": src_token,
                        "name": disp,
                        "bank": "Sampler Stems",
                        "ext": "vdjstems",
                        "sourceType": "vdjstems",
                        "baseUrl": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                    }
                )
            elif ext in AUDIO_EXTENSIONS:
                rel = entry.relative_to(sampler_root).as_posix()
                src_token = f"file::{rel}"
                samples.append(
                    {
                        "id": src_token,
                        "name": entry.stem,
                        "bank": "Sampler Root",
                        "vdjBank": "",
                        "vdjSlot": 0,
                        "ext": ext.lstrip("."),
                        "sourceType": "file",
                        "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                    }
                )
            elif ext == ".zip":
                pack_name = entry.stem
                try:
                    with zipfile.ZipFile(entry, "r") as zf:
                        z_idx = 0
                        for zinfo in sorted(zf.infolist(), key=lambda z: z.filename.lower()):
                            if zinfo.is_dir() or "__macosx" in zinfo.filename.lower():
                                continue
                            zpath = Path(zinfo.filename)
                            zext = zpath.suffix.lower()
                            if zext in AUDIO_EXTENSIONS:
                                z_idx += 1
                                rel_zip = entry.relative_to(sampler_root).as_posix()
                                src_token = f"zip::{rel_zip}::{zinfo.filename}"
                                samples.append(
                                    {
                                        "id": src_token,
                                        "name": zpath.stem,
                                        "bank": pack_name,
                                        "vdjBank": "",
                                        "vdjSlot": z_idx,
                                        "ext": zext.lstrip("."),
                                        "sourceType": "zip",
                                        "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                                    }
                                )
                except Exception:
                    pass

    # 4. Escanear todos los Stems (.vdjstems y stems de audio) en ~/Música/VDJ y ~/Música
    stem_keywords = ("-vocals-", "-drums-", "-bass-", "-other-", "bajo", "voz", "acapella", "stem")
    for m_idx, m_dir in enumerate(MUSICA_DIRS):
        if not m_dir.is_dir():
            continue
        label = "Música/VDJ" if m_dir.name == "VDJ" else "Música Stems"
        for entry in sorted(m_dir.iterdir(), key=lambda p: p.name.lower()):
            if not entry.is_file():
                continue
            fname_low = entry.name.lower()
            rel = entry.relative_to(m_dir).as_posix()

            if fname_low.endswith(".vdjstems"):
                disp = _clean_stem_display_name(entry.name)
                if not disp or disp == ".mp3" or disp.lower() in seen_stem_names:
                    continue
                seen_stem_names.add(disp.lower())
                src_token = f"vstem_m{m_idx}::{rel}"
                stems_catalog.append(
                    {
                        "id": src_token,
                        "name": disp,
                        "bank": label,
                        "ext": "vdjstems",
                        "sourceType": "vdjstems",
                        "baseUrl": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                    }
                )
            elif entry.suffix.lower() in AUDIO_EXTENSIONS and any(k in fname_low for k in stem_keywords):
                src_token = f"mfile_m{m_idx}::{rel}"
                samples.append(
                    {
                        "id": src_token,
                        "name": entry.stem,
                        "bank": "Stems Sueltos",
                        "vdjBank": "",
                        "vdjSlot": 0,
                        "ext": entry.suffix.lower().lstrip("."),
                        "sourceType": "extra",
                        "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                    }
                )

    # 5. Carpeta extra en Escritorio si tiene archivos
    if EXTRA_SAMPLES_DIR.is_dir():
        for root, _, files in os.walk(EXTRA_SAMPLES_DIR):
            for fname in sorted(files, key=lambda s: s.lower()):
                fpath = Path(root) / fname
                ext = fpath.suffix.lower()
                if ext in AUDIO_EXTENSIONS:
                    rel = fpath.relative_to(EXTRA_SAMPLES_DIR).as_posix()
                    src_token = f"extra::{rel}"
                    samples.append(
                        {
                            "id": src_token,
                            "name": fpath.stem,
                            "bank": "Escritorio Drums",
                            "vdjBank": "",
                            "vdjSlot": 0,
                            "ext": ext.lstrip("."),
                            "sourceType": "extra",
                            "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                        }
                    )

    return {
        "banks": banks,
        "samples": samples,
        "stems": stems_catalog,
        "samplerDir": str(sampler_root),
    }


def extract_vdjsample_audio(raw: bytes) -> tuple[bytes, str]:
    """Extrae el flujo Ogg Opus / WAV embebido dentro de un archivo .vdjsample de VirtualDJ."""
    if raw[:4] == b"VDJ\x00":
        ogg_pos = raw.find(b"OggS")
        if 0 <= ogg_pos < 4096:
            return raw[ogg_pos:], "audio/ogg"
        riff_pos = raw.find(b"RIFF")
        if 0 <= riff_pos < 4096:
            return raw[riff_pos:], "audio/wav"
        flac_pos = raw.find(b"fLaC")
        if 0 <= flac_pos < 4096:
            return raw[flac_pos:], "audio/flac"
        id3_pos = raw.find(b"ID3")
        if 0 <= id3_pos < 4096:
            return raw[id3_pos:], "audio/mpeg"
    return raw, "application/octet-stream"


def render_vdjstems_to_wav(target_file: Path, stem_part: str) -> Path:
    """
    Extrae con ffmpeg la pista solicitada de un archivo .vdjstems (o mezcla stems)
    en un archivo WAV PCM 16-bit en caché para reproducción instantánea en cualquier navegador.
    """
    STEM_CACHE_DIR.mkdir(parents=True, exist_ok=True)
    stat = target_file.stat()
    part = (stem_part or "vocal").lower().strip()
    cache_key = hashlib.sha1(f"{target_file}|{stat.st_mtime_ns}|{part}".encode("utf-8")).hexdigest()[:20]
    cached_wav = STEM_CACHE_DIR / f"{cache_key}_{part}.wav"

    if cached_wav.is_file() and cached_wav.stat().st_size > 256:
        return cached_wav

    ffmpeg_bin = shutil.which("ffmpeg") or "ffmpeg"
    tmp_out = STEM_CACHE_DIR / f".tmp_{cache_key}_{os.getpid()}.wav"

    if part in VDJSTEM_STREAMS:
        s_idx = VDJSTEM_STREAMS[part]
        cmd = [
            ffmpeg_bin, "-v", "error", "-y",
            "-i", str(target_file),
            "-map", f"0:a:{s_idx}",
            "-acodec", "pcm_s16le", "-ar", "44100", "-ac", "2",
            str(tmp_out),
        ]
    elif part == "drums":
        # Batería completa = Kick (4) + HiHat (1)
        cmd = [
            ffmpeg_bin, "-v", "error", "-y",
            "-i", str(target_file),
            "-filter_complex", "[0:a:1][0:a:4]amix=inputs=2:duration=longest:normalize=0[out]",
            "-map", "[out]",
            "-acodec", "pcm_s16le", "-ar", "44100", "-ac", "2",
            str(tmp_out),
        ]
    elif part == "inst_full":
        # Instrumental completo sin voz = HiHat (1) + Bass (2) + Instruments (3) + Kick (4)
        cmd = [
            ffmpeg_bin, "-v", "error", "-y",
            "-i", str(target_file),
            "-filter_complex", "[0:a:1][0:a:2][0:a:3][0:a:4]amix=inputs=4:duration=longest:normalize=0[out]",
            "-map", "[out]",
            "-acodec", "pcm_s16le", "-ar", "44100", "-ac", "2",
            str(tmp_out),
        ]
    else:
        # Mezcla completa de los 5 stems
        cmd = [
            ffmpeg_bin, "-v", "error", "-y",
            "-i", str(target_file),
            "-filter_complex", "[0:a:0][0:a:1][0:a:2][0:a:3][0:a:4]amix=inputs=5:duration=longest:normalize=0[out]",
            "-map", "[out]",
            "-acodec", "pcm_s16le", "-ar", "44100", "-ac", "2",
            str(tmp_out),
        ]

    subprocess.run(cmd, check=True, timeout=45)
    tmp_out.replace(cached_wav)
    return cached_wav


def guess_audio_mime(filename: str) -> str:
    ext = Path(filename).suffix.lower()
    mapping = {
        ".wav": "audio/wav",
        ".mp3": "audio/mpeg",
        ".ogg": "audio/ogg",
        ".opus": "audio/ogg",
        ".flac": "audio/flac",
        ".m4a": "audio/mp4",
        ".aac": "audio/aac",
    }
    if ext in mapping:
        return mapping[ext]
    guessed, _ = mimetypes.guess_type(filename)
    return guessed or "application/octet-stream"


def get_preset_path(vdj_dir: Path) -> Path:
    if vdj_dir.is_dir():
        return vdj_dir / "panel_fx_4decks.json"
    return SCRIPT_DIR / "panel_fx_4decks.json"


def get_padmaster_preset_path(vdj_dir: Path) -> Path:
    if vdj_dir.is_dir():
        return vdj_dir / "padmaster_sampler.json"
    return SCRIPT_DIR / "padmaster_sampler.json"


def _resolve_safe_path(root: Path, rel: str) -> Path | None:
    root_res = root.resolve()
    cand = (root_res / rel).resolve()
    if str(cand).startswith(str(root_res)) and cand.is_file():
        return cand
    return None


def get_active_pulse_monitor() -> str:
    """Detecta la fuente .monitor activa de PipeWire/PulseAudio para grabar el Master real."""
    try:
        out = subprocess.check_output(["pactl", "list", "short", "sources"], text=True, timeout=2)
        running = []
        monitors = []
        for line in out.splitlines():
            cols = line.split("\t")
            if len(cols) >= 2 and ".monitor" in cols[1]:
                monitors.append(cols[1])
                if "RUNNING" in line:
                    running.append(cols[1])
        if running:
            return running[0]
        def_sink = subprocess.check_output(["pactl", "get-default-sink"], text=True, timeout=2).strip()
        if def_sink:
            return f"{def_sink}.monitor"
        if monitors:
            return monitors[0]
    except Exception:
        pass
    return "default"


class MasterRecorderState:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.proc: subprocess.Popen | None = None
        self.filepath: Path | None = None
        self.started_at: float = 0.0
        self.source_name: str = ""

    def start(self, vdj_dir: Path) -> dict:
        with self.lock:
            if self.proc and self.proc.poll() is None:
                return {"ok": True, "alreadyRecording": True, "filename": self.filepath.name if self.filepath else ""}
            sampler_root = vdj_dir / "Sampler"
            bank_dir = sampler_root / "PADMASTER.bank"
            bank_dir.mkdir(parents=True, exist_ok=True)
            ts = time.strftime("%H%M%S")
            dest = bank_dir / f"MasterRec_{ts}.wav"
            mon = get_active_pulse_monitor()
            ffmpeg_bin = shutil.which("ffmpeg") or "ffmpeg"
            cmd = [
                ffmpeg_bin, "-v", "error", "-y",
                "-f", "pulse", "-i", mon,
                "-ac", "2", "-ar", "44100", "-acodec", "pcm_s16le",
                "-f", "wav", str(dest),
            ]
            self.proc = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.filepath = dest
            self.started_at = time.time()
            self.source_name = mon
            return {"ok": True, "recording": True, "filename": dest.name, "monitor": mon}

    def status(self) -> dict:
        with self.lock:
            active = self.proc is not None and self.proc.poll() is None
            elapsed = round(max(0.0, time.time() - self.started_at), 2) if active else 0.0
            peaks: list[float] = []
            if active and self.filepath and self.filepath.is_file():
                try:
                    size = self.filepath.stat().st_size
                    if size > 44:
                        # Leer hasta los últimos ~1.2 MB (~7s de stereo 44.1kHz) para forma de onda fluida en vivo
                        read_bytes = min(size - 44, 1200000)
                        with open(self.filepath, "rb") as f:
                            f.seek(max(44, size - read_bytes))
                            raw = f.read(read_bytes)
                        usable = len(raw) - (len(raw) % 2)
                        if usable > 0:
                            samples = array.array("h")
                            samples.frombytes(raw[:usable])
                            bars = 96
                            step = max(1, len(samples) // bars)
                            for b in range(bars):
                                seg = samples[b * step : (b + 1) * step : max(1, step // 32)]
                                if seg:
                                    mx = max(abs(x) for x in seg) / 32768.0
                                    peaks.append(round(min(1.0, mx), 3))
                                else:
                                    peaks.append(0.0)
                except Exception:
                    pass
            return {
                "ok": True,
                "recording": active,
                "elapsed": elapsed,
                "filename": self.filepath.name if self.filepath else "",
                "peaks": peaks,
            }

    def stop(self, vdj_dir: Path) -> dict:
        with self.lock:
            proc = self.proc
            dest = self.filepath
            self.proc = None
            if proc and proc.poll() is None:
                try:
                    proc.send_signal(signal.SIGINT)
                    proc.wait(timeout=3.0)
                except Exception:
                    try:
                        proc.terminate()
                        proc.wait(timeout=1.5)
                    except Exception:
                        proc.kill()
            if not dest or not dest.is_file() or dest.stat().st_size <= 44:
                return {"ok": False, "error": "No se capturó audio del Master"}
            sampler_root = vdj_dir / "Sampler"
            rel = dest.relative_to(sampler_root).as_posix()
            src_token = f"file::{rel}"
            return {
                "ok": True,
                "recording": False,
                "sample": {
                    "id": src_token,
                    "name": dest.stem,
                    "bank": "PADMASTER",
                    "vdjBank": "PADMASTER",
                    "vdjSlot": 0,
                    "ext": "wav",
                    "sourceType": "bank",
                    "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                },
            }


MASTER_REC = MasterRecorderState()


def _vdj_query_sync(base_url: str, token: str, script: str) -> str:
    url = f"{base_url.rstrip('/')}/query?{urllib.parse.urlencode({'script': script})}"
    headers = {"Content-Type": "text/plain; charset=utf-8"}
    if token:
        headers["Authorization"] = f"Bearer {token}"
    req = urllib.request.Request(url, headers=headers, method="GET")
    with urllib.request.urlopen(req, timeout=1.2) as resp:
        return resp.read().decode("utf-8", errors="replace").strip()


def _wine_path_to_linux(win_path: str) -> Path | None:
    p = (win_path or "").strip().strip('"')
    if not p:
        return None
    if p.startswith("/"):
        cand = Path(p)
        return cand if cand.is_file() else None
    if len(p) >= 3 and p[1:3] in (":\\", ":/"):
        drive = p[0].lower()
        rest = p[2:].replace("\\", "/").lstrip("/")
        if drive == "z":
            cand = Path("/") / rest
        else:
            cand = Path.home() / ".wine" / "dosdevices" / f"{drive}:" / rest
        if cand.is_file():
            return cand
    return None


def _detect_pitch_hz(samples: array.array, sr: int = 16000) -> float:
    """Detecta la frecuencia fundamental (Hz) de un segmento PCM mono usando autocorrelación."""
    n = len(samples)
    if n < 256:
        return 0.0
    # Energía RMS para descartar silencios
    rms = math.sqrt(sum(s * s for s in samples) / n) / 32768.0
    if rms < 0.015:
        return 0.0

    # Rango melódico ~130 Hz (C3) a ~1050 Hz (C6)
    min_lag = max(8, sr // 1050)
    max_lag = min(n // 2, sr // 130)
    if max_lag <= min_lag:
        return 0.0

    # Downsample ligero x2 si es largo para velocidad instantánea
    step = 2
    best_lag = 0
    best_corr = 0.0
    zero_e = sum(samples[i] * samples[i] for i in range(0, n - max_lag, step))
    if zero_e <= 0:
        return 0.0

    for lag in range(min_lag, max_lag):
        corr = 0.0
        for i in range(0, n - max_lag, step):
            corr += samples[i] * samples[i + lag]
        norm = corr / zero_e
        if norm > best_corr:
            best_corr = norm
            best_lag = lag

    if best_corr < 0.28 or best_lag == 0:
        return 0.0
    return sr / float(best_lag)


def extract_melody_for_piano_roll(base_url: str, token: str, req_deck: int = 0, stem_mode: str = "instruments") -> dict:
    """Extrae la melodía de 16 pasos de la canción actual en VirtualDJ (o del audio del Master)."""
    track_path: Path | None = None
    track_name = "Audio en Vivo (Master)"
    elapsed_sec = 0.0
    bpm = 125.0
    song_key = ""
    deck_used = 0

    try:
        decks_to_check = [req_deck] if req_deck in (1, 2, 3, 4) else [1, 2, 3, 4]
        chosen = None
        for d in decks_to_check:
            raw = _vdj_query_sync(
                base_url,
                token,
                f'get_text "`deck {d} play ? 1 : 0`|`deck {d} get_filepath`|`deck {d} get_time elapsed`|`deck {d} get_bpm`|`deck {d} get_key`|`deck {d} get_title`"',
            )
            parts = raw.split("|")
            if len(parts) >= 6:
                is_play = parts[0].strip() in ("1", "true")
                fpath = _wine_path_to_linux(parts[1])
                if fpath and (is_play or chosen is None):
                    # Convertir mm:ss.x o segundos a float
                    t_str = parts[2].strip()
                    t_sec = 0.0
                    try:
                        if ":" in t_str:
                            mm, ss = t_str.split(":", 1)
                            t_sec = float(mm) * 60.0 + float(ss)
                        else:
                            t_sec = float(t_str)
                    except Exception:
                        t_sec = 0.0
                    d_bpm = float(parts[3]) if parts[3].replace(".", "", 1).isdigit() else 125.0
                    chosen = (d, fpath, max(0.0, t_sec), d_bpm if d_bpm > 50 else 125.0, parts[4].strip(), parts[5].strip() or fpath.stem)
                    if is_play:
                        break
        if chosen:
            deck_used, track_path, elapsed_sec, bpm, song_key, track_name = chosen
    except Exception:
        pass

    step_sec = max(0.08, (60.0 / max(60.0, min(200.0, bpm))) / 4.0)
    total_sec = step_sec * 16.0
    sr = 16000
    ffmpeg_bin = shutil.which("ffmpeg") or "ffmpeg"
    source_used = "Master Live"

    if track_path and track_path.is_file():
        stem_file = Path(f"{track_path}.vdjstems")
        if stem_file.is_file():
            stream_idx = 0 if stem_mode == "vocal" else 3
            source_used = f"VDJ Stems ({'Voz' if stream_idx == 0 else 'Melodía'})"
            cmd = [
                ffmpeg_bin, "-v", "error",
                "-ss", f"{elapsed_sec:.2f}", "-t", f"{total_sec:.2f}",
                "-i", str(stem_file),
                "-map", f"0:a:{stream_idx}",
                "-af", "highpass=f=180,lowpass=f=1200",
                "-ac", "1", "-ar", str(sr), "-f", "s16le", "-",
            ]
        else:
            source_used = f"Deck {deck_used} Audio"
            cmd = [
                ffmpeg_bin, "-v", "error",
                "-ss", f"{elapsed_sec:.2f}", "-t", f"{total_sec:.2f}",
                "-i", str(track_path),
                "-af", "highpass=f=220,lowpass=f=1100",
                "-ac", "1", "-ar", str(sr), "-f", "s16le", "-",
            ]
    else:
        mon = get_active_pulse_monitor()
        source_used = f"Monitor Sistema ({total_sec:.1f}s)"
        cmd = [
            ffmpeg_bin, "-v", "error",
            "-f", "pulse", "-i", mon,
            "-t", f"{total_sec:.2f}",
            "-af", "highpass=f=200,lowpass=f=1200",
            "-ac", "1", "-ar", str(sr), "-f", "s16le", "-",
        ]

    raw_pcm = subprocess.check_output(cmd, timeout=15)
    usable = len(raw_pcm) - (len(raw_pcm) % 2)
    pcm = array.array("h")
    pcm.frombytes(raw_pcm[:usable])

    # 8 filas del Piano Roll: 0=C5, 1=B4, 2=A4, 3=G4, 4=F4, 5=E4, 6=D4, 7=C4
    row_notes = [
        (0, "C5", 523.25), (1, "B4", 493.88), (2, "A4", 440.00), (3, "G4", 392.00),
        (4, "F4", 349.23), (5, "E4", 329.63), (6, "D4", 293.66), (7, "C4", 261.63),
    ]
    pattern = [[False] * 16 for _ in range(8)]
    notes_detected: list[str] = []
    step_samples = max(256, len(pcm) // 16)

    for s_idx in range(16):
        seg = pcm[s_idx * step_samples : (s_idx + 1) * step_samples]
        f0 = _detect_pitch_hz(seg, sr)
        if f0 > 0:
            # Plegar octava al rango C4 (261.63) .. C5 (523.25)
            while f0 < 246.94:
                f0 *= 2.0
            while f0 > 554.37:
                f0 /= 2.0
            best_row, best_name, _ = min(row_notes, key=lambda rn: abs(math.log2(f0 / rn[2])))
            pattern[best_row][s_idx] = True
            notes_detected.append(best_name)
        else:
            notes_detected.append("—")

    return {
        "ok": True,
        "trackName": track_name,
        "deck": deck_used,
        "bpm": round(bpm, 1),
        "key": song_key,
        "sourceUsed": source_used,
        "pattern": pattern,
        "notesDetected": notes_detected,
    }


# =============================================================================
# SEPARADOR REAL DE 4 STEMS CON IA (Demucs HTDemucs + CUDA / CPU + Caché MP3)
# =============================================================================
STEMS_CACHE_DIR = SCRIPT_DIR / "stems_cache"
STEM_MAP_DEMUCS = {
    "vocals": "vocal",
    "other": "instru",
    "bass": "bass",
    "drums": "beat",
}


def _find_demucs_bin() -> str | None:
    candidates = [
        Path.home() / "stems-env" / "bin" / "demucs",
        Path.home() / "stems-env" / "Scripts" / "demucs.exe",
        SCRIPT_DIR / "stems-env" / "bin" / "demucs",
    ]
    for c in candidates:
        if c.is_file():
            return str(c)
    return shutil.which("demucs")


class AIStemManager:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._gpu_sem = threading.Semaphore(1)
        self._jobs: dict[str, dict] = {}
        self.demucs_bin = _find_demucs_bin()
        self.ffmpeg_bin = shutil.which("ffmpeg")
        self.has_cuda = bool(shutil.which("nvidia-smi"))

    def _urls_for(self, track_id: str) -> dict[str, str]:
        return {
            k: f"/stems/{track_id}/{k}.mp3"
            for k in ("vocal", "instru", "bass", "beat")
        }

    def is_cached(self, track_id: str) -> bool:
        d = STEMS_CACHE_DIR / track_id
        return all((d / f"{k}.mp3").is_file() for k in ("vocal", "instru", "bass", "beat"))

    def get_status(self, track_id: str) -> dict:
        if not re.match(r"^[a-f0-9]{8,32}$", track_id or ""):
            return {"ok": False, "status": "error", "error": "ID inválido"}
        if self.is_cached(track_id):
            return {"ok": True, "status": "ready", "trackId": track_id, "urls": self._urls_for(track_id)}
        with self._lock:
            job = self._jobs.get(track_id)
            if job:
                return {"ok": True, "trackId": track_id, **job}
        return {"ok": True, "status": "missing", "trackId": track_id}

    def submit(self, audio_bytes: bytes, filename: str) -> dict:
        if not self.demucs_bin:
            return {"ok": False, "status": "unavailable", "error": "Demucs no instalado en ~/stems-env"}
        if not audio_bytes:
            return {"ok": False, "status": "error", "error": "Archivo vacío"}

        track_id = hashlib.sha1(audio_bytes).hexdigest()[:16]
        if self.is_cached(track_id):
            return {"ok": True, "status": "ready", "trackId": track_id, "urls": self._urls_for(track_id)}

        with self._lock:
            existing = self._jobs.get(track_id)
            if existing and existing.get("status") == "processing":
                return {"ok": True, "status": "processing", "trackId": track_id}
            self._jobs[track_id] = {"status": "processing", "message": "Separando 4 Stems IA..."}

        ext = Path(filename or "track.mp3").suffix.lower()
        if ext not in AUDIO_EXTENSIONS:
            ext = ".mp3"

        t = threading.Thread(
            target=self._run_job,
            args=(track_id, audio_bytes, ext),
            daemon=True,
        )
        t.start()
        return {"ok": True, "status": "processing", "trackId": track_id}

    def _run_job(self, track_id: str, audio_bytes: bytes, ext: str) -> None:
        with self._gpu_sem:
            tmp_dir = Path(tempfile.mkdtemp(prefix=f"fxstems_{track_id}_"))
            try:
                in_file = tmp_dir / f"input{ext}"
                in_file.write_bytes(audio_bytes)
                out_root = tmp_dir / "out"
                out_root.mkdir(parents=True, exist_ok=True)

                device = "cuda" if self.has_cuda else "cpu"
                cmd = [
                    self.demucs_bin,
                    "-n", "htdemucs",
                    "-d", device,
                    "--segment", "7",
                    "-o", str(out_root),
                    str(in_file),
                ]
                res = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
                if res.returncode != 0 and device == "cuda":
                    # Reintento automático en CPU si CUDA fallara
                    cmd[cmd.index("cuda")] = "cpu"
                    res = subprocess.run(cmd, capture_output=True, text=True, timeout=420)
                if res.returncode != 0:
                    err = (res.stderr or res.stdout or "Error en Demucs").strip().splitlines()[-1][:200]
                    with self._lock:
                        self._jobs[track_id] = {"status": "error", "error": err}
                    return

                stem_src_dir = out_root / "htdemucs" / in_file.stem
                dest_dir = STEMS_CACHE_DIR / track_id
                dest_dir.mkdir(parents=True, exist_ok=True)

                for dem_name, fx_name in STEM_MAP_DEMUCS.items():
                    wav_path = stem_src_dir / f"{dem_name}.wav"
                    if not wav_path.is_file():
                        raise RuntimeError(f"Falta stem {dem_name}.wav")
                    mp3_dest = dest_dir / f"{fx_name}.mp3"
                    if self.ffmpeg_bin:
                        subprocess.run(
                            [
                                self.ffmpeg_bin, "-y", "-loglevel", "error",
                                "-i", str(wav_path),
                                "-codec:a", "libmp3lame", "-b:a", "192k",
                                str(mp3_dest),
                            ],
                            check=True,
                            timeout=60,
                        )
                    else:
                        shutil.copy2(wav_path, mp3_dest)

                with self._lock:
                    self._jobs[track_id] = {
                        "status": "ready",
                        "urls": self._urls_for(track_id),
                    }
            except Exception as exc:
                with self._lock:
                    self._jobs[track_id] = {"status": "error", "error": str(exc)[:200]}
            finally:
                shutil.rmtree(tmp_dir, ignore_errors=True)


AI_STEMS = AIStemManager()


class PanelHandler(BaseHTTPRequestHandler):
    vdj_dir: Path = Path(DEFAULT_VDJ_DIR)

    def log_message(self, fmt: str, *args) -> None:
        if self.path.startswith(("/api/vdj", "/api/sample-audio")):
            return
        sys.stderr.write("[PADMASTER VDJ] " + (fmt % args) + "\n")

    def _send_json(self, status: int, payload: dict) -> None:
        raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def _send_bytes(self, status: int, data: bytes, content_type: str, cache: str = "public, max-age=3600") -> None:
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", cache)
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self) -> None:
        parsed = urllib.parse.urlparse(self.path)

        if parsed.path in ("/", "/index.html", "/panel_efectos_dj.html"):
            if not HTML_FILE.is_file():
                self._send_json(404, {"ok": False, "error": f"No se encontró {HTML_FILE}"})
                return
            self._send_bytes(200, HTML_FILE.read_bytes(), "text/html; charset=utf-8", "no-store")
            return

        if parsed.path in ("/phone", "/phone.html", "/phone_live.html"):
            if not PHONE_HTML_FILE.is_file():
                self._send_json(404, {"ok": False, "error": "phone_live.html no encontrado"})
                return
            self._send_bytes(200, PHONE_HTML_FILE.read_bytes(), "text/html; charset=utf-8", "no-store")
            return

        if parsed.path == "/api/midi/phone-events":
            qs = urllib.parse.parse_qs(parsed.query)
            try:
                since = int((qs.get("since") or ["0"])[0])
            except Exception:
                since = 0
            with PHONE_MIDI_LOCK:
                evts = [e for e in PHONE_MIDI_EVENTS if e["seq"] > since]
                latest = PHONE_MIDI_SEQ
            self._send_json(200, {"ok": True, "latest": latest, "events": evts})
            return

        if parsed.path in ("/panel_fx.css", "/tailwindcss.min.js", "/padmaster_sampler.js", "/padmaster_sampler.css", "/panel-fx-vdj.svg"):
            asset_file = SCRIPT_DIR / parsed.path.lstrip("/")
            if asset_file.is_file():
                mime_map = {
                    ".js": "application/javascript; charset=utf-8",
                    ".css": "text/css; charset=utf-8",
                    ".svg": "image/svg+xml",
                }
                ctype = mime_map.get(asset_file.suffix.lower(), "application/octet-stream")
                cache_hdr = "public, max-age=86400" if asset_file.name == "tailwindcss.min.js" else "no-store"
                self._send_bytes(200, asset_file.read_bytes(), ctype, cache_hdr)
                return

        if parsed.path == "/api/stems-status":
            qs = urllib.parse.parse_qs(parsed.query)
            track_id = (qs.get("id") or [""])[0]
            self._send_json(200, AI_STEMS.get_status(track_id))
            return

        if parsed.path.startswith("/stems/"):
            parts = parsed.path.strip("/").split("/")
            if len(parts) == 3 and re.match(r"^[a-f0-9]{8,32}$", parts[1]) and parts[2] in ("vocal.mp3", "instru.mp3", "bass.mp3", "beat.mp3"):
                stem_file = STEMS_CACHE_DIR / parts[1] / parts[2]
                if stem_file.is_file():
                    total = stem_file.stat().st_size
                    range_hdr = self.headers.get("Range")
                    if range_hdr and range_hdr.startswith("bytes="):
                        try:
                            spec = range_hdr[6:].split(",")[0].strip()
                            s_str, e_str = spec.split("-", 1)
                            start = int(s_str) if s_str else 0
                            end = int(e_str) if e_str else total - 1
                            start = max(0, min(start, total - 1))
                            end = max(start, min(end, total - 1))
                            chunk_len = end - start + 1
                            with stem_file.open("rb") as fh:
                                fh.seek(start)
                                chunk = fh.read(chunk_len)
                            self.send_response(206)
                            self.send_header("Content-Type", "audio/mpeg")
                            self.send_header("Accept-Ranges", "bytes")
                            self.send_header("Content-Range", f"bytes {start}-{end}/{total}")
                            self.send_header("Content-Length", str(len(chunk)))
                            self.send_header("Cache-Control", "public, max-age=86400")
                            self.end_headers()
                            self.wfile.write(chunk)
                            return
                        except Exception:
                            pass
                    raw = stem_file.read_bytes()
                    self.send_response(200)
                    self.send_header("Content-Type", "audio/mpeg")
                    self.send_header("Accept-Ranges", "bytes")
                    self.send_header("Content-Length", str(len(raw)))
                    self.send_header("Cache-Control", "public, max-age=86400")
                    self.end_headers()
                    self.wfile.write(raw)
                    return
            self._send_json(404, {"ok": False, "error": "Stem no encontrado"})
            return

        if parsed.path == "/api/adb/status":
            qs = urllib.parse.parse_qs(parsed.query)
            srv_port = self.server.server_address[1] if hasattr(self.server, "server_address") else DEFAULT_PANEL_PORT
            if (qs.get("refresh") or ["0"])[0] == "1":
                devs = _adb_auto_sync_once(srv_port)
            else:
                with ADB_LOCK:
                    devs = list(ADB_CONNECTED_DEVICES)
            self._send_json(200, {"ok": True, "devices": devs, "count": len(devs), "port": srv_port})
            return

        if parsed.path == "/api/info":
            plugins = scan_vdj_sound_effects(self.vdj_dir)
            catalog = scan_vdj_full_catalog(self.vdj_dir, plugins)
            preset_path = get_preset_path(self.vdj_dir)
            sample_data = scan_vdj_samples(self.vdj_dir)
            lan_ip = _get_lan_ip()
            srv_port = self.server.server_address[1] if hasattr(self.server, "server_address") else DEFAULT_PANEL_PORT
            with ADB_LOCK:
                adb_devs = list(ADB_CONNECTED_DEVICES)
            self._send_json(
                200,
                {
                    "ok": True,
                    "bridge": True,
                    "vdjDir": str(self.vdj_dir),
                    "vdjDirExists": self.vdj_dir.is_dir(),
                    "presetPath": str(preset_path),
                    "plugins": plugins,
                    "catalog": catalog,
                    "sampleCount": len(sample_data["samples"]),
                    "stemTrackCount": len(sample_data["stems"]),
                    "samplerBanks": sample_data["banks"],
                    "lanIp": lan_ip,
                    "phoneUrl": f"http://{lan_ip}:{srv_port}/phone",
                    "adbDevices": adb_devs,
                },
            )
            return

        if parsed.path == "/api/samples":
            sample_data = scan_vdj_samples(self.vdj_dir)
            self._send_json(200, {"ok": True, **sample_data})
            return

        if parsed.path == "/api/sample-audio":
            qs = urllib.parse.parse_qs(parsed.query)
            src = (qs.get("src") or [""])[0]
            stem_part = (qs.get("stem") or ["vocal"])[0]
            sampler_root = self.vdj_dir / "Sampler"

            try:
                # Extracción de pista desde contenedor .vdjstems (en Sampler o en Música)
                if src.startswith("vstem_sampler::"):
                    rel = src[len("vstem_sampler::"):]
                    target = _resolve_safe_path(sampler_root, rel)
                    if not target:
                        self._send_json(404, {"ok": False, "error": "Archivo .vdjstems no encontrado"})
                        return
                    wav_file = render_vdjstems_to_wav(target, stem_part)
                    self._send_bytes(200, wav_file.read_bytes(), "audio/wav")
                    return

                for m_idx, m_dir in enumerate(MUSICA_DIRS):
                    prefix = f"vstem_m{m_idx}::"
                    if src.startswith(prefix):
                        rel = src[len(prefix):]
                        target = _resolve_safe_path(m_dir, rel)
                        if not target:
                            self._send_json(404, {"ok": False, "error": "Stem de Música no encontrado"})
                            return
                        wav_file = render_vdjstems_to_wav(target, stem_part)
                        self._send_bytes(200, wav_file.read_bytes(), "audio/wav")
                        return

                    mprefix = f"mfile_m{m_idx}::"
                    if src.startswith(mprefix):
                        rel = src[len(mprefix):]
                        target = _resolve_safe_path(m_dir, rel)
                        if not target:
                            self._send_json(404, {"ok": False, "error": "Audio de Música no encontrado"})
                            return
                        self._send_bytes(200, target.read_bytes(), guess_audio_mime(target.name))
                        return

                if src.startswith("file::"):
                    rel = src[len("file::"):]
                    target = _resolve_safe_path(sampler_root, rel)
                    if not target:
                        self._send_json(404, {"ok": False, "error": "Sample no encontrado"})
                        return
                    raw = target.read_bytes()
                    if target.suffix.lower() == ".vdjsample":
                        audio_bytes, mime = extract_vdjsample_audio(raw)
                        self._send_bytes(200, audio_bytes, mime)
                    else:
                        self._send_bytes(200, raw, guess_audio_mime(target.name))
                    return

                if src.startswith("extra::"):
                    rel = src[len("extra::"):]
                    target = _resolve_safe_path(EXTRA_SAMPLES_DIR, rel)
                    if not target:
                        self._send_json(404, {"ok": False, "error": "Sample extra no encontrado"})
                        return
                    self._send_bytes(200, target.read_bytes(), guess_audio_mime(target.name))
                    return

                if src.startswith("zip::"):
                    rest = src[len("zip::"):]
                    zip_rel, inner_name = rest.split("::", 1)
                    zip_target = _resolve_safe_path(sampler_root, zip_rel)
                    if not zip_target:
                        self._send_json(404, {"ok": False, "error": "Paquete ZIP no encontrado"})
                        return
                    with zipfile.ZipFile(zip_target, "r") as zf:
                        raw = zf.read(inner_name)
                    self._send_bytes(200, raw, guess_audio_mime(inner_name))
                    return
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
                return

            self._send_json(400, {"ok": False, "error": "Origen de sample inválido"})
            return

        if parsed.path == "/api/preset":
            preset_path = get_preset_path(self.vdj_dir)
            if preset_path.is_file():
                try:
                    content = json.loads(preset_path.read_text(encoding="utf-8"))
                    self._send_json(200, {"ok": True, "preset": content, "path": str(preset_path)})
                    return
                except Exception as exc:
                    self._send_json(500, {"ok": False, "error": str(exc)})
                    return
            self._send_json(200, {"ok": True, "preset": None, "path": str(preset_path)})
            return

        if parsed.path == "/api/master-rec/status":
            self._send_json(200, MASTER_REC.status())
            return

        if parsed.path == "/api/padmaster":
            pm_path = get_padmaster_preset_path(self.vdj_dir)
            if pm_path.is_file():
                try:
                    content = json.loads(pm_path.read_text(encoding="utf-8"))
                    self._send_json(200, {"ok": True, "padmaster": content, "path": str(pm_path)})
                    return
                except Exception as exc:
                    self._send_json(500, {"ok": False, "error": str(exc)})
                    return
            self._send_json(200, {"ok": True, "padmaster": None, "path": str(pm_path)})
            return

        self._send_json(404, {"ok": False, "error": "Ruta no encontrada"})

    def do_POST(self) -> None:
        parsed = urllib.parse.urlparse(self.path)
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length) if length > 0 else b"{}"

        if parsed.path == "/api/separate-stems":
            fname = urllib.parse.unquote(self.headers.get("X-Filename", "track.mp3"))
            self._send_json(200, AI_STEMS.submit(body, fname))
            return

        try:
            data = json.loads(body.decode("utf-8"))
        except Exception as exc:
            self._send_json(400, {"ok": False, "error": f"JSON inválido: {exc}"})
            return

        if parsed.path == "/api/master-rec/start":
            try:
                self._send_json(200, MASTER_REC.start(self.vdj_dir))
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/master-rec/stop":
            try:
                self._send_json(200, MASTER_REC.stop(self.vdj_dir))
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/piano/extract-melody":
            try:
                base_url = str(data.get("baseUrl") or DEFAULT_VDJ_URL).rstrip("/")
                token = str(data.get("token") or "").strip()
                req_deck = int(data.get("deck") or 0)
                stem_mode = str(data.get("stemMode") or "instruments").strip()
                result = extract_melody_for_piano_roll(base_url, token, req_deck, stem_mode)
                self._send_json(200, result)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/preset":
            preset_path = get_preset_path(self.vdj_dir)
            try:
                preset_path.parent.mkdir(parents=True, exist_ok=True)
                preset_path.write_text(
                    json.dumps(data.get("preset"), ensure_ascii=False, indent=2),
                    encoding="utf-8",
                )
                self._send_json(200, {"ok": True, "path": str(preset_path)})
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/padmaster":
            pm_path = get_padmaster_preset_path(self.vdj_dir)
            try:
                pm_path.parent.mkdir(parents=True, exist_ok=True)
                pm_path.write_text(
                    json.dumps(data.get("padmaster"), ensure_ascii=False, indent=2),
                    encoding="utf-8",
                )
                self._send_json(200, {"ok": True, "path": str(pm_path)})
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/upload-sample":
            try:
                raw_name = str(data.get("filename") or "sample.wav").strip()
                bank_raw = str(data.get("bank") or "PADMASTER").strip()
                stem_part = str(data.get("stem") or "vocal").strip()
                b64_payload = str(data.get("dataBase64") or "").strip()
                if "," in b64_payload and b64_payload.startswith("data:"):
                    b64_payload = b64_payload.split(",", 1)[1]
                audio_bytes = base64.b64decode(b64_payload)

                safe_bank = re.sub(r"[^A-Za-z0-9 _\-]", "", bank_raw).strip() or "PADMASTER"
                sampler_root = self.vdj_dir / "Sampler"
                bank_dir = sampler_root / f"{safe_bank}.bank"
                bank_dir.mkdir(parents=True, exist_ok=True)

                is_vdjstems = raw_name.lower().endswith((".vdjstems", ".mka", ".stem.mp4"))
                if is_vdjstems:
                    clean_base = re.sub(r"[^A-Za-z0-9 _\-\(\)]", "", _clean_stem_display_name(raw_name)).strip() or f"Stem_{int(time.time())}"
                    dest = bank_dir / f"{clean_base}.vdjstems"
                    dest.write_bytes(audio_bytes)
                    rel = dest.relative_to(sampler_root).as_posix()
                    src_token = f"vstem_sampler::{rel}"
                    base_url = f"/api/sample-audio?src={urllib.parse.quote(src_token)}"
                    self._send_json(
                        200,
                        {
                            "ok": True,
                            "isStems": True,
                            "stemEntry": {
                                "id": src_token,
                                "name": clean_base,
                                "bank": f"{safe_bank} (Stems)",
                                "ext": "vdjstems",
                                "sourceType": "vdjstems",
                                "baseUrl": base_url,
                            },
                            "sample": {
                                "id": f"{src_token}::stem={stem_part}",
                                "name": f"{clean_base} ({stem_part.upper()})",
                                "bank": safe_bank,
                                "vdjBank": "",
                                "vdjSlot": 0,
                                "ext": "vdjstems",
                                "sourceType": "vdjstems",
                                "stemBaseId": src_token,
                                "stemPart": stem_part,
                                "url": f"{base_url}&stem={urllib.parse.quote(stem_part)}",
                            },
                        },
                    )
                    return

                p_obj = Path(raw_name)
                ext = p_obj.suffix.lower()
                if ext not in AUDIO_EXTENSIONS:
                    ext = ".wav"
                safe_stem = re.sub(r"[^A-Za-z0-9 _\-\(\)]", "", p_obj.stem).strip() or f"Sample_{int(time.time())}"

                dest = bank_dir / f"{safe_stem}{ext}"
                dest.write_bytes(audio_bytes)

                rel = dest.relative_to(sampler_root).as_posix()
                src_token = f"file::{rel}"
                sample_info = {
                    "id": src_token,
                    "name": safe_stem,
                    "bank": safe_bank,
                    "vdjBank": safe_bank,
                    "vdjSlot": 0,
                    "ext": ext.lstrip("."),
                    "sourceType": "bank",
                    "url": f"/api/sample-audio?src={urllib.parse.quote(src_token)}",
                }
                self._send_json(200, {"ok": True, "isStems": False, "sample": sample_info, "savedPath": str(dest)})
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/midi/phone-event":
            global PHONE_MIDI_SEQ
            evt_type = str(data.get("type") or "noteon")
            note = max(0, min(127, int(data.get("note") or 60)))
            velocity = max(0, min(127, int(data.get("velocity") or 110)))
            label = str(data.get("label") or "")[:24]
            pad = int(data.get("pad") or 0)
            with PHONE_MIDI_LOCK:
                PHONE_MIDI_SEQ += 1
                evt = {
                    "seq": PHONE_MIDI_SEQ,
                    "type": evt_type,
                    "note": note,
                    "velocity": velocity,
                    "label": label,
                    "pad": pad,
                    "ts": time.time(),
                }
                PHONE_MIDI_EVENTS.append(evt)
            self._send_json(200, {"ok": True, "seq": evt["seq"]})
            return

        if parsed.path == "/api/vdj":
            base_url = str(data.get("baseUrl") or DEFAULT_VDJ_URL).rstrip("/")
            mode = "query" if data.get("mode") == "query" else "execute"
            script = str(data.get("script") or "").strip()
            token = str(data.get("token") or "").strip()

            if not script:
                self._send_json(400, {"ok": False, "error": "VDJScript vacío"})
                return

            target_parsed = urllib.parse.urlparse(base_url)
            if target_parsed.scheme not in ("http", "https"):
                self._send_json(400, {"ok": False, "error": "Esquema URL inválido"})
                return

            qs = {"script": script}
            headers = {"Content-Type": "text/plain; charset=utf-8"}
            if token:
                headers["Authorization"] = f"Bearer {token}"

            url = f"{base_url}/{mode}?{urllib.parse.urlencode(qs)}"
            req = urllib.request.Request(url, headers=headers, method="GET")

            try:
                with urllib.request.urlopen(req, timeout=1.2) as resp:
                    reply = resp.read().decode("utf-8", errors="replace").strip()
                    self._send_json(200, {"ok": True, "result": reply})
            except urllib.error.HTTPError as http_err:
                err_txt = http_err.read().decode("utf-8", errors="replace").strip()
                self._send_json(
                    200,
                    {
                        "ok": False,
                        "status": http_err.code,
                        "error": f"HTTP {http_err.code}: {err_txt or http_err.reason}",
                    },
                )
            except Exception as exc:
                self._send_json(
                    200,
                    {
                        "ok": False,
                        "error": f"No se pudo conectar a VirtualDJ en {base_url} ({exc})",
                    },
                )
            return

        self._send_json(404, {"ok": False, "error": "Ruta no encontrada"})


def open_app_window(url: str) -> None:
    time.sleep(0.4)
    if sys.platform == "win32":
        win_browsers = [
            Path(os.environ.get("PROGRAMFILES(X86)", r"C:\Program Files (x86)")) / "Microsoft" / "Edge" / "Application" / "msedge.exe",
            Path(os.environ.get("PROGRAMFILES", r"C:\Program Files")) / "Google" / "Chrome" / "Application" / "chrome.exe",
            Path(os.environ.get("LOCALAPPDATA", "")) / "Google" / "Chrome" / "Application" / "chrome.exe",
        ]
        for wb in win_browsers:
            if wb.is_file():
                try:
                    subprocess.Popen([str(wb), f"--app={url}"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    return
                except Exception:
                    pass
    for browser_bin in ("chromium", "chromium-browser", "google-chrome", "brave-browser", "brave", "msedge", "chrome"):
        path = shutil.which(browser_bin)
        if path:
            try:
                subprocess.Popen(
                    [path, f"--app={url}"],
                    stdout=subprocess.DEVNULL,
                    stderr=subprocess.DEVNULL,
                )
                return
            except Exception:
                pass
    webbrowser.open(url)


# =========================================================================
# DETECCIÓN AUTOMÁTICA DE ADB (USB + WI-FI mDNS) Y TÚNEL REVERSE AUTOMÁTICO
# =========================================================================
ADB_LOCK = threading.Lock()
ADB_CONNECTED_DEVICES: list[dict] = []
ADB_REVERSED_SERIALS: set[str] = set()


def _find_adb_bin() -> str | None:
    found = shutil.which("adb")
    if found:
        return found
    candidates = [
        Path.home() / "Android" / "Sdk" / "platform-tools" / ("adb.exe" if sys.platform == "win32" else "adb"),
        Path.home() / ".local" / "bin" / "adb",
    ]
    for c in candidates:
        if c.is_file():
            return str(c)
    return None


def _adb_auto_sync_once(port: int = DEFAULT_PANEL_PORT) -> list[dict]:
    adb = _find_adb_bin()
    if not adb:
        with ADB_LOCK:
            ADB_CONNECTED_DEVICES.clear()
        return []

    creationflags = getattr(subprocess, "CREATE_NO_WINDOW", 0) if sys.platform == "win32" else 0
    # 1. Descubrir ADB inalámbrico por mDNS y conectar automáticamente si no está conectado
    try:
        mdns = subprocess.run(
            [adb, "mdns", "services"],
            capture_output=True, text=True, timeout=2.5, creationflags=creationflags
        )
        mdns_endpoints: list[str] = []
        for line in (mdns.stdout or "").splitlines():
            m = re.search(r"(\d+\.\d+\.\d+\.\d+:\d+)", line)
            if m and ("_adb._tcp" in line or "_adb-tls-connect._tcp" in line):
                ep = m.group(1)
                if ep not in mdns_endpoints:
                    mdns_endpoints.append(ep)
    except Exception:
        mdns_endpoints = []

    # 2. Listar dispositivos actuales (USB + Wi-Fi)
    devices: list[dict] = []
    connected_serials: set[str] = set()
    try:
        res = subprocess.run(
            [adb, "devices", "-l"],
            capture_output=True, text=True, timeout=2.5, creationflags=creationflags
        )
        for line in (res.stdout or "").splitlines()[1:]:
            line = line.strip()
            if not line or "\t" not in line and " device " not in line:
                continue
            parts = line.split()
            if len(parts) >= 2 and parts[1] == "device":
                serial = parts[0]
                connected_serials.add(serial)
                model = serial
                for p in parts[2:]:
                    if p.startswith("model:"):
                        model = p.split(":", 1)[1]
                transport = "wifi" if (":" in serial or "_adb-tls" in serial) else "usb"
                devices.append({"serial": serial, "model": model, "transport": transport})
    except Exception:
        pass

    # Conectar endpoints mDNS inalámbricos si todavía no hay conexión inalámbrica activa
    for ep in mdns_endpoints:
        if ep not in connected_serials:
            try:
                subprocess.run(
                    [adb, "connect", ep],
                    capture_output=True, text=True, timeout=2.0, creationflags=creationflags
                )
            except Exception:
                pass

    # 3. Aplicar automáticamente `adb -s <serial> reverse tcp:<port> tcp:<port>` en todos los dispositivos activos
    for dev in devices:
        serial = dev["serial"]
        try:
            r = subprocess.run(
                [adb, "-s", serial, "reverse", f"tcp:{port}", f"tcp:{port}"],
                capture_output=True, text=True, timeout=2.5, creationflags=creationflags
            )
            dev["reversed"] = (r.returncode == 0)
            if dev["reversed"]:
                ADB_REVERSED_SERIALS.add(serial)
        except Exception:
            dev["reversed"] = False

    with ADB_LOCK:
        ADB_CONNECTED_DEVICES.clear()
        ADB_CONNECTED_DEVICES.extend(devices)
        return list(ADB_CONNECTED_DEVICES)


def _start_adb_monitor(port: int = DEFAULT_PANEL_PORT) -> None:
    def _loop() -> None:
        while True:
            try:
                _adb_auto_sync_once(port)
            except Exception:
                pass
            time.sleep(4.0)

    threading.Thread(target=_loop, daemon=True, name="fxstudio-adb-monitor").start()


def main() -> None:
    parser = argparse.ArgumentParser(description="Puente y lanzador PADMASTER (FX 4 Decks + Sampler 8×8 + Stems) para VirtualDJ")
    parser.add_argument(
        "--vdj-dir",
        default=os.environ.get("VDJ_DIR", DEFAULT_VDJ_DIR),
        help="Ruta de tu carpeta VirtualDJ (por defecto: %(default)s)",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=DEFAULT_PANEL_PORT,
        help="Puerto local para abrir PADMASTER (por defecto: %(default)s)",
    )
    parser.add_argument(
        "--no-browser",
        action="store_true",
        help="No abrir ventana del navegador automáticamente",
    )
    args = parser.parse_args()

    PanelHandler.vdj_dir = Path(args.vdj_dir).expanduser()
    plugins = scan_vdj_sound_effects(PanelHandler.vdj_dir)
    sample_info = scan_vdj_samples(PanelHandler.vdj_dir)
    panel_url = f"http://127.0.0.1:{args.port}"

    ThreadingHTTPServer.allow_reuse_address = True
    try:
        server = ThreadingHTTPServer(("0.0.0.0", args.port), PanelHandler)
    except OSError:
        print(f"[PADMASTER VDJ] El servidor ya está activo en {panel_url}. Abriendo ventana...")
        if not args.no_browser:
            open_app_window(panel_url)
        return

    print("=" * 72)
    print("  PADMASTER — PANEL FX 4 DECKS + SAMPLER 8×8 + MOTOR STEMS (.vdjstems)")
    print("=" * 72)
    print(f"  Consola local     : {panel_url}")
    print(f"  Carpeta VirtualDJ : {PanelHandler.vdj_dir}")
    print(f"  Plugins FX        : {len(plugins)} efectos detectados")
    print(f"  Samples / Packs   : {len(sample_info['samples'])} audios detectados")
    print(f"  Stems (.vdjstems) : {len(sample_info['stems'])} pistas multipista listas (Voz/Inst/Bajo/Kick/Hat)")
    print("=" * 72)

    _start_adb_monitor(args.port)
    if not args.no_browser:
        threading.Thread(target=open_app_window, args=(panel_url,), daemon=True).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nCerrando puente PADMASTER...")
        server.server_close()


if __name__ == "__main__":
    main()
