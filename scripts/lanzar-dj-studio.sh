#!/usr/bin/env bash
# ==============================================================================
# Lanzador Todo-en-Uno: VirtualDJ + PADMASTER + OBS Studio (Optimizado para Grabar)
# ==============================================================================
set -euo pipefail

export DISPLAY="${DISPLAY:-:0}"
export WAYLAND_DISPLAY="${WAYLAND_DISPLAY:-wayland-1}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}"

VDJ_DIR="/home/aroonvaldes/.wine/drive_c/users/aroonvaldes/AppData/Local/VirtualDJ"
PANEL_DIR="$VDJ_DIR/PanelFX"

# 1. Asegurar que PanelFXBridge esté instalado en AutoStart y SoundEffect de VirtualDJ
if [[ -d "$PANEL_DIR" ]]; then
  mkdir -p "$VDJ_DIR/Plugins64/AutoStart" "$VDJ_DIR/Plugins64/SoundEffect" \
           "$VDJ_DIR/Plugins/AutoStart" "$VDJ_DIR/Plugins/SoundEffect"
  [[ -f "$PANEL_DIR/PanelFXBridge64.dll" ]] && cp -f "$PANEL_DIR/PanelFXBridge64.dll" "$VDJ_DIR/Plugins64/AutoStart/PanelFXBridge.dll"
  [[ -f "$PANEL_DIR/PanelFXBridge64.dll" ]] && cp -f "$PANEL_DIR/PanelFXBridge64.dll" "$VDJ_DIR/Plugins64/SoundEffect/PanelFXBridge.dll"
  [[ -f "$PANEL_DIR/PanelFXBridge32.dll" ]] && cp -f "$PANEL_DIR/PanelFXBridge32.dll" "$VDJ_DIR/Plugins/AutoStart/PanelFXBridge.dll"
  [[ -f "$PANEL_DIR/PanelFXBridge32.dll" ]] && cp -f "$PANEL_DIR/PanelFXBridge32.dll" "$VDJ_DIR/Plugins/SoundEffect/PanelFXBridge.dll"
fi

# 2. Activar autoConnect en panel_fx_4decks.json para que PADMASTER se enlace solo a VirtualDJ
python3 - << 'PYEOF'
import json, pathlib
p = pathlib.Path("/home/aroonvaldes/.wine/drive_c/users/aroonvaldes/AppData/Local/VirtualDJ/panel_fx_4decks.json")
if p.is_file():
    try:
        d = json.loads(p.read_text(encoding="utf-8"))
        d.setdefault("vdjConfig", {})["baseUrl"] = "http://127.0.0.1:8088"
        d["vdjConfig"]["autoConnect"] = True
        p.write_text(json.dumps(d, ensure_ascii=False, indent=2), encoding="utf-8")
    except Exception:
        pass
PYEOF

# 3. Iniciar VirtualDJ (si no está ya abierto) con Wine + NVIDIA CUDA + Latencia estable
if ! pgrep -f "virtualdj\.exe" >/dev/null 2>&1; then
  nohup /home/aroonvaldes/.local/bin/wine-nvidia "C:\\Program Files\\VirtualDJ\\virtualdj.exe" >/tmp/vdj_studio.log 2>&1 &
  sleep 3
fi

# 4. Iniciar PADMASTER (si no está ya escuchando en 8765, o abrir su ventana)
nohup python3 "$PANEL_DIR/iniciar_panel_vdj.py" --vdj-dir "$VDJ_DIR" >/tmp/padmaster_studio.log 2>&1 &

# 5. Iniciar OBS Studio con perfil SYNC (NVENC Hardware + 48kHz) listo para grabar
if ! pgrep -f "obs" >/dev/null 2>&1; then
  nohup flatpak run com.obsproject.Studio --profile "SYNC" >/tmp/obs_studio.log 2>&1 &
fi
