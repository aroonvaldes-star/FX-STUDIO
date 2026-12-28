#!/usr/bin/env bash
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
MIXXX_CTRL_DIR="$HOME/.mixxx/controllers"
mkdir -p "$MIXXX_CTRL_DIR"
cp -f "$SCRIPT_DIR/FX_MASTER_Mixxx.midi.xml" "$MIXXX_CTRL_DIR/"
cp -f "$SCRIPT_DIR/FX_MASTER_Mixxx.js" "$MIXXX_CTRL_DIR/"
echo "✓ Mapeo de FX MASTER instalado en: $MIXXX_CTRL_DIR"
echo "  1. Abre Mixxx -> Preferencias -> Controladores -> Midi Through Port-0"
echo "  2. Marca 'Activado' y selecciona el preset 'FX MASTER 4-Deck Console'."
echo "  3. En FX MASTER, pulsa el botón 'MIXXX (MIDI)' en la barra superior."
