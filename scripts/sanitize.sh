#!/bin/bash
# 构建并运行全部 gtest：ASAN + UBSAN。
#
# 用法:
#   ./scripts/sanitize.sh
#   CXX=clang++ ./scripts/sanitize.sh
#
# 产物在 /tmp/wedb_sanitize，不修改 output/ 或 build/。
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${TMPDIR:-/tmp}/wedb_sanitize"
CXX="${CXX:-g++}"
SAN_FLAGS=(
    -std=c++14
    -g
    -O1
    -fno-omit-frame-pointer
    -fsanitize=address,undefined
    -pthread
    -I"$ROOT/include"
    -I"$ROOT/lsm"
    -I"$ROOT/extern_inc"
)

if [ ! -f "$ROOT/lib/debug/libgtest.a" ]; then
    echo "missing $ROOT/lib/debug/libgtest.a; run: pm deps install wedb" >&2
    exit 1
fi

echo "==> work dir: $WORK"
rm -rf "$WORK"
mkdir -p "$WORK/obj" "$WORK/bin"

echo "==> building instrumented lsm library"
OBJ_FILES=()
for src in "$ROOT"/lsm/*.cc; do
    base="$(basename "$src" .cc)"
    obj="$WORK/obj/$base.o"
    "$CXX" "${SAN_FLAGS[@]}" -c "$src" -o "$obj"
    OBJ_FILES+=("$obj")
done
ar rcs "$WORK/libwedb_sanitize.a" "${OBJ_FILES[@]}"

echo "==> building tests"
for test_src in "$ROOT"/tests/*_test.cc; do
    name="$(basename "$test_src" .cc)"
    "$CXX" "${SAN_FLAGS[@]}" "$test_src" "$WORK/libwedb_sanitize.a" \
        -L"$ROOT/lib/debug" -lalgorithm -lbasic -lgtest \
        -o "$WORK/bin/$name"
done

echo "==> running tests"
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1:abort_on_error=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}"
for test in "$WORK"/bin/*; do
    echo "===== $(basename "$test") ====="
    "$test"
done

echo "==> sanitizer run passed"
