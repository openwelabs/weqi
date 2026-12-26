# Weqi

**Weqi** は、モダンでクリーンなオープンソースのデスクトップチェスアプリケーションです。すべてのチェスのルールはローカルの C++ エンジンで実装されており、対人対局、人機対局、AI 同士の対局、棋譜の再生に対応しています。

> **このドキュメントを読む言語を選択：**
> [English](../../README.md) · [简体中文](../zh-CN/README.md) · [繁體中文](../zh-TW/README.md) · [Español](../es/README.md) · [Українська](../uk/README.md) · [한국어](../ko/README.md)

---

## 機能

- **4 つの対局モード**
  - **対人対局** — 同じ端末で 2 人が対局。
  - **人機対局** — 選択した AI プロバイダーと対局。
  - **AI 対局** — 2 つの AI が自動で対局（あなたの戦績にはカウントされません）。
  - **棋譜の再生** — 過去の対局を振り返る。
- **完全なチェスのルール** をローカル C++ で実装（合法手の検証、チェック、チェックメイト、ステイルメイト、キャスリング、アンパッサン、プロモーションなど）。
- **プレイヤープロフィールとレーティング** — レーティング、最高レーティングを追跡し、プレイヤー名を編集できます。
- **戦績統計** — 対局数、勝率、勝ち、引き分け、負け、最高連勝、現在の連勝、最高レーティング。
- **対局履歴** — 日付、モード、対戦相手、結果、レーティング変動を含む過去の対局を閲覧。
- **未完了の対局を続行** — 進行中の対局をいつでも再開。
- **AI プロバイダー** — AI プロバイダーを追加・編集・削除（名前、タイプ、Base URL、API キー、モデル）。API キーはシステムのユーザーデータディレクトリにのみ保存され、プロジェクトには書き込まれません。
- **AI チャット** — AI が自分の手について短いコメントを表示し、メッセージは UI 言語に従います。
- **国際化（i18n）** — 7 つの UI 言語：簡体字中国語、繁体字中国語、英語、日本語、スペイン語、ウクライナ語、韓国語。再起動せずに実行時に言語を切り替えられます。

## 技術スタック

- **C++17**
- **Qt 6**（Widgets）
- **CMake**

## ディレクトリ構成

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Python AI アダプター（言語検出、リトライ/調整）
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # パッケージングスクリプトとデスクトップ用資産
├── resources/           # Qt リソースファイル
├── scripts/             # 補助スクリプト
├── src/
│   ├── main.cpp         # プログラムのエントリポイント
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # AI マネージャ（QProcess <-> Python アダプタ）
│   ├── net/             # DSH ローカル制御ブリッジ（ループバック HTTP/SSE）
│   ├── data/            # 設定・言語・プロフィール・戦績・履歴・プロバイダ
│   └── pages/           # ホーム、新規対局、対局、人機、AI 対局、履歴、設定、バージョン情報
├── tests/               # C++ テスト
├── tools/               # 開発ツール
└── translations/        # Qt .ts 翻訳ファイル（7 言語）
```

## ビルド

### 依存関係

- CMake ≥ 3.16
- Qt 6（≥ 6.2、Widgets モジュールを含む）
- C++17 対応コンパイラ（GCC / Clang）
- Python 3（AI アダプター用）

### ビルド手順

```bash
# 1. 設定
cmake -S . -B build

# 2. ビルド
cmake --build build -j

# 3. 実行
./build/Weqi
```

またはワンライナーで：

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### 翻訳

翻訳ファイルは `translations/` にあり、Qt の `qt_add_translations` によってバイナリにコンパイルされます。`tr()` 文字列を変更した後は翻訳を更新します：

```bash
# .ts ファイルを更新（新しい文字列を抽出）
lupdate src -ts translations/weqi_<lang>.ts

