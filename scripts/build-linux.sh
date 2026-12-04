#!/usr/bin/env bash
set -euo pipefail

# Dependencias en Fedora:
# sudo dnf install -y gcc-c++ cmake ninja-build alsa-lib-devel freetype-devel \
#   fontconfig-devel libX11-devel libXrandr-devel libXinerama-devel \
#   libXcursor-devel libXcomposite-devel mesa-libGL-devel

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

cmake -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --target Ardesy61MasterFX_VST3 Ardesy61MasterFX_Standalone --parallel

echo ""
echo "Compilacion Linux lista:"
echo "  VST3:       $ROOT_DIR/build-linux/Ardesy61MasterFX_artefacts/Release/VST3/ARDESY61 Master FX.vst3"
echo "  Standalone: $ROOT_DIR/build-linux/Ardesy61MasterFX_artefacts/Release/Standalone/ARDESY61 Master FX"
