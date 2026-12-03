# wedb 稳定性与问题排查手册

> 适用版本：v0.3.2  
> 原则：先备份现场，再做只读检查；不要在没有备份的情况下手工删除或修改文件。

## 1. 当前保证与边界

- 单进程打开一个 DB 目录，`LOCK` 是 `flock` 独占锁；
- 写路径是 WAL + MemTable，MemTable 达到阈值后同步 flush 成 L0 SSTable；
- compaction 当前是整层合并，同步执行；
- `sync=false` 时进程崩溃通常可由 WAL 恢复，掉电可能丢失 WAL 尾部；
- 不支持多进程共享、Snapshot、WriteBatch、后台 compaction。

## 2. 先看错误码

公共头文件：`include/wedb/error.h`

| 值 | 名称 | 常见原因 |
|---:|---|---|
| 0 | `kOK` | 成功 |
| 200 | `kIO` | 目录/文件权限、磁盘满、fsync/rename 失败 |
| 201 | `kCorruption` | MANIFEST/WAL/SSTable 格式或 CRC 错误 |
| 202 | `kNotFound` | key 不存在（不是内部故障） |
| 203 | `kInvalidArgument` | 空 key、超长 key/value、空 callback |
| 204 | `kLocked` | 另一个进程仍持有 DB 的 `LOCK` |
| 205 | `kUnsupported` | 未知格式版本 |
| 206 | `kAlreadyExists` | 重复打开或 `error_if_exists=true` |
| 207 | `kInternal` | 内部状态错误，优先带日志/ASAN 复现 |

`last_error_message()` 会尽量包含路径、文件编号和 errno。典型格式：

```text
open wal failed: /db/LOG-7 (errno=13: Permission denied)
```

## 3. 只读诊断工具

发布包里包含 `wedb_diag`（源码 `main/wedb_diag.cc`）。它**不调用** `DB::open()`，
因此不会重放 WAL、清理临时文件或修改 MANIFEST。

```bash
wedb_diag <db_dir> info
wedb_diag <db_dir> check
wedb_diag <db_dir> dump-manifest
wedb_diag <db_dir> dump-wal [log_number]
```

### 3.1 info

查看：

- MANIFEST 是否存在，是否使用了 `.bak`；
- `last_sequence`、`next_file_number`、`log_number`；
- 每层文件数、总字节数、每个 SSTable 的编号/大小/key range；
- WAL 文件列表；
- LOCK 文件是否存在。

### 3.2 check

只读校验：

- MANIFEST 语法和文件引用；
- 每个 SSTable 是否存在、大小是否和 MANIFEST 一致；
- footer/index/data block 校验、key 顺序；
- WAL 能否完整解析，是否有 torn tail；
- 孤儿 `.sst` 和残留 `.tmp`。

输出中的 `[FAIL]` 表示需要处理的错误，`[WARN]` 表示需要关注但可能可恢复的情况。
`check` 不会自动修复任何东西。

### 3.3 dump-manifest / dump-wal

- `dump-manifest`：直接输出行式文本 MANIFEST；
- `dump-wal`：输出 WAL 的 seq、PUT/DEL、key 十六进制、value 长度和预览；
- 二进制 key（例如 Collections 的 key）请以十六进制为准。

## 4. 数据目录怎么看

```text
<db_dir>/
├── MANIFEST          # 当前版本的文件列表和 last_sequence
├── MANIFEST.bak      # 最近一次成功提交的镜像备份
├── LOCK              # flock 独占锁，进程退出后文件本身可能仍存在
├── LOG-<n>           # 当前 WAL，可能含尚未 flush 的最新数据
├── L0/<n>.sst        # 已落盘数据，不可变
├── L1/<n>.sst
└── ...
```

注意：

- `LOCK` 文件存在不代表锁被占用；要看是否还有进程持有 flock；
- `LOG-<n>` 是二进制格式，不要用编辑器改动；
- `.sst` 是不可变文件，不要手工改名或覆盖；
- `.tmp` 是未完成写入的临时文件，启动时会清理；
- `MANIFEST.bak` 是“最近一次提交的镜像”，不是任意历史版本快照。

## 5. 排查流程

### 第 1 步：停止写入、保留现场

1. 先尝试正常停止应用；
2. 如果进程卡住，使用 `gdb -p <pid>` 取线程堆栈，不要直接删除 DB；
3. 备份整个目录：

```bash
cp -a <db_dir> <db_dir>.backup.$(date +%Y%m%d%H%M%S)
```

4. 记录：程序版本、`DBOptions`、完整操作、`last_error_code()`、
   `last_error_message()`、发生时间。

