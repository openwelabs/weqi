# Weqi

**Weqi** 是一款現代、簡潔的開源桌面西洋棋應用。所有棋規均在本地 C++ 引擎中實現，支援真人對戰、人機對戰、AI 對戰與覆盤。

> **選擇語言閱讀本文檔：**
> [English](../../README.md) · [简体中文](../zh-CN/README.md) · [日本語](../ja/README.md) · [Español](../es/README.md) · [Українська](../uk/README.md) · [한국어](../ko/README.md)

---

## 功能特性

- **四種遊戲模式**
  - **真人對戰** — 同一裝置上雙人對弈。
  - **人機對戰** — 與所選 AI 提供商對弈。
  - **AI 對戰** — 兩個 AI 自動對弈（不計入你的戰績）。
  - **覆盤** — 回顧歷史對局。
- **完整棋規** 在本地 C++ 中實現（合法走法校驗、將軍、將死、逼和、王車易位、吃過路兵、升變等）。
- **玩家資料與 Rating** — 追蹤你的 Rating、最佳 Rating，並可編輯玩家名稱。
- **戰績統計** — 對局數、勝率、勝、和、負、最高連勝、當前連勝、最佳 Rating。
- **對局歷史** — 瀏覽過往對局，包含日期、模式、對手、結果與 Rating 變化。
- **繼續未完成對局** — 隨時恢復進行中的對局。
- **AI Providers** — 新增、編輯、刪除 AI 提供商（名稱、類型、Base URL、API Key、模型）。API Key 為私密資料，僅保存在系統使用者資料目錄，不會寫入專案。
- **AI 聊天** — AI 會對其走法做簡短點評，訊息語言跟隨介面語言。
- **國際化（i18n）** — 7 種介面語言：簡體中文、繁體中文、英語、日語、西班牙語、烏克蘭語、韓語。執行時切換語言，無需重啟。

## 技術棧

- **C++17**
- **Qt 6**（Widgets）
- **CMake**

## 目錄結構

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Python AI 介面卡（語言偵測、重試/調教）
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # 打包腳本與桌面入口/圖示
├── resources/           # Qt 資源檔
├── scripts/             # 輔助腳本
├── src/
│   ├── main.cpp         # 程式進入點
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # AI 管理器（QProcess <-> Python 適配器）
│   ├── net/             # DSH 本機控制橋（回環 HTTP/SSE）
│   ├── data/            # 設定、語言、資料、戰績、歷史、服務商預設
│   └── pages/           # 首頁、新對局、對局、人機、AI 對戰、歷史、設定、關於
├── tests/               # C++ 測試
├── tools/               # 開發工具
└── translations/        # Qt .ts 翻譯檔（7 種語言）
```

## 建置

### 依賴

- CMake ≥ 3.16
- Qt 6（≥ 6.2，含 Widgets 模組）
- 支援 C++17 的編譯器（GCC / Clang）
- Python 3（用於 AI 介面卡）

### 建置步驟

```bash
# 1. 設定
cmake -S . -B build

# 2. 編譯
cmake --build build -j

# 3. 執行
./build/Weqi
```

也可以使用一行命令：

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### 翻譯

翻譯檔位於 `translations/`，透過 Qt 的 `qt_add_translations` 編譯進二進位檔。修改 `tr()` 字串後更新翻譯：

```bash
# 更新 .ts 檔（擷取新字串）
lupdate src -ts translations/weqi_<lang>.ts

