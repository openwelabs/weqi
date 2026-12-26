#!/usr/bin/env bash
# 打包 Weqi 为 RPM（Linux，Fedora/RHEL/openSUSE 等）。
# 用法: ./package-rpm.sh
# 依赖: rpmbuild
set -euo pipefail

DIST_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$DIST_DIR/.." && pwd)"
cd "$DIST_DIR"

APP="weqi"
VERSION="$(sed -n 's/^[[:space:]]*VERSION[[:space:]]*\([0-9][0-9.]*\).*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -1)"
SPEC="weqi.spec"

# 从源码构建，使用根目录 ai_adapter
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

# 检查 rpmbuild
if ! command -v rpmbuild >/dev/null 2>&1; then
    echo "错误: 未找到 rpmbuild，请先安装 rpm-build 包。" >&2
    exit 1
fi

# 临时工作目录（不污染 ~/rpmbuild）
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/BUILD" "$WORK/RPMS" "$WORK/SRPMS" "$WORK/SPECS" "$WORK/SOURCES"

# 打包源码目录（含二进制与 Python 适配器）
SRC_DIR="$WORK/SOURCES/$APP-$VERSION"
mkdir -p "$SRC_DIR/ai_adapter/providers"
cp "$BIN" "$SRC_DIR/Weqi"
cp "$ADAPTER/main.py" "$SRC_DIR/ai_adapter/main.py"
cp "$ADAPTER/parser.py" "$SRC_DIR/ai_adapter/parser.py"
cp "$ADAPTER/providers/__init__.py" "$SRC_DIR/ai_adapter/providers/__init__.py"
cp "$ADAPTER/providers/openai_compatible.py" "$SRC_DIR/ai_adapter/providers/openai_compatible.py"
cp "$DIST_DIR/weqi.desktop" "$SRC_DIR/weqi.desktop"
cp "$DIST_DIR/weqi.png" "$SRC_DIR/weqi.png"

# 生成 tar.gz 源码包
tar -C "$WORK/SOURCES" -czf "$WORK/SOURCES/$APP-$VERSION.tar.gz" "$APP-$VERSION"

# 复制 spec 并同步版本号（与 CMakeLists.txt 保持一致）
sed "s/^Version:.*/Version:        $VERSION/" "$SPEC" > "$WORK/SPECS/$SPEC"

# 构建 RPM
rpmbuild --define "_topdir $WORK" \
         --define "_builddir $WORK/BUILD" \
         --define "_rpmdir $WORK/RPMS" \
         --define "_srcrpmdir $WORK/SRPMS" \
         --define "_specdir $WORK/SPECS" \
         --define "_sourcedir $WORK/SOURCES" \
         -bb "$WORK/SPECS/$SPEC"

# 复制生成的 RPM 到当前目录（覆盖同名旧包）
rm -f "${APP}-${VERSION}"-*.rpm
find "$WORK/RPMS" -name "*.rpm" -exec cp {} . \;
echo "已生成:"
ls -1 *.rpm 2>/dev/null || true
