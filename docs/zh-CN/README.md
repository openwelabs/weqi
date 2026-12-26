# Weqi

**Weqi** 是一款现代、简洁的开源桌面国际象棋应用。所有棋规均在本地 C++ 引擎中实现，支持真人对战、人机对战、AI 对战与复盘。

> **选择语言阅读本文档：**
> [English](../../README.md) · [繁體中文](../zh-TW/README.md) · [日本語](../ja/README.md) · [Español](../es/README.md) · [Українська](../uk/README.md) · [한국어](../ko/README.md)

---

## 功能特性

- **四种游戏模式**
  - **真人对战** — 同一设备上双人对弈。
  - **人机对战** — 与所选 AI 提供商对弈。
  - **AI 对战** — 两个 AI 自动对弈（不计入你的战绩）。
  - **复盘** — 回顾历史对局。
- **完整棋规** 在本地 C++ 中实现（合法走法校验、将军、将死、逼和、王车易位、吃过路兵、升变等）。
- **玩家资料与 Rating** — 追踪你的 Rating、最佳 Rating，并可编辑玩家名称。
- **战绩统计** — 对局数、胜率、胜、和、负、最高连胜、当前连胜、最佳 Rating。
- **对局历史** — 浏览过往对局，包含日期、模式、对手、结果与 Rating 变化。
- **继续未完成对局** — 随时恢复进行中的对局。
- **AI Providers** — 添加、编辑、删除 AI 提供商（名称、类型、Base URL、API Key、模型）。API Key 为私密数据，仅保存在系统用户数据目录，不会写入项目。
- **AI 聊天** — AI 会对其走法做简短点评，消息语言跟随界面语言。
- **国际化（i18n）** — 7 种界面语言：简体中文、繁体中文、英语、日语、西班牙语、乌克兰语、韩语。运行时切换语言，无需重启。

## 技术栈

- **C++17**
- **Qt 6**（Widgets）
- **CMake**

## 目录结构

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Python AI 适配器（语言检测、重试/调教）
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # 打包脚本与桌面入口/图标
├── resources/           # Qt 资源文件
├── scripts/             # 辅助脚本
├── src/
│   ├── main.cpp         # 程序入口
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # AI 管理器（QProcess <-> Python 适配器）
│   ├── net/             # DSH 本机控制桥（回环 HTTP/SSE）
│   ├── data/            # 设置、语言、资料、战绩、历史、服务商预设
│   └── pages/           # 首页、新对局、对局、人机、AI 对战、历史、设置、关于
├── tests/               # C++ 测试
├── tools/               # 开发工具
└── translations/        # Qt .ts 翻译文件（7 种语言）
```

## 构建

### 依赖

- CMake ≥ 3.16
- Qt 6（≥ 6.2，含 Widgets 模块）
- 支持 C++17 的编译器（GCC / Clang）
- Python 3（用于 AI 适配器）

### 构建步骤

```bash
# 1. 配置
cmake -S . -B build

# 2. 编译
cmake --build build -j

# 3. 运行
./build/Weqi
```

也可以使用一行命令：

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### 翻译

翻译文件位于 `translations/`，通过 Qt 的 `qt_add_translations` 编译进二进制。修改 `tr()` 字符串后更新翻译：

```bash
# 更新 .ts 文件（提取新字符串）
lupdate src -ts translations/weqi_<lang>.ts

