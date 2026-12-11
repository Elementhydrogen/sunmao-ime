#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${1:-$ROOT/models}"
mkdir -p "$DEST"

if [ ! -d "$ROOT/third_party/ggml/.git" ]; then
    echo "Cloning ggml into $ROOT/third_party/ggml ..."
    mkdir -p "$ROOT/third_party"
    git clone --depth 1 https://github.com/ggml-org/ggml.git "$ROOT/third_party/ggml"
fi

cd "$DEST"
BASE_URL="https://github.com/nova-ime/nova-model/releases/download/v1"
echo "Checking Chinese GPT-2 model (nova-model v1) in $DEST ..."
curl -fL -o SHA256SUMS "$BASE_URL/SHA256SUMS"

if [ ! -f charmap.tsv ] || [ ! -f gpt2.gguf ] || ! sha256sum -c SHA256SUMS >/dev/null 2>&1; then
    echo "Downloading charmap.tsv and gpt2.gguf ..."
    curl -fL -o charmap.tsv "$BASE_URL/charmap.tsv"
    curl -fL -o gpt2.gguf "$BASE_URL/gpt2.gguf"
fi

echo "Verifying SHA256SUMS ..."
sha256sum -c SHA256SUMS

if [ ! -f "$DEST/gpt2-en.gguf" ]; then
    echo "Downloading English GPT-2 (Q4_K_M) into $DEST/gpt2-en.gguf ..."
    curl -fL -o gpt2-en.gguf "https://huggingface.co/QuantFactory/gpt2-GGUF/resolve/main/gpt2.Q4_K_M.gguf"
fi

echo "Done."
