#!/usr/bin/env python3
"""
fx_studio_upgrade.py — Actualizador y Gestor de Manifiesto (Linux & Windows) para FX STUDIO.

Funciones:
  - Sincroniza solo archivos modificados (comparación SHA-256) desde una carpeta fuente o URL remota.
  - Instala/actualiza automáticamente PanelFXBridge64.dll y PanelFXBridge32.dll en VirtualDJ.
  - Genera/actualiza version.json con hashes SHA-256 (--build-manifest).
  - Modo --watch: vigila cambios en tiempo real y actualiza la instalación automáticamente.
  - Modo --restart-server: reinicia iniciar_panel_vdj.py si cambió el servidor Python.
"""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import os
import shutil
import signal
import subprocess
import sys
import time
import urllib.request
from pathlib import Path

APP_VERSION = "3.2.2"

CORE_FILES = [
    "panel_efectos_dj.html",
    "panel_fx.css",
    "iniciar_panel_vdj.py",
    "fx_studio_desktop.py",
    "fx_studio_upgrade.py",
    "actualizar_fx_studio.py",
    "actualizar_fx_studio.sh",
    "actualizar_fx_studio.bat",
    "FxStudioUpgrade.cs",
    "FXStudioLauncher.cs",
    "FXStudio.exe",
    "FxStudioUpgrade.exe",
    "fx-studio.ico",
    "fx-studio-logo.png",
    "studio_tools.html",
    "phone_live.html",
    "padmaster_sampler.js",
    "padmaster_sampler.css",
    "panel-fx-vdj.svg",
    "PanelFXBridge64.dll",
    "PanelFXBridge32.dll",
    "lanzar_panel.sh",
    "lanzar_windows.bat",
    "instalar_linux.sh",
    "instalar_windows.bat",
    "panel_fx_studio.html",
    "fx_sync.js",
    "vdj_waveforms.js",
    "instrument_sampler.js",
    "ventana_piano.html",
    "ventana_midi.html",
    "ventana_microfono.html",
    "ventana_demucs.html",
    "ventana_conectar.html",
    "ventana_barra.html",
    "ventana_config.html",
    "ventana_stream.html",
    "demucs_library_config.json",
    "instalar_demucs_cuda.bat",
    "version.json",
    "README.md",
]


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def collect_rel_files(base_dir: Path) -> list[str]:
    rels: list[str] = []
    for rel in CORE_FILES:
        if (base_dir / rel).is_file():
            rels.append(rel)
    mixxx_dir = base_dir / "mixxx"
    if mixxx_dir.is_dir():
        for p in sorted(mixxx_dir.iterdir()):
            if p.is_file():
                rels.append(f"mixxx/{p.name}")
    return rels


def build_manifest(source_dir: Path) -> Path:
    files_map: dict[str, str] = {}
    for rel in collect_rel_files(source_dir):
        if rel == "version.json":
            continue
        files_map[rel] = sha256_file(source_dir / rel)
    manifest = {
        "app": "FX STUDIO 6 DECKS",
        "version": APP_VERSION,
        "updatedAt": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "files": files_map,
    }
    out = source_dir / "version.json"
    out.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    return out


def resolve_default_target_dir() -> Path:
    if sys.platform == "win32":
        local_app = Path(os.environ.get("LOCALAPPDATA", Path.home() / "AppData" / "Local"))
        return local_app / "VirtualDJ" / "PanelFX"
    user = os.environ.get("USER") or Path.home().name
    wine_vdj = Path.home() / ".wine" / "drive_c" / "users" / user / "AppData" / "Local" / "VirtualDJ"
    if wine_vdj.is_dir():
        return wine_vdj / "PanelFX"
    return Path.home() / ".local" / "share" / "fx-studio" / "PanelFX"


def sync_vdj_plugins(panel_dir: Path) -> None:
    vdj_dir = panel_dir.parent
    if not vdj_dir.is_dir() or vdj_dir.name.lower() != "virtualdj":
        return
    dll64 = panel_dir / "PanelFXBridge64.dll"
    dll32 = panel_dir / "PanelFXBridge32.dll"
    pairs = [
        (dll64, vdj_dir / "Plugins64" / "AutoStart" / "PanelFXBridge.dll"),
        (dll64, vdj_dir / "Plugins64" / "SoundEffect" / "PanelFXBridge.dll"),
        (dll32, vdj_dir / "Plugins" / "AutoStart" / "PanelFXBridge.dll"),
        (dll32, vdj_dir / "Plugins" / "SoundEffect" / "PanelFXBridge.dll"),
    ]
    for src, dst in pairs:
        if not src.is_file():
            continue
        if dst.is_file() and sha256_file(src) == sha256_file(dst):
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)


