#!/usr/bin/env bash
# 打包 Weqi 为 Windows .exe 分发目录（需在 Windows 上运行）。
# 用法: ./package-exe.sh
# 依赖: windeployqt（随 Qt 安装）、Python 3
set -euo pipefail

DIST_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$DIST_DIR/.." && pwd)"
cd "$DIST_DIR"

APP="Weqi"
OUT="weqi-win"

# 从源码构建（Windows 上 CMake 产物为 Weqi.exe），使用根目录 ai_adapter
BUILD_DIR="${WEQI_BUILD_DIR:-$ROOT_DIR/build}"
if [ -n "${WEQI_BINARY:-}" ]; then
    BIN="$WEQI_BINARY"
else
    cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD_DIR" -j
    BIN="$BUILD_DIR/Weqi.exe"
    [ -f "$BIN" ] || BIN="$BUILD_DIR/Weqi"
fi
[ -f "$BIN" ] || { echo "错误: 找不到编译产物 $BIN" >&2; exit 1; }
ADAPTER="$ROOT_DIR/ai_adapter"

# 清理旧的输出目录
rm -rf "$OUT"
mkdir -p "$OUT/ai_adapter/providers"

# 复制二进制与 Python 适配器
cp "$BIN" "$OUT/$APP.exe"
cp "$ADAPTER/main.py" "$OUT/ai_adapter/main.py"
cp "$ADAPTER/parser.py" "$OUT/ai_adapter/parser.py"
cp "$ADAPTER/providers/__init__.py" "$OUT/ai_adapter/providers/__init__.py"
cp "$ADAPTER/providers/openai_compatible.py" "$OUT/ai_adapter/providers/openai_compatible.py"

# 用 windeployqt 收集 Qt 运行库（DLL、插件、翻译等）
# 若 windeployqt 不在 PATH，请指定完整路径，例如：
#   WINDEPLOYQT="/c/Qt/6.11.1/mingw_64/bin/windeployqt.exe"
WINDEPLOYQT="${WINDEPLOYQT:-windeployqt}"
"$WINDEPLOYQT" --no-translations --no-system-d3d-compiler --no-opengl-sw \
    --dir "$OUT" "$OUT/$APP.exe"

echo "已生成分发目录: $OUT/"
echo "可直接分发，或用 Inno Setup / NSIS 进一步打成安装包。"
