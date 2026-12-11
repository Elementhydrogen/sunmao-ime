#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="$ROOT/build"

if [ ! -f "$BUILD_DIR/sunmao.so" ]; then
    echo "Error: $BUILD_DIR/sunmao.so not found. Build first with: cmake -B build && cmake --build build -j\$(nproc)"
    exit 1
fi

# 1. Install CLI, floating UI & Control Center into ~/.local/bin
install -Dm755 "$BUILD_DIR/sunmao-cli" "$HOME/.local/bin/sunmao-cli"
install -Dm755 "$ROOT/src/ui/sunmao_ui.py" "$HOME/.local/bin/sunmao-ui"
install -Dm755 "$ROOT/src/ui/sunmao_settings.py" "$HOME/.local/bin/sunmao-settings"

# 2. Install Fcitx5 addon & metadata into system Fcitx5 paths (Ubuntu 22.04 loads addons from /usr/lib/x86_64-linux-gnu/fcitx5/)
sudo install -Dm755 "$BUILD_DIR/sunmao.so" /usr/lib/x86_64-linux-gnu/fcitx5/sunmao.so
sudo install -Dm644 "$ROOT/src/fcitx5/sunmao-addon.conf" /usr/share/fcitx5/addon/sunmao.conf
sudo install -Dm644 "$ROOT/src/fcitx5/sunmao.conf" /usr/share/fcitx5/inputmethod/sunmao.conf

# 3. Install model files into ~/.local/share/sunmao-ime
mkdir -p "$HOME/.local/share/sunmao-ime" "$HOME/.config/sunmao-ime"
for f in gpt2.gguf gpt2-en.gguf charmap.tsv; do
    if [ -f "$ROOT/models/$f" ]; then
        cp -f "$ROOT/models/$f" "$HOME/.local/share/sunmao-ime/$f"
    fi
done

# 4. Install icons and .desktop entries (autostart floating UI + Control Center menu shortcut)
mkdir -p "$HOME/.local/share/icons/hicolor/scalable/apps" "$HOME/.local/share/icons/hicolor/512x512/apps"
cp -f "$ROOT/assets/logo.svg" "$HOME/.local/share/icons/hicolor/scalable/apps/sunmao.svg"
cp -f "$ROOT/assets/logo.png" "$HOME/.local/share/icons/hicolor/512x512/apps/sunmao.png"

mkdir -p "$HOME/.config/autostart" "$HOME/.local/share/applications"
cat > "$HOME/.config/autostart/sunmao-ui.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=榫卯输入法悬浮窗
Exec=$HOME/.local/bin/sunmao-ui
Icon=sunmao
X-GNOME-Autostart-enabled=true
EOF

cat > "$HOME/.local/share/applications/sunmao-settings.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=榫卯输入法总控台
Exec=$HOME/.local/bin/sunmao-settings
Icon=sunmao
Categories=Settings;Utility;
Terminal=false
EOF

echo "Installed sunmao.so, sunmao-cli, sunmao-ui, sunmao-settings, icons, and models."
