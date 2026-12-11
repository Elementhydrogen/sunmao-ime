#!/usr/bin/env bash
set -euo pipefail

AUTO_YES=0
for arg in "$@"; do
    if [ "$arg" = "-y" ] || [ "$arg" = "--yes" ]; then
        AUTO_YES=1
    fi
done

if [ ! -t 0 ] && [ "$AUTO_YES" -eq 0 ]; then
    if command -v konsole >/dev/null 2>&1; then
        exec konsole --hold -e bash "$0" "$@"
    elif command -v x-terminal-emulator >/dev/null 2>&1; then
        exec x-terminal-emulator -e bash "$0" "$@"
    fi
fi

echo "========================================================"
echo "  切换系统输入法框架到 Fcitx5 并启用 榫卯输入法"
echo "========================================================"
echo "注意：Ubuntu 22.04 上 fcitx5 与旧版 fcitx4 互斥，安装 fcitx5 会卸载 fcitx4。"

if [ "$AUTO_YES" -eq 0 ]; then
    read -r -p "确认继续安装 fcitx5 并切换？[y/N] " ans
    if [[ ! "$ans" =~ ^[Yy]$ ]]; then
        echo "已取消。"
        exit 0
    fi
fi

sudo apt-get update
sudo apt-get install -y fcitx5 fcitx5-frontend-qt5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk2 kde-config-fcitx5

im-config -n fcitx5 || true

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
"$ROOT/scripts/install-local.sh"

# Install Fcitx5 addon into distro's Fcitx5 directory via pkg-config
FCITX5_LIBDIR="$(pkg-config --variable=libdir Fcitx5Core 2>/dev/null || pkg-config --variable=libdir fcitx5 2>/dev/null || echo /usr/lib/x86_64-linux-gnu)"
FCITX5_DATADIR="$(pkg-config --variable=datadir Fcitx5Core 2>/dev/null || echo /usr/share)/fcitx5"
sudo install -Dm755 "$ROOT/build/sunmao.so" "$FCITX5_LIBDIR/fcitx5/sunmao.so"
sudo install -Dm644 "$ROOT/src/fcitx5/sunmao-addon.conf" "$FCITX5_DATADIR/addon/sunmao.conf"
sudo install -Dm644 "$ROOT/src/fcitx5/sunmao.conf" "$FCITX5_DATADIR/inputmethod/sunmao.conf"

echo ""
echo "完成！请注销并重新登录桌面（或执行 'fcitx5 -r -d'），"
echo "然后在「系统设置 -> 区域与语言 -> 输入法」或 fcitx5-configtool 中添加「榫卯」。"
if [ "$AUTO_YES" -eq 0 ]; then
    read -r -p "按回车键关闭..." _
fi
