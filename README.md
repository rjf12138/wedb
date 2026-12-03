# wedb

当前版本：**v0.3.2**（故障演练与 CI）

一个自用级、LevelDB 风格的 LSM KV 数据库，使用 C++14 实现。  
提供 `libwedb.a` 静态库、公共头文件和示例 CLI。

文档：

- [`doc/api.md`](doc/api.md)：C++ 接口参考
- [`doc/collections.md`](doc/collections.md)：Set / List / Map 辅助模块
- [`doc/troubleshooting.md`](doc/troubleshooting.md)：稳定性与问题排查手册
- [`doc/design.md`](doc/design.md)：项目设计与实现说明
- [`doc/leveldb-tech-summary.md`](doc/leveldb-tech-summary.md)：LevelDB 技术全景总结
- [`doc/leveldb-handbook.tar.gz`](doc/leveldb-handbook.tar.gz)：LevelDB 手册（解压查看）
- [`doc/CHANGELOG.md`](doc/CHANGELOG.md)：版本记录
- [`doc/TODO.md`](doc/TODO.md)：后续事项与优先级
- [`VERSION`](VERSION)：当前版本号（构建/打包脚本读取）

## 特性

- `Put / Get / Delete / Scan / Flush / Compact / Close`
- WAL 预写日志 + 崩溃重放
- MemTable（`ds::SkipList`，data_structure 0.1.2）+ SSTable
- data block / index block / BloomFilter / footer
- `MANIFEST` 文件列表与启动恢复
- 整层合并 compaction，L5 丢弃 tombstone
- 单进程、单写锁、同步 flush/compaction
- `Collections`（Set / List / Map）可选的复合 key 辅助 API
- 公共错误码、MANIFEST 备份、孤儿 SSTable 清理、损坏传播
- 只读诊断工具 `wedb_diag`（info / check / dump-manifest / dump-wal）
- 故障注入、`SIGKILL` 崩溃恢复、随机长跑、备份恢复演练
- parser fuzz、ASAN/UBSAN、CI 脚本
- gtest 单元测试：Entry / Bloom / MemTable / WAL / SSTable / DB / Collections /
  Stability / FaultInjection / Stress
- release 脚本

## 依赖

- C++14、CMake 3.10+
- 通过 pm 管理：`algorithm`、`basic`、`data_structure 0.1.2`、`gtest`

## 构建

```bash
cd /home/ruanjian/workspace/project/wedb

# 新 clone / 清理 extern_inc、lib 后，先安装依赖
pm load .
pm deps install wedb

pm build wedb -r      # 清理后构建
pm -r                 # 增量构建
```

`extern_inc/` 和 `lib/` 是 PM 安装的依赖目录，不提交到仓库。

产物：

```text
output/debug/bin/wedb
output/debug/bin/wedb_diag
output/debug/bin/entry_test
output/debug/bin/bloom_test
output/debug/bin/memtable_test
output/debug/bin/wal_test
output/debug/bin/sstable_test
output/debug/bin/db_test
output/debug/bin/collections_test
output/debug/bin/db_stability_test
output/debug/bin/fault_injection_test
output/debug/bin/stress_test
```

## CLI

```bash
./output/debug/bin/wedb /tmp/wedb_demo put name alice
./output/debug/bin/wedb /tmp/wedb_demo get name
./output/debug/bin/wedb /tmp/wedb_demo scan
./output/debug/bin/wedb /tmp/wedb_demo del name
./output/debug/bin/wedb /tmp/wedb_demo flush
./output/debug/bin/wedb /tmp/wedb_demo compact
```

出问题时先使用只读诊断工具，不要直接用业务程序打开问题库：

```bash
./output/debug/bin/wedb_diag /tmp/wedb_demo info
./output/debug/bin/wedb_diag /tmp/wedb_demo check
./output/debug/bin/wedb_diag /tmp/wedb_demo dump-manifest
./output/debug/bin/wedb_diag /tmp/wedb_demo dump-wal
```

详细排查流程见 [`doc/troubleshooting.md`](doc/troubleshooting.md)。

## 作为库使用

```bash
# 编译并发布库包到 pm 本地仓库
./pack/pack.sh

# 在其他 PM 项目中安装
pm deps add wedb@0.3.2 -p my_app
```

安装后：

- 头文件：`extern_inc/wedb/*.h`（含 `db.h`、`collections.h`、`error.h`）
- 库：`lib/debug/libwedb.a` / `lib/release/libwedb.a`
- 使用时 `#include <wedb/db.h>`，链接库名 `wedb`（PM 会自动处理依赖库）；
- Set / List / Map 使用 `#include <wedb/collections.h>`；
- 错误码常量使用 `#include <wedb/error.h>`。

## C++ API

```cpp
#include <wedb/db.h>

wedb::DB db;
wedb::DBOptions options;   // create_if_missing / sync / write_buffer_size / ...
if (!db.open("/tmp/my_db", options)) {
    // db.last_error_message()
}

db.put("key", "value");
std::string value;
db.get("key", &value);
db.remove("key");

db.scan("", "", [](const std::string &key, const std::string &value) {
    // return false 可以提前结束
    return true;
});

db.flush();
db.compact();
db.close();
```

## Collections（Set / List / Map）

`Collections` 是建立在普通 KV 之上的辅助模块，不修改 LSM 文件格式：

