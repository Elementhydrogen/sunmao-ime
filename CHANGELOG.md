# 更新日志 (Changelog)

本文件记录 榫卯输入法 (Sunmao IME) 的重要变更。

## [0.1.0] - 2026-12-14

首个公开版本，**仅支持 Linux（Fcitx5）**。

### 下架

- **Windows 版已下架**：Windows 版出现了暂时无法修复的问题，已从仓库中移除 `windows/` 目录（C ABI 引擎封装、MinGW 交叉编译配置、桌面键盘钩子前端、构建脚本）及 CI 中的 Windows 交叉编译任务。在问题解决前不再提供 Windows 构建。
- **Android 版已下架**：Android 版实际使用卡顿严重，体验不达标，已从仓库中移除 `android/` 目录与 `scripts/push-android.sh`。在性能问题解决前不再提供 Android 构建。

### 新增

- **中文整句引擎**：基于 `ggml` 本地运行量化中文 GPT-2（`gpt2.gguf`），前缀树 KV 缓存 + Beam Search，与 `libime` 候选联合重排；支持 `的/地/得` 消歧与全角中文标点。
- **英文自动补全引擎**：本地英文 GPT-2（`gpt2-en.gguf`），按上下文补全单词，支持 1 处编辑距离的拼写纠错（如 `teh` → `the`）。
- **拼音方案**：全拼（含 `yv`→鱼、`xve`→学 等 `v` 别名）及自然码、小鹤、微软、搜狗四种双拼。
- **自动学习**：记录个人高频拼写与前后搭配；上屏后 2 秒内删除的内容不参与学习。
- **Fcitx5 插件**：`Shift` 单击切换中/英、`CapsLock` 大写直通、`↓` 展开 5×5 候选网格、展开后按行用 `1`–`5` 选词、方向键（含小键盘）导航。
- **悬浮候选窗与总控台**：PyQt5 动画浮窗，提供谷歌四色、极夜紫、苹果磨砂三套主题；`sunmao-settings` 总控台可实时调整主题、字号、透明度、动画、拼音方案、Beam 宽度及管理学习词库。
- **命令行工具**：`sunmao-cli` 交互模式与 `--bench` 基准测试。
- **一键安装脚本**：`scripts/agent-install.sh`，以及 README 中可直接交给 AI 编程助手执行的安装说明。
- **Logo**：两笔画、白底黑线的榫卯结构图标（`assets/logo.svg`）。

### 修复

- 修复模型下载地址错误（指向不存在的仓库导致 404），改回上游真实地址 `nova-ime/nova-model` Releases v1。
- 安装脚本不再覆盖用户已有的 `~/.config/fcitx5/profile`：先备份为 `profile.bak.<时间戳>`，再仅追加「榫卯」，保留原有输入法。
- Fcitx5 插件安装路径改为通过 `pkg-config` 动态获取，不再硬编码 `x86_64-linux-gnu`。
- 单元测试改用不受 `-DNDEBUG` 影响的 `SUNMAO_CHECK`，Release 构建下断言真实生效；由此暴露并修复了英文纠错被稀有前缀匹配抑制的问题。
- CI 改为先下载模型再运行全部 4 组测试，不再只验证"能编译"。
- 补齐 Linux 运行期依赖（`libime-data`、`libime-data-language-model`、Fcitx5 前端包、`im-config`）与 `PATH` 提示。

### 许可证

- 与上游 `nova-ime` 各项目保持一致，采用 **GPL-3.0**；中文模型权重与字表来自 `nova-ime/nova-model`（GPL-3.0），英文模型来自 `QuantFactory/gpt2-GGUF`（MIT）。详见 README「许可证」一节与 `NOTICE`。
- 上游官方另有 Linux 移植 `nova-ime/nova-linux`，本项目为独立实现，与其无关联。

### 测试范围

- 仅在 Ubuntu 22.04.5 LTS（x86_64，KDE Plasma / X11）上开发并实机测试。其他发行版与 Wayland 会话尚未测试。
