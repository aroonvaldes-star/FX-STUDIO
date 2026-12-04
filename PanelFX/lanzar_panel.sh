#!/usr/bin/env bash
set -euo pipefail
VDJ_DIR="/home/aroonvaldes/.wine/drive_c/users/aroonvaldes/AppData/Local/VirtualDJ"
INSTALL_DIR="$VDJ_DIR/PanelFX"

if [[ -d "$VDJ_DIR" && -w "$VDJ_DIR" && ! -f "$VDJ_DIR/Plugins64/SoundEffect/PanelFXBridge.dll" ]]; then
  mkdir -p "$VDJ_DIR/Plugins64/AutoStart" "$VDJ_DIR/Plugins64/SoundEffect" \
           "$VDJ_DIR/Plugins/AutoStart" "$VDJ_DIR/Plugins/SoundEffect"
  cp -f "$INSTALL_DIR/PanelFXBridge64.dll" "$VDJ_DIR/Plugins64/AutoStart/PanelFXBridge.dll"
  cp -f "$INSTALL_DIR/PanelFXBridge64.dll" "$VDJ_DIR/Plugins64/SoundEffect/PanelFXBridge.dll"
  cp -f "$INSTALL_DIR/PanelFXBridge32.dll" "$VDJ_DIR/Plugins/AutoStart/PanelFXBridge.dll"
  cp -f "$INSTALL_DIR/PanelFXBridge32.dll" "$VDJ_DIR/Plugins/SoundEffect/PanelFXBridge.dll"
fi
exec python3 "$INSTALL_DIR/iniciar_panel_vdj.py" --vdj-dir "$VDJ_DIR" "$@"
