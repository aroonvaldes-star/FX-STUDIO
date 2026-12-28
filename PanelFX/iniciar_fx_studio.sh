#!/usr/bin/env bash
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PORT="${1:-8770}"
cd "$DIR"
python3 "$DIR/iniciar_panel_vdj.py" --port "$PORT" --no-browser &
SERVER_PID=$!
sleep 1.2
URL="http://127.0.0.1:${PORT}/panel_fx_studio.html"
echo "FX Studio activo en: $URL (PID $SERVER_PID)"
if command -v xdg-open >/dev/null 2>&1; then
  xdg-open "$URL" >/dev/null 2>&1 || true
fi
wait "$SERVER_PID"
