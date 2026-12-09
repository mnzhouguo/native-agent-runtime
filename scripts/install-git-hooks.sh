#!/usr/bin/env sh

set -eu

ROOT_DIR="$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)"
HOOKS_DIR="$ROOT_DIR/.git/hooks"
SRC_HOOK="$ROOT_DIR/.githooks/pre-commit"
DST_HOOK="$HOOKS_DIR/pre-commit"

if [ ! -d "$ROOT_DIR/.git" ]; then
    echo "[ERROR] Not a git repository. Run: git init"
    exit 1
fi

if [ ! -f "$SRC_HOOK" ]; then
    echo "[ERROR] Missing hook source: $SRC_HOOK"
    exit 1
fi

mkdir -p "$HOOKS_DIR"
cp "$SRC_HOOK" "$DST_HOOK"
chmod +x "$DST_HOOK" "$ROOT_DIR/scripts/pre-commit-verify.sh" "$SRC_HOOK"

echo "[SUCCESS] Installed pre-commit hook -> $DST_HOOK"
echo "Commits will require configure + build + tests to pass."
