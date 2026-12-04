#!/usr/bin/env bash
set -euo pipefail
rm -f "/home/aroonvaldes/.local/share/applications/virtualdj-fx-panel.desktop" "/home/aroonvaldes/.local/share/icons/hicolor/scalable/apps/virtualdj-fx-panel.svg" "/home/aroonvaldes/.local/bin/panel-vdj"
rm -f "/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/Plugins64/AutoStart/PanelFXBridge.dll"       "/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/Plugins64/SoundEffect/PanelFXBridge.dll"       "/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/Plugins/AutoStart/PanelFXBridge.dll"       "/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/Plugins/SoundEffect/PanelFXBridge.dll" 2>/dev/null || true
echo "Eliminando /run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/PanelFX ..."
rm -rf "/run/media/aroonvaldes/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ/PanelFX"
echo "Panel FX VirtualDJ desinstalado."
