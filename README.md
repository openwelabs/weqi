# Weqi

**Weqi** is a modern, clean, open-source desktop chess application. All chess rules are implemented in a local C++ engine, with support for human vs human, human vs AI, AI vs AI, and game replay.

> **Read this document in your language:**
> [简体中文](docs/zh-CN/README.md) · [繁體中文](docs/zh-TW/README.md) · [日本語](docs/ja/README.md) · [Español](docs/es/README.md) · [Українська](docs/uk/README.md) · [한국어](docs/ko/README.md)

---

## Features

- **Four game modes**
  - **Human vs Human** — two players on the same device.
  - **Human vs AI** — play against an AI provider of your choice.
  - **AI vs AI** — two AIs play against each other automatically (does not count toward your stats).
  - **Replay** — review your historical games.
- **Full chess rules** implemented locally in C++ (legal move validation, check, checkmate, stalemate, castling, en passant, promotion, etc.).
- **Player profile & rating** — track your rating, best rating, and edit your player name.
- **Statistics** — games played, win rate, wins, draws, losses, best/current win streak, best rating.
- **Game history** — browse past games with date, mode, opponent, result, and rating change.
- **Continue unfinished game** — resume an in-progress game at any time.
- **AI providers** — add, edit, and delete AI providers (name, type, base URL, API key, model). API keys are stored privately in the system user-data directory, never in the project.
- **AI chat** — the AI briefly comments on its move; the message follows your UI language.
- **Internationalization (i18n)** — 7 interface languages: Simplified Chinese, Traditional Chinese, English, Japanese, Spanish, Ukrainian, and Korean. Switch languages at runtime without restarting.

## Tech Stack

- **C++17**
- **Qt 6** (Widgets)
- **CMake**

## Directory Structure

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Python AI adapter (language detection, retry/coaching)
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # Packaging scripts and desktop assets
├── resources/           # Qt resource files
├── scripts/             # Helper scripts
├── src/
│   ├── main.cpp         # Program entry
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # AI manager (QProcess <-> Python adapter)
│   ├── net/             # Local DSH control bridge (loopback HTTP/SSE)
│   ├── data/            # Settings, language, profile, stats, history, provider presets
│   └── pages/           # Home, NewGame, Game, AIOpponent, AIVsAI, History, Settings, About
├── tests/               # C++ tests
├── tools/               # Development tools
└── translations/        # Qt .ts translation files (7 languages)
```

## Build

### Dependencies

- CMake ≥ 3.16
- Qt 6 (≥ 6.2, including the Widgets module)
- A C++17-capable compiler (GCC / Clang)
- Python 3 (for the AI adapter)

### Build Steps

```bash
# 1. Configure
cmake -S . -B build

# 2. Build
cmake --build build -j

# 3. Run
./build/Weqi
```

Or as a one-liner:

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### Translations

Translation files live in `translations/` and are compiled into the binary via Qt's `qt_add_translations`. To update them after changing `tr()` strings:

```bash
# Update .ts files (extract new strings)
lupdate src -ts translations/weqi_<lang>.ts

