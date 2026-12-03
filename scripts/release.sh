#!/bin/bash
# 构建 release 二进制并生成可分发归档。
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

VERSION="$(tr -d '[:space:]' < VERSION)"
ARCH="$(uname -m)"
PKG_NAME="wedb-${VERSION}-linux-${ARCH}"
DIST_DIR="$ROOT/dist"
PKG_DIR="$DIST_DIR/$PKG_NAME"

echo "==> building wedb ${VERSION} (release)"
MAKEFLAGS="${MAKEFLAGS:--j2}" pm build wedb -t release -r

if [ ! -x "$ROOT/output/release/bin/wedb" ]; then
    echo "release binary not found: $ROOT/output/release/bin/wedb" >&2
    exit 1
fi
if [ ! -x "$ROOT/output/release/bin/wedb_diag" ]; then
    echo "release diagnostic binary not found: $ROOT/output/release/bin/wedb_diag" >&2
    exit 1
fi

echo "==> building library package"
"$ROOT/pack/pack.sh" -f

echo "==> packaging $PKG_NAME"
rm -rf "$PKG_DIR"
mkdir -p "$PKG_DIR/doc" "$PKG_DIR/include" "$PKG_DIR/lib/debug" "$PKG_DIR/lib/release"
cp "$ROOT/output/release/bin/wedb" "$PKG_DIR/"
cp "$ROOT/output/release/bin/wedb_diag" "$PKG_DIR/"
mkdir -p "$PKG_DIR/include/wedb"
cp "$ROOT"/pack/build/wedb/include/*.h "$PKG_DIR/include/wedb/"
cp "$ROOT/pack/build/wedb/lib/debug/libwedb.a" "$PKG_DIR/lib/debug/"
cp "$ROOT/pack/build/wedb/lib/release/libwedb.a" "$PKG_DIR/lib/release/"
cp "$ROOT/README.md" "$ROOT/doc/CHANGELOG.md" "$ROOT/doc/TODO.md" "$ROOT/VERSION" "$PKG_DIR/"
cp "$ROOT/doc/api.md" "$ROOT/doc/design.md" "$ROOT/doc/collections.md" \
   "$ROOT/doc/troubleshooting.md" "$ROOT/doc/leveldb-tech-summary.md" "$PKG_DIR/doc/"
if [ -f "$HOME/.project_manager/repo/wedb-${VERSION}.pm" ]; then
    cp "$HOME/.project_manager/repo/wedb-${VERSION}.pm" "$PKG_DIR/"
fi

ARCHIVE="$DIST_DIR/${PKG_NAME}.tar.gz"
rm -f "$ARCHIVE" "$ARCHIVE.sha256"
tar -C "$DIST_DIR" -czf "$ARCHIVE" "$PKG_NAME"
( cd "$DIST_DIR" && sha256sum "$(basename "$ARCHIVE")" > "$(basename "$ARCHIVE").sha256" )

echo "==> done"
echo "archive:  $ARCHIVE"
echo "checksum: $ARCHIVE.sha256"
