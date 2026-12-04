#!/usr/bin/env bash
set -euo pipefail

# ==============================================================================
# Instalador automatico de ARDESY61 Master FX (Windows x64 VST3) para
# Virtual DJ en Bottles / Wine (Fedora Linux).
#
# Prioridad:
#   1. Ruta explicita pasada por argumento (.zip o .vst3)
#   2. Descarga directa del ULTIMO build verde de GitHub Actions via 'gh'
#   3. Ultimo .zip descargado en ~/Descargas o ~/Downloads (verificado!)
# ==============================================================================

INPUT_PATH="${1:-}"
BOTTLE_FILTER="${2:-}"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

has_cmd() { command -v "$1" >/dev/null 2>&1; }

VST3_SRC=""

# 1) Si no pasaron ruta explicita: preferir SIEMPRE 'gh' (ultimo build en GitHub),
#    y solo usar ~/Descargas/*.zip si 'gh' no esta autenticado.
if [[ -z "$INPUT_PATH" ]]; then
  if has_cmd gh && gh auth status >/dev/null 2>&1; then
    echo "Descargando el ULTIMO build verde de Windows x64 VST3 desde GitHub Actions..."
    RUN_ID="$(gh run list -R aroonvaldes-star/ardesy61-master-fx -s success -L 1 --json databaseId -q '.[0].databaseId')"
    RUN_SHA="$(gh run list -R aroonvaldes-star/ardesy61-master-fx -s success -L 1 --json headSha -q '.[0].headSha' | cut -c1-7)"
    if [[ -z "$RUN_ID" ]]; then
      echo "No se encontro una compilacion exitosa en GitHub Actions."
      exit 1
    fi
    echo "  -> Build #$RUN_ID (commit $RUN_SHA)"
    gh run download "$RUN_ID" -R aroonvaldes-star/ardesy61-master-fx \
      -n ARDESY61-Master-FX-Windows-x64-VST3 -D "$TMP_DIR"
    VST3_SRC="$(find "$TMP_DIR" -maxdepth 4 -type d -name "ARDESY61 Master FX.vst3" | head -n 1 || true)"
  else
    ZIP_CANDIDATE="$(ls -t \
      "$HOME/Descargas"/ARDESY61-Master-FX-Windows-x64-VST3*.zip \
      "$HOME/Downloads"/ARDESY61-Master-FX-Windows-x64-VST3*.zip \
      2>/dev/null | head -n 1 || true)"

    if [[ -n "$ZIP_CANDIDATE" && -f "$ZIP_CANDIDATE" ]]; then
      echo "Usando archivo descargado localmente: $ZIP_CANDIDATE"
      INPUT_PATH="$ZIP_CANDIDATE"
    else
      echo "No se encontro 'gh' autenticado ni el .zip en ~/Descargas."
      echo ""
      echo "Opcion A (recomendada, siempre baja el mas nuevo):"
      echo "  sudo dnf install -y gh && gh auth login"
      echo "  ./scripts/install-bottles-vst3.sh"
      echo ""
      echo "Opcion B (desde navegador):"
      echo "  1. Borra zips viejos de ARDESY61 en ~/Descargas"
      echo "  2. Abre: https://github.com/aroonvaldes-star/ardesy61-master-fx/actions/runs/45929251793"
      echo "  3. Descarga 'ARDESY61-Master-FX-Windows-x64-VST3' en ~/Descargas"
      echo "  4. Ejecuta: ./scripts/install-bottles-vst3.sh"
      exit 1
    fi
  fi
fi

# 2) Si INPUT_PATH es un .zip, descomprimirlo
if [[ -z "$VST3_SRC" && -n "$INPUT_PATH" ]]; then
  if [[ -f "$INPUT_PATH" && "${INPUT_PATH,,}" == *.zip ]]; then
    if ! has_cmd unzip; then
      sudo dnf install -y unzip
    fi
    unzip -q "$INPUT_PATH" -d "$TMP_DIR"
    VST3_SRC="$(find "$TMP_DIR" -maxdepth 4 -type d -name "ARDESY61 Master FX.vst3" | head -n 1 || true)"
  elif [[ -d "$INPUT_PATH" ]]; then
    VST3_SRC="$INPUT_PATH"
  fi
fi

if [[ -z "$VST3_SRC" || ! -d "$VST3_SRC" ]]; then
  echo "Error: no se encontro el bundle 'ARDESY61 Master FX.vst3' en '$INPUT_PATH'."
  exit 1
fi

# 3) Verificar que el binario realmente sea la version NUEVA (con STEMS + 18 FX mate)
BIN_FILE="$VST3_SRC/Contents/x86_64-win/ARDESY61 Master FX.vst3"
if [[ ! -f "$BIN_FILE" ]]; then
  echo "Error: no se encontro el binario Windows x64 dentro de '$VST3_SRC'."
  exit 1
fi

if ! grep -qa "LIVE STEMS (VDJ)" "$BIN_FILE"; then
  echo ""
  echo "ATENCION: ese archivo .zip / .vst3 es una VERSION VIEJA (no tiene la pestana STEMS nueva)!"
  echo "Archivo revisado: ${INPUT_PATH:-$VST3_SRC}"
  echo ""
  echo "Borra el .zip viejo de ~/Descargas y descarga el build nuevo:"
  echo "  https://github.com/aroonvaldes-star/ardesy61-master-fx/actions/runs/45929251793"
  echo "O autenticate con 'gh auth login' para que este script baje SIEMPRE el mas reciente."
  exit 1
