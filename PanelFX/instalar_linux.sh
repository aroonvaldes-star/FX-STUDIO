#!/usr/bin/env bash
set -euo pipefail

SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
USER_NAME="${USER:-$(whoami)}"
WINE_VDJ_DIR="$HOME/.wine/drive_c/users/$USER_NAME/AppData/Local/VirtualDJ"

if [[ -d "$WINE_VDJ_DIR" ]]; then
  INSTALL_DIR="$WINE_VDJ_DIR/PanelFX"
else
  INSTALL_DIR="$HOME/.local/share/fx-studio/PanelFX"
fi

BIN_DIR="$HOME/.local/bin"
APPS_DIR="$HOME/.local/share/applications"

echo "============================================================"
echo "  FX STUDIO — Instalador Oficial para Linux"
echo "============================================================"
echo "  Origen : $SRC_DIR"
echo "  Destino: $INSTALL_DIR"
echo ""

if ! command -v python3 >/dev/null 2>&1; then
  echo "[ERROR] Se requiere python3. Instálalo con tu gestor de paquetes (dnf/apt/pacman)."
  exit 1
fi

# 1. Generar version.json y sincronizar todos los archivos + DLLs de VirtualDJ
python3 "$SRC_DIR/fx_studio_upgrade.py" --source "$SRC_DIR" --target "$INSTALL_DIR" --build-manifest --restart-server

# 2. Permisos de ejecución
chmod +x "$INSTALL_DIR/lanzar_panel.sh" "$INSTALL_DIR/fx_studio_desktop.py" "$INSTALL_DIR/fx_studio_upgrade.py" "$INSTALL_DIR/iniciar_panel_vdj.py" "$INSTALL_DIR/actualizar_fx_studio.py" "$INSTALL_DIR/actualizar_fx_studio.sh" 2>/dev/null || true

# 2b. Activar actualizaciones automáticas en segundo plano (cada 30 min desde GitHub)
python3 "$INSTALL_DIR/actualizar_fx_studio.py" --install-auto --target "$INSTALL_DIR" || true

# 3. Instalar mapeo de Mixxx si existe Mixxx en el sistema
if [[ -d "$HOME/.mixxx" && -x "$SRC_DIR/mixxx/instalar_en_mixxx_linux.sh" ]]; then
  echo "[INFO] Detectado Mixxx — instalando controlador MIDI FX MASTER..."
  bash "$SRC_DIR/mixxx/instalar_en_mixxx_linux.sh" || true
fi

# 4. Crear comandos rápidos ~/.local/bin/fx-studio y ~/.local/bin/fx-studio-upgrade
mkdir -p "$BIN_DIR" "$APPS_DIR"

cat > "$BIN_DIR/fx-studio" <<EOF
#!/usr/bin/env bash
if python3 -c "import PySide6" >/dev/null 2>&1; then
  exec python3 "$INSTALL_DIR/fx_studio_desktop.py" "\$@"
else
  exec "$INSTALL_DIR/lanzar_panel.sh" "\$@"
fi
EOF
chmod +x "$BIN_DIR/fx-studio"

cat > "$BIN_DIR/fx-studio-upgrade" <<EOF
#!/usr/bin/env bash
exec python3 "$INSTALL_DIR/actualizar_fx_studio.py" --target "$INSTALL_DIR" "\$@"
EOF
chmod +x "$BIN_DIR/fx-studio-upgrade"

# 5. Crear acceso directo en el Menú de Aplicaciones (.desktop)
cat > "$APPS_DIR/fx-studio.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=FX Studio (4 Decks Pro)
Comment=Consola DJ 4 Decks + Caja MIDI de Melodías para VirtualDJ y Mixxx
Exec=$BIN_DIR/fx-studio
Icon=$INSTALL_DIR/panel-fx-vdj.svg
Terminal=false
Categories=AudioVideo;Audio;Mixer;
StartupWMClass=fx-studio
EOF

cat > "$APPS_DIR/fx-studio-upgrade.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Actualizar FX Studio
Comment=Sincroniza los últimos cambios de FX Studio automáticamente
Exec=$BIN_DIR/fx-studio-upgrade
Icon=$INSTALL_DIR/panel-fx-vdj.svg
Terminal=true
Categories=AudioVideo;Utility;
EOF

update-desktop-database "$APPS_DIR" >/dev/null 2>&1 || true

echo ""
echo "============================================================"
echo "  ✓ FX STUDIO instalado correctamente en Linux"
echo "============================================================"
echo "  • Abrir app       : fx-studio  (o desde el menú de aplicaciones)"
echo "  • Actualizar      : fx-studio-upgrade"
echo "  • Auto-actualizar : fx-studio-upgrade --watch"
if ! python3 -c "import PySide6" >/dev/null 2>&1; then
  echo "  • Tip (ventana nativa): pip install PySide6"
fi
echo ""
