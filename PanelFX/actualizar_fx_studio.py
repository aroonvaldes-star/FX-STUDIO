#!/usr/bin/env python3
"""
actualizar_fx_studio.py — Actualizador automático multiplataforma (Linux & Windows) para FX STUDIO.

Uso:
  python3 actualizar_fx_studio.py                    # Busca y aplica actualizaciones desde GitHub ahora
  python3 actualizar_fx_studio.py --check            # Solo comprueba si hay actualizaciones disponibles
  python3 actualizar_fx_studio.py --install-auto     # Activa actualizaciones automáticas (al iniciar sesión + cada 30 min)
  python3 actualizar_fx_studio.py --uninstall-auto   # Desactiva las actualizaciones automáticas
  python3 actualizar_fx_studio.py --publish          # Empaqueta cambios locales en el repo git (PanelFX/) y regenera version.json
  python3 actualizar_fx_studio.py --url <URL_BASE>   # Usar una URL personalizada con version.json
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import platform
import shutil
import subprocess
import sys
import urllib.error
import urllib.request
from pathlib import Path

DEFAULT_REMOTE_URL = os.environ.get(
    "FXSTUDIO_UPDATE_URL",
    "https://raw.githubusercontent.com/aroonvaldes-star/FX-STUDIO/main/PanelFX",
).rstrip("/")

SCRIPT_DIR = Path(__file__).resolve().parent


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().lower()


def resolve_target_dir() -> Path:
    if platform.system() == "Windows":
        local_app = os.environ.get("LOCALAPPDATA")
        if local_app:
            return Path(local_app) / "VirtualDJ" / "PanelFX"
        return Path.home() / "AppData" / "Local" / "VirtualDJ" / "PanelFX"
    # Linux: preferir carpeta instalada en Wine VirtualDJ si existe
    wine_vdj = Path.home() / ".wine" / "drive_c" / "users" / os.environ.get("USER", "user") / "AppData" / "Local" / "VirtualDJ" / "PanelFX"
    if wine_vdj.parent.is_dir():
        return wine_vdj
    if (SCRIPT_DIR / "iniciar_panel_vdj.py").is_file():
        return SCRIPT_DIR
    return Path.home() / ".local" / "share" / "FX-STUDIO" / "PanelFX"


def sync_from_remote(base_url: str, target_dir: Path, check_only: bool = False) -> list[str]:
    manifest_url = f"{base_url.rstrip('/')}/version.json"
    print(f"[FX STUDIO] Comprobando actualizaciones en:\n  {manifest_url}")
    req = urllib.request.Request(manifest_url, headers={"User-Agent": "FX-STUDIO-Updater/2.4"})
    with urllib.request.urlopen(req, timeout=12) as resp:
        manifest = json.loads(resp.read().decode("utf-8"))

    files_map = manifest.get("files") or {}
    if not files_map:
        print("  ! version.json remoto no contiene archivos.")
        return []

    if not check_only:
        target_dir.mkdir(parents=True, exist_ok=True)

    changed: list[str] = []
    for rel, remote_hash in files_map.items():
        dst = target_dir / rel
        if dst.is_file() and sha256_file(dst) == str(remote_hash).lower():
            continue
        changed.append(rel)
        if check_only:
            print(f"  [DISPONIBLE] {rel}")
            continue
        dst.parent.mkdir(parents=True, exist_ok=True)
        file_req = urllib.request.Request(
            f"{base_url.rstrip('/')}/{rel}",
            headers={"User-Agent": "FX-STUDIO-Updater/2.4"},
        )
        with urllib.request.urlopen(file_req, timeout=20) as fresp:
            dst.write_bytes(fresp.read())
        if rel.endswith((".sh", ".py")):
            try:
                dst.chmod(dst.stat().st_mode | 0o111)
            except OSError:
                pass
        print(f"  [ACTUALIZADO] {rel}")

    if not check_only and changed:
        # Guardar el version.json actualizado localmente
        (target_dir / "version.json").write_text(
            json.dumps(manifest, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )
        # Sincronizar DLLs y reiniciar servidor si cambió iniciar_panel_vdj.py
        upgrader = target_dir / "fx_studio_upgrade.py"
        if upgrader.is_file():
            cmd = [sys.executable, str(upgrader), "--source", str(target_dir), "--target", str(target_dir)]
            if "iniciar_panel_vdj.py" in changed:
                cmd.append("--restart-server")
            subprocess.run(cmd, check=False)

    if not changed:
        print("  ✓ FX STUDIO ya está en la última versión.")
    else:
        verb = "pendiente(s)" if check_only else "actualizado(s)"
        print(f"  ✓ {len(changed)} archivo(s) {verb} en {target_dir}")
    return changed


def install_autostart(base_url: str, target_dir: Path) -> int:
    updater_script = target_dir / "actualizar_fx_studio.py"
    if not updater_script.is_file():
        shutil.copy2(Path(__file__).resolve(), updater_script)

    if platform.system() == "Windows":
        cmd_str = f'"{sys.executable}" "{updater_script}" --url "{base_url}"'
        res = subprocess.run(
            [
                "schtasks", "/Create", "/F",
                "/SC", "MINUTE", "/MO", "30",
                "/TN", "FXStudioAutoUpdate",
                "/TR", cmd_str,
            ],
            check=False,
        )
        if res.returncode == 0:
            print("✓ Tarea programada 'FXStudioAutoUpdate' creada en Windows (cada 30 min).")
        return res.returncode

    # Linux: systemd --user timer
    systemd_dir = Path.home() / ".config" / "systemd" / "user"
    systemd_dir.mkdir(parents=True, exist_ok=True)
    service_path = systemd_dir / "fx-studio-autoupdate.service"
    timer_path = systemd_dir / "fx-studio-autoupdate.timer"

    service_path.write_text(
        f"""[Unit]
