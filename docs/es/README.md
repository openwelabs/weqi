# Weqi

**Weqi** es una aplicación de ajedrez de escritorio moderna, limpia y de código abierto. Todas las reglas del ajedrez están implementadas en un motor C++ local, con soporte para humano contra humano, humano contra IA, IA contra IA y reproducción de partidas.

> **Lea este documento en su idioma:**
> [English](../../README.md) · [简体中文](../zh-CN/README.md) · [繁體中文](../zh-TW/README.md) · [日本語](../ja/README.md) · [Українська](../uk/README.md) · [한국어](../ko/README.md)

---

## Características

- **Cuatro modos de juego**
  - **Humano contra humano** — dos jugadores en el mismo dispositivo.
  - **Humano contra IA** — juega contra un proveedor de IA de tu elección.
  - **IA contra IA** — dos IAs juegan automáticamente (no cuenta para tus estadísticas).
  - **Reproducción** — revisa tus partidas históricas.
- **Reglas completas del ajedrez** implementadas localmente en C++ (validación de movimientos legales, jaque, jaque mate, ahogado, enroque, captura al paso, promoción, etc.).
- **Perfil de jugador y rating** — sigue tu rating, tu mejor rating y edita tu nombre de jugador.
- **Estadísticas** — partidas jugadas, porcentaje de victorias, victorias, tablas, derrotas, mejor/racha actual de victorias, mejor rating.
- **Historial de partidas** — explora partidas pasadas con fecha, modo, oponente, resultado y cambio de rating.
- **Continuar partida sin terminar** — reanuda una partida en curso en cualquier momento.
- **Proveedores de IA** — añade, edita y elimina proveedores de IA (nombre, tipo, URL base, clave API, modelo). Las claves API se guardan de forma privada en el directorio de datos del usuario del sistema, nunca en el proyecto.
- **Chat de IA** — la IA comenta brevemente su movimiento; el mensaje sigue el idioma de tu interfaz.
- **Internacionalización (i18n)** — 7 idiomas de interfaz: chino simplificado, chino tradicional, inglés, japonés, español, ucraniano y coreano. Cambia de idioma en tiempo de ejecución sin reiniciar.

## Pila tecnológica

- **C++17**
- **Qt 6** (Widgets)
- **CMake**

## Estructura de directorios

```
weqi/
├── CMakeLists.txt
├── README.md
├── ai_adapter/          # Adaptador de IA en Python (detección de idioma, reintento/ajuste)
│   ├── main.py
│   ├── parser.py
│   └── providers/
│       └── openai_compatible.py
├── dist/                # Scripts de empaquetado y recursos de escritorio
├── resources/           # Archivos de recursos Qt
├── scripts/             # Scripts auxiliares
├── src/
│   ├── main.cpp         # Punto de entrada del programa
│   ├── MainWindow.h/.cpp
│   ├── GameController.h/.cpp
│   ├── ChessBoard.h/.cpp
│   ├── ChessPiece.h/.cpp
│   ├── ai/              # Gestor de IA (QProcess <-> adaptador Python)
│   ├── net/             # Puente de control DSH local (HTTP/SSE de bucle)
│   ├── data/            # Ajustes, idioma, perfil, estadísticas, historial, proveedores
│   └── pages/           # Inicio, nueva partida, partida, humano-IA, IA-IA, historial, configuración, acerca de
├── tests/               # Pruebas C++
├── tools/               # Herramientas de desarrollo
└── translations/        # Archivos de traducción Qt .ts (7 idiomas)
```

## Compilación

### Dependencias

- CMake ≥ 3.16
- Qt 6 (≥ 6.2, incluido el módulo Widgets)
- Un compilador compatible con C++17 (GCC / Clang)
- Python 3 (para el adaptador de IA)

### Pasos de compilación

```bash
# 1. Configurar
cmake -S . -B build

# 2. Compilar
cmake --build build -j

# 3. Ejecutar
./build/Weqi
```

