# 榫卯输入法 · Windows 版说明

Windows 版复用与 Linux / Android 完全一致的 `src/core/` 双模型 C++17 引擎与 `ggml` 本地 CPU 推理层，编译为独立无额外运行库依赖的 `sunmao-engine.dll` 与 `sunmao-cli.exe`，并通过 `windows/sunmao_win_ime.py` 提供系统托盘与多主题动画浮窗输入体验。

## 依赖准备

1. 下载模型与 `ggml`（在 Git Bash 或 WSL 中执行 `./scripts/download-model.sh`，或将 `gpt2.gguf`、`gpt2-en.gguf`、`charmap.tsv` 放入项目 `models/` 目录）。
2. Python 依赖：
   ```powershell
   pip install PyQt5
   ```

## 编译方式

### 方式一：Windows 本地编译（Visual Studio / CMake）
```powershell
powershell -ExecutionPolicy Bypass -File windows\build-windows.ps1
```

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
