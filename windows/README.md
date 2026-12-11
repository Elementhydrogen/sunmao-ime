# 榫卯输入法 · Windows 版说明

Windows 版复用与 Linux / Android 完全一致的 `src/core/` 双模型 C++17 引擎与 `ggml` 本地 CPU 推理层，编译为独立无额外运行库依赖的 `sunmao-engine.dll` 与 `sunmao-cli.exe`，并通过 `windows/sunmao_win_ime.py` 提供系统托盘与多主题动画浮窗输入体验。

## 依赖准备

1. 需要安装 Git、CMake 与 Visual Studio（包含「使用 C++ 的桌面开发」工具集）以及 Python 3.8+。
2. 安装 Python 界面依赖：
   ```powershell
   pip install PyQt5
   ```

## 编译方式

### 方式一：Windows 本地一键拉取模型并编译（PowerShell）
```powershell
powershell -ExecutionPolicy Bypass -File windows\build-windows.ps1
```
> 该脚本会自动拉取 `third_party/ggml`、`models/gpt2.gguf`、`models/gpt2-en.gguf` 与 `models/charmap.tsv`，并编译出 `sunmao-engine.dll` 与 `sunmao-cli.exe`（无需 WSL/Git Bash）。

### 方式二：Linux 交叉编译 Windows 二进制
```bash
sudo apt install -y g++-mingw-w64-x86-64
cmake -S windows -B build-win -DCMAKE_TOOLCHAIN_FILE=windows/toolchain-mingw64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win -j$(nproc)
```

产物位于 `build-win/`：
- `sunmao-engine.dll`：输入法核心动态库
- `sunmao-cli.exe`：命令行交互与基准测试工具

## 启动桌面输入法

将 `sunmao-engine.dll` 留在 `build-win/`（或复制到 `windows/`）后运行：

```bat
windows\run-sunmao.bat
```

托盘图标右键可切换中/英模式、打开 **榫卯总控台** 或退出。
