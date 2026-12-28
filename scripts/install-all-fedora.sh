#!/usr/bin/env bash
set -euo pipefail

# ==============================================================================
# ARDESY61 Studio & Master FX — Instalador Robusto Todo-en-Uno para Fedora Linux
# ==============================================================================

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
has_cmd() { command -v "$1" >/dev/null 2>&1; }

echo "=== [1/5] Instalando dependencias en Fedora (sin conflictos) ==="
sudo dnf install -y --skip-unavailable \
  git gcc-c++ cmake ninja-build \
  alsa-lib-devel freetype-devel fontconfig-devel \
  libX11-devel libXrandr-devel libXinerama-devel \
  libXcursor-devel libXcomposite-devel mesa-libGL-devel \
  python3 python3-pip zenity qpwgraph pipewire-utils

# Instalar Python 3.12 si esta disponible en Fedora (evita errores de ruedas de PyTorch/Demucs en Python 3.14)
if ! has_cmd python3.12; then
  sudo dnf install -y python3.12 2>/dev/null || true
fi

# Instalar FFmpeg sin chocar entre ffmpeg y ffmpeg-free
if ! has_cmd ffmpeg; then
  sudo dnf install -y ffmpeg 2>/dev/null || sudo dnf install -y ffmpeg-free
fi

# Instalar Audacity solo si no esta ya instalado (evita conflicto audacity vs audacity-freeworld o Flatpak)
if ! has_cmd audacity && !(has_cmd flatpak && flatpak info org.audacityteam.Audacity >/dev/null 2>&1); then
  sudo dnf install -y audacity-freeworld 2>/dev/null || sudo dnf install -y audacity
fi

echo ""
echo "=== [2/5] Instalando ARDESY61 Master FX (18 efectos VDJ · Linux VST3 para Audacity) ==="
chmod +x "$ROOT_DIR"/scripts/*.sh "$ROOT_DIR/scripts/run_stems.py"
bash "$ROOT_DIR/scripts/install-linux-vst3.sh"

echo ""
echo "=== [3/5] Instalando separador de 6 instrumentos sin limite (Demucs IA local) ==="
VENV_DIR="$HOME/stems-env"
PY_BIN="python3"
if has_cmd python3.12; then
  PY_BIN="python3.12"
elif has_cmd python3.11; then
  PY_BIN="python3.11"
fi
echo "Usando Python: $($PY_BIN --version)"

# Recrear venv si estaba roto o incompleto
if [[ -d "$VENV_DIR" ]] && ! "$VENV_DIR/bin/python" -c "import torch, demucs, soundfile" >/dev/null 2>&1; then
  echo "Limpiando entorno anterior incompleto en $VENV_DIR..."
  rm -rf "$VENV_DIR"
fi

FORCE_CPU=0
if [[ "${1:-}" == "--cpu" ]]; then
  FORCE_CPU=1
fi

if [[ ! -d "$VENV_DIR" ]]; then
  "$PY_BIN" -m venv "$VENV_DIR"
  "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 --upgrade pip wheel

  if [[ "$FORCE_CPU" -eq 0 ]] && has_cmd nvidia-smi && nvidia-smi >/dev/null 2>&1; then
    echo "GPU NVIDIA detectada: instalando PyTorch CUDA sin triton (Demucs no usa triton; reutiliza cache)..."
    TORCH_DEPS_FILE="$(mktemp)"
    if "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 --no-deps torch torchaudio && \
       "$VENV_DIR/bin/python" -c '
import importlib.metadata
try:
    from packaging.requirements import Requirement
except ImportError:
    from pip._vendor.packaging.requirements import Requirement
for raw in importlib.metadata.requires("torch") or []:
    r = Requirement(raw)
    if r.name.lower() == "triton":
        continue
    if r.marker and not r.marker.evaluate({"extra": ""}):
        continue
    print(str(r))
' > "$TORCH_DEPS_FILE" && \
       "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 -r "$TORCH_DEPS_FILE"; then
      echo "PyTorch CUDA instalado correctamente (sin triton)."
    else
      echo "Aviso: fallo instalacion CUDA; cambiando a PyTorch ligero para CPU (~180 MB)..."
      "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 --force-reinstall \
        --index-url https://download.pytorch.org/whl/cpu torch torchaudio
    fi
    rm -f "$TORCH_DEPS_FILE"
  else
    echo "Instalando PyTorch ligero para CPU (~180 MB, sin 3 GB de CUDA/Triton)..."
    "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 \
      --index-url https://download.pytorch.org/whl/cpu torch torchaudio
  fi

  # Dependencias puras Python de demucs (evitando compilar lameenc; usamos soundfile + ffmpeg!)
  "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 \
    soundfile numpy dora-search einops julius openunmix pyyaml tqdm
  "$VENV_DIR/bin/pip" install --retries 20 --resume-retries 20 --timeout 120 --no-deps demucs
else
  echo "Entorno IA (PyTorch + Demucs + SoundFile) ya listo y verificado en $VENV_DIR."
fi

# Verificacion rapida de importacion real
"$VENV_DIR/bin/python" -c "import torch, demucs.pretrained, demucs.apply, soundfile; print('Motor IA OK - CUDA:', torch.cuda.is_available())"

echo ""
echo "=== [4/5] Creando accesos directos en el menu de aplicaciones ==="
APPS_DIR="$HOME/.local/share/applications"
mkdir -p "$APPS_DIR"

cat > "$APPS_DIR/ardesy61-studio-stems.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=ARDESY61 Studio (Separar Stems -> Audacity)
Comment=Separa canciones en 6 instrumentos sin limite y abre en Audacity
Exec=bash -lc '"$ROOT_DIR/scripts/ardesy-studio-stems.sh"; echo ""; read -p "Presiona Enter para cerrar..."'
Icon=audio-x-generic
Terminal=true
Categories=AudioVideo;Audio;Music;
EOF

cat > "$APPS_DIR/ardesy61-master-fx.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=ARDESY61 Master FX (Standalone)
Comment=Consola Maestra DJ con 18 efectos estilo Virtual DJ, Sampler, Piano y Mic
Exec=$HOME/.local/bin/ardesy61-master-fx
Icon=multimedia-volume-control
Terminal=false
Categories=AudioVideo;Audio;Music;
EOF

update-desktop-database "$APPS_DIR" 2>/dev/null || true

echo ""
echo "=== [5/5] Verificando Bottles / Virtual DJ (opcional via gh CLI o ~/Descargas) ==="
if (has_cmd gh && gh auth status >/dev/null 2>&1) || \
   ls "$HOME/Descargas"/ARDESY61-Master-FX-Windows-x64-VST3*.zip "$HOME/Downloads"/ARDESY61-Master-FX-Windows-x64-VST3*.zip >/dev/null 2>&1; then
  bash "$ROOT_DIR/scripts/install-bottles-vst3.sh" || true
else
  echo "  (Opcional) Para instalar en Virtual DJ/Bottles corre: ./scripts/install-bottles-vst3.sh"
fi

echo ""
echo "======================================================================"
echo "  TODO INSTALADO Y VERIFICADO!"
echo "======================================================================"
echo "  VST3 Audacity: $HOME/.vst3/ARDESY61 Master FX.vst3"
echo "  Motor IA:      $VENV_DIR (Demucs 6 instrumentos sin limite)"
echo "  Lanzador:      $ROOT_DIR/scripts/ardesy-studio-stems.sh"
echo ""
echo "  Abre Audacity -> Efectos -> Administrador de plugins -> Volver a explorar"
echo "  y activa 'ARDESY61 Master FX'."
echo "======================================================================"