O como una sola línea:

```bash
cmake -S . -B build && cmake --build build -j && ./build/Weqi
```

### Traducciones

Los archivos de traducción están en `translations/` y se compilan en el binario mediante `qt_add_translations` de Qt. Después de cambiar las cadenas `tr()`, actualiza las traducciones:

```bash
# Actualizar archivos .ts (extraer nuevas cadenas)
lupdate src -ts translations/weqi_<lang>.ts

# Publicar archivos .qm
lrelease translations/weqi_<lang>.ts
```

## Empaquetado

Los scripts en `dist/` compilan Weqi desde el código, sincronizan `ai_adapter/` de la raíz y generan paquetes. Usa `WEQI_BINARY` para reutilizar un binario existente.

```
dist/
├── package-deb.sh        # .deb (Linux)
├── package-rpm.sh        # .rpm (Linux, Fedora/RHEL/openSUSE)
├── weqi.spec             # Especificación RPM
├── package-exe.sh        # Directorio .exe (Windows, ejecutar en Windows)
├── package-appimage.sh   # .AppImage (Linux, cualquier distro)
├── weqi.desktop          # Entrada de escritorio AppImage
├── weqi.png              # Icono AppImage (512×512)
└── README.md
```

- **.deb**: `cd dist && ./package-deb.sh` → `weqi_2.0.0_amd64.deb`
- **.rpm**: `cd dist && ./package-rpm.sh` → `weqi-2.0.0-1.fc44.x86_64.rpm`
- **.exe**: en Windows ejecuta `./package-exe.sh` → `weqi-win/` (usa `windeployqt`)
- **.AppImage**: `cd dist && ./package-appimage.sh` → `Weqi-2.0.0-x86_64.AppImage` (archivo único)
- **.tar.gz / zip de Windows**: generados por GitHub Actions

El binario busca `ai_adapter/main.py` relativo al ejecutable, o `/usr/share/weqi/ai_adapter/main.py` en instalaciones de paquete.

**GitHub Actions** (`.github/workflows/release.yml`) genera todos los artefactos al ejecutarse manualmente o al enviar una etiqueta `v*`: `.deb`, `.rpm`, `.AppImage`, `-linux-x86_64.tar.gz` y `-win64.zip`. En etiquetas `v*`, los 5 se adjuntan al Release de GitHub.

## Uso

- **Seleccionar pieza**: haz clic izquierdo para resaltar sus movimientos legales.
- **Mover pieza**: haz clic en la casilla destino; el motor local valida el movimiento.
- **Deshacer**: usa el botón «Deshacer».
- **Nueva partida**: desde la página de inicio o de juego.
- **IA vs IA**: elige dos proveedores y controla con Iniciar / Pausar / Reanudar / Detener.
- **Idioma**: Ajustes → Idioma (7 idiomas o «Seguir sistema»).
- **Integración DSH**: activa el puente local en Ajustes → AI Providers o lanza `weqi --bridge` para que un plugin de DeepSeek Harness (DSH) controle Weqi; también puedes elegir «DeepSeek Harness（DSH）» como oponente en Weqi para invitar a DSH.

## Añadir un modelo de IA

Abre **Ajustes → AI Providers** y elige un proveedor en el desplegable **Proveedor de modelo** (24 preajustos con iconos de letras originales y nombres oficiales: `deepseek`, `qwen`, `openai`, `glm`, `kimi`, `siliconflow`, `gemini`, `grok`, `openrouter`, `groq`, `mistral`, `together`, `fireworks`, Doubao, Qianfan, Hunyuan, MiniMax, StepFun, Spark, SenseNova, Ollama / LM Studio / vLLM locales, **DeepSeek Harness（DSH）** y **Personalizado**).

El preajusto rellena nombre, tipo, Base URL y modelos sugeridos: solo introduces tu **API Key** y eliges el modelo. Con **Personalizado** se muestran los campos editables y el botón **Obtener modelos** consulta `{baseUrl}/models` (con paginación) para poblar el desplegable.