### 第 2 步：只读检查

```bash
wedb_diag <db_dir> check
wedb_diag <db_dir> info
```

不要先运行会打开 DB 的业务程序，因为正常 `open()` 会重放 WAL、清理临时文件，
可能改变现场。

### 第 3 步：按现象分流

| 现象 | 优先检查 |
|---|---|
| `kLocked` | `lsof +D <db_dir>`，确认是否有进程仍持有 LOCK |
| `kIO` | 磁盘空间、权限、`dmesg`、文件系统错误；看消息里的 errno |
| `kCorruption` | `check` 定位具体 SST/WAL；保留原文件，先恢复备份 |
| 数据比预期少 | 是否 `sync=false` 掉电、WAL 尾部是否 torn、是否执行过删除 |
| `kInvalidArgument` | key 是否为空/超过 65535，value 是否超过 16MB-1 |
| `kInternal` | 代码路径问题，使用 ASAN/gdb 复现，附完整操作 |

### 第 4 步：常见系统级命令

```bash
# 谁占用了 DB
lsof +D <db_dir>

# 观察文件/fsync/rename 失败
strace -f -e trace=file,fsync,rename ./your_app

# 内核/磁盘错误
dmesg | tail -n 100

# 卡死时取堆栈（需要 gdb）
gdb -p <pid> -batch -ex 'thread apply all bt'
```

### 第 5 步：在副本上复现

- 复制 `<db_dir>.backup.*` 和同版本二进制；
- 使用相同的 `DBOptions`；
- 尽量缩小数据量；
- 记录最小复现步骤；
- 修复后把这个场景补成 gtest 回归测试。

## 6. MANIFEST 损坏时

启动流程会先尝试主 `MANIFEST`，失败后尝试 `MANIFEST.bak`。如果二者都无效，
`open()` 返回 `kCorruption`，不会自动猜测或重建文件列表。

使用 `MANIFEST.bak` 打开时，启动会暂时跳过孤儿 SSTable 清理，避免删除备份
未引用、但可能仍包含有效数据的文件；确认恢复完成后再让正常启动清理。

处理原则：

1. 保留 `MANIFEST`、`MANIFEST.bak` 和所有 SSTable；
2. 用 `check`/`dump-manifest` 确认哪个文件可用；
3. 优先从完整备份恢复，而不是手工编辑 MANIFEST；
4. 如果确实要使用旧备份，先复制到独立目录验证，确认能打开并扫描后再替换。

## 7. 孤儿 SSTable 和临时文件

- 正常启动在 MANIFEST 加载成功后，会删除各层中未被 MANIFEST 引用的 `.sst`；
- `.tmp` 在启动时清理；
- `check` 发现孤儿文件只报告，不删除；
- 如果孤儿文件出现在 `check` 中，先确认它是否属于一次未完成但可能包含数据的写入，
  再决定是否让正常启动清理。

## 8. Sanitizer、fuzz、故障演练与 CI

```bash
./scripts/sanitize.sh          # ASAN/UBSAN + 全部测试
./scripts/fuzz.sh 5000         # 5 类解析器随机输入
./scripts/recovery_drill.sh    # 备份 -> 损坏 -> 检查 -> 恢复
./scripts/ci.sh                # 本地/self-hosted 全流程
```

- `sanitize.sh` 用 ASAN + UBSAN 编译 `lsm/` 和全部测试；
- `fuzz.sh` 覆盖 Entry / Block / MANIFEST / WAL / SSTable 解析器；
- `recovery_drill.sh` 会实际制造 MANIFEST 损坏和 SSTable 截断，验证只读检查与备份恢复；
- CI 使用 self-hosted runner，因为项目依赖 `pm` 安装的本地/私有包。

### 测试专用故障注入

故障注入仅用于测试，生产环境不要设置：

```bash
WEDB_FAULT_POINT=wal_append_before WEDB_FAULT_ACTION=error
WEDB_FAULT_POINT=manifest_commit_after WEDB_FAULT_ACTION=kill9
```

故障点包括 WAL append、SSTable rename、MANIFEST commit、compaction commit 的前后。
`fault_injection_test` 使用子进程验证 `SIGKILL` 后重新打开的数据一致性。

## 9. 当前不提供的自动能力

- 不自动 repair 损坏的 SSTable；
- 不自动猜测 MANIFEST；
- 不提供 Snapshot/回滚到任意时间点；
- 不做跨 key 原子恢复；
- 不做 per-key 日志（避免性能和磁盘开销）。

这些能力如果需要，应作为独立工具和设计评审后再加，不应在故障现场临时代码实现。