```cpp
#include <wedb/collections.h>

wedb::Collections collections(&db);

collections.set_add("colors", "red");
collections.set_add("colors", "green");
collections.set_contains("colors", "red"); // true

uint64_t index = 0;
collections.list_push_back("tasks", "write code", &index);
std::string task;
collections.list_get("tasks", index, &task);

collections.map_put("user:1", "name", "alice");
std::string name;
collections.map_get("user:1", "name", &name);
```

- Set / Map 扫描顺序是编码顺序（先长度、后字节），不是字典序；
- List 的 index 使用 `be64` 编码，扫描按数字升序，删除会产生空洞；
- `list_push_back` 是“扫描最大 index + 写入 index+1”，不是跨 key 事务；
- `Collections` 不拥有 `DB`，`DB` 必须比它生命周期长；
- 详细编码与错误语义见 [`doc/collections.md`](doc/collections.md)。

## 数据目录与持久化

```text
<db_dir>/
├── MANIFEST       # 行式文本快照
├── MANIFEST.bak   # 最近一次成功提交的镜像备份
├── LOCK           # flock 独占锁
├── LOG-<n>        # 当前 WAL
├── L0/<n>.sst
├── L1/<n>.sst
└── ...
```

写路径：

```text
Put/Delete
  → 追加到 LOG-<n>（WAL）
  → 写入 MemTable
  → MemTable 超过阈值时 flush
      → 写 L0/<n>.sst.tmp
      → fsync + rename 成 L0/<n>.sst
      → 原子更新 MANIFEST
      → 删除旧 WAL
```

说明：

- **不依赖 `system` 库**：`lsm/env.*` 直接封装 POSIX `open/write/pread/fsync/rename/mkdir/flock`。
- **WAL 写入文件**：`Put` 先写 `LOG-<n>`；进程重启会重放 WAL。
- **`sync` 选项**：默认 `sync=false`，依赖 OS page cache；`sync=true` 或 `put(..., true)` 会在每条写后 `fsync`。  
  `sync=false` 时进程崩溃通常可由 page cache 恢复，但机器掉电可能丢最后一段写入。
- **SSTable/Manifest** 写入始终执行 `fsync`，并用临时文件 + `rename` 保证不出现半个文件。
- 每次 MANIFEST 成功提交后会尽力镜像一份 `MANIFEST.bak`；主文件损坏时启动会尝试备份。
- 启动加载 MANIFEST 后会清理未被引用的 `.sst`，并继续清理 `.tmp`。
- SSTable 读取损坏会传播为 `kCorruption`，不再被 Scan/Compaction 静默跳过。
- `close()` 不强制把 MemTable flush 成 SSTable；当前数据已在 WAL 中，下次 `open()` 会重放并 flush。

## 测试

```bash
./output/debug/bin/entry_test
./output/debug/bin/bloom_test
./output/debug/bin/memtable_test
./output/debug/bin/wal_test
./output/debug/bin/sstable_test
./output/debug/bin/db_test
./output/debug/bin/collections_test
./output/debug/bin/db_stability_test
./output/debug/bin/fault_injection_test
./output/debug/bin/stress_test
```

稳定性演练：

```bash
./scripts/sanitize.sh          # ASAN/UBSAN + 全部测试
./scripts/fuzz.sh 5000         # 解析器随机输入 fuzz
./scripts/recovery_drill.sh    # 备份 -> 损坏 -> 检查 -> 恢复
./scripts/ci.sh                # 本地/self-hosted CI 全流程
```

`fault_injection_test` 使用 `WEDB_FAULT_POINT` / `WEDB_FAULT_ACTION`
仅做测试用故障注入；生产环境不要设置这两个变量。

## 发布

```bash
# 生成 dist/wedb-0.3.2-linux-x86_64.tar.gz + .sha256
./scripts/release.sh
```

发布归档包含：

- release 二进制 `wedb`、`wedb_diag`
- `include/wedb/*.h` 公共头文件
- `lib/debug/libwedb.a`、`lib/release/libwedb.a`
- `wedb-0.3.2.pm` 库包（如果本地仓库已生成）
- `README.md` / `CHANGELOG.md` / `TODO.md` / `VERSION`
- `doc/design.md` / `doc/collections.md` / `doc/troubleshooting.md` / `doc/leveldb-tech-summary.md`

仓库内还包含稳定性脚本：`scripts/sanitize.sh`、`scripts/fuzz.sh`、
`scripts/recovery_drill.sh`、`scripts/ci.sh`。

## 目录结构

```text
wedb/
├── include/wedb/  # 公共头文件
├── lsm/           # 存储引擎实现（内部）
├── main/          # CLI 入口
├── tests/         # gtest 测试
├── pack/          # libwedb 打包脚本和 manifest
├── doc/           # 设计、LevelDB 总结、CHANGELOG、TODO、参考资料
├── scripts/       # release / sanitizer 脚本
├── .pmconfig/     # PM 项目配置
├── README.md
└── VERSION        # 构建/打包脚本读取
```

## 限制

- 单进程、单写锁，不支持多进程共享同一个 DB。
- 无 Block Cache / Snapshot / WriteBatch / 压缩。
- 不支持事务、跨 key 原子性和关系型查询。
- 适合自用、工具、离线批处理和小数据量场景；生产级关键数据请使用 LevelDB/RocksDB。
