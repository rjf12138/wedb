#!/bin/bash
# 本地/self-hosted CI 入口：构建、全部 gtest、sanitizer、parser fuzz、恢复演练。
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if ! command -v pm >/dev/null 2>&1; then
    echo "pm is required for CI; install project_manager and its package repository first" >&2
    exit 1
fi

echo "==> install dependencies"
pm load .
pm deps install wedb

echo "==> debug build"
pm build wedb -r

echo "==> tests"
for test in entry_test bloom_test memtable_test wal_test sstable_test db_test \
            collections_test db_stability_test fault_injection_test stress_test; do
    echo "----- $test -----"
    "./output/debug/bin/$test"
done

echo "==> sanitizer"
./scripts/sanitize.sh

echo "==> parser fuzz"
./scripts/fuzz.sh "${FUZZ_ITERATIONS:-5000}"

echo "==> recovery drill"
./scripts/recovery_drill.sh

echo "==> CI passed"
