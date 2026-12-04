#!/usr/bin/env bash
set -euo pipefail

# Compila (incrementalmente) e instala ARDESY61 Master FX nativo de Linux
# en ~/.vst3/ para Audacity (RPM o Flatpak), REAPER, Ardour o Bitwig.

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VST3_BUILD="$ROOT_DIR/build-linux/Ardesy61MasterFX_artefacts/Release/VST3/ARDESY61 Master FX.vst3"
STANDALONE_BUILD="$ROOT_DIR/build-linux/Ardesy61MasterFX_artefacts/Release/Standalone/ARDESY61 Master FX"

echo "Compilando/actualizando ARDESY61 Master FX (Linux VST3 + Standalone)..."
bash "$ROOT_DIR/scripts/build-linux.sh"

mkdir -p "$HOME/.vst3" "$HOME/.local/bin" "$HOME/.local/share/ardesy61"
rm -rf "$HOME/.vst3/ARDESY61 Master FX.vst3"
cp -r "$VST3_BUILD" "$HOME/.vst3/"
cp "$ROOT_DIR/scripts/run_stems.py" "$HOME/.local/share/ardesy61/run_stems.py"
chmod +x "$HOME/.local/share/ardesy61/run_stems.py"

if [[ -f "$STANDALONE_BUILD" ]]; then
  cp "$STANDALONE_BUILD" "$HOME/.local/bin/ardesy61-master-fx"
  chmod +x "$HOME/.local/bin/ardesy61-master-fx"
fi

# Si el usuario tiene Audacity por Flatpak, darle permisos para ~/.vst3 y Stems IA
if command -v flatpak >/dev/null 2>&1 && flatpak info org.audacityteam.Audacity >/dev/null 2>&1; then
  flatpak override --user --filesystem="$HOME/.vst3:ro" \
    --filesystem="$HOME/Musica" \
    --filesystem="$HOME/stems-env:ro" \
    --filesystem="$HOME/.local/share/ardesy61:ro" \
    org.audacityteam.Audacity || true
  echo "Permisos Flatpak configurados para Audacity (~/.vst3 y Stems IA)."
fi

echo ""
echo "Instalado correctamente para Audacity / DAWs en Linux:"
echo "  VST3:       $HOME/.vst3/ARDESY61 Master FX.vst3"
echo "  Standalone: $HOME/.local/bin/ardesy61-master-fx"
