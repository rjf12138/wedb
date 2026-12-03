#!/bin/bash
# 将 wedb 编译成静态库并发布到本地 PM 仓库。
#
# 用法:
#   ./pack.sh          # 编译 debug/release 两套 libwedb.a 并发布
#   ./pack.sh -f       # 同名同版本已存在时强制覆盖
#
# 产物:
#   ~/.project_manager/repo/wedb-<version>.pm
#
# 包结构:
#   wedb/
#   ├── manifest.json
#   ├── include/wedb/*.h
#   └── lib/
#       ├── debug/libwedb.a
#       └── release/libwedb.a
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PKG_NAME="wedb"
PKG_VERSION="$(tr -d '[:space:]' < "$ROOT/VERSION")"
WORK_DIR="$ROOT/pack/build"
PKG_DIR="$WORK_DIR/$PKG_NAME"

FORCE_FLAG=""
if [ "$1" = "-f" ]; then
    FORCE_FLAG="-f"
fi

SOURCES=()
while IFS= read -r src; do
    SOURCES+=("$src")
done < <(find "$ROOT/lsm" -maxdepth 1 -name '*.cc' | sort)

if [ "${#SOURCES[@]}" -eq 0 ]; then
    echo "no lsm sources found" >&2
    exit 1
fi

echo "==> 清理旧的打包产物"
rm -rf "$WORK_DIR"
mkdir -p "$PKG_DIR/include" "$PKG_DIR/lib/debug" "$PKG_DIR/lib/release"

build_lib() {
    local mode="$1"
    local flags="$2"
    local obj_dir="$WORK_DIR/obj_$mode"
    mkdir -p "$obj_dir"

    echo "==> 编译 $mode 静态库 (flags: $flags)"
    for src in "${SOURCES[@]}"; do
        local base
        base="$(basename "$src" .cc)"
        g++ -std=c++14 $flags \
            -I"$ROOT/include" -I"$ROOT/lsm" -I"$ROOT/extern_inc" \
            -c "$src" -o "$obj_dir/$base.o"
    done
    ar rcs "$PKG_DIR/lib/$mode/lib$PKG_NAME.a" "$obj_dir"/*.o
    echo "    -> $PKG_DIR/lib/$mode/lib$PKG_NAME.a"
}

build_lib debug "-g -O0 -DDEBUG"
build_lib release "-O2 -DNDEBUG"

echo "==> 拷贝公共头文件与 manifest"
# PM 会把包内 include/ 的内容平铺到 extern_inc/<pkg>/，
# 因此这里直接放 *.h，安装后就是 extern_inc/wedb/db.h。
cp "$ROOT"/include/wedb/*.h "$PKG_DIR/include/"
cp "$ROOT/pack/manifest.json" "$PKG_DIR/"

echo "==> 打包并发布到本地仓库"
pm pkg create "$PKG_DIR" $FORCE_FLAG

echo "==> 完成, 仓库内容:"
pm pkg list | grep -E "$PKG_NAME|name" || true
