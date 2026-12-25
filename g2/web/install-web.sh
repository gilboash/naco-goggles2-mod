#!/bin/sh
# NACO G2 web installer: serves this package folder on http://localhost:8724 (this computer only) and opens the installer page.
# Needs python3 (macOS and Linux have it). Use Chrome or Edge. Ctrl+C here when done.
cd "$(dirname "$0")" || exit 1
PORT=${PORT:-8724}; URL="http://localhost:$PORT/install.html"
command -v python3 >/dev/null || { echo "python3 not found. Install it, or use ./install.sh (needs adb)."; exit 1; }
echo "NACO G2 installer: $URL   (Ctrl+C to stop)"
( sleep 1; command -v open >/dev/null && open "$URL" || { command -v xdg-open >/dev/null && xdg-open "$URL"; } ) >/dev/null 2>&1 &
exec python3 -m http.server "$PORT" --bind 127.0.0.1
