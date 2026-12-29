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
DEFAULT_PANEL_PORT = 8770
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
STUDIO_HTML_FILE = SCRIPT_DIR / "panel_fx_studio.html"
PHONE_HTML_FILE = SCRIPT_DIR / "phone_live.html"
SAMPLES_SEARCH_DIRS = [
    SCRIPT_DIR / "samples",
    SCRIPT_DIR.parent / "samples",
    SCRIPT_DIR.parent / "wpf-app" / "dist" / "samples",
]
STUDIO_PAGE_ROUTES = {
    "/": "panel_fx_studio.html",
    "/index.html": "panel_fx_studio.html",
    "/studio": "panel_fx_studio.html",
    "/panel_fx_studio.html": "panel_fx_studio.html",
    "/classic": "panel_efectos_dj.html",
    "/panel_efectos_dj.html": "panel_efectos_dj.html",
    "/piano": "ventana_piano.html",
    "/ventana_piano.html": "ventana_piano.html",
    "/midi": "ventana_midi.html",
    "/ventana_midi.html": "ventana_midi.html",
    "/mic": "ventana_microfono.html",
    "/microfono": "ventana_microfono.html",
    "/ventana_microfono.html": "ventana_microfono.html",
    "/demucs": "ventana_demucs.html",
    "/ventana_demucs.html": "ventana_demucs.html",
    "/conectar": "ventana_conectar.html",
    "/ventana_conectar.html": "ventana_conectar.html",
    "/barra": "ventana_barra.html",
    "/ventana_barra.html": "ventana_barra.html",
    "/config": "ventana_config.html",
    "/ventana_config.html": "ventana_config.html",
    "/stream": "ventana_stream.html",
    "/restream": "ventana_stream.html",
    "/ventana_stream.html": "ventana_stream.html",
    "/studio_tools.html": "studio_tools.html",
    "/phone": "phone_live.html",
    "/phone.html": "phone_live.html",
    "/phone_live.html": "phone_live.html",
}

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
# SEPARADOR REAL DE 4 STEMS CON IA (Demucs HTDemucs_FT + <Música>/Stems_Demucs)
# =============================================================================
DEMUCS_CONFIG_PATH = SCRIPT_DIR / "demucs_library_config.json"
MUSIC_SCAN_EXTENSIONS = AUDIO_EXTENSIONS - {".vdjsample"}


def _default_music_dir() -> Path:
    for candidate in (Path.home() / "Música", Path.home() / "Music"):
        if candidate.is_dir():
            return candidate
    return Path.home() / "Música"


def _load_demucs_config() -> dict:
    default_dir = _default_music_dir()
    cfg = {
        "musicDir": str(default_dir),
        "autoScanOnStart": False,
        "recursive": True,
        "model": "htdemucs_ft",
        "mode": "5stems",
    }
    if DEMUCS_CONFIG_PATH.is_file():
        try:
            loaded = json.loads(DEMUCS_CONFIG_PATH.read_text(encoding="utf-8"))
            if isinstance(loaded, dict):
                if loaded.get("musicDir"):
                    cand = Path(str(loaded["musicDir"])).expanduser()
                    cfg["musicDir"] = str(cand if cand.is_dir() else default_dir)
                if "autoScanOnStart" in loaded:
                    cfg["autoScanOnStart"] = bool(loaded["autoScanOnStart"])
                if "recursive" in loaded:
                    cfg["recursive"] = bool(loaded["recursive"])
                if loaded.get("model") in ("htdemucs_ft", "htdemucs", "htdemucs_6s"):
                    cfg["model"] = str(loaded["model"])
                if loaded.get("mode") in ("5stems", "4stems", "2stems"):
                    cfg["mode"] = str(loaded["mode"])
        except Exception:
            pass
    return cfg


def _save_demucs_config(cfg: dict) -> None:
    try:
        DEMUCS_CONFIG_PATH.parent.mkdir(parents=True, exist_ok=True)
        DEMUCS_CONFIG_PATH.write_text(
            json.dumps(
                {
                    "musicDir": str(cfg.get("musicDir", "")),
                    "autoScanOnStart": bool(cfg.get("autoScanOnStart", False)),
                    "recursive": bool(cfg.get("recursive", True)),
                    "model": str(cfg.get("model", "htdemucs_ft")),
                    "mode": str(cfg.get("mode", "5stems")),
                },
                ensure_ascii=False,
                indent=2,
            ),
            encoding="utf-8",
        )
    except Exception:
        pass


def _resolve_demucs_library_dir(music_dir: Path | None = None) -> Path:
    base = music_dir if music_dir is not None else _default_music_dir()
    if base.is_dir():
        return base / "Stems_Demucs"
    fallback = SCRIPT_DIR / "stems_cache"
    fallback.mkdir(parents=True, exist_ok=True)
    return fallback


def _sha1_file_16(path: Path) -> str:
    h = hashlib.sha1()
    with path.open("rb") as fh:
        while True:
            chunk = fh.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()[:16]


STEMS_CACHE_DIR = _resolve_demucs_library_dir()
LEGACY_STEMS_CACHE_DIR = SCRIPT_DIR / "stems_cache"
DEMUCS_MODEL_CLEAN = "htdemucs_ft"
ALLOWED_DEMUCS_MODELS = {"htdemucs_ft", "htdemucs", "htdemucs_6s"}
STEM_MAP_DEMUCS = {
    "vocals": "vocal",
    "other": "instru",
    "bass": "bass",
    "drums": "beat",
}
ALL_STEM_KEYS = ("vocal", "instru", "bass", "beat", "kick", "hat")


def _safe_folder_name(filename: str, track_id: str) -> str:
    stem = Path(filename or "track").stem.strip()
    stem = re.sub(r'[<>:"/\\|?*\x00-\x1f]+', "_", stem)
    stem = re.sub(r"\s+", " ", stem).strip(" .")
    if len(stem) > 72:
        stem = stem[:72].strip(" .")
    return f"{stem}__{track_id}" if stem else track_id


def _free_vram_mib() -> int | None:
    if not shutil.which("nvidia-smi"):
        return None
    try:
        out = subprocess.check_output(
            ["nvidia-smi", "--query-gpu=memory.free", "--format=csv,noheader,nounits"],
            text=True,
            timeout=5,
        ).strip()
        first = out.splitlines()[0].strip()
        return int(first)
    except Exception:
        return None


def _find_demucs_bin() -> str | None:
    candidates = [
        Path.home() / "stems-env" / "bin" / "demucs",
        Path.home() / "stems-env" / "Scripts" / "demucs.exe",
        SCRIPT_DIR / "stems-env" / "bin" / "demucs",
        SCRIPT_DIR / "stems-env" / "Scripts" / "demucs.exe",
        SCRIPT_DIR.parent / "stems-env" / "bin" / "demucs",
        SCRIPT_DIR.parent / "stems-env" / "Scripts" / "demucs.exe",
    ]
    for c in candidates:
        if c.is_file():
            return str(c)
    return shutil.which("demucs")


def _find_demucs_python() -> str | None:
    py_candidates = [
        Path.home() / "stems-env" / "bin" / "python",
        Path.home() / "stems-env" / "Scripts" / "python.exe",
        SCRIPT_DIR / "stems-env" / "bin" / "python",
        SCRIPT_DIR / "stems-env" / "Scripts" / "python.exe",
        Path(sys.executable),
    ]
    seen: set[str] = set()
    for p in py_candidates:
        sp = str(p)
        if sp in seen or not p.is_file():
            continue
        seen.add(sp)
        try:
            r = subprocess.run(
                [sp, "-c", "import demucs"],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=4,
            )
            if r.returncode == 0:
                return sp
        except Exception:
            pass
    return None


def _find_run_stems_script() -> Path | None:
    for cand in (
        SCRIPT_DIR.parent / "scripts" / "run_stems.py",
        SCRIPT_DIR / "run_stems.py",
    ):
        if cand.is_file():
            return cand
    return None