# .qm ファイルをリリース
lrelease translations/weqi_<lang>.ts
```

## パッケージング

`dist/` のスクリプトはソースから Weqi をビルドし、ルートの `ai_adapter/` を同期してインストーラを生成します。既存バイナリを使う場合は `WEQI_BINARY` を指定してください。

```
dist/
├── package-deb.sh        # .deb（Linux）
├── package-rpm.sh        # .rpm（Linux, Fedora/RHEL/openSUSE）
├── weqi.spec             # RPM spec
├── package-exe.sh        # .exe 配布ディレクトリ（Windows 上で実行）
├── package-appimage.sh   # .AppImage（Linux, ディストリ非依存）
├── weqi.desktop          # AppImage デスクトップエントリ
├── weqi.png              # AppImage アイコン（512×512）
└── README.md
```

- **.deb**：`cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**：`cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**：Windows で `./package-exe.sh` → `weqi-win/`（`windeployqt` 使用）
- **.AppImage**：`cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage`（単一ファイル）
- **.tar.gz / Windows zip**：GitHub Actions で同時生成

バイナリは実行ファイル相対で `ai_adapter/main.py` を探し、パッケージ導入時は `/usr/share/weqi/ai_adapter/main.py` から読み込みます。

**GitHub Actions**（`.github/workflows/release.yml`）は手動実行または `v*` タグ_push で全成果物を生成します：Linux `.deb`、`.rpm`、`.AppImage`、`-linux-x86_64.tar.gz`、Windows `-win64.zip`。タグ_push 時は 5 つすべて GitHub Release に添付されます。

## 使い方

- **駒を選ぶ**：駒を左クリックすると合法手が表示されます。
- **駒を動かす**：対象マスをクリックするとローカル引擎が合法性を検証します。
- **棋譜を戻す**：「着手を戻す」ボタンで 1 手取り消します。
- **新規対局**：ホームまたは対局ページから開始します。
- **AI 対戦**：2 つの AI プロバイダを選び、開始 / 一時停止 / 再開 / 停止で自動対戦を制御します。
- **言語切替**：「設定 → 言語」から 7 言語（または「システムに従う」）を選択します。
- **DSH 連携**：「設定 → AI Providers」でローカル制御ブリッジを有効化するか `weqi --bridge` で起動すると、DeepSeek Harness（DSH）プラグインが Weqi を操作できます。逆に Weqi の人間対 AI で「DeepSeek Harness（DSH）」を選べば、ユーザーから DSH に対局を招待できます。

## AI モデルの追加

「設定 → AI Providers」の「モデルプロバイダーを選択」ドロップダウンから服务商を選びます（24 種のプリセット、独自アルファベットバッジ付き：`deepseek`、`qwen`、`openai`、`glm`、`kimi`、`siliconflow`、`gemini`、`grok`、`openrouter`、`groq`、`mistral`、`together`、`fireworks`、豆包、千帆、混元、MiniMax、StepFun、讯飞星火、SenseNova、ローカル Ollama / LM Studio / vLLM、**DeepSeek Harness（DSH）**、**カスタム**）。

プリセットは正式名称・タイプ・Base URL・推奨モデルが自動入力されるため、**API Key** を入力してモデルを選ぶだけです。**カスタム** を選ぶと名称/タイプ/Base URL を手入力でき、「モデル取得」で `{baseUrl}/models` から全モデル（ページング対応）を取得してドロップダウンに表示します。

各 Provider ごとに「速度を設定（gpt モデルのみ）」をチェックして **最速 / 標準 / 深度** を選べます（グローバルではなくその Provider に保存）。最速モードは単一リクエスト、`max_tokens` 制限（推論モデルは `reasoning_effort=low`）、言語再試行のスキップ、履歴切り詰めで後半のタイムアウトを抑えます。

| プロバイダー | Base URL | モデル（例） |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`、`deepseek-reasoner` |
| **Qwen（通義千問）** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`、`qwen-turbo` |
| **豆包（Doubao）** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`、`gpt-4o` |
| **Gemini** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | DSH プラグインの `/v1/models` から取得 |

> **注**：モデル名とエンドポイントは頻繁に変わります。中継サービスの場合は「カスタム → モデル取得」で最新一覧を取得してください。API Key はユーザーデータディレクトリにのみ保存され、プロジェクトには書き込まれません。

## DSH 連携（DeepSeek Harness）

Weqi と DSH プラグインはループバック経由で双方向に接続します：

- **Weqi 制御ブリッジ**（`127.0.0.1:31811`、`--bridge [--bridge-port=N]` または設定ページのスイッチ）：起動時にユーザーデータディレクトリへ `bridge.json`（`port`、`token`、`pid`、`executable`、`protocol`、権限 0600）を書き出し、終了時に削除します。全リクエストに `Authorization: Bearer <token>` が必要で、`POST /api/v1/move` は必ず Weqi の合法手検証を通ります。
  - `GET /api/v1/status`：FEN、手番、合法手、最終手、履歴、結果、AI 状態、`bridgeOwner`
  - `GET /api/v1/events`：SSE 長接続。`status`、`move`（`actor: human|ai|bridge`）、`game_over`、`undo`、`reset` を配信
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - DSH プラグインは Weqi を起動し、ユーザーと対局させたり、Weqi に設定済みの別の AI と対戦させたりできます。
- **DSH プロバイダー**（`http://127.0.0.1:31812/v1`）：DSH プラグインが `GET /v1/models` と `POST /v1/chat/completions`（OpenAI 互換、`system` ロール、SSE/JSON 対応、DSH Host の `llm` サービス経由）を提供します。Weqi で「DeepSeek Harness（DSH）」を選ぶとユーザーから DSH を招待できます。

双方向は排他です：DSH 開始の対局は `bridgeOwner=true` となり Weqi 内蔵 AI は `aiSide` 側のみを担当、ユーザーが Weqi で DSH を AI として選んだ場合は制御ブリッジは接管しません。

## データ保存

- **設定とプロフィール**：システムユーザーデータディレクトリ（Linux では組織名・アプリ名ともに `Weqi` のため `~/.local/share/Weqi/Weqi/`）。
- **AI プロバイダー設定**：`config/ai_providers.json`（各 Provider の `gptSpeed` を含む）、プロジェクトには保存されません。
- **DSH 制御ブリッジの資格情報**：`bridge.json`（0600）、ブリッジ有効中のみ存在。
- **対局履歴とセーブ**：ユーザーデータディレクトリ。

## ライセンス

オープンソース。詳細はリポジトリを参照してください。
