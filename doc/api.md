# wedb C++ API 参考（v0.3.2）

> 公共头文件：`include/wedb/db.h`、`include/wedb/options.h`、`include/wedb/collections.h`、`include/wedb/error.h`、`include/wedb/export.h`  
> 当前版本：v0.3.2  
> 目标：自用级、嵌入式、单进程 LSM KV；不是 LevelDB 的全功能兼容实现。

## 1. 安装与链接

### 1.1 PM 项目（推荐）

```bash
./pack/pack.sh
pm deps add wedb@0.3.2 -p my_app
```

安装后：

```text
extern_inc/wedb/db.h
extern_inc/wedb/options.h
extern_inc/wedb/collections.h
extern_inc/wedb/error.h
extern_inc/wedb/export.h
lib/debug/libwedb.a
lib/release/libwedb.a
```

代码中：

```cpp
#include <wedb/db.h>
```

PM 会自动处理 `wedb` 的依赖库（`algorithm`、`basic`、`data_structure`）。

### 1.2 手动链接

需要：

```text
-I include  或  -I extern_inc（包含 wedb/ 头文件）
-L lib/debug 或 lib/release
-lwedb -lalgorithm -lbasic -lpthread
```

### 1.3 要求

- C++14 或更高；
- Linux（当前实现使用 POSIX 文件 API）；
- 单进程打开同一个 DB。

## 2. 快速示例

```cpp
#include <wedb/db.h>

#include <iostream>

int main()
{
    wedb::DB db;
    wedb::DBOptions options;
    options.create_if_missing = true;

    if (!db.open("/tmp/wedb_demo", options)) {
        std::cerr << "open failed: " << db.last_error_message() << std::endl;
        return 1;
    }

    db.put("name", "alice");
    db.put("city", "beijing");

    std::string value;
    if (db.get("name", &value)) {
        std::cout << value << std::endl; // alice
    }

    db.scan("", "", [](const std::string &key, const std::string &value) {
        std::cout << key << "=" << value << std::endl;
        return true; // false 可以提前结束
    });

    db.remove("name");

    db.flush();
    db.compact();
    db.close();
    return 0;
}
```

## 3. 生命周期

```cpp
wedb::DB db;

// open 之前不可读写
bool ok = db.open(path, options);

// open 成功后可以 Put/Get/Delete/Scan
// ...

db.close(); // 释放 LOCK、WAL、TableReader；析构也会自动 close
```

- `DB` 不可拷贝，也不可移动；
- 同一个 DB 目录**同一时间只允许一个进程打开**（`LOCK` 文件）；
- `open()` 失败后应检查 `last_error_code()` / `last_error_message()`；
- `close()` 可以重复调用；
- `close()` 不会强制把 MemTable flush 成 SSTable；未 flush 数据已在 WAL 中，下次 `open()` 会重放。

## 4. DBOptions

```cpp
struct DBOptions {
    bool create_if_missing;
    bool error_if_exists;
    bool sync;
    std::size_t write_buffer_size;
    std::size_t block_size;
    std::uint32_t bits_per_key;
    std::size_t compaction_trigger;
    int num_levels;
};
```

| 字段 | 默认值 | 说明 |
|---|---:|---|
| `create_if_missing` | `true` | 目录不存在时创建 |
| `error_if_exists` | `false` | 已存在 DB 时是否返回 `AlreadyExists` |
| `sync` | `false` | 全局默认写同步策略；单次 `put/remove` 的 `sync` 参数可覆盖 |
| `write_buffer_size` | 5 MB | MemTable 达到该近似内存后 flush |
| `block_size` | 4096 | SSTable data block 目标大小 |
| `bits_per_key` | 10 | BloomFilter 每个 key 的 bit 数 |
| `compaction_trigger` | 4 | 某层文件数达到该值触发整层合并（最小 2） |
| `num_levels` | 6 | 磁盘层数（L0..L5，最小 1） |

> `DBOptions` 只在 `open()` 时读取；打开后修改结构体不会影响已打开的 DB 实例。

## 5. DB 接口

### 5.1 open

```cpp
bool open(const std::string &path,
          const DBOptions &options = DBOptions());
```

- 创建一个嵌入式 DB 实例并打开 `path` 目录。
- 成功返回 `true`；失败返回 `false`，并设置错误码/消息。
- 失败后 DB 对象可以再次 `open()`。
- 可能的错误：

