#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build"

if [ ! -f "$BUILD_DIR/sunmao.so" ]; then
    echo "Error: $BUILD_DIR/sunmao.so not found. Build first with: cmake -B build && cmake --build build -j"
    exit 1
fi

# 1. Install sunmao-cli into ~/.local/bin
mkdir -p "$HOME/.local/bin"
cp -f "$BUILD_DIR/sunmao-cli" "$HOME/.local/bin/sunmao-cli"

# 2. Install Fcitx5 addon & metadata into ~/.local/
mkdir -p "$HOME/.local/lib/fcitx5"
mkdir -p "$HOME/.local/share/fcitx5/addon"
mkdir -p "$HOME/.local/share/fcitx5/inputmethod"

cp -f "$BUILD_DIR/sunmao.so" "$HOME/.local/lib/fcitx5/sunmao.so"
cp -f "$ROOT/src/fcitx5/sunmao-addon.conf" "$HOME/.local/share/fcitx5/addon/sunmao.conf"
cp -f "$ROOT/src/fcitx5/sunmao.conf" "$HOME/.local/share/fcitx5/inputmethod/sunmao.conf"

# 3. Install model files into ~/.local/share/sunmao-ime
mkdir -p "$HOME/.local/share/sunmao-ime"
if [ -f "$ROOT/models/gpt2.gguf" ] && [ -f "$ROOT/models/charmap.tsv" ]; then
    cp -f "$ROOT/models/gpt2.gguf" "$HOME/.local/share/sunmao-ime/gpt2.gguf"
    cp -f "$ROOT/models/charmap.tsv" "$HOME/.local/share/sunmao-ime/charmap.tsv"
fi
if [ -f "$ROOT/models/gpt2-en.gguf" ]; then
    cp -f "$ROOT/models/gpt2-en.gguf" "$HOME/.local/share/sunmao-ime/gpt2-en.gguf"
fi

echo "Installed sunmao-cli, sunmao.so, Fcitx5 metadata, and models into ~/.local/."
