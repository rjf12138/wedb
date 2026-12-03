#!/bin/bash
# 备份 -> 损坏 -> 只读检查 -> 恢复的完整演练。
# 不会修改真实业务库；所有操作都在临时目录中。
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BIN="${WEDB_BIN:-$ROOT/output/debug/bin/wedb}"
DIAG="${WEDB_DIAG:-$ROOT/output/debug/bin/wedb_diag}"
TMP="$(mktemp -d "${TMPDIR:-/tmp}/wedb_recovery_drill.XXXXXX")"
DB="$TMP/db"
BACKUP="$TMP/backup"
RESTORED="$TMP/restored"
RESTORED2="$TMP/restored2"
CORRUPT="$TMP/corrupt_sst"

cleanup() {
    rm -rf "$TMP"
}
trap cleanup EXIT

if [ ! -x "$BIN" ] || [ ! -x "$DIAG" ]; then
    echo "missing binaries: $BIN or $DIAG" >&2
    exit 1
fi

echo "==> create database"
for i in $(seq 1 20); do
    "$BIN" "$DB" put "key-$i" "value-$i" >/dev/null
done
"$BIN" "$DB" flush >/dev/null

echo "==> backup while database is closed"
cp -a "$DB" "$BACKUP"
"$DIAG" "$BACKUP" check >/dev/null

echo "==> corrupt main MANIFEST and verify read-only check uses backup"
printf 'broken manifest\n' > "$DB/MANIFEST"
CHECK_LOG="$TMP/check_backup.log"
if ! "$DIAG" "$DB" check > "$CHECK_LOG" 2>&1; then
    echo "diagnostic check failed unexpectedly" >&2
    cat "$CHECK_LOG" >&2
    exit 1
fi
if ! grep -q 'using MANIFEST.bak' "$CHECK_LOG"; then
    echo "expected MANIFEST.bak fallback was not reported" >&2
    cat "$CHECK_LOG" >&2
    exit 1
fi
echo "    fallback detected"

echo "==> restore from backup into a new directory"
cp -a "$BACKUP" "$RESTORED"
"$DIAG" "$RESTORED" check >/dev/null
[ "$("$BIN" "$RESTORED" get key-7)" = "value-7" ]

echo "==> simulate a truncated SSTable"
cp -a "$BACKUP" "$CORRUPT"
SST="$(find "$CORRUPT" -name '*.sst' | sort | head -n 1)"
if [ -z "$SST" ]; then
    echo "no SSTable found for corruption drill" >&2
    exit 1
fi
truncate -s -1 "$SST"
if "$DIAG" "$CORRUPT" check >/dev/null 2>&1; then
    echo "truncated SSTable was not detected" >&2
    exit 1
fi

echo "==> restore again and verify"
cp -a "$BACKUP" "$RESTORED2"
"$DIAG" "$RESTORED2" check >/dev/null
[ "$("$BIN" "$RESTORED2" get key-7)" = "value-7" ]

echo "==> recovery drill passed"
