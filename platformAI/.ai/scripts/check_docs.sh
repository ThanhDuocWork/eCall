#!/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
AI="$ROOT/platformAI/.ai"
errors=0

fail() {
    echo "FAIL: $*" >&2
    errors=$((errors + 1))
}

is_ignored() {
    git -C "$ROOT" check-ignore -q "$1" 2>/dev/null
}

check_refs() {
    local doc="$1"
    local docdir
    docdir="$(dirname "$doc")"
    local tok
    while IFS= read -r tok; do
        tok="${tok#@}"
        tok="${tok%%#*}"
        [ -n "$tok" ] || continue
        case "$tok" in
            /*|*'<'*|*'>'*|*'*'*|*'{'*|*'}'*|*' '*|*:*|*'|'*|.claude/*|http*) continue ;;
        esac
        if [[ "$tok" != */* && ! "$tok" =~ \.(md|sh|py|h|hpp|cpp|aidl|cmake|txt|conf)$ ]]; then
            continue
        fi
        if [ -e "$ROOT/$tok" ] || [ -e "$AI/$tok" ] || [ -e "$docdir/$tok" ]; then
            continue
        fi
        if is_ignored "$tok"; then
            continue
        fi
        fail "${doc#"$ROOT"/}: referenced path '$tok' does not exist"
    done < <(
        {
            grep -o '`[^`]*`' "$doc" | tr -d '`' || true
            grep -o '](\([^)]*\))' "$doc" | sed 's/^](\(.*\))$/\1/' || true
            grep -oE '^@[^[:space:]]+' "$doc" || true
        } | sort -u
    )
}

check_frontmatter() {
    local file="$1"
    shift
    local fm
    if [ "$(head -n 1 "$file")" != "---" ]; then
        fail "${file#"$ROOT"/}: missing frontmatter"
        return
    fi
    fm="$(awk 'NR==1{next} /^---$/{exit} {print}' "$file")"
    local key
    for key in "$@"; do
        if ! grep -qE "^$key:[[:space:]]*[^[:space:]]" <<< "$fm"; then
            fail "${file#"$ROOT"/}: frontmatter has no non-empty '$key'"
        fi
    done
}

[ -d "$AI" ] || { echo "FAIL: $AI not found" >&2; exit 1; }

expected_claude="$(printf '@AGENTS.md\n@platformAI/.ai/CLAUDE.md')"
if [ ! -f "$ROOT/CLAUDE.md" ]; then
    fail "root CLAUDE.md is missing"
elif [ "$(cat "$ROOT/CLAUDE.md")" != "$expected_claude" ]; then
    fail "root CLAUDE.md must contain exactly two lines: '@AGENTS.md' and '@platformAI/.ai/CLAUDE.md'"
fi

[ -f "$ROOT/AGENTS.md" ] || fail "AGENTS.md is missing"

docs=("$ROOT/AGENTS.md" "$ROOT/CLAUDE.md" "$AI/README.md" "$AI/CLAUDE.md")
while IFS= read -r -d '' m; do
    docs+=("$m")
done < <(find "$AI/modules" -type f -name '*.md' -print0 | sort -z)

for d in "${docs[@]}"; do
    if [ -f "$d" ]; then
        check_refs "$d"
    else
        fail "${d#"$ROOT"/} is missing"
    fi
done

agent_count=0
while IFS= read -r -d '' a; do
    agent_count=$((agent_count + 1))
    check_frontmatter "$a" name description
done < <(find "$AI/agents" -maxdepth 1 -type f -name '*.md' -print0 | sort -z)
[ "$agent_count" -gt 0 ] || fail "no agents found in platformAI/.ai/agents"

skill_count=0
while IFS= read -r -d '' s; do
    skill_count=$((skill_count + 1))
    if [ -f "$s/SKILL.md" ]; then
        check_frontmatter "$s/SKILL.md" name description
    else
        fail "${s#"$ROOT"/}: missing SKILL.md"
    fi
done < <(find "$AI/skills" -mindepth 1 -maxdepth 1 -type d -print0 | sort -z)
[ "$skill_count" -gt 0 ] || fail "no skills found in platformAI/.ai/skills"

file_count=0
while IFS= read -r -d '' f; do
    if is_ignored "$f"; then
        continue
    fi
    file_count=$((file_count + 1))
    rel="${f#"$AI"/}"
    if ! grep -Fq "\`$rel\`" "$AI/README.md"; then
        fail "platformAI/.ai/README.md index does not list '$rel'"
    fi
done < <(find "$AI" -type f -print0 | sort -z)

if [ "$errors" -gt 0 ]; then
    echo "check_docs: $errors problem(s) found" >&2
    exit 1
fi

echo "check_docs: OK (${#docs[@]} docs scanned, $agent_count agents, $skill_count skills, $file_count files indexed)"
