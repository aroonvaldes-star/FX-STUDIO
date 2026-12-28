#!/usr/bin/env bash
set -euo pipefail

# ==============================================================================
# ARDESY61 Studio — Separador de Instrumentos Sin Limite + Apertura en Audacity
# ==============================================================================

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
VENV_DIR="$HOME/stems-env"
OUT_BASE="$HOME/ARDESY61-Studio"
mkdir -p "$OUT_BASE"

has_cmd() { command -v "$1" >/dev/null 2>&1; }

open_in_audacity() {
  if has_cmd audacity; then
    audacity "$@" >/dev/null 2>&1 &
  elif has_cmd flatpak && flatpak info org.audacityteam.Audacity >/dev/null 2>&1; then
    flatpak run org.audacityteam.Audacity "$@" >/dev/null 2>&1 &
  else
    echo "Audacity no detectado. Tus pistas WAV quedaron listas en: $(dirname "$1")"
  fi
}

if ! has_cmd ffmpeg; then
  echo "Falta 'ffmpeg'. Instalalo en Fedora con: sudo dnf install -y ffmpeg-free"
  exit 1
fi

INPUT_FILE="${1:-}"
MODE="${2:-}"

if [[ -z "$INPUT_FILE" ]]; then
  if has_cmd zenity; then
    INPUT_FILE="$(zenity --file-selection \
      --title="ARDESY61 Studio - Selecciona una cancion o .vdjstems" \
      --file-filter="Audio / Video / VDJ Stems | *.mp3 *.wav *.flac *.m4a *.ogg *.aiff *.mp4 *.mkv *.webm *.vdjstems" \
      --file-filter="Todos los archivos | *")" || exit 0
  elif has_cmd kdialog; then
    INPUT_FILE="$(kdialog --getopenfilename "$HOME" "*.mp3 *.wav *.flac *.m4a *.ogg *.mp4 *.vdjstems|Audio y Stems")" || exit 0
  else
    echo "Uso: $0 \"/ruta/a/cancion.mp3\" [6|4|2]"
    exit 1
  fi
fi

if [[ ! -f "$INPUT_FILE" ]]; then
  echo "Error: no existe el archivo '$INPUT_FILE'"
  exit 1
fi

FILENAME="$(basename "$INPUT_FILE")"
SONG_NAME="${FILENAME%.*}"
EXT="${FILENAME##*.}"
EXT_LOWER="${EXT,,}"

# Extraccion instantanea de .vdjstems de Virtual DJ
if [[ "$EXT_LOWER" == "vdjstems" ]]; then
  TARGET_DIR="$OUT_BASE/${SONG_NAME}_VDJ_Stems"
  mkdir -p "$TARGET_DIR"
  echo "Extrayendo pistas multipista desde Virtual DJ (.vdjstems)..."
  STREAM_COUNT="$(ffprobe -v error -select_streams a -show_entries stream=index -of csv=p=0 "$INPUT_FILE" | wc -l)"
  NAMES=("01_Vocals" "02_Instruments" "03_Bass" "04_Drums_HiHat" "05_Kick")
  for ((i=0; i<STREAM_COUNT; i++)); do
    OUT_NAME="${NAMES[$i]:-stem_$((i+1))}"
    ffmpeg -y -v error -i "$INPUT_FILE" -map "0:a:$i" "$TARGET_DIR/${OUT_NAME}.wav"
  done
  echo "Listo! Abriendo en Audacity..."
  open_in_audacity "$TARGET_DIR"/*.wav
  exit 0
fi

if [[ -z "$MODE" ]]; then
  if has_cmd zenity; then
    MODE="$(zenity --list --radiolist \
      --title="ARDESY61 Studio - Modo de separacion" \
      --text="Elige como separar '$FILENAME':" \
      --width=540 --height=250 \
      --column="" --column="Modo" --column="Pistas resultantes" \
      TRUE  "6" "6 Instrumentos (Voz, Bateria, Bajo, Guitarra, Piano, Otros)" \
      FALSE "4" "4 Stems Ultra Limpios (Voz, Bateria, Bajo, Otros)" \
      FALSE "2" "2 Stems Rapido (Solo Voz + Instrumental / Karaoke)")" || exit 0
  else
    MODE="6"
  fi
fi

if [[ ! -x "$VENV_DIR/bin/python" ]]; then
  echo "No existe el entorno IA en $VENV_DIR. Ejecuta primero ./scripts/install-all-fedora.sh"
  exit 1
fi

MODEL="htdemucs_6s"
EXTRA=""
case "$MODE" in
  6) MODEL="htdemucs_6s" ;;
  4) MODEL="htdemucs_ft" ;;
  2) MODEL="htdemucs"; EXTRA="vocals" ;;
  *) MODEL="htdemucs_6s" ;;
esac

RESULT_DIR="$OUT_BASE/${SONG_NAME}_${MODEL}"
"$VENV_DIR/bin/python" "$ROOT_DIR/scripts/run_stems.py" "$INPUT_FILE" "$MODEL" "$RESULT_DIR" "$EXTRA"

echo "Abriendo pistas separadas en Audacity..."
open_in_audacity "$RESULT_DIR"/*.wav
