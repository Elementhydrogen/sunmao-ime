#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APK="$ROOT/android/app/build/outputs/apk/debug/app-debug.apk"

if [ ! -f "$APK" ]; then
    echo "Error: $APK not found. Build first with Gradle."
    exit 1
fi

echo "Installing $APK ..."
adb install -r "$APK"

DEST="/sdcard/Android/data/com.sunmao.ime/files/models"
echo "Pushing models to $DEST ..."
adb shell mkdir -p "$DEST"
for f in charmap.tsv gpt2.gguf gpt2-en.gguf; do
    if [ -f "$ROOT/models/$f" ]; then
        echo "  pushing $f ..."
        adb push "$ROOT/models/$f" "$DEST/$f"
    fi
done

echo "Done! Open '榫卯输入法' on your phone to enable it in Android Settings."
