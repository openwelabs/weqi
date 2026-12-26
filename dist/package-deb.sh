#!/usr/bin/env bash
# 打包 Weqi 为 .deb（Linux）。
# 用法: ./package-deb.sh
# 依赖: dpkg-deb, fakeroot（可选）
set -euo pipefail

DIST_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$DIST_DIR/.." && pwd)"
cd "$DIST_DIR"

APP="weqi"
VERSION="$(sed -n 's/^[[:space:]]*VERSION[[:space:]]*\([0-9][0-9.]*\).*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -1)"
ARCH="amd64"

# 从源码构建，使用根目录 ai_adapter，避免打包过期副本
BUILD_DIR="${WEQI_BUILD_DIR:-$ROOT_DIR/build}"
if [ -n "${WEQI_BINARY:-}" ]; then
    BIN="$WEQI_BINARY"
else
    cmake -S "$ROOT_DIR" -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
    cmake --build "$BUILD_DIR" -j
    BIN="$BUILD_DIR/Weqi"
fi
[ -f "$BIN" ] || { echo "错误: 找不到编译产物 $BIN" >&2; exit 1; }
ADAPTER="$ROOT_DIR/ai_adapter"
PKG="${APP}_${VERSION}_${ARCH}.deb"

# 临时打包目录
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

# 目录结构
mkdir -p "$STAGE/DEBIAN"
mkdir -p "$STAGE/usr/bin"
mkdir -p "$STAGE/usr/share/$APP/ai_adapter/providers"
mkdir -p "$STAGE/usr/share/applications"
mkdir -p "$STAGE/usr/share/icons/hicolor/512x512/apps"

# 控制文件
cat > "$STAGE/DEBIAN/control" <<EOF
Package: $APP
Version: $VERSION
Section: games
Priority: optional
Architecture: $ARCH
Depends: libqt6widgets6 (>= 6.2), libqt6gui6, libqt6core6, libqt6network6, python3
Maintainer: Weqi Developers <liuhuiquan12022@outlook.com>
Description: A modern open-source desktop chess application
 Weqi is a modern, clean open-source desktop chess application.
 All chess rules are implemented in a local C++ engine, with support
 for human vs human, human vs AI, AI vs AI, and game replay.
Homepage: https://github.com/openwelabs/weqi
EOF

# 安装文件
install -m 0755 "$BIN" "$STAGE/usr/bin/$APP"
install -m 0644 "$ADAPTER/main.py" "$STAGE/usr/share/$APP/ai_adapter/main.py"
install -m 0644 "$ADAPTER/parser.py" "$STAGE/usr/share/$APP/ai_adapter/parser.py"
install -m 0644 "$ADAPTER/providers/__init__.py" "$STAGE/usr/share/$APP/ai_adapter/providers/__init__.py"
install -m 0644 "$ADAPTER/providers/openai_compatible.py" "$STAGE/usr/share/$APP/ai_adapter/providers/openai_compatible.py"
install -m 0644 "$DIST_DIR/weqi.desktop" "$STAGE/usr/share/applications/weqi.desktop"
install -m 0644 "$DIST_DIR/weqi.png" "$STAGE/usr/share/icons/hicolor/512x512/apps/weqi.png"

# 打包
dpkg-deb --build --root-owner-group "$STAGE" "$PKG"
echo "已生成: $PKG"