| 错误码 | 场景 |
|---|---|
| `InvalidArgument`（203） | 空路径 |
| `AlreadyExists`（206） | DB 已经打开；或 `error_if_exists=true` 且 DB 已存在 |
| `IO`（200） | 创建目录、打开 LOCK/WAL/MANIFEST 失败 |
| `Locked`（204） | 另一个进程已经持有该 DB 的 LOCK |
| `NotFound`（202） | 没有 MANIFEST 且 `create_if_missing=false` |
| `Corruption`（201） | MANIFEST/ SSTable/ WAL 损坏 |

### 5.2 close / is_open

```cpp
bool close(void);
bool is_open(void) const;
```

- `close()` 释放 LOCK、关闭 WAL 和 SSTable 句柄；
- 可重复调用；
- 关闭后 `is_open()` 返回 `false`；
- 关闭后仍可再次 `open()`。

### 5.3 put

```cpp
bool put(const std::string &key,
         const std::string &value,
         bool sync = false);
```

- 写入或覆盖一个 key；
- 返回 `true` 表示 WAL + MemTable 写入成功；
- `sync=true` 时该次写后 `fsync` WAL；否则使用 `DBOptions::sync`；
- 空 key、key > 65535 字节、value > 16MB-1 返回 `InvalidArgument`；
- WAL 写入失败返回 `IO`；
- 如果写入触发 flush/compaction，失败会返回对应的 `IO`/`Corruption`/`Internal`。

> `put` 返回 `true` 不代表数据已经完全进入 SSTable；它表示 WAL/MemTable 已接受，崩溃后可通过 WAL 恢复。

### 5.4 get

```cpp
bool get(const std::string &key, std::string *value);
```

- 查找 key 的最新可见版本；
- 找到返回 `true`，`*value` 为值；
- key 不存在或已删除：返回 `false`，错误码 `NotFound`（202）；
- 空 key/`value == nullptr`：`InvalidArgument`；
- 读到损坏 SSTable block：`Corruption`；
- 命中 MemTable/Immutable/L0..L5 时按 `seq` 选择最新版本。

### 5.5 remove

```cpp
bool remove(const std::string &key, bool sync = false);
```

- 逻辑删除：写入 tombstone，不是立即物理删除；
- key 不存在时也返回成功（写入删除标记）；
- 空 key/超长 key 返回 `InvalidArgument`；
- `sync` 语义与 `put` 相同；
- 删除标记会在后续 compaction 中按规则清理。

### 5.6 scan

```cpp
bool scan(const std::string &start_key,
          const std::string &end_key,
          const ScanCallback &callback);
```

`ScanCallback`：

```cpp
typedef std::function<bool(const std::string &key,
                           const std::string &value)> ScanCallback;
```

语义：

- 范围是 `[start_key, end_key)`；
- `start_key` 为空表示从最小 key 开始；
- `end_key` 为空表示扫描到最大 key；
- 按 key 字节序升序输出；
- 自动跳过已删除 key；
- 相同 key 只输出最新版本；
- callback 返回 `false` 可以提前结束；
- callback 返回 `false` 时 `scan()` 仍返回 `true`（提前结束不是错误）。

**注意事项**：

- `scan()` 持有 DB 内部锁，callback **不要回调同一个 DB**（否则可能死锁）；
- 当前实现没有 Snapshot；
- callback 中的 `key`/`value` 只在本次回调期间有效，不要保存引用。

### 5.7 flush

```cpp
bool flush(void);
```

- 把当前 MemTable 同步 flush 成 L0 SSTable；
- MemTable 为空时直接返回 `true`；
- 会同步执行必要的 compaction；
- 可能返回 `IO`/`Corruption`/`Internal`。

### 5.8 compact

```cpp
bool compact(void);
```

- 对满足条件的层执行整层合并；
- 与 `flush` 一样是同步操作，可能阻塞；
- 可能返回 `IO`/`Corruption`/`Internal`。

### 5.9 last_error_code / last_error_message

```cpp
int last_error_code(void) const;
const std::string &last_error_message(void) const;
```

- 返回最近一次失败的错误码/消息；
- 成功操作后错误码为 0；
- `last_error_message()` 只在 `last_error_code() != 0` 时具有意义（成功不保证清空旧消息）。

## 6. Collections（Set / List / Map）