def restart_local_server(target_dir: Path) -> None:
    server_py = target_dir / "iniciar_panel_vdj.py"
    if not server_py.is_file():
        return
    if sys.platform != "win32":
        try:
            out = subprocess.check_output(["pgrep", "-f", "iniciar_panel_vdj.py"], text=True)
            for line in out.splitlines():
                pid = int(line.strip())
                if pid != os.getpid():
                    os.kill(pid, signal.SIGTERM)
            time.sleep(0.35)
        except Exception:
            pass
        subprocess.Popen(
            [sys.executable, str(server_py), "--no-browser"],
            stdin=subprocess.DEVNULL,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            start_new_session=True,
        )
        print("  [SERVER] Servidor reiniciado en http://127.0.0.1:8765")


def sync_local(source_dir: Path, target_dir: Path, check_only: bool = False, quiet: bool = False) -> list[str]:
    if not source_dir.is_dir():
        raise FileNotFoundError(f"Carpeta origen no encontrada: {source_dir}")
    if source_dir.resolve() == target_dir.resolve():
        sync_vdj_plugins(target_dir)
        return []

    if not check_only:
        target_dir.mkdir(parents=True, exist_ok=True)

    changed: list[str] = []
    for rel in collect_rel_files(source_dir):
        src = source_dir / rel
        dst = target_dir / rel
        if dst.is_file() and sha256_file(src) == sha256_file(dst):
            continue
        changed.append(rel)
        if check_only:
            print(f"  [PENDIENTE]   {rel}")
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)
        if rel.endswith(".sh") and sys.platform != "win32":
            try:
                dst.chmod(dst.stat().st_mode | 0o111)
            except Exception:
                pass
        print(f"  [ACTUALIZADO] {rel}")

    if not check_only:
        sync_vdj_plugins(target_dir)
    elif not changed and not quiet:
        print("  ✓ Sin cambios pendientes.")
    return changed


def sync_remote(base_url: str, target_dir: Path, check_only: bool = False) -> list[str]:
    base_url = base_url.rstrip("/")
    with urllib.request.urlopen(f"{base_url}/version.json", timeout=10) as resp:
        manifest = json.loads(resp.read().decode("utf-8"))
    files_map = manifest.get("files") or {}
    if not check_only:
        target_dir.mkdir(parents=True, exist_ok=True)
    changed: list[str] = []
    for rel, remote_hash in files_map.items():
        dst = target_dir / rel
        if dst.is_file() and sha256_file(dst) == str(remote_hash).lower():
            continue
        changed.append(rel)
        if check_only:
            print(f"  [DISPONIBLE]  {rel}")
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        with urllib.request.urlopen(f"{base_url}/{rel}", timeout=15) as fresp:
            dst.write_bytes(fresp.read())
        print(f"  [DESCARGADO]  {rel}")
    if not check_only:
        sync_vdj_plugins(target_dir)
    return changed


def main() -> int:
    parser = argparse.ArgumentParser(description="FX STUDIO — Actualizador automático (Linux/Windows)")
    parser.add_argument("--source", "-s", default=str(Path(__file__).resolve().parent), help="Carpeta fuente de PanelFX")
    parser.add_argument("--target", "-t", default=str(resolve_default_target_dir()), help="Carpeta destino instalada")
    parser.add_argument("--url", "-u", default="", help="URL remota base con version.json")
    parser.add_argument("--build-manifest", action="store_true", help="Regenerar version.json en la carpeta fuente")
    parser.add_argument("--check", "-c", action="store_true", help="Solo verificar cambios sin copiar")
    parser.add_argument("--watch", "-w", action="store_true", help="Vigilar cambios cada 2s y actualizar en vivo")
    parser.add_argument("--restart-server", action="store_true", help="Reiniciar iniciar_panel_vdj.py si cambió")
    args = parser.parse_args()

    source_dir = Path(args.source).resolve()
    target_dir = Path(args.target).resolve()

    if args.build_manifest:
        m = build_manifest(source_dir)
        print(f"✓ Manifiesto generado: {m}")

    if args.url:
        changed = sync_remote(args.url, target_dir, args.check)
        if not args.check and args.restart_server and "iniciar_panel_vdj.py" in changed:
            restart_local_server(target_dir)
        print(f"✓ {len(changed)} archivo(s) procesados desde {args.url}.")
        return 0

    if args.watch:
        print(f"[WATCH] Vigilando {source_dir} -> {target_dir} (Ctrl+C para detener)...")
        try:
            while True:
                changed = sync_local(source_dir, target_dir, check_only=False, quiet=True)
                if changed:
                    build_manifest(source_dir)
                    if args.restart_server and "iniciar_panel_vdj.py" in changed:
                        restart_local_server(target_dir)
                    ts = time.strftime("%H:%M:%S")
                    print(f"[{ts}] ✓ Sincronizados {len(changed)} archivo(s).")
                time.sleep(2.0)
        except KeyboardInterrupt:
            print("\n[WATCH] Detenido.")
            return 0

    changed = sync_local(source_dir, target_dir, check_only=args.check)
    if not args.check:
        if args.restart_server and "iniciar_panel_vdj.py" in changed:
            restart_local_server(target_dir)
        print(f"✓ FX Studio actualizado ({len(changed)} archivo(s) sincronizados) -> {target_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
