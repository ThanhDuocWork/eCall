#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SRC="$ROOT/platformAI/.ai"
DST="$ROOT/.claude"
MANIFEST="$DST/.ai-sync-manifest"

[ -d "$SRC/agents" ] || { echo "ERROR: missing $SRC/agents" >&2; exit 1; }
[ -d "$SRC/skills" ] || { echo "ERROR: missing $SRC/skills" >&2; exit 1; }

mkdir -p "$DST/agents" "$DST/skills"

NEW_LIST="$(mktemp)"
trap 'rm -f "$NEW_LIST"' EXIT

copied=0
unchanged=0
removed=0

sync_file() {
    local rel="$1"
    local src="$SRC/$rel"
    local dst="$DST/$rel"
    mkdir -p "$(dirname "$dst")"
    if [ -f "$dst" ] && cmp -s "$src" "$dst"; then
        unchanged=$((unchanged + 1))
    else
        cp "$src" "$dst"
        copied=$((copied + 1))
        echo "  copied   $rel"
    fi
    echo "$rel" >> "$NEW_LIST"
}

while IFS= read -r -d '' f; do
    sync_file "agents/$(basename "$f")"
done < <(find "$SRC/agents" -maxdepth 1 -type f -name '*.md' -print0 | sort -z)

while IFS= read -r -d '' f; do
    sync_file "${f#"$SRC"/}"
done < <(find "$SRC/skills" -mindepth 2 -type f -print0 | sort -z)

if [ -f "$MANIFEST" ]; then
    while IFS= read -r rel; do
        [ -n "$rel" ] || continue
        case "$rel" in
            agents/*|skills/*) ;;
            *) continue ;;
        esac
        case "$rel" in
            *..*) continue ;;
        esac
        if ! grep -Fxq "$rel" "$NEW_LIST" && [ -f "$DST/$rel" ]; then
            rm -f "$DST/$rel"
            removed=$((removed + 1))
            echo "  removed  $rel"
            dir="$(dirname "$DST/$rel")"
            while [ "$dir" != "$DST/skills" ] && [ "$dir" != "$DST/agents" ] && [ "$dir" != "$DST" ]; do
                rmdir "$dir" 2>/dev/null || break
                dir="$(dirname "$dir")"
            done
        fi
    done < "$MANIFEST"
fi

sort -u "$NEW_LIST" > "$MANIFEST"

echo "sync_ai: $copied copied, $unchanged unchanged, $removed removed ($(wc -l < "$MANIFEST") files tracked in ${MANIFEST#"$ROOT"/})"