Description=FX STUDIO Auto-Updater
After=network-online.target

[Service]
Type=oneshot
ExecStart={sys.executable} "{updater_script}" --url "{base_url}"
""",
        encoding="utf-8",
    )
    timer_path.write_text(
        """[Unit]
Description=Comprobar actualizaciones de FX STUDIO cada 30 minutos

[Timer]
OnBootSec=2min
OnUnitActiveSec=30min
Persistent=true

[Install]
WantedBy=timers.target
""",
        encoding="utf-8",
    )
    subprocess.run(["systemctl", "--user", "daemon-reload"], check=False)
    res = subprocess.run(["systemctl", "--user", "enable", "--now", "fx-studio-autoupdate.timer"], check=False)
    if res.returncode == 0:
        print(f"✓ Timer automático activado (systemd --user, cada 30 min):\n  {timer_path}")
    else:
        print("! No se pudo activar systemd --user; ejecuta manualmente este script cuando quieras actualizar.")
    return res.returncode


def uninstall_autostart() -> int:
    if platform.system() == "Windows":
        res = subprocess.run(["schtasks", "/Delete", "/F", "/TN", "FXStudioAutoUpdate"], check=False)
        if res.returncode == 0:
            print("✓ Tarea 'FXStudioAutoUpdate' eliminada.")
        return res.returncode

    subprocess.run(["systemctl", "--user", "disable", "--now", "fx-studio-autoupdate.timer"], check=False)
    systemd_dir = Path.home() / ".config" / "systemd" / "user"
    for name in ("fx-studio-autoupdate.timer", "fx-studio-autoupdate.service"):
        p = systemd_dir / name
        if p.exists():
            p.unlink()
    subprocess.run(["systemctl", "--user", "daemon-reload"], check=False)
    print("✓ Actualizaciones automáticas desactivadas.")
    return 0


def publish_to_repo(source_dir: Path, repo_dir: Path) -> int:
    upgrader = source_dir / "fx_studio_upgrade.py"
    if upgrader.is_file():
        subprocess.run(
            [sys.executable, str(upgrader), "--build-manifest", "--source", str(source_dir), "--target", str(source_dir)],
            check=False,
        )

    dest = repo_dir / "PanelFX"
    dest.mkdir(parents=True, exist_ok=True)
    manifest_file = source_dir / "version.json"
    if not manifest_file.is_file():
        print("! No se encontró version.json en", source_dir)
        return 1

    manifest = json.loads(manifest_file.read_text(encoding="utf-8"))
    files_to_copy = list((manifest.get("files") or {}).keys()) + [
        "version.json",
        "actualizar_fx_studio.py",
        "actualizar_fx_studio.sh",
        "actualizar_fx_studio.bat",
    ]
    copied = 0
    for rel in files_to_copy:
        src = source_dir / rel
        if src.is_file():
            out = dest / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, out)
            copied += 1

    print(f"✓ Copiados {copied} archivos a {dest}")
    print("Para publicarlos a las demás computadoras, ejecuta en esa carpeta:")
    print(f'  cd "{repo_dir}" && git add PanelFX && git commit -m "chore: actualizar PanelFX" && git push')
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="FX STUDIO — Actualizador automático (Linux & Windows)")
    parser.add_argument("--url", default=DEFAULT_REMOTE_URL, help="URL base remota con version.json")
    parser.add_argument("--target", default=str(resolve_target_dir()), help="Carpeta destino PanelFX")
    parser.add_argument("--check", action="store_true", help="Solo verificar si hay cambios sin descargar")
    parser.add_argument("--install-auto", action="store_true", help="Instalar actualización automática cada 30 min")
    parser.add_argument("--uninstall-auto", action="store_true", help="Quitar actualización automática")
    parser.add_argument("--publish", action="store_true", help="Copiar PanelFX + version.json al repo git para publicar")
    parser.add_argument("--repo", default=str(Path.home() / "Descargas" / "FX STUDIO"), help="Ruta del repo git local (para --publish)")
    args = parser.parse_args()

    target_dir = Path(args.target).resolve()

    if args.uninstall_auto:
        return uninstall_autostart()
    if args.install_auto:
        return install_autostart(args.url, target_dir)
    if args.publish:
        return publish_to_repo(target_dir, Path(args.repo).resolve())

    try:
        sync_from_remote(args.url, target_dir, check_only=args.check)
        return 0
    except urllib.error.HTTPError as err:
        print(f"! Error HTTP {err.code} al consultar {args.url}/version.json")
        print("  Asegúrate de haber subido la carpeta PanelFX/ a tu repositorio de GitHub (--publish + git push).")
        return 1
    except Exception as err:
        print(f"! No se pudo conectar para actualizar: {err}")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
