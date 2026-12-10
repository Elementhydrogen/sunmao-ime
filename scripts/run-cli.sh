#!/usr/bin/env bash
set -euo pipefail

BIN="$HOME/.local/bin/sunmao-cli"
if [ ! -x "$BIN" ]; then
    ROOT="$(cd "$(dirname "$0")/.." && pwd)"
    BIN="$ROOT/build/sunmao-cli"
fi

if [ ! -t 0 ]; then
    if command -v konsole >/dev/null 2>&1; then
        exec konsole -e "$BIN" "$@"
    elif command -v x-terminal-emulator >/dev/null 2>&1; then
        exec x-terminal-emulator -e "$BIN" "$@"
    fi
fi

exec "$BIN" "$@"
