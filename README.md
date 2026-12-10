<p align="center">
  <img src="assets/logo.svg" alt="榫卯输入法 Logo" width="128" height="128" />
</p>

<h1 align="center">榫卯输入法 (Sunmao IME)</h1>

<p align="center">
  完全离线、本地双模型 GPT-2 整句输入法（Linux Fcitx5 + Windows + Android）
</p>

**榫卯（Sunmao）** 是一款完全基于本地 CPU 推理的跨平台双模型 AI 整句输入法，核心 C++17 引擎与 `ggml` 推理层共享代码，支持 **Linux (Fcitx5)**、**Windows (x86_64)** 与 **Android (arm64-v8a)**。

---

## 核心特性

- **100% 本地离线**：中文（`gpt2.gguf`，Q8_0 ~111 MB）+ 英文（`gpt2-en.gguf`，Q4_K_M ~108 MB），无云端请求、零隐私上传。
- **双模型中英切换**：
  - **中文整句引擎**：全拼 + 4 种双拼（自然码 / 小鹤 / 微软 / 搜狗）+ `v` 别名纠错（`yv`→鱼、`xve`→学）+ Beam Search + `的/地/得` 语义消歧 + 全角中文标点。
  - **英文自动补全引擎**：基于上下文的英文 GPT-2 单词补全与 1-edit 拼写纠错（如 `teh` → `the`、`machine lear` → `learning`）。
  - **高效按键交互**：`Shift` 单击秒切中/英、`CapsLock` 原生大写直通、`Tab`/`Shift+Tab` 块焦点移动。
- **自适应学习与防误学**：
  - 持续学习前后高频搭配与个人高频拼写（`user_learned.tsv`）。
  - **2 秒防误学撤销**：上屏后 2 秒内按退格删除该条，系统自动撤回学习，不污染个人词库。
- **多主题悬浮候选窗 & 总控台**：
  - Linux 与 Windows 桌面端共享 60fps 非线性弹簧高亮动画浮窗，支持 **谷歌四色**、**极夜紫**、**苹果磨砂** 三套主题。
  - 方向键 / 小键盘 `↓` 展开 5×5 更多候选词网格，选中行内直接按 `1`–`5` 上屏；通过 **榫卯总控台** 实时热更新主题、字号、透明度、拼音方案、Beam 宽度、防误学开关与词库管理。

---

## 快速开始

### 1. 获取模型与 `ggml` 源码

仓库默认不包含大体积二进制模型权重（`.gguf`）与 `third_party/ggml`：

```bash
./scripts/download-model.sh
```

### 2. Linux (Ubuntu / Fcitx5)

安装构建与运行依赖（`fcitx5`、`libime`、`PyQt5`、`cmake`、`g++`）：

```bash
sudo apt install -y build-essential cmake libfcitx5core-dev libfcitx5config-dev \
  libfcitx5utils-dev libime-dev libimecore-dev libimepinyin-dev python3-pyqt5
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./scripts/install-local.sh
```

运行总控台：`sunmao-settings`；运行终端交互版：`sunmao-cli`。

### 3. Windows (x86_64)

- **原生构建（MSVC / MinGW）**：详见 [windows/README.md](windows/README.md) 与 [windows/build-windows.ps1](windows/build-windows.ps1)。
- **Linux 交叉编译**：安装 `g++-mingw-w64-x86-64` 后执行：
  ```bash
  cmake -S windows -B build-win -DCMAKE_TOOLCHAIN_FILE=windows/toolchain-mingw64.cmake -DCMAKE_BUILD_TYPE=Release
  cmake --build build-win -j$(nproc)
  ```
  生成零 MinGW 运行时依赖的 `sunmao-engine.dll` 与 `sunmao-cli.exe`，配合 `windows/sunmao_win_ime.py` 即可在 Windows 10/11 桌面端运行。

### 4. Android (`arm64-v8a`)

详见 [scripts/push-android.sh](scripts/push-android.sh) 与 `android/` 目录，模型已内嵌于 APK `assets/models/`，安装后完全离线运行。

---

## 致谢与引用 (Acknowledgments)

- **nova-ime / nova-model** (<https://github.com/nova-ime>): 本项目的中文局部 GPT-2 整句输入思路、前缀树 KV 缓存架构与 `的/地/得` 消歧规则受其启发，并复用了开源仓库 `nova-ime/nova-model` 中的中文 GPT-2 模型权重（`gpt2.gguf`）与拼音映射表（`charmap.tsv`），遵循 GPL-3.0 协议开源。
- **Fcitx5 & LibIME** (<https://github.com/fcitx/fcitx5>): 提供 Linux 原生输入法框架与拼音 N-gram 解码库（LGPL-2.1+）。
- **ggml** (<https://github.com/ggml-org/ggml>): 提供跨平台高性能本地 CPU 张量推理引擎（MIT）。
- **English GPT-2 GGUF** (<https://huggingface.co/QuantFactory/gpt2-GGUF>): 提供本地英文 GPT-2 量化模型用于单词补全与拼写纠错（MIT）。

---

## 免责声明 (Disclaimer)

1. **独立开源项目**：**榫卯输入法（Sunmao IME）** 为独立开发的跨平台输入法项目，与上述致谢项目团队不存在官方隶属、授权或背书关系。
2. **第三方版权**：项目引用的第三方开源库及模型权重均归其各自原作者所有，并受相应开源许可证约束；若上游权利人对引用方式有任何异议，欢迎通过 GitHub Issue 联系，我们将第一时间配合调整或移除。
3. **软件担保**：本软件按“现状（AS IS）”依据 **GPL-3.0** 协议发布，不附带任何明示或暗示的担保；所有输入推理均在本地离线完成，不会采集或上传任何用户输入数据。