# Release .qm files
lrelease translations/weqi_<lang>.ts
```

## Packaging

The `dist/` scripts build Weqi from source, sync the root `ai_adapter/`, and produce installers. Set `WEQI_BINARY` to reuse an existing build.

```
dist/
├── package-deb.sh        # Build a .deb (Linux)
├── package-rpm.sh        # Build a .rpm (Linux, Fedora/RHEL/openSUSE)
├── weqi.spec             # RPM spec file
├── package-exe.sh        # Build a .exe (Windows, run on Windows)
├── package-appimage.sh   # Build a .AppImage (Linux, any distro)
├── weqi.desktop          # AppImage desktop entry
├── weqi.png              # AppImage icon (512×512)
└── README.md
```

- **.deb**: `cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**: `cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**: run `./package-exe.sh` on Windows → `weqi-win/` directory (uses `windeployqt`)
- **.AppImage**: `cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage` (single file, no install needed)

The binary locates `ai_adapter/main.py` relative to the executable, or at `/usr/share/weqi/ai_adapter/main.py` when installed via a package.

**GitHub Actions** (`.github/workflows/release.yml`) builds all targets on `workflow_dispatch` or push of a `v*` tag: Linux `.deb`, `.rpm`, `.AppImage`, `-linux-x86_64.tar.gz`, and Windows `-win64.zip`. Tag pushes attach all five artifacts to the GitHub Release.

## Usage

- **Select a piece**: left-click any piece to highlight it.
- **Move a piece**: after selecting, click a target square. Legal moves are validated by the local engine.
- **Undo**: use the "Undo" button to take back a move.
- **New game**: start a fresh game from the game page or the home screen.
- **AI vs AI**: choose two AI providers, then use Start / Pause / Resume / Stop to control the automatic match.
- **Change language**: open Settings → Language and pick one of the 7 supported languages (or "Follow System").
- **DSH integration**: enable the local control bridge in Settings → AI Providers, or launch with `weqi --bridge`, to let a DeepSeek Harness (DSH) plugin drive Weqi; you can also select **DeepSeek Harness（DSH）** as an AI opponent (see below).

## Adding an AI Model

Open **Settings → AI Providers** and pick a provider from the **Model provider** dropdown (24 presets with icons and official names: `deepseek`, `qwen`, `openai`, `glm`, `kimi`, `siliconflow`, `gemini`, `grok`, `openrouter`, `groq`, `mistral`, `together`, `fireworks`, 豆包, 千帆, 混元, MiniMax, 阶跃星辰, 星火, 日日新, 本地 Ollama / LM Studio / vLLM, **DeepSeek Harness（DSH）**, and **自定义**).

For a preset, Weqi fills in the display name, type, Base URL and suggested models automatically — you only need to enter your **API Key** and pick a model from the dropdown. Choose **自定义** to edit Name / Provider type / Base URL manually, and click **获取模型** to fetch the full model list from `{baseUrl}/models` (pagination included) into the dropdown.

Each provider also has an optional per-provider checkbox **设置速度（仅 gpt 模型）** with **极速 / 标准 / 深度** (stored with that provider, not global). Fast mode sends one request with a tight `max_tokens` (and `reasoning_effort=low` for reasoning models), skips language retries, and truncates move history to keep late-game responses fast.

| Provider | Base URL | Model (example) |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`, `deepseek-reasoner` |
| **Qwen (通义千问)** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`, `qwen-turbo` |
| **豆包 (Doubao)** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`, `gpt-4o` |
| **Gemini** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | fetched from DSH plugin `/v1/models` |

> **Note:** Model names and endpoints change frequently. Use **获取模型** in Custom mode to query the live list, or consult the provider's official documentation. API Keys are stored only in the local user-data directory and never written into the project.

## DSH Bridge (DeepSeek Harness)

Weqi and the DSH plugin bind bidirectionally over loopback only:

- **Weqi control bridge** (`127.0.0.1:31811`, optional `--bridge [--bridge-port=N]` or Settings toggle): writes `bridge.json` (`port`, `token`, `pid`, `executable`, `protocol`) with mode `0600` in the user-data directory on start and removes it on exit. All endpoints require `Authorization: Bearer <token>`; `POST /api/v1/move` always goes through Weqi's legal-move validation.
  - `GET /api/v1/status` → FEN, turn, legalMoves, lastMoveUci, moveHistory, result, aiEnabled, aiSide, bridgeOwner
  - `GET /api/v1/events` → SSE (`status`, `move` with `actor: human|ai|bridge`, `game_over`, `undo`, `reset`)
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - This lets DSH start Weqi, invite the user, or play against another AI configured in Weqi.
- **DSH provider** (`http://127.0.0.1:31812/v1`): the DSH plugin serves `GET /v1/models` and `POST /v1/chat/completions` (OpenAI-compatible, `system` role, SSE or JSON) via DSH Host's `llm` service, so selecting **DeepSeek Harness（DSH）** in Weqi's AI opponent page lets the user invite DSH to play.

The two directions are mutually exclusive: a DSH-initiated game sets `bridgeOwner=true` (Weqi's internal AI drives only `aiSide`), while a Weqi-initiated game with the DSH provider leaves the control bridge inactive.

## Data Storage

- **Settings & profile**: stored in the system user-data directory (e.g. `~/.local/share/Weqi/Weqi/` on Linux because both organization and application name are `Weqi`).
- **AI provider config**: `config/ai_providers.json` in the user-data directory, including per-provider `gptSpeed`; never in the project.
- **DSH bridge credentials**: `bridge.json` (0600), created only while the bridge is enabled.
- **Game history & saved games**: stored in the user-data directory.

## License

Open source. See the repository for details.
