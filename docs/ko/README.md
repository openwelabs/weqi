# Weqi

**Weqi**는 현대적이고 깔끔한 오픈소스 데스크톱 체스 애플리케이션입니다. 모든 체스 규칙은 로컬 C++ 엔진에 구현되어 있으며, 인간 대 인간, 인간 대 AI, AI 대 AI, 기보 재생을 지원합니다.

> **이 문서를 원하는 언어로 읽으세요:**
> [English](../../README.md) · [简体中文](../zh-CN/README.md) · [繁體中文](../zh-TW/README.md) · [日本語](../ja/README.md) · [Español](../es/README.md) · [Українська](../uk/README.md)

---

## 기능

- **네 가지 게임 모드**
  - **인간 대 인간** — 같은 기기에서 두 명이 대국.
  - **인간 대 AI** — 선택한 AI 제공업체와 대국.
  - **AI 대 AI** — 두 AI가 자동으로 대국 (당신의 전적에 포함되지 않음).
  - **기보 재생** — 과거 대국을 다시 보기.
- **완전한 체스 규칙**이 로컬 C++로 구현됨 (합법 수 검증, 체크, 체크메이트, 스테일메이트, 캐슬링, 앙파상, 프로모션 등).
- **플레이어 프로필 및 레이팅** — 레이팅, 최고 레이팅을 추적하고 플레이어 이름을 편집할 수 있습니다.
- **전적 통계** — 대국 수, 승률, 승, 무, 패, 최고/현재 연승, 최고 레이팅.
- **대국 기록** — 날짜, 모드, 상대, 결과, 레이팅 변동이 포함된 과거 대국을 탐색.
- **미완료 대국 계속하기** — 진행 중인 대국을 언제든지 재개.
- **AI 제공업체** — AI 제공업체 추가·편집·삭제 (이름, 유형, Base URL, API 키, 모델). API 키는 시스템 사용자 데이터 디렉터리에만 비공개로 저장되며 프로젝트에는 절대 기록되지 않습니다.
- **AI 채팅** — AI가 자신의 수에 대해 짧은 코멘트를 표시하며, 메시지는 UI 언어를 따릅니다.
- **국제화(i18n)** — 7가지 UI 언어: 간체 중국어, 번체 중국어, 영어, 일본어, 스페인어, 우크라이나어, 한국어. 재시작 없이 런타임에 언어를 전환할 수 있습니다.

## 기술 스택

- **C++17**
- **Qt 6** (Widgets)
- **CMake**

## 디렉터리 구조

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Python AI 어댑터 (언어 감지, 재시도/조정)
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # 패키징 스크립트 및 데스크톱 리소스
├── resources/           # Qt 리소스 파일
├── scripts/             # 보조 스크립트
├── src/
│   ├── main.cpp         # 프로그램 진입점
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # AI 관리자 (QProcess <-> Python 어댑터)
│   ├── net/             # DSH 로컬 제어 브리지(루프백 HTTP/SSE)
│   ├── data/            # 설정, 언어, 프로필, 전적, 기록, 제공자 프리셋
│   └── pages/           # 홈, 새 대국, 대국, 인간-AI, AI-AI, 기록, 설정, 정보
├── tests/               # C++ 테스트
├── tools/               # 개발 도구
└── translations/        # Qt .ts 번역 파일 (7개 언어)
```

## 빌드

### 의존성

- CMake ≥ 3.16
- Qt 6 (≥ 6.2, Widgets 모듈 포함)
- C++17 지원 컴파일러 (GCC / Clang)
- Python 3 (AI 어댑터용)

### 빌드 단계

```bash
# 1. 설정
cmake -S . -B build

# 2. 빌드
cmake --build build -j

# 3. 실행
./build/Weqi
```

또는 한 줄로:

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### 번역

번역 파일은 `translations/`에 있으며 Qt의 `qt_add_translations`를 통해 바이너리에 컴파일됩니다. `tr()` 문자열을 변경한 후 번역을 업데이트하세요:

```bash
# .ts 파일 업데이트 (새 문자열 추출)
lupdate src -ts translations/weqi_<lang>.ts

