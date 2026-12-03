#!/bin/bash
# 解析器随机输入 fuzz（g++ + ASAN/UBSAN 独立驱动）。
#
# 用法:
#   ./scripts/fuzz.sh            # 5000 个随机输入
#   ./scripts/fuzz.sh 20000      # 指定数量
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${TMPDIR:-/tmp}/wedb_fuzz"
CXX="${CXX:-g++}"
ITERATIONS="${1:-5000}"
FLAGS=(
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

if [ ! -f "$ROOT/lib/debug/libbasic.a" ]; then
    echo "missing $ROOT/lib/debug/libbasic.a; run: pm deps install wedb" >&2
    exit 1
fi

echo "==> building parser fuzz driver"
rm -rf "$WORK"
mkdir -p "$WORK"
"$CXX" "${FLAGS[@]}" \
    "$ROOT/tests/fuzz/parser_fuzz.cc" \
    "$ROOT"/lsm/*.cc \
    -L"$ROOT/lib/debug" -lalgorithm -lbasic \
    -o "$WORK/parser_fuzz"

echo "==> running $ITERATIONS inputs"
export ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1:abort_on_error=1}"
export UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1}"
"$WORK/parser_fuzz" "$ITERATIONS"

echo "==> fuzz run passed"