class AIStemManager:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self._gpu_sem = threading.Semaphore(1)
        self._jobs: dict[str, dict] = {}
        self._index: dict[str, Path] = {}
        self.demucs_bin = _find_demucs_bin()
        self.demucs_python = _find_demucs_python()
        self.run_stems_script = _find_run_stems_script()
        self.ffmpeg_bin = shutil.which("ffmpeg")
        self.has_cuda = bool(shutil.which("nvidia-smi"))
        self.config = _load_demucs_config()
        self.music_dir = Path(self.config["musicDir"]).expanduser()
        self.library_dir = _resolve_demucs_library_dir(self.music_dir)
        self.library_dir.mkdir(parents=True, exist_ok=True)
        # Estado de escaneo de carpeta de música y cola automática
        self._scanning = False
        self._batch_running = False
        self._batch_stop = False
        self._batch_queue: deque[dict] = deque()
        self._scan_items: list[dict] = []
        self._scan_error = ""
        self._last_scan_at = ""
        self._current_batch_track: dict | None = None
        self.scan_library()

    @property
    def demucs_ready(self) -> bool:
        return bool(self.demucs_bin or self.demucs_python)

    def _has_all_stems(self, d: Path) -> bool:
        return d.is_dir() and all((d / f"{k}.mp3").is_file() for k in ("vocal", "instru", "bass", "beat"))

    def get_config_snapshot(self) -> dict:
        with self._lock:
            return {
                "musicDir": str(self.music_dir),
                "outputDir": str(self.library_dir),
                "autoScanOnStart": bool(self.config.get("autoScanOnStart", False)),
                "recursive": bool(self.config.get("recursive", True)),
                "model": str(self.config.get("model", DEMUCS_MODEL_CLEAN)),
                "mode": str(self.config.get("mode", "5stems")),
                "suggestedDirs": [str(p) for p in MUSICA_DIRS],
            }

    def update_config(
        self,
        music_dir: str | None = None,
        auto_scan_on_start: bool | None = None,
        recursive: bool | None = None,
        model: str | None = None,
        mode: str | None = None,
        persist: bool = True,
    ) -> dict:
        if music_dir is not None and str(music_dir).strip():
            cand = Path(str(music_dir).strip()).expanduser()
            if not cand.is_dir():
                return {"ok": False, "error": f"La carpeta no existe: {cand}"}
            with self._lock:
                self.music_dir = cand.resolve()
                self.library_dir = _resolve_demucs_library_dir(self.music_dir)
                self.config["musicDir"] = str(self.music_dir)
            self.library_dir.mkdir(parents=True, exist_ok=True)
        with self._lock:
            if auto_scan_on_start is not None:
                self.config["autoScanOnStart"] = bool(auto_scan_on_start)
            if recursive is not None:
                self.config["recursive"] = bool(recursive)
            if model is not None and str(model).strip() in ALLOWED_DEMUCS_MODELS:
                self.config["model"] = str(model).strip()
            if mode is not None and str(mode).strip() in ("5stems", "4stems", "2stems"):
                self.config["mode"] = str(mode).strip()
            cfg_copy = dict(self.config)
        if persist:
            _save_demucs_config(cfg_copy)
        self.scan_library()
        return {"ok": True, "config": self.get_config_snapshot()}

    def scan_library(self) -> int:
        found: dict[str, Path] = {}
        roots: list[Path] = []
        for r in (self.library_dir, STEMS_CACHE_DIR, LEGACY_STEMS_CACHE_DIR):
            if r not in roots:
                roots.append(r)
        for root in roots:
            if not root.is_dir():
                continue
            for entry in root.iterdir():
                if not entry.is_dir() or not self._has_all_stems(entry):
                    continue
                tid = None
                meta_path = entry / "meta.json"
                if meta_path.is_file():
                    try:
                        meta = json.loads(meta_path.read_text(encoding="utf-8"))
                        raw_id = str(meta.get("trackId", "")).strip()
                        if re.match(r"^[a-f0-9]{8,32}$", raw_id):
                            tid = raw_id
                    except Exception:
                        pass
                if not tid:
                    if "__" in entry.name:
                        cand = entry.name.rsplit("__", 1)[-1]
                        if re.match(r"^[a-f0-9]{8,32}$", cand):
                            tid = cand
                    elif re.match(r"^[a-f0-9]{8,32}$", entry.name):
                        tid = entry.name
                if tid and tid not in found:
                    found[tid] = entry
        with self._lock:
            self._index = found
        return len(found)

    def resolve_dir(self, track_id: str) -> Path | None:
        with self._lock:
            p = self._index.get(track_id)
        if p and self._has_all_stems(p):
            return p
        self.scan_library()
        with self._lock:
            p = self._index.get(track_id)
        return p if (p and self._has_all_stems(p)) else None

    def get_library_summary(self) -> dict:
        self.scan_library()
        tracks = []
        with self._lock:
            items = list(self._index.items())
        for tid, path in sorted(items, key=lambda kv: kv[1].name.lower()):
            label = path.name.rsplit("__", 1)[0] if "__" in path.name else tid
            model = ""
            meta_path = path / "meta.json"
            if meta_path.is_file():
                try:
                    meta = json.loads(meta_path.read_text(encoding="utf-8"))
                    label = str(meta.get("filename") or label)
                    model = str(meta.get("model") or "")
                except Exception:
                    pass
            tracks.append({"trackId": tid, "name": label, "model": model, "urls": self._urls_for(tid)})
        return {"ok": True, "dir": str(self.library_dir), "count": len(tracks), "tracks": tracks}

    def _urls_for(self, track_id: str) -> dict[str, str]:
        return {
            k: f"/stems/{track_id}/{k}.mp3"
            for k in ALL_STEM_KEYS
        }

    def ensure_kick_hat_files(self, track_dir: Path) -> None:
        """Genera kick.mp3 (<=200 Hz) y hat.mp3 (>200 Hz) a partir de beat.mp3 si faltan."""
        beat_file = track_dir / "beat.mp3"
        kick_file = track_dir / "kick.mp3"
        hat_file = track_dir / "hat.mp3"
        if not beat_file.is_file():
            return
        if kick_file.is_file() and hat_file.is_file():
            return
        if self.ffmpeg_bin:
            try:
                if not kick_file.is_file():
                    subprocess.run(
                        [
                            self.ffmpeg_bin, "-y", "-loglevel", "error",
                            "-i", str(beat_file),
                            "-af", "lowpass=f=200:p=2",
                            "-codec:a", "libmp3lame", "-b:a", "320k",
                            str(kick_file),
                        ],
                        check=True,
                        timeout=60,
                    )
                if not hat_file.is_file():
                    subprocess.run(
                        [
                            self.ffmpeg_bin, "-y", "-loglevel", "error",
                            "-i", str(beat_file),
                            "-af", "highpass=f=200:p=2",
                            "-codec:a", "libmp3lame", "-b:a", "320k",
                            str(hat_file),
                        ],
                        check=True,
                        timeout=60,
                    )
                return
            except Exception:
                pass
        # Si no hay ffmpeg, copiar beat.mp3 como respaldo para evitar 404
        if not kick_file.is_file():
            shutil.copy2(beat_file, kick_file)
        if not hat_file.is_file():
            shutil.copy2(beat_file, hat_file)

    def is_cached(self, track_id: str) -> bool:
        return self.resolve_dir(track_id) is not None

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

    def _is_stem_output_dir(self, dir_path: Path, out_dir_resolved: Path) -> bool:
        try:
            if dir_path.resolve() == out_dir_resolved:
                return True
        except Exception:
            pass
        name_low = dir_path.name.lower()
        if name_low in ("stems_demucs", "stems_cache"):
            return True
        if (dir_path / "meta.json").is_file() and (dir_path / "vocal.mp3").is_file():
            return True
        return False

    def _collect_audio_files(self, base_dir: Path, recursive: bool, out_dir: Path) -> list[Path]:
        files: list[Path] = []
        try:
            out_resolved = out_dir.resolve()
        except Exception:
            out_resolved = out_dir

        if recursive:
            for root_str, dirnames, filenames in os.walk(base_dir):
                root_p = Path(root_str)
                # Evitar entrar en carpetas de salida de Demucs o carpetas ocultas
                dirnames[:] = sorted(
                    d for d in dirnames
                    if not d.startswith(".") and not self._is_stem_output_dir(root_p / d, out_resolved)
                )
                for fn in sorted(filenames):
                    if fn.startswith("."):
                        continue
                    fp = root_p / fn
                    if fp.suffix.lower() in MUSIC_SCAN_EXTENSIONS:
                        files.append(fp)
        else:
            for entry in sorted(base_dir.iterdir()):
                if entry.is_file() and not entry.name.startswith(".") and entry.suffix.lower() in MUSIC_SCAN_EXTENSIONS:
                    files.append(entry)
        return files

    def scan_music_folder(self, auto_separate: bool = False, music_dir: str | None = None) -> dict:
        if music_dir is not None and str(music_dir).strip():
            upd = self.update_config(music_dir=music_dir, persist=True)
            if not upd.get("ok"):
                return upd

        with self._lock:
            target_dir = self.music_dir
            out_dir = self.library_dir
            recursive = bool(self.config.get("recursive", True))
            if self._scanning:
                return {"ok": True, "scanning": True, "message": "Escaneo ya en curso"}
            if not target_dir.is_dir():
                self._scan_error = f"La carpeta de música no existe: {target_dir}"
                return {"ok": False, "error": self._scan_error}
            self._scanning = True
            self._scan_error = ""

        def _worker() -> None:
            try:
                out_dir.mkdir(parents=True, exist_ok=True)
                self.scan_library()
                audio_files = self._collect_audio_files(target_dir, recursive, out_dir)
                items: list[dict] = []
                to_queue: list[dict] = []

                with self._lock:
                    existing_index = dict(self._index)
                    jobs_snap = dict(self._jobs)
                    queued_ids = {q["trackId"] for q in self._batch_queue}

                for fp in audio_files:
                    try:
                        tid = _sha1_file_16(fp)
                        rel = str(fp.relative_to(target_dir))
                    except Exception as exc:
                        items.append({
                            "trackId": "",
                            "name": fp.name,
                            "relPath": fp.name,
                            "status": "error",
                            "error": str(exc)[:120],
                        })
                        continue

                    if tid in existing_index and self._has_all_stems(existing_index[tid]):
                        status = "ready"
                        err = ""
                    elif jobs_snap.get(tid, {}).get("status") == "processing":
                        status = "processing"
                        err = ""
                    elif tid in queued_ids:
                        status = "queued"
                        err = ""
                    elif jobs_snap.get(tid, {}).get("status") == "error":
                        status = "error"
                        err = str(jobs_snap[tid].get("error", ""))
                    else:
                        status = "missing"
                        err = ""

                    item = {
                        "trackId": tid,
                        "name": fp.name,
                        "relPath": rel,
                        "path": str(fp),
                        "status": status,
                        "error": err,
                    }
                    items.append(item)
                    if auto_separate and status in ("missing", "error"):
                        to_queue.append(item)

                start_batch = False
                with self._lock:
                    self._scan_items = items
                    self._last_scan_at = time.strftime("%Y-%m-%d %H:%M:%S")
                    self._scanning = False
                    if auto_separate and to_queue:
                        if not self.demucs_ready and not self.ffmpeg_bin:
                            self._scan_error = "Demucs no está instalado (ni FFmpeg disponible)"
                        else:
                            self._batch_stop = False
                            current_q_ids = {q["trackId"] for q in self._batch_queue}
                            for it in to_queue:
                                if it["trackId"] not in current_q_ids:
                                    it["status"] = "queued"
                                    it["error"] = ""
                                    self._batch_queue.append(it)
                                    current_q_ids.add(it["trackId"])
                            if not self._batch_running and self._batch_queue:
                                self._batch_running = True
                                start_batch = True

                ready_n = sum(1 for i in items if i["status"] == "ready")
                missing_n = sum(1 for i in items if i["status"] in ("missing", "queued"))
                sys.stderr.write(
                    f"[DEMUCS SCAN] {target_dir}: {len(items)} canciones | "
                    f"{ready_n} listas | {missing_n} faltantes | salida: {out_dir}\n"
                )

                if start_batch:
                    threading.Thread(
                        target=self._run_batch_worker,
                        args=(out_dir,),
                        daemon=True,
                        name="demucs-batch-worker",
                    ).start()
            except Exception as exc:
                with self._lock:
                    self._scan_error = str(exc)[:200]
                    self._scanning = False

        threading.Thread(target=_worker, daemon=True, name="demucs-music-scan").start()
        return {"ok": True, "scanning": True, "autoSeparate": bool(auto_separate)}

    def _run_batch_worker(self, out_dir: Path) -> None:
        try:
            while True:
                with self._lock:
                    if self._batch_stop or not self._batch_queue:
                        self._current_batch_track = None
                        self._batch_running = False
                        return
                    item = self._batch_queue.popleft()
                    tid = item["trackId"]
                    model_name = str(self.config.get("model", DEMUCS_MODEL_CLEAN))
                    mode = str(self.config.get("mode", "5stems"))
                    if tid in self._index and self._has_all_stems(self._index[tid]):
                        item["status"] = "ready"
                        continue
                    self._current_batch_track = {"trackId": tid, "name": item["name"], "relPath": item["relPath"]}
                    item["status"] = "processing"
                    self._jobs[tid] = {
                        "status": "processing",
                        "filename": item["name"],
                        "model": model_name,
                        "mode": mode,
                        "progress": 10,
                        "message": f"Separando {item['name']} ({model_name})...",
                    }

                src_path = Path(item["path"])
                if not src_path.is_file():
                    with self._lock:
                        item["status"] = "error"
                        item["error"] = "Archivo no encontrado"
                        self._jobs[tid] = {"status": "error", "error": "Archivo no encontrado"}
                    continue

                sys.stderr.write(f"[DEMUCS AUTO] Separando: {item['relPath']} -> {out_dir}\n")
                self._run_job(
                    track_id=tid,
                    audio_bytes=b"",
                    ext=src_path.suffix.lower() or ".mp3",
                    orig_filename=src_path.name,
                    source_path=src_path,
                    dest_library_dir=out_dir,
                    model_name=model_name,
                    mode=mode,
                )
                with self._lock:
                    job_state = self._jobs.get(tid, {})
                    if job_state.get("status") == "ready":
                        item["status"] = "ready"
                        item["error"] = ""
                    else:
                        item["status"] = "error"
                        item["error"] = str(job_state.get("error", "Error en Demucs"))
        finally:
            with self._lock:
                self._current_batch_track = None
                self._batch_running = False

    def stop_batch(self) -> dict:
        with self._lock:
            self._batch_stop = True
            cleared = len(self._batch_queue)
            for item in self._batch_queue:
                if item.get("status") == "queued":
                    item["status"] = "missing"
            self._batch_queue.clear()
        return {"ok": True, "cleared": cleared}

    def get_demucs_status(self) -> dict:
        self.scan_library()
        with self._lock:
            jobs_snap = {k: dict(v) for k, v in self._jobs.items()}
            tracks_count = len(self._index)
            cfg = {
                "musicDir": str(self.music_dir),
                "outputDir": str(self.library_dir),
                "autoScanOnStart": bool(self.config.get("autoScanOnStart", False)),
                "recursive": bool(self.config.get("recursive", True)),
                "model": str(self.config.get("model", DEMUCS_MODEL_CLEAN)),
                "mode": str(self.config.get("mode", "5stems")),
                "suggestedDirs": [str(p) for p in MUSICA_DIRS],
            }
        return {
            "ok": True,
            "demucsAvailable": self.demucs_ready,
            "demucsBin": self.demucs_bin or "",
            "demucsPython": self.demucs_python or "",
            "runStemsScript": str(self.run_stems_script) if self.run_stems_script else "",
            "ffmpegAvailable": bool(self.ffmpeg_bin),
            "hasCuda": self.has_cuda,
            "freeVramMib": _free_vram_mib() if self.has_cuda else None,
            "defaultModel": cfg["model"],
            "defaultMode": cfg["mode"],
            "models": ["htdemucs_ft", "htdemucs", "htdemucs_6s"],
            "stems": ["vocal", "instru", "bass", "kick", "hat"],
            "config": cfg,
            "libraryCount": tracks_count,
            "activeJobs": jobs_snap,
        }

    def get_scan_status(self) -> dict:
        with self._lock:
            items_pub = [
                {
                    "trackId": i.get("trackId", ""),
                    "name": i.get("name", ""),
                    "relPath": i.get("relPath", ""),
                    "status": i.get("status", "missing"),
                    "error": i.get("error", ""),
                }
                for i in self._scan_items
            ]
            counts = {
                "total": len(items_pub),
                "ready": sum(1 for i in items_pub if i["status"] == "ready"),
                "missing": sum(1 for i in items_pub if i["status"] == "missing"),
                "queued": sum(1 for i in items_pub if i["status"] == "queued"),
                "processing": sum(1 for i in items_pub if i["status"] == "processing"),
                "error": sum(1 for i in items_pub if i["status"] == "error"),
            }
            return {
                "ok": True,
                "config": {
                    "musicDir": str(self.music_dir),
                    "outputDir": str(self.library_dir),
                    "autoScanOnStart": bool(self.config.get("autoScanOnStart", False)),
                    "recursive": bool(self.config.get("recursive", True)),
                    "model": str(self.config.get("model", DEMUCS_MODEL_CLEAN)),
                    "mode": str(self.config.get("mode", "5stems")),
                    "suggestedDirs": [str(p) for p in MUSICA_DIRS],
                },
                "demucsAvailable": self.demucs_ready,
                "ffmpegAvailable": bool(self.ffmpeg_bin),
                "hasCuda": self.has_cuda,
                "scanning": self._scanning,
                "batchRunning": self._batch_running,
                "lastScanAt": self._last_scan_at,
                "currentTrack": dict(self._current_batch_track) if self._current_batch_track else None,
                "error": self._scan_error,
                "counts": counts,
                "items": items_pub,
            }

    def submit(
        self,
        audio_bytes: bytes,
        filename: str,
        model_name: str | None = None,
        mode: str | None = None,
        deck: str = "",
    ) -> dict:
        if not audio_bytes:
            return {"ok": False, "status": "error", "error": "Archivo vacío"}

        chosen_model = model_name if model_name in ALLOWED_DEMUCS_MODELS else str(self.config.get("model", DEMUCS_MODEL_CLEAN))
        chosen_mode = (mode or str(self.config.get("mode", "5stems"))).lower().strip()
        if not self.demucs_ready and chosen_mode != "ffmpeg_fast":
            if self.ffmpeg_bin:
                chosen_mode = "ffmpeg_fast"
            else:
                return {
                    "ok": False,
                    "status": "unavailable",
                    "error": "Demucs no está instalado en ~/stems-env (instala con: pip install demucs torch soundfile)",
                }

        track_id = hashlib.sha1(audio_bytes).hexdigest()[:16]
        if self.is_cached(track_id):
            tdir = self.resolve_dir(track_id)
            if tdir:
                self.ensure_kick_hat_files(tdir)
            return {
                "ok": True,
                "status": "ready",
                "trackId": track_id,
                "filename": filename,
                "model": chosen_model,
                "mode": chosen_mode,
                "deck": deck,
                "urls": self._urls_for(track_id),
            }

        with self._lock:
            existing = self._jobs.get(track_id)
            if existing and existing.get("status") == "processing":
                return {"ok": True, "status": "processing", "trackId": track_id, "deck": deck}
            engine_lbl = "DSP Rápido FFmpeg (5 bandas)" if chosen_mode == "ffmpeg_fast" else f"Demucs IA ({chosen_model})"
            self._jobs[track_id] = {
                "status": "processing",
                "filename": filename or "track.mp3",
                "model": chosen_model,
                "mode": chosen_mode,
                "deck": deck,
                "progress": 10,
                "message": f"Separando 5 Stems · {engine_lbl}...",
            }

        ext = Path(filename or "track.mp3").suffix.lower()
        if ext not in AUDIO_EXTENSIONS:
            ext = ".mp3"

        t = threading.Thread(
            target=self._run_job,
            args=(track_id, audio_bytes, ext, filename or "track.mp3", None, None, chosen_model, chosen_mode, deck),
            daemon=True,
        )
        t.start()
        return {
            "ok": True,
            "status": "processing",
            "trackId": track_id,
            "filename": filename,
            "model": chosen_model,
            "mode": chosen_mode,
            "deck": deck,
        }

    def separate_local_path(
        self,
        file_path: str,
        model_name: str | None = None,
        mode: str | None = None,
        deck: str = "",
    ) -> dict:
        p = Path(str(file_path or "")).expanduser()
        if not p.is_file():
            linux_p = _wine_path_to_linux(str(file_path or ""))
            if linux_p and linux_p.is_file():
                p = linux_p
        if not p.is_file():
            return {"ok": False, "status": "error", "error": f"Archivo no encontrado: {file_path}"}
        track_id = _sha1_file_16(p)
        if self.is_cached(track_id):
            tdir = self.resolve_dir(track_id)
            if tdir:
                self.ensure_kick_hat_files(tdir)
            return {
                "ok": True,
                "status": "ready",
                "trackId": track_id,
                "filename": p.name,
                "deck": deck,
                "urls": self._urls_for(track_id),
            }
        chosen_model = model_name if model_name in ALLOWED_DEMUCS_MODELS else str(self.config.get("model", DEMUCS_MODEL_CLEAN))
        chosen_mode = (mode or str(self.config.get("mode", "5stems"))).lower().strip()
        if not self.demucs_ready and chosen_mode != "ffmpeg_fast":
            if self.ffmpeg_bin:
                chosen_mode = "ffmpeg_fast"
            else:
                return {"ok": False, "status": "unavailable", "error": "Demucs no está instalado en ~/stems-env"}
        with self._lock:
            self._jobs[track_id] = {
                "status": "processing",
                "filename": p.name,
                "model": chosen_model,
                "mode": chosen_mode,
                "deck": deck,
                "progress": 10,
                "message": f"Separando {p.name} ({chosen_model})...",
            }
        threading.Thread(
            target=self._run_job,
            args=(track_id, b"", p.suffix.lower() or ".mp3", p.name, p, None, chosen_model, chosen_mode, deck),
            daemon=True,
        ).start()
        return {"ok": True, "status": "processing", "trackId": track_id, "filename": p.name, "deck": deck}

    def separate_vdj_deck(
        self,
        base_url: str,
        token: str,
        deck_id: int,
        model_name: str | None = None,
        mode: str | None = None,
    ) -> dict:
        if deck_id not in (1, 2, 3, 4):
            return {"ok": False, "error": "Deck VirtualDJ debe ser 1, 2, 3 o 4"}
        try:
            raw = _vdj_query_sync(
                base_url,
                token,
                f'get_text "`deck {deck_id} get_filepath`|`deck {deck_id} get_title`"',
            )
        except Exception as exc:
            return {"ok": False, "error": f"VirtualDJ no responde en {base_url}: {exc}"}
        parts = raw.split("|")
        raw_path = parts[0].strip() if parts else ""
        if not raw_path:
            return {"ok": False, "error": f"No hay canción cargada en VirtualDJ Deck {deck_id}"}
        resolved = Path(raw_path) if Path(raw_path).is_file() else _wine_path_to_linux(raw_path)
        if not resolved or not resolved.is_file():
            return {"ok": False, "error": f"No se encontró el archivo de Deck {deck_id}: {raw_path}"}
        deck_letter = {1: "A", 2: "B", 3: "C", 4: "D"}.get(deck_id, str(deck_id))
        return self.separate_local_path(str(resolved), model_name=model_name, mode=mode, deck=deck_letter)

    def delete_track(self, track_id: str) -> dict:
        if not re.match(r"^[a-f0-9]{8,32}$", track_id or ""):
            return {"ok": False, "error": "ID inválido"}
        target = self.resolve_dir(track_id)
        if not target or not target.is_dir():
            return {"ok": False, "error": "Stems no encontrados"}
        try:
            shutil.rmtree(target)
            with self._lock:
                self._index.pop(track_id, None)
                self._jobs.pop(track_id, None)
            return {"ok": True, "deleted": track_id}
        except Exception as exc:
            return {"ok": False, "error": str(exc)[:200]}

    def _encode_mp3(self, src_path: Path, dst_path: Path, audio_filter: str = "") -> None:
        if self.ffmpeg_bin:
            cmd = [self.ffmpeg_bin, "-y", "-loglevel", "error", "-i", str(src_path)]
            if audio_filter:
                cmd += ["-af", audio_filter]
            cmd += ["-codec:a", "libmp3lame", "-b:a", "320k", str(dst_path)]
            subprocess.run(cmd, check=True, timeout=120)
        else:
            shutil.copy2(src_path, dst_path)

    def _run_ffmpeg_fast_split(self, in_file: Path, dest_dir: Path) -> None:
        """Separador rápido 5 bandas con FFmpeg cuando Demucs/PyTorch aún no está instalado."""
        if not self.ffmpeg_bin:
            raise RuntimeError("FFmpeg no disponible para separación rápida")
        filters = {
            "vocal": "highpass=f=260,lowpass=f=3600,pan=stereo|c0=0.5*c0+0.5*c1|c1=0.5*c0+0.5*c1",
            "instru": "highpass=f=220,lowpass=f=12000,pan=stereo|c0=c0-0.5*c1|c1=c1-0.5*c0",
            "bass": "lowpass=f=220:p=2",
            "beat": "highpass=f=40,lowpass=f=16000,compand=attacks=0.01:decays=0.15:points=-80/-80|-30/-30|-10/-4|0/0",
            "kick": "lowpass=f=200:p=2",
            "hat": "highpass=f=2400:p=2",
        }
        for key, af in filters.items():
            self._encode_mp3(in_file, dest_dir / f"{key}.mp3", audio_filter=af)

    def _run_job(
        self,
        track_id: str,
        audio_bytes: bytes,
        ext: str,
        orig_filename: str,
        source_path: Path | None = None,
        dest_library_dir: Path | None = None,
        model_name: str | None = None,
        mode: str = "5stems",
        deck: str = "",
    ) -> None:
        with self._gpu_sem:
            tmp_dir = Path(tempfile.mkdtemp(prefix=f"fxstems_{track_id}_"))
            try:
                if source_path is not None and source_path.is_file():
                    in_file = source_path
                else:
                    in_file = tmp_dir / f"input{ext}"
                    in_file.write_bytes(audio_bytes)

                chosen_model = model_name if model_name in ALLOWED_DEMUCS_MODELS else str(self.config.get("model", DEMUCS_MODEL_CLEAN))
                target_lib_dir = dest_library_dir if dest_library_dir is not None else self.library_dir
                dest_dir = target_lib_dir / _safe_folder_name(orig_filename, track_id)
                dest_dir.mkdir(parents=True, exist_ok=True)

                if mode == "ffmpeg_fast" or not self.demucs_ready:
                    with self._lock:
                        self._jobs[track_id] = {
                            "status": "processing",
                            "filename": orig_filename,
                            "model": "ffmpeg_5band",
                            "mode": "ffmpeg_fast",
                            "deck": deck,
                            "progress": 45,
                            "message": f"Generando 5 Stems (DSP FFmpeg) para {orig_filename}...",
                        }
                    self._run_ffmpeg_fast_split(in_file, dest_dir)
                    meta = {
                        "trackId": track_id,
                        "filename": orig_filename,
                        "model": "ffmpeg_5band",
                        "mode": "ffmpeg_fast",
                        "stems": list(ALL_STEM_KEYS),
                        "bitrate": "320k",
                    }
                    (dest_dir / "meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")
                    with self._lock:
                        self._index[track_id] = dest_dir
                        self._jobs[track_id] = {
                            "status": "ready",
                            "filename": orig_filename,
                            "model": "ffmpeg_5band",
                            "mode": "ffmpeg_fast",
                            "deck": deck,
                            "progress": 100,
                            "urls": self._urls_for(track_id),
                        }
                    return

                out_root = tmp_dir / "out"
                out_root.mkdir(parents=True, exist_ok=True)

                free_mib = _free_vram_mib() if self.has_cuda else None
                use_cuda = free_mib is not None and free_mib >= 1500
                device = "cuda" if use_cuda else "cpu"
                env = os.environ.copy()
                env.setdefault("PYTORCH_CUDA_ALLOC_CONF", "expandable_segments:True")

                with self._lock:
                    self._jobs[track_id] = {
                        "status": "processing",
                        "filename": orig_filename,
                        "model": chosen_model,
                        "mode": mode,
                        "deck": deck,
                        "progress": 25,
                        "message": f"Ejecutando Demucs ({chosen_model} · {device.upper()})...",
                    }

                # Priorizar run_stems.py si existe y tenemos python con demucs (inmune a bugs de torchaudio)
                used_run_stems = False
                if self.run_stems_script and self.demucs_python and mode == "5stems":
                    run_out = out_root / "run_stems_out"
                    run_out.mkdir(parents=True, exist_ok=True)
                    res = subprocess.run(
                        [self.demucs_python, str(self.run_stems_script), str(in_file), chosen_model, str(run_out), "5stems"],
                        capture_output=True,
                        text=True,
                        env=env,
                        timeout=600,
                    )
                    if res.returncode == 0 and (run_out / "01_voz.wav").is_file():
                        used_run_stems = True
                        with self._lock:
                            self._jobs[track_id]["progress"] = 80
                            self._jobs[track_id]["message"] = "Codificando 5 Stems a MP3 320k..."
                        mapping_5 = {
                            "01_voz.wav": "vocal.mp3",
                            "02_inst.wav": "instru.mp3",
                            "03_bass.wav": "bass.mp3",
                            "04_kick.wav": "kick.mp3",
                            "05_hat.wav": "hat.mp3",
                        }
                        for src_w, dst_m in mapping_5.items():
                            self._encode_mp3(run_out / src_w, dest_dir / dst_m)
                        # Generar beat.mp3 combinando kick + hat para compatibilidad 4-stems
                        if self.ffmpeg_bin:
                            subprocess.run(
                                [
                                    self.ffmpeg_bin, "-y", "-loglevel", "error",
                                    "-i", str(run_out / "04_kick.wav"),
                                    "-i", str(run_out / "05_hat.wav"),
                                    "-filter_complex", "[0:a][1:a]amix=inputs=2:duration=longest:normalize=0[out]",
                                    "-map", "[out]",
                                    "-codec:a", "libmp3lame", "-b:a", "320k",
                                    str(dest_dir / "beat.mp3"),
                                ],
                                check=True,
                                timeout=120,
                            )
                        else:
                            shutil.copy2(dest_dir / "kick.mp3", dest_dir / "beat.mp3")

                if not used_run_stems:
                    cmd_prefix = [self.demucs_bin] if self.demucs_bin else [self.demucs_python, "-m", "demucs"]
                    cmd = [
                        *cmd_prefix,
                        "-n", chosen_model,
                        "-d", device,
                        "--overlap", "0.5",
                        "--clip-mode", "rescale",
                        "-o", str(out_root),
                        str(in_file),
                    ]
                    if device == "cuda" and (free_mib or 0) < 3500:
                        cmd[cmd.index("-o"):cmd.index("-o")] = ["--segment", "7"]

                    res = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=480)
                    if res.returncode != 0 and device == "cuda":
                        cmd = [
                            *cmd_prefix,
                            "-n", chosen_model,
                            "-d", "cpu",
                            "--overlap", "0.5",
                            "--clip-mode", "rescale",
                            "-o", str(out_root),
                            str(in_file),
                        ]
                        res = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=600)
                    if res.returncode != 0:
                        err = (res.stderr or res.stdout or "Error en Demucs").strip().splitlines()[-1][:200]
                        with self._lock:
                            self._jobs[track_id] = {"status": "error", "filename": orig_filename, "deck": deck, "error": err}
                        return

                    stem_src_dir = out_root / chosen_model / in_file.stem
                    with self._lock:
                        self._jobs[track_id]["progress"] = 80
                        self._jobs[track_id]["message"] = "Codificando 5 Stems (VOZ/INST/BASS/KICK/HAT)..."

                    for dem_name, fx_name in STEM_MAP_DEMUCS.items():
                        wav_path = stem_src_dir / f"{dem_name}.wav"
                        if not wav_path.is_file():
                            raise RuntimeError(f"Falta stem {dem_name}.wav")
                        self._encode_mp3(wav_path, dest_dir / f"{fx_name}.mp3")

                    # Separar drums.wav en kick.mp3 (<=200 Hz) y hat.mp3 (>200 Hz)
                    drums_wav = stem_src_dir / "drums.wav"
                    if drums_wav.is_file() and self.ffmpeg_bin:
                        self._encode_mp3(drums_wav, dest_dir / "kick.mp3", audio_filter="lowpass=f=200:p=2")
                        self._encode_mp3(drums_wav, dest_dir / "hat.mp3", audio_filter="highpass=f=200:p=2")
                    else:
                        self.ensure_kick_hat_files(dest_dir)

                meta = {
                    "trackId": track_id,
                    "filename": orig_filename,
                    "model": chosen_model,
                    "mode": mode,
                    "stems": list(ALL_STEM_KEYS),
                    "overlap": 0.5,
                    "clipMode": "rescale",
                    "bitrate": "320k",
                }
                (dest_dir / "meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2), encoding="utf-8")

                with self._lock:
                    self._index[track_id] = dest_dir
                    self._jobs[track_id] = {
                        "status": "ready",
                        "filename": orig_filename,
                        "model": chosen_model,
                        "mode": mode,
                        "deck": deck,
                        "progress": 100,
                        "urls": self._urls_for(track_id),
                    }
            except Exception as exc:
                with self._lock:
                    self._jobs[track_id] = {
                        "status": "error",
                        "filename": orig_filename,
                        "deck": deck,
                        "error": str(exc)[:200],
                    }
            finally:
                shutil.rmtree(tmp_dir, ignore_errors=True)


AI_STEMS = AIStemManager()


# =============================================================================
# MOTOR DE TRANSMISIÓN EN VIVO RTMP/RTMPS PARA RESTREAM.IO (WebM -> FFmpeg -> FLV)
# =============================================================================
RESTREAM_INGESTS = [
    {"id": "auto",    "label": "Restream.io Global (Auto)",    "url": "rtmp://live.restream.io/live"},
    {"id": "us-east", "label": "Restream.io US East",          "url": "rtmp://us-east.restream.io/live"},
    {"id": "us-west", "label": "Restream.io US West",          "url": "rtmp://us-west.restream.io/live"},
    {"id": "latam",   "label": "Restream.io LATAM (São Paulo)","url": "rtmp://sa-east.restream.io/live"},
    {"id": "eu",      "label": "Restream.io Europa Central",   "url": "rtmp://eu-central.restream.io/live"},
]


def _detect_video_encoders(ffmpeg_bin: str | None) -> list[str]:
    if not ffmpeg_bin:
        return []
    found = ["libx264"]
    try:
        out = subprocess.check_output([ffmpeg_bin, "-hide_banner", "-encoders"], text=True, stderr=subprocess.DEVNULL, timeout=4)
        for enc in ("h264_nvenc", "h264_qsv", "h264_amf", "h264_vaapi"):
            if re.search(rf"\b{enc}\b", out):
                found.append(enc)
    except Exception:
        pass
    return found


class RestreamBroadcastManager:
    def __init__(self) -> None:
        self._lock = threading.Lock()
        self.ffmpeg_bin = shutil.which("ffmpeg")
        self.encoders = _detect_video_encoders(self.ffmpeg_bin)
        self.proc: subprocess.Popen | None = None
        self.stream_id: str = ""
        self.state: str = "idle"  # idle | connecting | live | error | stopped
        self.started_at: float = 0.0
        self.bytes_sent: int = 0
        self.chunks_received: int = 0
        self.fps: float = 0.0
        self.bitrate_kbps: float = 0.0
        self.frames: int = 0
        self.speed: str = ""
        self.encoder_used: str = "libx264"
        self.ingest_label: str = ""
        self.last_error: str = ""
        self._secret_key: str = ""

    def _redact(self, text: str) -> str:
        s = str(text or "")
        if self._secret_key and len(self._secret_key) >= 4:
            s = s.replace(self._secret_key, "****")
        return s

    def _build_full_rtmp_url(self, rtmp_url: str, stream_key: str) -> str:
        base = (rtmp_url or "rtmp://live.restream.io/live").strip().rstrip("/")
        key = (stream_key or "").strip().lstrip("/")
        if not base.startswith(("rtmp://", "rtmps://")):
            raise ValueError("La URL RTMP debe empezar por rtmp:// o rtmps://")
        if not key:
            raise ValueError("Ingresa tu Stream Key de Restream.io")
        return f"{base}/{key}"

    def start(self, cfg: dict) -> dict:
        if not self.ffmpeg_bin:
            return {
                "ok": False,
                "error": "FFmpeg no está instalado en este equipo. Instala FFmpeg para emitir RTMP en vivo a Restream.io.",
            }
        self.stop()

        rtmp_url = str(cfg.get("rtmpUrl") or "rtmp://live.restream.io/live").strip()
        stream_key = str(cfg.get("streamKey") or "").strip()
        test_local = bool(cfg.get("testLocal", False))
        fps = max(15, min(60, int(cfg.get("fps") or 30)))
        video_kbps = max(800, min(12000, int(cfg.get("videoBitrate") or 3500)))
        audio_kbps = max(96, min(320, int(cfg.get("audioBitrate") or 192)))
        req_enc = str(cfg.get("encoder") or "auto").strip()

        if req_enc == "auto":
            enc = "h264_nvenc" if "h264_nvenc" in self.encoders else "libx264"
        elif req_enc in self.encoders:
            enc = req_enc
        else:
            enc = "libx264"

        if test_local:
            dest_target = "-"
            out_fmt_args = ["-f", "null", os.devnull]
            ingest_lbl = "Prueba Local (Sin emitir a Internet)"
        else:
            try:
                dest_target = self._build_full_rtmp_url(rtmp_url, stream_key)
            except ValueError as exc:
                return {"ok": False, "error": str(exc)}
            out_fmt_args = ["-f", "flv", "-flvflags", "no_duration_filesize", dest_target]
            ingest_lbl = rtmp_url

        v_args: list[str]
        if enc == "h264_nvenc":
            v_args = [
                "-c:v", "h264_nvenc",
                "-preset", "p3",
                "-tune", "ll",
                "-rc", "cbr",
                "-b:v", f"{video_kbps}k",
                "-maxrate", f"{video_kbps}k",
                "-bufsize", f"{video_kbps * 2}k",
            ]
        else:
            v_args = [
                "-c:v", "libx264",
                "-preset", "veryfast",
                "-tune", "zerolatency",
                "-b:v", f"{video_kbps}k",
                "-maxrate", f"{video_kbps}k",
                "-bufsize", f"{video_kbps * 2}k",
            ]

        cmd = [
            self.ffmpeg_bin,
            "-hide_banner",
            "-loglevel", "warning",
            "-stats",
            "-fflags", "+genpts+discardcorrupt",
            "-i", "pipe:0",
            *v_args,
            "-pix_fmt", "yuv420p",
            "-r", str(fps),
            "-g", str(fps * 2),
            "-c:a", "aac",
            "-b:a", f"{audio_kbps}k",
            "-ar", "44100",
            "-ac", "2",
            *out_fmt_args,
        ]

        creationflags = getattr(subprocess, "CREATE_NO_WINDOW", 0) if sys.platform == "win32" else 0
        try:
            proc = subprocess.Popen(
                cmd,
                stdin=subprocess.PIPE,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                bufsize=0,
                creationflags=creationflags,
            )
        except Exception as exc:
            return {"ok": False, "error": f"No se pudo iniciar FFmpeg: {exc}"}

        sid = hashlib.sha1(f"{time.time()}_{os.getpid()}".encode("utf-8")).hexdigest()[:12]
        with self._lock:
            self.proc = proc
            self.stream_id = sid
            self.state = "connecting"
            self.started_at = time.time()
            self.bytes_sent = 0
            self.chunks_received = 0
            self.fps = 0.0
            self.bitrate_kbps = 0.0
            self.frames = 0
            self.speed = ""
            self.encoder_used = enc
            self.ingest_label = ingest_lbl
            self.last_error = ""
            self._secret_key = stream_key

        threading.Thread(target=self._read_stderr_loop, args=(proc, sid), daemon=True, name="restream-ffmpeg-stderr").start()
        return {
            "ok": True,
            "streamId": sid,
            "state": "connecting",
            "encoder": enc,
            "ingest": ingest_lbl,
        }

    def _read_stderr_loop(self, proc: subprocess.Popen, sid: str) -> None:
        buf = ""
        try:
            assert proc.stderr is not None
            while True:
                ch = proc.stderr.read(1)
                if not ch:
                    break
                c = ch.decode("utf-8", errors="replace")
                if c in ("\r", "\n"):
                    line = buf.strip()
                    buf = ""
                    if not line:
                        continue
                    safe_line = self._redact(line)
                    m_frame = re.search(r"frame=\s*(\d+)", safe_line)
                    m_fps = re.search(r"fps=\s*([\d.]+)", safe_line)
                    m_br = re.search(r"bitrate=\s*([\d.]+)\s*kbits/s", safe_line)
                    m_sp = re.search(r"speed=\s*([^\s]+)", safe_line)
                    with self._lock:
                        if self.stream_id != sid:
                            return
                        if m_frame or m_fps or m_br:
                            if m_frame:
                                self.frames = int(m_frame.group(1))
                            if m_fps:
                                self.fps = float(m_fps.group(1))
                            if m_br:
                                self.bitrate_kbps = float(m_br.group(1))
                            if m_sp:
                                self.speed = m_sp.group(1)
                            if self.frames > 0 and self.state == "connecting":
                                self.state = "live"
                        elif any(k in safe_line.lower() for k in ("error", "failed", "refused", "invalid", "broken pipe", "timed out")):
                            self.last_error = safe_line[:220]
                else:
                    buf += c
        except Exception:
            pass
        finally:
            rc = proc.poll()
            with self._lock:
                if self.stream_id == sid:
                    if self.state in ("connecting", "live"):
                        if rc not in (0, None):
                            self.state = "error"
                            if not self.last_error:
                                self.last_error = f"FFmpeg finalizó (código {rc}). Revisa tu Stream Key de Restream.io y conexión."
                        else:
                            self.state = "stopped"
                    self.proc = None

    def push_chunk(self, stream_id: str, chunk: bytes) -> dict:
        with self._lock:
            proc = self.proc
            cur_id = self.stream_id
            last_err = self.last_error
        if not proc or proc.poll() is not None or (stream_id and stream_id != cur_id):
            return {"ok": False, "active": False, "error": last_err or "Transmisión detenida"}
        if not chunk:
            return {"ok": True, "active": True}
        try:
            assert proc.stdin is not None
            proc.stdin.write(chunk)
            proc.stdin.flush()
            with self._lock:
                self.bytes_sent += len(chunk)
                self.chunks_received += 1
                if self.state == "connecting" and self.chunks_received >= 2:
                    self.state = "live"
            return {"ok": True, "active": True, "bytesSent": self.bytes_sent}
        except Exception as exc:
            with self._lock:
                self.state = "error"
                self.last_error = self._redact(f"Error enviando video a FFmpeg: {exc}")[:200]
            self.stop()
            return {"ok": False, "active": False, "error": self.last_error}

    def stop(self) -> dict:
        with self._lock:
            proc = self.proc
            self.proc = None
            if self.state in ("connecting", "live"):
                self.state = "stopped"
        if proc:
            try:
                if proc.stdin:
                    proc.stdin.close()
            except Exception:
                pass
            try:
                proc.wait(timeout=2.5)
            except Exception:
                try:
                    proc.terminate()
                    proc.wait(timeout=1.5)
                except Exception:
                    try:
                        proc.kill()
                    except Exception:
                        pass
        return {"ok": True, "state": self.state}

    def status(self) -> dict:
        with self._lock:
            running = self.proc is not None and self.proc.poll() is None
            elapsed = round(max(0.0, time.time() - self.started_at), 1) if running else 0.0
            return {
                "ok": True,
                "ffmpegAvailable": bool(self.ffmpeg_bin),
                "encoders": list(self.encoders),
                "ingests": RESTREAM_INGESTS,
                "active": running,
                "streamId": self.stream_id if running else "",
                "state": self.state if running or self.state == "error" else "idle",
                "elapsedSec": elapsed,
                "bytesSent": self.bytes_sent,
                "chunksReceived": self.chunks_received,
                "fps": self.fps,
                "bitrateKbps": self.bitrate_kbps,
                "frames": self.frames,
                "speed": self.speed,
                "encoder": self.encoder_used,
                "ingest": self.ingest_label,
                "error": self.last_error,
            }


RESTREAM_MGR = RestreamBroadcastManager()

# =============================================================================
# VERIFICADOR DE ACTUALIZACIONES AUTOMÁTICO (GitHub Releases + version.json)
# =============================================================================
GITHUB_REPO = "aroonvaldes-star/FX-STUDIO"
DEFAULT_APP_VERSION = "3.2.0"


def _local_app_version() -> str:
    vfile = SCRIPT_DIR / "version.json"
    if vfile.is_file():
        try:
            v = str(json.loads(vfile.read_text(encoding="utf-8")).get("version") or "").strip().lstrip("vV")
            if v:
                return v
        except Exception:
            pass
    return DEFAULT_APP_VERSION


def _parse_semver(ver: str) -> tuple[int, ...]:
    nums = [int(x) for x in re.findall(r"\d+", str(ver or "0"))]
    while len(nums) < 3:
        nums.append(0)
    return tuple(nums[:3])


def _check_github_update() -> dict:
    cur_ver = _local_app_version()
    latest_ver = cur_ver
    release_url = f"https://github.com/{GITHUB_REPO}/releases"
    download_url = f"https://github.com/{GITHUB_REPO}/releases/latest"
    release_name = f"FX Studio v{cur_ver}"
    notes = ""

    # 1. Consultar GitHub Releases API (último tag con paquete compilado Windows/Tauri)
    try:
        req = urllib.request.Request(
            f"https://api.github.com/repos/{GITHUB_REPO}/releases/latest",
            headers={"User-Agent": f"FX-Studio/{cur_ver}", "Accept": "application/vnd.github+json"},
        )
        with urllib.request.urlopen(req, timeout=6) as resp:
            rel = json.loads(resp.read().decode("utf-8"))
        tag = str(rel.get("tag_name") or "").strip().lstrip("vV")
        if tag:
            latest_ver = tag
            release_url = str(rel.get("html_url") or release_url)
            release_name = str(rel.get("name") or f"FX Studio v{tag}")
            notes = str(rel.get("body") or "")[:400]
            for asset in rel.get("assets") or []:
                aname = str(asset.get("name") or "").lower()
                if "wpf" in aname and aname.endswith(".zip"):
                    download_url = str(asset.get("browser_download_url") or download_url)
                    break
    except Exception:
        # 2. Respaldo con PanelFX/version.json en main
        try:
            req = urllib.request.Request(
                f"https://raw.githubusercontent.com/{GITHUB_REPO}/main/PanelFX/version.json",
                headers={"User-Agent": f"FX-Studio/{cur_ver}"},
            )
            with urllib.request.urlopen(req, timeout=6) as resp:
                man = json.loads(resp.read().decode("utf-8"))
            v = str(man.get("version") or "").strip().lstrip("vV")
            if v:
                latest_ver = v
        except Exception as exc:
            return {
                "ok": False,
                "currentVersion": cur_ver,
                "latestVersion": cur_ver,
                "updateAvailable": False,
                "error": f"Sin conexión a GitHub ({exc})",
            }

    update_avail = _parse_semver(latest_ver) > _parse_semver(cur_ver)
    return {
        "ok": True,
        "currentVersion": cur_ver,
        "latestVersion": latest_ver,
        "updateAvailable": update_avail,
        "releaseUrl": release_url,
        "downloadUrl": download_url,
        "releaseName": release_name,
        "notes": notes,
    }


def _apply_github_update() -> dict:
    updater = SCRIPT_DIR / "actualizar_fx_studio.py"
    if not updater.is_file():
        return {"ok": False, "error": "No se encontró actualizar_fx_studio.py. Descarga el ZIP desde GitHub Releases."}
    try:
        res = subprocess.run(
            [sys.executable, str(updater)],
            capture_output=True,
            text=True,
            timeout=60,
        )
        out = (res.stdout or res.stderr or "").strip()
        return {
            "ok": res.returncode == 0,
            "output": out[-500:],
            "newVersion": _local_app_version(),
        }
    except Exception as exc:
        return {"ok": False, "error": str(exc)[:200]}


class PanelHandler(BaseHTTPRequestHandler):
    vdj_dir: Path = Path(DEFAULT_VDJ_DIR)

    def log_message(self, fmt: str, *args) -> None:
        if self.path.startswith(("/api/vdj", "/api/sample-audio", "/api/stream/chunk", "/api/stream/status")):
            return
        sys.stderr.write("[PADMASTER VDJ] " + (fmt % args) + "\n")

    def _send_cors_headers(self) -> None:
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type, Authorization, X-Filename, X-Model, X-Mode, X-Deck, X-Stream-Id")

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self._send_cors_headers()
        self.end_headers()

    def _send_json(self, status: int, payload: dict) -> None:
        raw = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self._send_cors_headers()
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(raw)

    def _send_bytes(self, status: int, data: bytes, content_type: str, cache: str = "public, max-age=3600") -> None:
        self.send_response(status)
        self._send_cors_headers()
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", cache)
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self) -> None:
        parsed = urllib.parse.urlparse(self.path)

        if parsed.path in STUDIO_PAGE_ROUTES:
            fname = STUDIO_PAGE_ROUTES[parsed.path]
            page_file = SCRIPT_DIR / fname
            if not page_file.is_file():
                alt = SCRIPT_DIR.parent / "wpf-app" / "dist" / fname
                if alt.is_file():
                    page_file = alt
            if not page_file.is_file():
                self._send_json(404, {"ok": False, "error": f"No se encontró {fname}"})
                return
            self._send_bytes(200, page_file.read_bytes(), "text/html; charset=utf-8", "no-store")
            return

        if parsed.path.startswith("/samples/"):
            rel_name = urllib.parse.unquote(parsed.path[len("/samples/"):]).lstrip("/")
            if rel_name and ".." not in rel_name and "\\" not in rel_name:
                for sdir in SAMPLES_SEARCH_DIRS:
                    if not sdir.is_dir():
                        continue
                    cand = _resolve_safe_path(sdir, rel_name)
                    if cand and cand.is_file():
                        ctype = "application/json; charset=utf-8" if cand.suffix.lower() == ".json" else guess_audio_mime(cand.name)
                        self._send_bytes(200, cand.read_bytes(), ctype, "public, max-age=86400")
                        return
            self._send_json(404, {"ok": False, "error": f"Sample no encontrado: {rel_name}"})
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

        if parsed.path == "/favicon.ico":
            ico = SCRIPT_DIR / "panel-fx-vdj.svg"
            if ico.is_file():
                self._send_bytes(200, ico.read_bytes(), "image/svg+xml", "public, max-age=86400")
            else:
                self.send_response(204)
                self._send_cors_headers()
                self.end_headers()
            return

        if parsed.path in ("/panel_fx.css", "/tailwindcss.min.js", "/padmaster_sampler.js", "/padmaster_sampler.css", "/panel-fx-vdj.svg", "/fx_sync.js", "/instrument_sampler.js"):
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

        if parsed.path == "/api/demucs/status":
            self._send_json(200, AI_STEMS.get_demucs_status())
            return

        if parsed.path == "/api/stems-library":
            self._send_json(200, AI_STEMS.get_library_summary())
            return

        if parsed.path == "/api/stems-scan/status":
            self._send_json(200, AI_STEMS.get_scan_status())
            return

        if parsed.path == "/api/stems-status":
            qs = urllib.parse.parse_qs(parsed.query)
            track_id = (qs.get("id") or [""])[0]
            self._send_json(200, AI_STEMS.get_status(track_id))
            return

        if parsed.path.startswith("/stems/"):
            parts = parsed.path.strip("/").split("/")
            valid_stems = {f"{k}.mp3" for k in ALL_STEM_KEYS}
            if len(parts) == 3 and re.match(r"^[a-f0-9]{8,32}$", parts[1]) and parts[2] in valid_stems:
                resolved_dir = AI_STEMS.resolve_dir(parts[1])
                if resolved_dir and parts[2] in ("kick.mp3", "hat.mp3") and not (resolved_dir / parts[2]).is_file():
                    AI_STEMS.ensure_kick_hat_files(resolved_dir)
                stem_file = (resolved_dir / parts[2]) if resolved_dir else (STEMS_CACHE_DIR / parts[1] / parts[2])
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
                            self._send_cors_headers()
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
                    self._send_cors_headers()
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

        if parsed.path == "/api/studio-preset":
            studio_path = (self.vdj_dir if self.vdj_dir.is_dir() else SCRIPT_DIR) / "fx_studio_6decks_preset.json"
            if studio_path.is_file():
                try:
                    content = json.loads(studio_path.read_text(encoding="utf-8"))
                    self._send_json(200, {"ok": True, "preset": content, "path": str(studio_path)})
                    return
                except Exception as exc:
                    self._send_json(500, {"ok": False, "error": str(exc)})
                    return
            self._send_json(200, {"ok": True, "preset": None, "path": str(studio_path)})
            return

        if parsed.path == "/api/master-rec/status":
            self._send_json(200, MASTER_REC.status())
            return

        if parsed.path == "/api/stream/status":
            self._send_json(200, RESTREAM_MGR.status())
            return

        if parsed.path == "/api/update/check":
            self._send_json(200, _check_github_update())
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

        if parsed.path == "/api/stream/chunk":
            sid = self.headers.get("X-Stream-Id", "").strip()
            self._send_json(200, RESTREAM_MGR.push_chunk(sid, body))
            return

        if parsed.path == "/api/separate-stems":
            fname = urllib.parse.unquote(self.headers.get("X-Filename", "track.mp3"))
            model_name = self.headers.get("X-Model", "").strip() or None
            mode = self.headers.get("X-Mode", "").strip() or None
            deck = self.headers.get("X-Deck", "").strip()
            self._send_json(200, AI_STEMS.submit(body, fname, model_name=model_name, mode=mode, deck=deck))
            return

        try:
            data = json.loads(body.decode("utf-8"))
        except Exception as exc:
            self._send_json(400, {"ok": False, "error": f"JSON inválido: {exc}"})
            return

        if parsed.path == "/api/update/apply":
            try:
                res = _apply_github_update()
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/stream/start":
            try:
                res = RESTREAM_MGR.start(data if isinstance(data, dict) else {})
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/stream/stop":
            try:
                self._send_json(200, RESTREAM_MGR.stop())
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/demucs/separate-deck":
            try:
                base_url = str(data.get("baseUrl") or DEFAULT_VDJ_URL).rstrip("/")
                token = str(data.get("token") or "").strip()
                deck_id = int(data.get("deck") or 1)
                model_name = str(data.get("model") or "").strip() or None
                mode = str(data.get("mode") or "").strip() or None
                res = AI_STEMS.separate_vdj_deck(base_url, token, deck_id, model_name=model_name, mode=mode)
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/demucs/separate-path":
            try:
                fpath = str(data.get("path") or "").strip()
                model_name = str(data.get("model") or "").strip() or None
                mode = str(data.get("mode") or "").strip() or None
                deck = str(data.get("deck") or "").strip()
                res = AI_STEMS.separate_local_path(fpath, model_name=model_name, mode=mode, deck=deck)
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/demucs/delete":
            try:
                tid = str(data.get("trackId") or "").strip()
                res = AI_STEMS.delete_track(tid)
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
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

        if parsed.path == "/api/stems-scan/config":
            try:
                res = AI_STEMS.update_config(
                    music_dir=data.get("musicDir") if "musicDir" in data else None,
                    auto_scan_on_start=data.get("autoScanOnStart") if "autoScanOnStart" in data else None,
                    recursive=data.get("recursive") if "recursive" in data else None,
                    model=data.get("model") if "model" in data else None,
                    mode=data.get("mode") if "mode" in data else None,
                    persist=True,
                )
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/stems-scan/start":
            try:
                auto_sep = bool(data.get("autoSeparate", False))
                m_dir = data.get("musicDir") if "musicDir" in data else None
                res = AI_STEMS.scan_music_folder(auto_separate=auto_sep, music_dir=m_dir)
                self._send_json(200 if res.get("ok") else 400, res)
            except Exception as exc:
                self._send_json(500, {"ok": False, "error": str(exc)})
            return

        if parsed.path == "/api/stems-scan/stop":
            try:
                self._send_json(200, AI_STEMS.stop_batch())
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

        if parsed.path == "/api/studio-preset":
            studio_path = (self.vdj_dir if self.vdj_dir.is_dir() else SCRIPT_DIR) / "fx_studio_6decks_preset.json"
            try:
                studio_path.parent.mkdir(parents=True, exist_ok=True)
                studio_path.write_text(
                    json.dumps(data.get("preset"), ensure_ascii=False, indent=2),
                    encoding="utf-8",
                )
                self._send_json(200, {"ok": True, "path": str(studio_path)})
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
    parser.add_argument(
        "--music-dir",
        default="",
        help="Carpeta de música para escanear y guardar Stems Demucs en <carpeta>/Stems_Demucs",
    )
    parser.add_argument(
        "--no-auto-stems",
        action="store_true",
        help="No ejecutar el escaneo/separación automática de Demucs al iniciar",
    )
    args = parser.parse_args()

    if args.music_dir:
        res_cfg = AI_STEMS.update_config(music_dir=args.music_dir, persist=False)
        if not res_cfg.get("ok"):
            print(f"[DEMUCS] Aviso: {res_cfg.get('error')}")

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
    print(f"  Stems Demucs IA   : {len(AI_STEMS._index)} listas en {AI_STEMS.library_dir} (modelo {DEMUCS_MODEL_CLEAN})")
    print(f"  Carpeta Música    : {AI_STEMS.music_dir} (auto-escanear al iniciar: {'SÍ' if AI_STEMS.config.get('autoScanOnStart') else 'NO'})")
    print("=" * 72)

    if AI_STEMS.config.get("autoScanOnStart") and not args.no_auto_stems:
        def _auto_start_scan() -> None:
            time.sleep(1.5)
            AI_STEMS.scan_music_folder(auto_separate=True)
        threading.Thread(target=_auto_start_scan, daemon=True, name="demucs-autostart").start()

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
