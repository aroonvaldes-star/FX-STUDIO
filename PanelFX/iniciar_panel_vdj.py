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
import base64
import hashlib
import json
import mimetypes
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import webbrowser
import zipfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

SSD_VDJ_DIR = Path("/home/aroonvaldes/.wine/drive_c/users/aroonvaldes/AppData/Local/VirtualDJ")
USB_VDJ_DIR = Path("/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ")
DEFAULT_VDJ_DIR = str(SSD_VDJ_DIR if SSD_VDJ_DIR.is_dir() else USB_VDJ_DIR)
DEFAULT_PANEL_PORT = 8765
DEFAULT_VDJ_URL = "http://127.0.0.1:8088"

EXTRA_SAMPLES_DIR = Path("/home/aroonvaldes/Escritorio/drumps samples")
MUSICA_DIRS = [
    Path("/home/aroonvaldes/Música/VDJ"),
    Path("/home/aroonvaldes/Música"),
]
STEM_CACHE_DIR = Path(tempfile.gettempdir()) / "padmaster_vdjstems_cache"

SCRIPT_DIR = Path(__file__).resolve().parent
HTML_FILE = SCRIPT_DIR / "panel_efectos_dj.html"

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


def scan_vdj_sound_effects(vdj_dir: Path) -> list[str]:
    effects: set[str] = set()
    candidates = [
        vdj_dir / "Plugins64" / "SoundEffect",
        vdj_dir / "Plugins" / "SoundEffect",
        vdj_dir / "Plugins64" / "SoundEffects",
        vdj_dir / "Plugins" / "SoundEffects",
    ]
    ignored_dirs = {"ignore", "__macosx"}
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
            dirs[:] = [d for d in dirs if d.lower() not in ignored_dirs]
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
            params = (sliders + ["—", "—", "—"])[:3] if sliders else ["Slider 1", "Slider 2", "Slider 3"]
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

    se_dirs = [vdj_dir / "Plugins64" / "SoundEffect", vdj_dir / "Plugins" / "SoundEffect"]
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
            params = [sliders[0], f"Beat ({buttons[0]}..)", "—"]
        elif sliders:
            params = (sliders + ["—", "—", "—"])[:3]
        else:
            params = ["Slider 1", "Slider 2", "Slider 3"]
        seen.add(key)
        catalog.append(
            {
                "category": "Plugin DLL",
                "name": plug[:18],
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

        if parsed.path in ("/tailwindcss.min.js", "/padmaster_sampler.js", "/padmaster_sampler.css", "/panel-fx-vdj.svg"):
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

        if parsed.path == "/api/info":
            plugins = scan_vdj_sound_effects(self.vdj_dir)
            catalog = scan_vdj_full_catalog(self.vdj_dir, plugins)
            preset_path = get_preset_path(self.vdj_dir)
            sample_data = scan_vdj_samples(self.vdj_dir)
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

        try:
            data = json.loads(body.decode("utf-8"))
        except Exception as exc:
            self._send_json(400, {"ok": False, "error": f"JSON inválido: {exc}"})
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
    for browser_bin in ("chromium", "chromium-browser", "google-chrome", "brave-browser", "brave"):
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
        server = ThreadingHTTPServer(("127.0.0.1", args.port), PanelHandler)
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

    if not args.no_browser:
        threading.Thread(target=open_app_window, args=(panel_url,), daemon=True).start()

    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nCerrando puente PADMASTER...")
        server.server_close()


if __name__ == "__main__":
    main()