`include/wedb/collections.h` 在普通 KV 之上提供 Set / List / Map 辅助接口。它不修改
WAL / SSTable / MANIFEST 格式，所有数据仍然是普通 key-value。

### 6.1 生命周期与保留前缀

```cpp
wedb::DB db;
db.open("/tmp/my_db", options);

wedb::Collections collections(&db);
```

- `Collections` 不拥有 `DB`，`DB` 必须比 `Collections` 生命周期长；
- `Collections` 不可拷贝；
- 使用二进制保留前缀 `\x00WEDB:COL:v1:`；普通业务 key 不要以该前缀开头；
- 同一进程内多个线程共享同一个 `Collections` 时，模块内部 `mutex_` 会串行化操作；
- 不要用多个 `Collections` 对象同时写同一个 DB 的集合命名空间，也不要在
  `scan` callback 中回调同一个 DB/Collections。

### 6.2 接口

```cpp
typedef std::function<bool(const std::string &member)> SetScanCallback;
typedef std::function<bool(const std::string &field,
                           const std::string &value)> MapScanCallback;
typedef std::function<bool(uint64_t index,
                           const std::string &value)> ListScanCallback;
```

| 类别 | 方法 | 说明 |
|---|---|---|
| Set | `bool set_add(set, member)` | 添加成员，重复添加幂等 |
| Set | `bool set_contains(set, member)` | 存在返回 `true`；不存在返回 `false` + `NotFound` |
| Set | `bool set_remove(set, member)` | 删除成员，不存在也返回 `true` |
| Set | `bool set_scan(set, callback)` | 扫描成员；callback 返回 `false` 提前结束 |
| List | `bool list_push_back(list, value, uint64_t *index = nullptr)` | 追加到最大 index+1，可返回新 index |
| List | `bool list_get(list, index, std::string *value)` | 按 index 读取；不存在 `NotFound` |
| List | `bool list_set(list, index, value)` | 覆盖已存在的 index；不存在 `NotFound` |
| List | `bool list_remove(list, index)` | 删除 index，不存在也返回 `true` |
| List | `bool list_size(list, uint64_t *size)` | 统计现存元素数量（不是 max index+1） |
| List | `bool list_scan(list, callback)` | 按 index 升序扫描，跳过空洞 |
| Map | `bool map_put(map, field, value)` | 写入/覆盖字段 |
| Map | `bool map_get(map, field, std::string *value)` | 读取字段；不存在 `NotFound` |
| Map | `bool map_remove(map, field)` | 删除字段，不存在也返回 `true` |
| Map | `bool map_scan(map, callback)` | 扫描 field/value；callback 返回 `false` 提前结束 |

`Collections` 同样提供：

```cpp
int last_error_code(void) const;
const std::string &last_error_message(void) const;
```

### 6.3 编码与扫描顺序

```text
NS = "\x00WEDB:COL:v1:"
enc(x) = be32(x.size()) + x

set_key = NS + "S" + enc(set_name) + enc(member)
list_key = NS + "L" + enc(list_name) + be64(index)
map_key = NS + "M" + enc(map_name) + enc(field)
```

- 集合名、成员、字段支持空字符串和任意二进制内容（包括 `\0`、`:`）；
- 空集合名不允许，返回 `InvalidArgument`；
- 拼接后 key 超过 65535 字节返回 `InvalidArgument`；
- Set / Map 的扫描顺序是编码顺序（先长度、后字节），**不是字典序**；
- List 的 `be64(index)` 保证扫描按数字升序，删除会产生空洞；
- `list_push_back` 会先扫描当前最大 index，再写 `index+1`；不是跨 key 原子操作。

### 6.4 错误与并发

- 成功操作后 `last_error_code()` 为 0；
- 不存在 / 越界读取返回 `NotFound`（202）；
- 空名称、空 callback、空输出指针、超长 key 返回 `InvalidArgument`（203）；
- `DB` 未打开或 `DB* == nullptr` 返回 `Internal`（207）；
- 其余错误透传 `DB` 的 `IO` / `Corruption` / `Locked` 等错误码；
- 模块锁只保证同一 `Collections` 对象的调用串行，不提供跨 key 事务；
- `set_scan` / `map_scan` / `list_scan` 先收集结果，再在 DB 锁外调用用户 callback，
  但用户 callback 仍不能回调同一个 DB/Collections。

### 6.5 示例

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

## 7. 错误码