# 發佈 .qm 檔
lrelease translations/weqi_<lang>.ts
```

## 打包

`dist/` 中的腳本會從原始碼建置 Weqi 並同步根目錄 `ai_adapter/`，再產生安裝包；可透過 `WEQI_BINARY` 指定既有二進位。

```
dist/
├── package-deb.sh        # 打包 .deb（Linux）
├── package-rpm.sh        # 打包 .rpm（Linux，Fedora/RHEL/openSUSE）
├── weqi.spec             # RPM spec 檔
├── package-exe.sh        # 打包 .exe（Windows，需在 Windows 上執行）
├── package-appimage.sh   # 打包 .AppImage（Linux，任意發行版）
├── weqi.desktop          # AppImage 桌面入口
├── weqi.png              # AppImage 圖示（512×512）
└── README.md
```

- **.deb**：`cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**：`cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**：在 Windows 上執行 `./package-exe.sh` → `weqi-win/` 目錄（使用 `windeployqt`）
- **.AppImage**：`cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage`（單檔，無需安裝）
- **.tar.gz / Windows zip**：由 GitHub Actions 一併產出

二進位會相對於可執行檔查找 `ai_adapter/main.py`；透過安裝包安裝時，則從 `/usr/share/weqi/ai_adapter/main.py` 載入。

**GitHub Actions**（`.github/workflows/release.yml`）在手動觸發或推送 `v*` 標籤時自動打包全部產物：Linux `.deb`、`.rpm`、`.AppImage`、`-linux-x86_64.tar.gz`，以及 Windows `-win64.zip`；標籤推送會自動將 5 個產物附加到 GitHub Release。

## 使用說明

- **選中棋子**：左鍵點擊任意棋子，該格會高亮。
- **移動棋子**：選中後點擊目標格，本地引擎會校驗走法合法性。
- **悔棋**：使用「悔棋」按鈕撤銷一步。
- **新遊戲**：在對局頁或首頁開始新對局。
- **AI 對戰**：選擇兩個 AI 提供商，使用「開始 / 暫停 / 繼續 / 停止」控制自動對局。
- **切換語言**：開啟「設定 → 語言」，選擇 7 種支援的語言之一（或「跟隨系統」）。
- **DSH 聯動**：在「設定 → AI Providers」啟用本機控制橋，或以 `weqi --bridge` 啟動，讓 DeepSeek Harness（DSH）外掛操控 Weqi；也可在人機對戰中選擇「DeepSeek Harness（DSH）」作為對手，由使用者邀請 DSH 下棋。

## 新增 AI 模型

開啟「設定 → AI Providers」，在「選擇模型提供商」下拉選單中選擇服務商（24 項預設，附原創字母徽標與正式名稱：`deepseek`、`qwen`、`openai`、`glm`、`kimi`、`siliconflow`、`gemini`、`grok`、`openrouter`、`groq`、`mistral`、`together`、`fireworks`、豆包、千帆、混元、MiniMax、階躍星辰、訊飛星火、商湯日日新、本機 Ollama / LM Studio / vLLM、**DeepSeek Harness（DSH）** 以及 **自訂**）。

選擇預設後會自動填入正式名稱、類型、Base URL 與建議模型，只需填 **API Key** 並在模型下拉中選擇即可；選 **自訂** 才展開名稱/類型/Base URL 手填區，並可點「取得模型」從 `{baseUrl}/models` 分頁拉取全部模型到下拉選單。

每條 Provider 還可單獨勾選「設定速度（僅 gpt 模型）」並選擇 **極速 / 標準 / 深度**（隨該條設定儲存，非全域）。極速模式只發一次請求、限制 `max_tokens`（推理模型帶 `reasoning_effort=low`）、跳過語言重試並截斷歷史走法，改善後半局逾時。

| 提供商 | Base URL | 模型（範例） |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`、`deepseek-reasoner` |
| **Qwen（通義千問）** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`、`qwen-turbo` |
| **豆包（Doubao）** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`、`gpt-4o` |
| **Gemini（谷歌）** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | 從 DSH 外掛 `/v1/models` 拉取 |

> **注意**：模型名稱與介面位址會經常變動，中轉站可用「自訂 → 取得模型」即時查詢；API Key 僅保存在本機使用者資料目錄，不會寫入專案。

## DSH 聯動（DeepSeek Harness）

Weqi 與 DSH 外掛透過本機回環雙向綁定：

- **Weqi 控制橋**（`127.0.0.1:31811`，支援 `--bridge [--bridge-port=N]` 或設定頁開關）：啟動時在使用者資料目錄寫入 `bridge.json`（`port`、`token`、`pid`、`executable`、`protocol`，權限 0600），退出時刪除。所有請求需帶 `Authorization: Bearer <token>`，`POST /api/v1/move` 始終經 Weqi 合法著法校驗。
  - `GET /api/v1/status`：FEN、回合、合法著法、上一步、歷史、結果、AI 與 `bridgeOwner` 狀態
  - `GET /api/v1/events`：SSE 長連線，推送 `status`、`move`（含 `actor: human|ai|bridge`）、`game_over`、`undo`、`reset`
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - DSH 外掛可據此啟動 Weqi、邀請使用者對弈，或與 Weqi 已設定的另一個 AI 對弈。
- **DSH 提供商**（`http://127.0.0.1:31812/v1`）：DSH 外掛提供 `GET /v1/models` 與 `POST /v1/chat/completions`（OpenAI 相容，`system` 角色，支援 SSE 與 JSON，經 DSH Host 的 `llm` 服務呼叫），使用者在 Weqi 人機對戰頁選「DeepSeek Harness（DSH）」即可邀請 DSH 下棋。

兩個方向互斥：DSH 發起的對局置 `bridgeOwner=true`，Weqi 內建 AI 只驅動 `aiSide` 一側；使用者在 Weqi 中選 DSH 作為 AI 對手時控制橋不接管，避免雙回應。

## 資料儲存

- **設定與資料**：儲存於系統使用者資料目錄（Linux 下因組織名與應用名均為 `Weqi`，實際路徑為 `~/.local/share/Weqi/Weqi/`）。
- **AI 提供商設定**：`config/ai_providers.json`，含每條 Provider 的 `gptSpeed`，不會寫入專案。
- **DSH 控制橋憑據**：`bridge.json`（0600），僅在啟用橋接期間存在。
- **對局歷史與存檔**：儲存於使用者資料目錄。

## 授權

開源。詳見儲存庫。
