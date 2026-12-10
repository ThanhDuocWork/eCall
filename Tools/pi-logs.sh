#!/bin/bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
CONF="$ROOT_DIR/Tools/pi.conf"
[ -f "$CONF" ] && . "$CONF"

PI_HOST="${PI_HOST:-}"
MINUTES="${1:-30}"

if [ -z "$PI_HOST" ]; then
    echo "Set PI_HOST, e.g. echo 'PI_HOST=user@192.168.1.10' > Tools/pi.conf" >&2
    exit 1
fi

LOG_DIR="$ROOT_DIR/Logs"
mkdir -p "$LOG_DIR"
OUT="$LOG_DIR/pi-$(date +%F_%H%M%S).log"

ssh "$PI_HOST" "journalctl -t eCall --since '$MINUTES min ago' -o short-precise --no-pager" > "$OUT"
ln -sfn "$(basename "$OUT")" "$LOG_DIR/latest.log"

echo "Saved $(wc -l < "$OUT") lines to $OUT (Logs/latest.log)"
