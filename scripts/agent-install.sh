#!/usr/bin/env bash
# 榫卯输入法 (Sunmao IME) — Ubuntu / Debian 一键安装与部署脚本
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/5] 安装构建与运行依赖 (apt) ==="
if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get update
    sudo apt-get install -y \
        build-essential cmake git curl \
        libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev \
        libime-dev libimecore-dev libimepinyin-dev \
        fcitx5 python3-pyqt5
else
    echo "警告：未检测到 apt-get，请手动安装 cmake、g++、fcitx5 开发包、libime 开发包与 PyQt5。"
fi

echo "=== [2/5] 拉取 ggml 与本地双模型 (中文 + 英文 GPT-2) ==="
chmod +x scripts/download-model.sh
./scripts/download-model.sh

echo "=== [3/5] 编译与单元测试 ==="
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure

echo "=== [4/5] 部署 Fcitx5 插件、动画浮窗与总控台 ==="
sudo install -Dm755 build/sunmao.so /usr/lib/x86_64-linux-gnu/fcitx5/sunmao.so
sudo install -Dm644 src/fcitx5/sunmao-addon.conf /usr/share/fcitx5/addon/sunmao.conf
sudo install -Dm644 src/fcitx5/sunmao.conf /usr/share/fcitx5/inputmethod/sunmao.conf

install -Dm755 build/sunmao-cli "$HOME/.local/bin/sunmao-cli"
install -Dm755 src/ui/sunmao_ui.py "$HOME/.local/bin/sunmao-ui"
install -Dm755 src/ui/sunmao_settings.py "$HOME/.local/bin/sunmao-settings"

mkdir -p "$HOME/.local/share/sunmao-ime" "$HOME/.config/sunmao-ime"
cp -f models/gpt2.gguf models/gpt2-en.gguf models/charmap.tsv "$HOME/.local/share/sunmao-ime/"

mkdir -p "$HOME/.local/share/icons/hicolor/scalable/apps" "$HOME/.local/share/icons/hicolor/512x512/apps"
cp -f assets/logo.svg "$HOME/.local/share/icons/hicolor/scalable/apps/sunmao.svg"
cp -f assets/logo.png "$HOME/.local/share/icons/hicolor/512x512/apps/sunmao.png"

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

echo "=== [5/5] 配置 Fcitx5 默认输入法并启动服务 ==="
if [ -n "${DISPLAY:-}" ]; then
    fcitx5-remote -e >/dev/null 2>&1 || true
    sleep 1
fi

mkdir -p "$HOME/.config/fcitx5"
cat > "$HOME/.config/fcitx5/profile" <<'EOF'
[Groups/0]
Name=Default
Default Layout=us
DefaultIM=sunmao

[Groups/0/Items/0]
Name=keyboard-us
Layout=

[Groups/0/Items/1]
Name=sunmao
Layout=

[GroupOrder]
0=Default
EOF

if [ -n "${DISPLAY:-}" ]; then
    setsid -f "$HOME/.local/bin/sunmao-ui" </dev/null >/tmp/sunmao-ui.log 2>&1
    setsid -f fcitx5 </dev/null >/tmp/fcitx5.log 2>&1
    sleep 2
    fcitx5-remote -s sunmao >/dev/null 2>&1 || true
    fcitx5-remote -o >/dev/null 2>&1 || true
fi

echo "✅ 榫卯输入法 (Sunmao IME) 安装完成！"
echo "   - 终端交互体验: ~/.local/bin/sunmao-cli"
echo "   - 打开总控台设置: ~/.local/bin/sunmao-settings"