# .qm 파일 릴리스
lrelease translations/weqi_<lang>.ts
```

## 패키징

`dist/` 스크립트는 소스에서 Weqi를 빌드하고 루트의 `ai_adapter/`를 동기화한 뒤 설치 패키지를 생성합니다. 기존 바이너리를 재사용하려면 `WEQI_BINARY`를 지정하세요.

```
dist/
├── package-deb.sh        # .deb (Linux)
├── package-rpm.sh        # .rpm (Linux, Fedora/RHEL/openSUSE)
├── weqi.spec             # RPM spec
├── package-exe.sh        # .exe 배포 디렉터리 (Windows에서 실행)
├── package-appimage.sh   # .AppImage (Linux, 배포판 무관)
├── weqi.desktop          # AppImage 데스크톱 항목
├── weqi.png              # AppImage 아이콘 (512×512)
└── README.md
```

- **.deb**: `cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**: `cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**: Windows에서 `./package-exe.sh` → `weqi-win/` (`windeployqt` 사용)
- **.AppImage**: `cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage`
- **.tar.gz / Windows zip**: GitHub Actions에서 함께 생성

바이너리는 실행 파일 기준으로 `ai_adapter/main.py`를 찾고, 패키지 설치 시에는 `/usr/share/weqi/ai_adapter/main.py`를 사용합니다.

**GitHub Actions**(`.github/workflows/release.yml`)는 수동 실행 또는 `v*` 태그 푸시 시 모든 산출물을 생성합니다: Linux `.deb`, `.rpm`, `.AppImage`, `-linux-x86_64.tar.gz`, Windows `-win64.zip`. 태그 푸시 시 5개 파일이 GitHub Release에 첨부됩니다.

## 사용 방법

- **기물 선택**: 기기를 왼쪽 클릭하면 합법 수가 표시됩니다.
- **기물 이동**: 목표 칸을 클릭하면 로컬 엔진이 합법성을 검사합니다.
- **되돌리기**: «수 되돌리기» 버튼으로 한 수를 취소합니다.
- **새 게임**: 홈 또는 대국 페이지에서 시작합니다.
- **AI 대전**: 두 AI 제공자를 선택하고 시작 / 일시정지 / 재개 / 정지로 자동 대국을 제어합니다.
- **언어 변경**: «설정 → 언어»에서 7개 언어(또는 «시스템 따르기»)를 선택합니다.
- **DSH 연동**: «설정 → AI Providers»에서 로컬 제어 브리지를 켜거나 `weqi --bridge`로 실행하면 DeepSeek Harness(DSH) 플러그인이 Weqi를 조작할 수 있습니다. 반대로 Weqi의 인간 vs AI에서 «DeepSeek Harness（DSH）»를 선택해 DSH를 대국에 초대할 수도 있습니다.

## AI 모델 추가

«설정 → AI Providers»의 **모델 제공자 선택** 드롭다운에서 제공자를 고르세요(24개 프리셋, 고유 알파벳 배지와 공식 이름: `deepseek`, `qwen`, `openai`, `glm`, `kimi`, `siliconflow`, `gemini`, `grok`, `openrouter`, `groq`, `mistral`, `together`, `fireworks`, 두바오, 첸판, 훈위안, MiniMax, StepFun, Spark, SenseNova, 로컬 Ollama / LM Studio / vLLM, **DeepSeek Harness（DSH）**, **사용자 지정**).

프리셋은 이름·유형·Base URL·추천 모델을 자동으로 채우므로 **API Key**를 입력하고 모델을 선택하기만 하면 됩니다. **사용자 지정**에서는 이름/유형/Base URL을 직접 편집할 수 있고 «모델 가져오기»로 `{baseUrl}/models`에서 전체 모델(페이지네이션 지원)을 드롭다운에 채웁니다.

각 제공자마다 **속도 설정(gpt 모델만)**을 개별적으로 체크해 **최속 / 표준 / 심층**을 고를 수 있습니다(전역이 아닌 해당 제공자에 저장). 최속 모드는 단일 요청, `max_tokens` 제한(추론 모델은 `reasoning_effort=low`), 언어 재시도 생략, 기록 잘라내기로 후반부 시간 초과를 줄입니다.

| 제공자 | Base URL | 모델(예) |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`, `deepseek-reasoner` |
| **Qwen** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`, `qwen-turbo` |
| **Doubao** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`, `gpt-4o` |
| **Gemini** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | DSH 플러그인 `/v1/models`에서 가져옴 |

> **참고:** 모델명과 엔드포인트는 자주 바뀝니다. 중계 서비스는 **사용자 지정 → 모델 가져오기**로 최신 목록을 조회하세요. API Key는 사용자 데이터 디렉터리에만 저장되며 프로젝트에 기록되지 않습니다.

## DSH 연동(DeepSeek Harness)

Weqi와 DSH 플러그인은 루프백을 통해 양방향으로 연결됩니다:

- **Weqi 제어 브리지**(`127.0.0.1:31811`, `--bridge [--bridge-port=N]` 또는 설정 페이지 스위치): 시작 시 사용자 데이터 디렉터리에 `bridge.json`(`port`, `token`, `pid`, `executable`, `protocol`, 권한 0600)을 기록하고 종료 시 삭제합니다. 모든 요청에는 `Authorization: Bearer <token>`이 필요하며 `POST /api/v1/move`는 항상 Weqi의 합법 수 검증을 거칩니다.
  - `GET /api/v1/status`: FEN, 차례, 합법 수, 마지막 수, 기록, 결과, AI 상태, `bridgeOwner`
  - `GET /api/v1/events`: SSE 장기 연결, `status`, `move`(`actor: human|ai|bridge`), `game_over`, `undo`, `reset` 전송
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - DSH 플러그인은 Weqi를 실행해 사용자와 대국하거나 Weqi에 설정된 다른 AI와 대전할 수 있습니다.
- **DSH 제공자**(`http://127.0.0.1:31812/v1`): DSH 플러그인이 `GET /v1/models`와 `POST /v1/chat/completions`(OpenAI 호환, `system` 역할, SSE/JSON, DSH Host의 `llm` 서비스 경유)을 제공합니다. Weqi에서 «DeepSeek Harness（DSH）»를 선택하면 사용자가 DSH를 초대할 수 있습니다.

두 방향은 상호 배타적입니다: DSH가 시작한 대국은 `bridgeOwner=true`이며 Weqi 내장 AI는 `aiSide` 쪽만 담당하고, 사용자가 Weqi에서 DSH를 AI 상대로 고르면 제어 브리지는 개입하지 않습니다.

## 데이터 저장

- **설정과 프로필**: 시스템 사용자 데이터 디렉터리(Linux에서는 조직명과 앱 이름이 모두 `Weqi`이므로 `~/.local/share/Weqi/Weqi/`).
- **AI 제공자 설정**: `config/ai_providers.json`(각 제공자의 `gptSpeed` 포함), 프로젝트에는 저장되지 않습니다.
- **DSH 제어 브리지 자격 증명**: `bridge.json`(0600), 브리지가 활성화된 동안만 존재.
- **대국 기록과 저장 파일**: 사용자 데이터 디렉터리.

## 라이선스

오픈소스. 자세한 내용은 저장소를 참조하세요.
