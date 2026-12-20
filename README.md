<p align="center">
  <img src="assets/logo.svg" alt="榫卯输入法 Logo" width="128" height="128" />
</p>

<h1 align="center">榫卯输入法 (Sunmao IME)</h1>

<p align="center">
  <strong>完全离线 · 本地双模型 GPT-2 整句输入法</strong><br/>
  支持 Linux (Fcitx5)
</p>

<p align="center">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MITNC--1.0-blue.svg" alt="License: MITNC-1.0" /></a>
  <img src="https://img.shields.io/badge/Inference-100%25%20Offline%20CPU-brightgreen.svg" alt="100% Offline" />
  <img src="https://img.shields.io/badge/Platform-Linux-lightgrey.svg" alt="Platforms" />
</p>


> **Sunmao IME** is a fully offline, on-device Chinese sentence-level input method for Linux (Fcitx5), powered by two local quantized GPT-2 models (Chinese sentence prediction + English autocomplete) running on CPU via ggml — no cloud, no telemetry, your typing never leaves your machine. Supports full pinyin and four double-pinyin schemes, adaptive personal learning with 2-second undo, and animated candidate themes. Currently tested on Ubuntu 22.04 (X11/KDE); see the status table below.
>
> Licensed under [MITNC-1.0](LICENSE) (MIT + NO CLAUDE).

---

## 目录