公共头文件 `include/wedb/error.h` 定义了错误码枚举，`last_error_code()` 返回对应整数：

```cpp
#include <wedb/error.h>

if (db.last_error_code() == wedb::kCorruption) {
    // ...
}
```

公共 API 通过 `last_error_code()` 返回整数错误码：

| 值 | 名称 | 含义 |
|---:|---|---|
| 0 | OK | 成功 |
| 200 | IO | 文件/目录/fsync/rename 等失败 |
| 201 | Corruption | CRC、格式、MANIFEST/SSTable/WAL 损坏 |
| 202 | NotFound | key 不存在（`get`） |
| 203 | InvalidArgument | 空 key、超长 key/value、空 callback 等 |
| 204 | Locked | DB 已被其它进程打开 |
| 205 | Unsupported | 未知格式版本/未实现特性 |
| 206 | AlreadyExists | 重复 open / 已存在 DB |
| 207 | Internal | 内部状态错误 |

示例：

```cpp
std::string value;
if (!db.get("missing", &value)) {
    if (db.last_error_code() == 202) {
        // NotFound
    } else {
        std::cerr << db.last_error_message() << std::endl;
    }
}
```

> 公共错误码见 `include/wedb/error.h`；内部 `lsm/error_code.h` 只是兼容别名。

## 8. 持久化与恢复

写路径：

```text
Put/Delete
  → WAL（LOG-<n>）
  → MemTable
  → 达到 write_buffer_size
      → L0/<n>.sst.tmp
      → fsync + rename
      → 原子更新 MANIFEST
      → 删除旧 WAL
```

- 默认 `sync=false`：写 WAL 文件，依赖 OS page cache；进程崩溃可重放，掉电可能丢最后一段；
- `sync=true`：每次写后 `fsync` WAL；
- SSTable 和 MANIFEST 写入始终 `fsync`；
- 启动时重放 WAL、加载 MANIFEST、清理临时文件；
- `close()` 不强制 flush；下次 `open()` 重放 WAL。

## 9. 并发与进程模型

- 单进程：`LOCK` 是独占锁，第二个进程 `open()` 返回 `Locked`；
- 单个 DB 实例内部使用互斥锁，所有 API 串行执行；
- 当前没有后台 compaction/flush 线程，`flush/compact` 会阻塞调用线程；
- 不要从 `scan` callback 中重新调用同一个 DB；
- 不保证多线程高并发性能，但基本 API 调用是串行安全的。

## 10. 数据目录

```text
<db_dir>/
├── MANIFEST       # 行式文本文件列表
├── LOCK           # flock 独占锁
├── LOG-<n>        # 当前 WAL
├── L0/<n>.sst
├── L1/<n>.sst
└── ...
```

## 11. 公共头文件与库

```text
include/wedb/
├── db.h          # DB
├── options.h     # DBOptions / ScanCallback
├── collections.h # Collections（Set / List / Map）
├── error.h       # 公共错误码
└── export.h      # WEDB_API

lib/
├── debug/libwedb.a
└── release/libwedb.a
```

版本：`0.3.2`，对应 `VERSION` 和 `doc/CHANGELOG.md`。

## 12. 限制

- 单进程、单写锁，无后台线程；
- 无 Snapshot / WriteBatch / Block Cache / 压缩；
- 无 Leveled Compaction（当前整层合并）；
- 不支持事务、多 key 原子性、关系查询；
- 公共 API 目前是 `bool + last_error_code`，还不是 LevelDB 的 `Status + Slice`；
- 生产级关键数据请使用 LevelDB/RocksDB。

## 13. 相关文档

- `README.md`：构建、CLI、发布
- `doc/design.md`：设计与实现
- `doc/collections.md`：Set / List / Map 辅助模块设计
- `doc/troubleshooting.md`：稳定性与问题排查手册
- `doc/leveldb-tech-summary.md`：LevelDB 技术全景
- `doc/CHANGELOG.md`：版本历史
- `doc/TODO.md`：后续计划

## 14. 诊断工具

发布包提供只读的 `wedb_diag`，不会调用 `DB::open()`，不会修改数据库：

```bash
wedb_diag <db_dir> info
wedb_diag <db_dir> check
wedb_diag <db_dir> dump-manifest
wedb_diag <db_dir> dump-wal [log_number]
```

详见 [`doc/troubleshooting.md`](troubleshooting.md)。

