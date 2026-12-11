#!/usr/bin/env bash
# 榫卯输入法 (Sunmao IME) — Ubuntu / Debian 一键安装与部署脚本
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

echo "=== [1/5] 安装构建与运行依赖 (apt) ==="
if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get update
    sudo apt-get install -y \
        build-essential cmake git curl pkg-config im-config \
        libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev \
        libime-dev libimecore-dev libimepinyin-dev \
        libime-data libime-data-language-model \
        fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk2 fcitx5-frontend-qt5 \
        python3-pyqt5
    im-config -n fcitx5 || true
else
    echo "警告：未检测到 apt-get，请手动安装 cmake、g++、pkg-config、fcitx5 及前端包、libime 开发包与字库数据、PyQt5。"
fi

echo "=== [2/5] 拉取 ggml 与本地双模型 (中文 + 英文 GPT-2) ==="
chmod +x scripts/download-model.sh
./scripts/download-model.sh

echo "=== [3/5] 编译与单元测试 ==="
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
ctest --test-dir build --output-on-failure

echo "=== [4/5] 部署 Fcitx5 插件、动画浮窗与总控台 ==="
chmod +x scripts/install-local.sh
./scripts/install-local.sh

echo "=== [5/5] 备份并安全合并 Fcitx5 配置后启动服务 ==="
if [ -n "${DISPLAY:-}" ]; then
    fcitx5-remote -e >/dev/null 2>&1 || true
    sleep 1
fi

mkdir -p "$HOME/.config/fcitx5"
if [ ! -f "$HOME/.config/fcitx5/config" ]; then
    cat > "$HOME/.config/fcitx5/config" <<'EOF'
[Behavior]
ShareInputState=All

[Behavior/DisabledAddons]
0=kimpanel
EOF
fi

PROFILE_PATH="$HOME/.config/fcitx5/profile"
if [ -f "$PROFILE_PATH" ]; then
    BACKUP_PATH="$PROFILE_PATH.bak.$(date +%Y%m%d%H%M%S)"
    cp -a "$PROFILE_PATH" "$BACKUP_PATH"
    echo "已备份原有 Fcitx5 配置到: $BACKUP_PATH"
    python3 - "$PROFILE_PATH" <<'PY'
import re, sys

path = sys.argv[1]
with open(path, "r", encoding="utf-8") as f:
    text = f.read()

# Check if sunmao is already configured in Groups/0
if re.search(r"(?m)^Name=sunmao\s*$", text):
    sys.exit(0)

indices = [int(m.group(1)) for m in re.finditer(r"\[Groups/0/Items/(\d+)\]", text)]
next_idx = (max(indices) + 1) if indices else 0
addition = f"\n[Groups/0/Items/{next_idx}]\nName=sunmao\nLayout=\n"

# Insert before [GroupOrder] if present, else append
m = re.search(r"(?m)^\[GroupOrder\]", text)
if m:
    text = text[:m.start()] + addition + "\n" + text[m.start():]
else:
    text = text.rstrip() + "\n" + addition

with open(path, "w", encoding="utf-8") as f:
    f.write(text)
PY
else
    cat > "$PROFILE_PATH" <<'EOF'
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
fi

if [ -n "${DISPLAY:-}" ]; then
    setsid -f "$HOME/.local/bin/sunmao-ui" </dev/null >/tmp/sunmao-ui.log 2>&1
    setsid -f fcitx5 </dev/null >/tmp/fcitx5.log 2>&1
    sleep 2
    fcitx5-remote -s sunmao >/dev/null 2>&1 || true
    fcitx5-remote -o >/dev/null 2>&1 || true
fi

echo ""
echo "✅ 榫卯输入法 (Sunmao IME) 安装完成！"
echo "   - 终端交互体验: ~/.local/bin/sunmao-cli"
echo "   - 打开总控台设置: ~/.local/bin/sunmao-settings"
echo "   - 提示：若您此前使用 IBus 或 fcitx4，请注销并重新登录桌面使 Fcitx5 环境变量生效。"
echo "   - 若终端提示找不到 sunmao-cli，请将 ~/.local/bin 加入 PATH：export PATH=\"\$HOME/.local/bin:\$PATH\""