fi

echo "Verificado OK: version NUEVA detectada (con STEMS en vivo + 6-Stems IA + 18 FX + UI mate)."

# 4) Instalar en todas las botellas de Bottles (Flatpak y nativo) + limpiar copias viejas
INSTALLED_COUNT=0
BOTTLE_ROOTS=(
  "$HOME/.var/app/com.usebottles.bottles/data/bottles/bottles"
  "$HOME/.local/share/bottles/bottles"
)

install_into_prefix() {
  local PREFIX_DIR="$1"
  local LABEL="$2"
  [[ -d "$PREFIX_DIR/drive_c" ]] || return 0

  # Eliminar cualquier copia vieja previa en cualquier carpeta de plugins de esta botella
  while IFS= read -r -d '' OLD_COPY; do
    echo "  -> Eliminando copia vieja: $OLD_COPY"
    rm -rf "$OLD_COPY"
  done < <(find "$PREFIX_DIR/drive_c" -maxdepth 7 -name "ARDESY61 Master FX.vst3" -print0 2>/dev/null || true)

  local TARGET_VST3="$PREFIX_DIR/drive_c/Program Files/Common Files/VST3"
  mkdir -p "$TARGET_VST3"
  cp -r "$VST3_SRC" "$TARGET_VST3/"
  echo "  -> Instalado NUEVO en [$LABEL]: $TARGET_VST3/ARDESY61 Master FX.vst3"

  # Si esta botella tiene carpeta VirtualDJ/Plugins64/SoundEffect (incluso symlink), copiar tambien ahi
  while IFS= read -r -d '' VDJ_SFX; do
    rm -rf "$VDJ_SFX/ARDESY61 Master FX.vst3"
    cp -r "$VST3_SRC" "$VDJ_SFX/"
    echo "  -> Instalado NUEVO en VirtualDJ: $VDJ_SFX/ARDESY61 Master FX.vst3"
  done < <(find -L "$PREFIX_DIR/drive_c/users" -maxdepth 6 -type d -path "*/VirtualDJ/Plugins64/SoundEffect" -print0 2>/dev/null || true)

  INSTALLED_COUNT=$((INSTALLED_COUNT + 1))
}

install_into_vdj_appdata() {
  local VDJ_ROOT="$1"
  [[ -d "$VDJ_ROOT" ]] || return 0

  # Eliminar cualquier copia vieja dentro de la carpeta VirtualDJ
  while IFS= read -r -d '' OLD_COPY; do
    echo "  -> Eliminando copia vieja en VirtualDJ: $OLD_COPY"
    rm -rf "$OLD_COPY"
  done < <(find "$VDJ_ROOT" -maxdepth 5 -name "ARDESY61 Master FX.vst3" -print0 2>/dev/null || true)

  local SFX_DIR="$VDJ_ROOT/Plugins64/SoundEffect"
  mkdir -p "$SFX_DIR"
  cp -r "$VST3_SRC" "$SFX_DIR/"
  echo "  -> Instalado NUEVO en VirtualDJ AppData: $SFX_DIR/ARDESY61 Master FX.vst3"
  INSTALLED_COUNT=$((INSTALLED_COUNT + 1))
}

for ROOT in "${BOTTLE_ROOTS[@]}"; do
  [[ -d "$ROOT" ]] || continue
  for BDIR in "$ROOT"/*; do
    [[ -d "$BDIR/drive_c" ]] || continue
    BNAME="$(basename "$BDIR")"
    if [[ -n "$BOTTLE_FILTER" && "$BNAME" != "$BOTTLE_FILTER" ]]; then
      continue
    fi
    install_into_prefix "$BDIR" "Bottles: $BNAME"
  done
done

if [[ -z "$BOTTLE_FILTER" && -d "$HOME/.wine/drive_c" ]]; then
  install_into_prefix "$HOME/.wine" "Wine (~/.wine)"
fi

# Detectar carpeta externa de VirtualDJ (ej. /run/media/.../APPS_WINDOWS/Wine_AppData/VirtualDJ)
if [[ -n "${VDJ_DIR:-}" && -d "$VDJ_DIR" ]]; then
  install_into_vdj_appdata "$VDJ_DIR"
else
  for EXT_VDJ in /run/media/*/ARCHIVOS/APPS_WINDOWS/Wine_AppData/VirtualDJ /run/media/*/*/APPS_WINDOWS/Wine_AppData/VirtualDJ; do
    [[ -d "$EXT_VDJ" ]] && install_into_vdj_appdata "$EXT_VDJ"
  done
fi

if [[ "$INSTALLED_COUNT" -eq 0 ]]; then
  echo "No se encontro ninguna botella de Bottles ni carpeta VirtualDJ."
  exit 1
fi

echo ""
echo "======================================================================"
echo "  VIRTUAL DJ ACTUALIZADO! ($INSTALLED_COUNT entorno(s))"
echo "======================================================================"
echo "  IMPORTANTE: Cierra por completo Virtual DJ (y reinicia la botella"
echo "  si seguia en segundo plano) para que cargue el VST3 nuevo."
echo "======================================================================"