# 发布 .qm 文件
lrelease translations/weqi_<lang>.ts
```

## 打包

`dist/` 中的脚本会从源码构建 Weqi 并同步根目录 `ai_adapter/`，再生成安装包；可通过 `WEQI_BINARY` 指定已有二进制。

```
dist/
├── package-deb.sh        # 打包 .deb（Linux）
├── package-rpm.sh        # 打包 .rpm（Linux，Fedora/RHEL/openSUSE）
├── weqi.spec             # RPM spec 文件
├── package-exe.sh        # 打包 .exe（Windows，需在 Windows 上运行）
├── package-appimage.sh   # 打包 .AppImage（Linux，任意发行版）
├── weqi.desktop          # AppImage 桌面入口
├── weqi.png              # AppImage 图标（512×512）
└── README.md
```

- **.deb**：`cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**：`cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**：在 Windows 上运行 `./package-exe.sh` → `weqi-win/` 目录（使用 `windeployqt`）
- **.AppImage**：`cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage`（单文件，无需安装）

二进制会相对于可执行文件查找 `ai_adapter/main.py`；通过安装包安装时，则从 `/usr/share/weqi/ai_adapter/main.py` 加载。

**GitHub Actions**（`.github/workflows/release.yml`）在手动触发或推送 `v*` 标签时自动打包全部产物：Linux `.deb`、`.rpm`、`.AppImage`、`-linux-x86_64.tar.gz`，以及 Windows `-win64.zip`；标签推送会自动把 5 个产物附件到 GitHub Release。

## 使用说明

- **选中棋子**：左键点击任意棋子，该格会高亮。
- **移动棋子**：选中后点击目标格，本地引擎会校验走法合法性。
- **悔棋**：使用「悔棋」按钮撤销一步。
- **新游戏**：在对局页或首页开始新对局。
- **AI 对战**：选择两个 AI 提供商，使用「开始 / 暂停 / 继续 / 停止」控制自动对局。
- **切换语言**：打开「设置 → 语言」，选择 7 种支持的语言之一（或「跟随系统」）。
- **DSH 联动**：在「设置 → AI Providers」启用本机控制桥，或以 `weqi --bridge` 启动，让 DeepSeek Harness（DSH）插件操控 Weqi；也可以在人机对战中选择「DeepSeek Harness（DSH）」作为对手，由用户邀请 DSH 下棋。

## 添加 AI 模型

打开「设置 → AI Providers」，在「选择模型提供商」下拉菜单中选择服务商（24 项预设，带原创字母徽标与正式名称：`deepseek`、`qwen`、`openai`、`glm`、`kimi`、`siliconflow`、`gemini`、`grok`、`openrouter`、`groq`、`mistral`、`together`、`fireworks`、豆包、千帆、混元、MiniMax、阶跃星辰、讯飞星火、商汤日日新、本地 Ollama / LM Studio / vLLM、**DeepSeek Harness（DSH）** 以及 **自定义**）。

选择预设后会自动填入正式名称、类型、Base URL 与推荐模型，只需填 **API Key** 并在模型下拉中选择即可；选 **自定义** 才展开名称/类型/Base URL 手填区，并可点「获取模型」从 `{baseUrl}/models` 分页拉取全部模型到下拉框。

每条 Provider 还可单独勾选「设置速度（仅 gpt 模型）」并选择 **极速 / 标准 / 深度**（随该条配置保存，非全局）。极速模式只发一次请求、限制 `max_tokens`（推理模型带 `reasoning_effort=low`）、跳过语言重试并截断历史走法，改善后半局超时。

| 提供商 | Base URL | 模型（示例） |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`、`deepseek-reasoner` |
| **Qwen（通义千问）** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`、`qwen-turbo` |
| **豆包（Doubao）** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`、`gpt-4o` |
| **Gemini（谷歌）** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | 从 DSH 插件 `/v1/models` 拉取 |

> **注意**：模型名称和接口地址会经常变动，中转站可用「自定义 → 获取模型」实时查询；API Key 仅保存在本地用户数据目录，不会写入项目。

## DSH 联动（DeepSeek Harness）

Weqi 与 DSH 插件通过本机回环双向绑定：

- **Weqi 控制桥**（`127.0.0.1:31811`，支持 `--bridge [--bridge-port=N]` 或设置页开关）：启动时在用户数据目录写入 `bridge.json`（`port`、`token`、`pid`、`executable`、`protocol`，权限 0600），退出时删除。所有请求需带 `Authorization: Bearer <token>`，`POST /api/v1/move` 始终经 Weqi 合法着法校验。
  - `GET /api/v1/status`：FEN、回合、合法着法、上一步、历史、结果、AI 与 `bridgeOwner` 状态
  - `GET /api/v1/events`：SSE 长连接，推送 `status`、`move`（含 `actor: human|ai|bridge`）、`game_over`、`undo`、`reset`
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - DSH 插件可据此启动 Weqi、邀请用户对弈，或与 Weqi 已配置的另一个 AI 对弈。
- **DSH 提供商**（`http://127.0.0.1:31812/v1`）：DSH 插件提供 `GET /v1/models` 与 `POST /v1/chat/completions`（OpenAI 兼容，`system` 角色，支持 SSE 与 JSON，经 DSH Host 的 `llm` 服务调用），用户在 Weqi 人机对战页选「DeepSeek Harness（DSH）」即可邀请 DSH 下棋。

两个方向互斥：DSH 发起的对局置 `bridgeOwner=true`，Weqi 内置 AI 只驱动 `aiSide` 一侧；用户在 Weqi 中选 DSH 作为 AI 对手时控制桥不接管，避免双响应。

## 数据存储

- **设置与资料**：存储在系统用户数据目录（Linux 下因组织名与应用名均为 `Weqi`，实际路径为 `~/.local/share/Weqi/Weqi/`）。
- **AI 提供商配置**：`config/ai_providers.json`，含每条 Provider 的 `gptSpeed`，不会写入项目。
- **DSH 控制桥凭据**：`bridge.json`（0600），仅在启用桥接期间存在。
- **对局历史与存档**：存储在用户数据目录。

## 许可证

开源。详见仓库。