- [项目介绍](#项目介绍)
- [开发与测试状态声明](#开发与测试状态声明)
- [使用方法与快捷键](#使用方法与快捷键)
- [AI Agent 一键安装（推荐）](#ai-agent-一键安装推荐)
- [手动构建与安装](#手动构建与安装)
- [硬件要求与实测性能](#硬件要求与实测性能)
- [致敬与致谢 (Acknowledgments)](#致敬与致谢-acknowledgments)
- [许可证 (License)](#许可证-license)
- [免责声明 (Disclaimer)](#免责声明-disclaimer)
- [更新日志](CHANGELOG.md)

---

## 项目介绍

**榫卯输入法（Sunmao IME）** 取意传统木构“榫卯咬合、严丝合缝”之意，是一款完全在本地 CPU 上运行的 Linux 双模型 AI 整句输入法：

- **100% 本地离线，零隐私上传**：所有推理与个人词库均在本地完成，不发起任何云端请求。
- **双模型中英架构**：
  - **中文整句引擎**：基于 `ggml` 运行量化中文 GPT-2（`gpt2.gguf`，Q8_0，约 111 MB），维护前缀树 KV 缓存，结合 Beam Search 与 `libime` 候选进行融合重排，支持整句预测、`的/地/得` 语义消歧与全角中文标点。
  - **英文自动补全引擎**：基于本地英文 GPT-2（`gpt2-en.gguf`，Q4_K_M，约 108 MB），结合前文语境提供单词自动补全与 1-edit 拼写纠错（如 `teh` → `the`、`machine lear` → `learning`）。
- **多种拼音方案与容错**：支持全拼（含 `yv`→鱼、`xve`→学、`nue`→虐 等 `v` 别名纠错）及 **自然码、小鹤、微软、搜狗** 四种双拼方案。
- **自适应上下文学习 + 2 秒防误学**：持续记录个人高频拼写与前后词组搭配（`user_learned.tsv`）；若上屏后 **2 秒内按退格删除**，系统自动撤销本次学习，防止误打污染词库。
- **多主题动画浮窗与总控台**：支持 **谷歌四色**、**极夜紫**、**苹果磨砂** 三套主题及 60fps 非线性弹簧高亮动画，支持 `↓` 展开 5×5 更多候选词网格，并通过 **榫卯总控台** 实时热更新配置。

---

## 开发与测试状态声明

> [!NOTE]
> 请在使用或二次开发前确认以下平台验证范围，欢迎通过 GitHub Issue 反馈各平台实机使用情况：

| 平台 / 环境 | 当前状态 | 说明 |
| :--- | :--- | :--- |
| **Ubuntu 22.04.5 LTS (x86_64 · X11 / KDE Plasma)** | **已开发并实机测试** | 本项目的主要开发环境；已完成 C++ 核心单元测试（`ctest` 4/4）、Fcitx5 插件（`sunmao.so`）、PyQt5 多主题动画浮窗、总控台及 2 秒防误学等全流程实机验证。 |
| **Windows** | **已下架** | 出现暂时无法修复的问题，已从仓库移除，详见 [CHANGELOG.md](CHANGELOG.md)。 |
| **Android** | **已下架** | 实际使用卡顿严重，已从仓库移除，详见 [CHANGELOG.md](CHANGELOG.md)。 |
| **其他 Linux 发行版 / Wayland** | **暂未实机测试** | 如 Arch、Fedora、Debian 其他版本以及 GNOME/KDE Wayland 会话等，尚未进行实机兼容性测试。 |

---

## 使用方法与快捷键

### 基础按键交互

| 按键 | 功能说明 |
| :--- | :--- |
| **`Shift`（单击）** | 快速切换 **中文 / 英文** 输入模式（同时按其他键则正常作为组合键，不误触发） |
| **`CapsLock`** | 开启大写锁定时直接原样输出大写英文字母 |
| **`Space` / `Enter`** | `Space` 上屏当前高亮候选词或整句；`Enter` 将原始编码/英文直接上屏 |
| **`Tab` / `Shift+Tab`** | 在整句拼音块（Block）间前后移动焦点，局部改字而不打断整句 |
| **`←` / `→`（含小键盘方向键）** | 左右切换当前选中候选词（附带先弹出后收缩的非线性高亮动画） |
| **`↓` / `↑`** | 候选栏第一行按 **`↓`** 展开 **5×5 多行候选网格**；展开后可用方向键上下左右选词，在第一行按 **`↑`** 收起 |
| **`1` – `5`** | 未展开时选第 1–5 个候选；**展开 5×5 网格后，直接选当前高亮所在行的第 1–5 个词** |
| **`-` / `=` 或 `PageUp` / `PageDown`** | 候选词翻页 |
| **`Esc`** | 清空当前未上屏编码 |

### 榫卯总控台 (`sunmao-settings`)

安装完成后，在系统应用菜单搜索 **“榫卯输入法总控台”** 或终端运行 `sunmao-settings` 即可实时调节并热生效以下选项：

- **外观与动画**：切换主题（谷歌四色 / 极夜紫 / 苹果磨砂）、字体大小、窗口透明度、开/关高亮动画及动画时长。
- **输入与模型参数**：切换全拼 / 双拼方案、调整 Beam Search 宽度、`repick` 重选与 `的/地/得` 消歧开关。
- **自学习词库管理**：开/关 2 秒防误学自动学习、查看已学习高频拼写/搭配、一键清空自学习词库。

---

## AI Agent 一键安装（推荐）

### 方式一：交给你的 AI 编程助手自动完成

无论你使用 **Antigravity、Claude Code、Codex、Cursor** 还是其他终端 Agent，直接将下面这段指令发给它即可在 Ubuntu/Debian 上自动完成安装：

```text
请帮我拉取并安装开源项目 榫卯输入法 (Sunmao IME)：
仓库地址：https://github.com/Elementhydrogen/sunmao-ime
要求：
1. 确认当前系统为 Ubuntu/Debian Linux（本项目目前仅支持 Linux）；
2. 克隆仓库并运行 ./scripts/download-model.sh 下载 ggml 与双模型权重；
3. 若为 Ubuntu/Debian Linux，直接执行 ./scripts/agent-install.sh 完成依赖安装、Release 编译、单元测试、Fcitx5 插件部署、动画浮窗与总控台注册，并确认 fcitx5 已激活 sunmao；
4. 全程验证构建与运行无报错后向我汇报结果。
```

### 方式二：Linux 终端一行命令一键安装

```bash
git clone https://github.com/Elementhydrogen/sunmao-ime.git && cd sunmao-ime && chmod +x scripts/agent-install.sh && ./scripts/agent-install.sh
```

> 脚本会自动安装编译依赖与 Fcitx5、拉取 `ggml` 与本地双模型、执行全部单元测试、部署 `sunmao.so` / `sunmao-ui` / `sunmao-settings` 并激活输入法。

---

## 手动构建与安装

### Linux (Ubuntu / Fcitx5)

```bash
sudo apt update && sudo apt install -y build-essential cmake git curl im-config \
  libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev \
  libime-dev libimecore-dev libimepinyin-dev \
  libime-data libime-data-language-model \
  fcitx5 fcitx5-frontend-gtk3 fcitx5-frontend-gtk2 fcitx5-frontend-qt5 \
  python3-pyqt5

# 将系统输入法框架切换到 fcitx5（若此前使用 IBus/fcitx4，安装后需注销并重新登录桌面）
im-config -n fcitx5

./scripts/download-model.sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./scripts/install-local.sh
```

> 若终端提示找不到 `sunmao-cli` / `sunmao-settings`，请确保 `~/.local/bin` 已加入 `PATH`：
> `export PATH="$HOME/.local/bin:$PATH"`。安装后启动 `sunmao-ui &` 与 `fcitx5 -r -d`，并在 `fcitx5-configtool` 中添加「榫卯」即可使用。

- 终端交互体验与基准测试：`sunmao-cli` / `sunmao-cli --bench`
- 打开总控台：`sunmao-settings`


---

## 硬件要求与实测性能

| 维度 | 最低要求 | 推荐配置 |
| :--- | :--- | :--- |
| **CPU** | 64 位 x86_64（支持 AVX2） | 4 核及以上现代桌面处理器 |
| **内存 (RAM)** | 至少 512 MB 可用内存（双模型常驻 RSS 约 235 MB） | 2 GB 及以上可用内存 |
| **磁盘空间** | 约 300 MB（双量化模型 + 映射表 + 引擎） | 500 MB 及以上 |
| **GPU** | **无需独立显卡**，100% 纯 CPU 推理 | — |

---

## 致敬与致谢 (Acknowledgments)

本项目得以实现，离不开以下优秀开源项目与社区贡献者，在此致以诚挚敬意与感谢：

- **[nova-ime / nova-model](https://github.com/nova-ime/nova-model)**（[Releases v1](https://github.com/nova-ime/nova-model/releases/tag/v1)）：本项目的局部 GPT-2 整句输入架构思路、前缀树 KV 缓存重排设计以及 `的/地/得` 语义消歧规则受其启发；项目复用了 `nova-ime/nova-model` 开源仓库发布的中文 GPT-2 模型权重（`gpt2.gguf`）与拼音字表（`charmap.tsv`），该上游仓库以 **GPL-3.0** 协议开源。
  - 注：上游官方另有基于 Fcitx 5 / Rime 的 Linux 移植 [nova-ime/nova-linux](https://github.com/nova-ime/nova-linux)（GPL-3.0）。本项目为独立实现，与其无关联，如需官方版本请前往上游。
- **[Fcitx5](https://github.com/fcitx/fcitx5) & [LibIME](https://github.com/fcitx/libime)**：提供了稳定强大的 Linux 现代输入法框架与基础拼音/N-gram 解码能力（LGPL-2.1+）。
- **[ggml](https://github.com/ggml-org/ggml)**：提供了轻量级的本地 CPU 张量推理引擎（MIT）。
- **[QuantFactory/gpt2-GGUF](https://huggingface.co/QuantFactory/gpt2-GGUF)**：提供了面向本地量化推理的英文 GPT-2 GGUF 模型权重（MIT）。

---

## 许可证 (License)

本仓库自研源码采用 **[MITNC-1.0](LICENSE)**（MIT + NO CLAUDE：除 Anthropic 及其关联方外任何人可自由使用，含商用）发布。第三方组件保留其原协议，说明见 [NOTICE](NOTICE)；其中中文 GPT-2 权重与字表来自上游 `nova-ime/nova-model`（GPL-3.0），由安装脚本按需下载、不在本仓库内分发，下载使用时须遵守 GPL-3.0。

| 组件 | 来源 | 许可证 |
| :--- | :--- | :--- |
| 榫卯源码（本仓库） | 本项目 | MITNC-1.0 |
| 中文 GPT-2 权重 `gpt2.gguf`、字表 `charmap.tsv` | [nova-ime/nova-model](https://github.com/nova-ime/nova-model) | GPL-3.0 |
| 英文 GPT-2 权重 `gpt2-en.gguf` | [QuantFactory/gpt2-GGUF](https://huggingface.co/QuantFactory/gpt2-GGUF)（OpenAI GPT-2） | MIT |
| Fcitx5 / LibIME | [fcitx](https://github.com/fcitx) | LGPL-2.1+ |
| ggml | [ggml-org/ggml](https://github.com/ggml-org/ggml) | MIT |

本仓库源码的修改与再分发遵循 MITNC-1.0（保留版权与协议文本，且不得向 Anthropic 及其关联方授权）；第三方组件遵循其各自协议。

---

## 免责声明 (Disclaimer)

1. **独立开源声明**：**榫卯输入法（Sunmao IME）** 是独立开发的 Linux 输入法项目，**并非任何上游或第三方团队的官方发行版，亦不存在官方隶属、联合开发、授权或背书关系**。
2. **第三方版权与合规**：本仓库仅托管项目自研源码与构建脚本，不直接分发大型第三方二进制权重（由用户运行脚本按需从各自上游公开仓库获取）。所有第三方开源代码与模型权重均归其各自原作者与权利人所有，并受对应许可证约束；若任何权利人对本项目的引用、署名或分发方式存在异议，请通过 GitHub Issue 联系，我们将在核实后第一时间配合修改或移除。
3. **无担保声明（AS-IS）**：本软件依据 **MITNC-1.0** 按“现状（AS IS）”提供，不作任何明示或暗示的担保（包括但不限于适销性、特定用途适用性及不侵权保证）。因使用、修改、编译或分发本软件引起的任何直接或间接损失，作者及贡献者均不承担责任。
4. **本地隐私与离线说明**：本输入法的所有模型推理、候选重排与用户词库学习均在本地离线完成，程序本身不包含任何遥测、统计或网络上报代码；用户本地生成的配置与自学习词库文件（如 `user_learned.tsv`）由用户自行保管，请在公共设备上注意清理或关闭自学习功能。
5. **模型输出与内容边界**：本地语言模型及自学习模块生成的候选词与补全建议仅基于统计概率与历史输入习惯自动计算，不代表开发者立场，亦不保证 100% 准确；请勿将其用于对准确性有严格要求且未经人工复核的关键场景。