Cada proveedor puede activar individualmente **Ajustar velocidad (solo modelos gpt)** con **Rápida / Estándar / Profunda** (se guarda por proveedor, no global). El modo rápido envía una sola petición, limita `max_tokens` (`reasoning_effort=low` en modelos de razonamiento), omite reintentos de idioma y recorta el historial para evitar timeouts al final de la partida.

| Proveedor | Base URL | Modelo (ejemplo) |
| --- | --- | --- |
| **DeepSeek** | `https://api.deepseek.com/v1` | `deepseek-chat`, `deepseek-reasoner` |
| **Qwen** | `https://dashscope.aliyuncs.com/compatible-mode/v1` | `qwen-plus`, `qwen-turbo` |
| **Doubao** | `https://ark.cn-beijing.volces.com/api/v3` | `doubao-1-5-pro-32k-250115` |
| **OpenAI** | `https://api.openai.com/v1` | `gpt-4o-mini`, `gpt-4o` |
| **Gemini** | `https://generativelanguage.googleapis.com/v1beta/openai` | `gemini-2.0-flash` |
| **DeepSeek Harness（DSH）** | `http://127.0.0.1:31812/v1` | obtenido de `/v1/models` del plugin DSH |

> **Nota:** los nombres y endpoints cambian con frecuencia; en relays usa **Personalizado → Obtener modelos**. La API Key solo se guarda en el directorio de datos de usuario, nunca en el proyecto.

## Puente DSH (DeepSeek Harness)

Weqi y el plugin DSH se vinculan en ambos sentidos por loopback:

- **Puente de control de Weqi** (`127.0.0.1:31811`, `--bridge [--bridge-port=N]` o interruptor en Ajustes): al iniciar escribe `bridge.json` (`port`, `token`, `pid`, `executable`, `protocol`, modo 0600) en el directorio de datos y lo elimina al salir. Todas las peticiones requieren `Authorization: Bearer <token>`; `POST /api/v1/move` siempre pasa la validación de movimientos legales.
  - `GET /api/v1/status`: FEN, turno, movimientos legales, último movimiento, historial, resultado, estado de IA y `bridgeOwner`
  - `GET /api/v1/events`: SSE con `status`, `move` (`actor: human|ai|bridge`), `game_over`, `undo`, `reset`
  - `POST /api/v1/move` `{"uci":"e2e4"}` · `POST /api/v1/new-game` `{"aiEnabled":false,"aiSide":"white|black","providerId":"..."}` · `POST /api/v1/undo` · `POST /api/v1/chat` `{"message":"..."}`
  - El plugin DSH puede iniciar Weqi, invitar al usuario o jugar contra otra IA configurada en Weqi.
- **Proveedor DSH** (`http://127.0.0.1:31812/v1`): el plugin sirve `GET /v1/models` y `POST /v1/chat/completions` (OpenAI-compatible, rol `system`, SSE o JSON, vía servicio `llm` del Host DSH). Al elegir «DeepSeek Harness（DSH）» en Weqi, el usuario invita a DSH a jugar.

Los dos sentidos son mutuamente excluyentes: una partida iniciada por DSH fija `bridgeOwner=true` (la IA interna de Weqi solo controla `aiSide`); si el usuario elige DSH como oponente en Weqi, el puente de control no toma el mando.

## Almacenamiento de datos

- **Ajustes y perfil**: directorio de datos del usuario (en Linux, tanto la organización como la aplicación se llaman `Weqi`: `~/.local/share/Weqi/Weqi/`).
- **Configuración de proveedores**: `config/ai_providers.json`, con `gptSpeed` por proveedor; nunca en el proyecto.
- **Credenciales del puente DSH**: `bridge.json` (0600), solo mientras el puente está activo.
- **Historial y partidas guardadas**: directorio de datos del usuario.

## Licencia

Código abierto. Consulta el repositorio para más detalles.
