# wedb Collections 模块（v0.3.0）

> 状态：已实现，公共头文件 `include/wedb/collections.h`，实现 `lsm/collections.cc`  
> 依赖：`include/wedb/db.h` 的公共 KV API  
> 目标：在 LSM 核心之上提供 **Set / List / Map** 便捷接口，不修改 WAL/SSTable/Manifest 格式。

## 1. 定位

LevelDB/wedb 核心只有有序 KV：

```text
Put(key, value)
Get(key, value)
Delete(key)
Scan(start, end)
```

Collections 是一个**独立的上层模块**：

```text
应用
  ↓
wedb::Collections（本模块）
  ↓  复合 key + 普通 KV 操作
wedb::DB（LSM 核心）
  ↓
WAL / MemTable / SSTable / Manifest
```

原则：

- 不新增 LSM 文件格式；
- 不修改现有 `DB` API；
- 不把集合内容塞进单个大 value（大数组/大 Map 不适合）；
- 所有集合数据仍然是普通 KV，因此可以被 `Scan`、compaction、恢复机制统一处理；
- 模块只是 key 编码和操作封装。

## 2. 命名空间与保留前缀

Collections 使用二进制保留前缀：

```cpp
const char kCollectionPrefix[] = "\x00WEDB:COL:v1:";
```

- 前缀包含 `\x00`，不容易和普通文本 key 冲突；
- 用户 key **不得以该前缀开头**；
- 模块内部 key 都以此前缀开始，方便调试和隔离；
- `v1` 为编码版本，未来格式变化时可以增加 `v2`，并对旧数据做兼容/迁移。

## 3. 组件编码

为了避免分隔符冲突，集合名、成员、字段都使用长度前缀编码：

```text
enc(x) = be32(x.size()) + x bytes
```

- `be32`：4 字节大端无符号整数；
- 支持任意二进制内容，包括空字符串、`\0`、`:` 等；
- 不同的 `(name, member)` 不会因为简单拼接而产生歧义。

List 的索引使用：

```text
be64(index)
```

- 8 字节大端无符号整数；
- 大端保证字节序与数字序一致：0、1、2、10 按字节比较仍然是 0、1、2、10；
- 索引范围 `0 .. 2^64-1`，实际受 key 总长度限制。

## 4. key 格式

设：

```text
NS = "\x00WEDB:COL:v1:"
```

### 4.1 Set

```text
set_key    = NS + "S" + enc(set_name) + enc(member)
set_prefix = NS + "S" + enc(set_name)
```

- value 固定为空字符串；
- `SetAdd`：Put(set_key, "")；
- `SetContains`：Get(set_key) 成功即存在；
- `SetRemove`：Delete(set_key)；
- `SetScan`：从 set_prefix 开始扫描，遇到不以 set_prefix 开头的 key 停止。

### 4.2 List

```text
list_key    = NS + "L" + enc(list_name) + be64(index)
list_prefix = NS + "L" + enc(list_name)
```

- value 是该索引对应的元素；
- `ListPushBack`：扫描 list_prefix 找到当前最大 index，然后写 index+1；
- `ListGet`：按 index 直接 Get；
- `ListSet`：要求 index 已存在，否则返回 NotFound；
- `ListRemove`：Delete 对应 index；允许产生空洞；
- `ListSize`：扫描 list_prefix 统计元素个数（不是 max_index+1）；
- `ListScan`：按 index 升序扫描，跳过空洞。

### 4.3 Map

```text
map_key    = NS + "M" + enc(map_name) + enc(field)
map_prefix = NS + "M" + enc(map_name)
```

- value 是字段值；
- `MapPut`：Put；
- `MapGet`：按 field Get；
- `MapRemove`：Delete；
- `MapScan`：按 map_prefix 扫描，输出 field/value。

### 4.4 未来：SortedSet

先不在 v1 实现，预留设计：

```text
zset_key = NS + "Z" + enc(zset_name) + score_bytes + enc(member)
```

- score 必须使用 order-preserving encoding；
- 整数可以直接用有符号/无符号大端编码；
- 浮点数需要专门编码；
- value 可存 payload。

## 5. 扫描范围

模块内部的统一做法：

```cpp
std::vector<std::string> keys;
db_->scan(prefix, "", [&](key, value) {
    if (key.compare(0, prefix.size(), prefix) != 0) {
        return false; // 离开当前集合
    }
    keys.push_back(key);
    return true;
});
```

注意：

- `DB::scan` 持有 DB 内部锁，模块的 callback **不能**再调用 DB；
- 模块先收集 key，再在 `DB::scan` 返回后调用用户 callback；
- 用户 callback 也不能回调同一个 DB/Collections；
- Set/Map 的扫描顺序由 `enc` 决定（先长度、后字节），不是字典序；
- List 的扫描顺序由 `be64(index)` 保证是数字升序；
- 集合名 / 字段使用长度前缀，因此不会和相邻集合名串数据。

## 6. 公共 API

已新增：

```text
include/wedb/collections.h
lsm/collections.cc
```

```cpp
namespace wedb {

typedef std::function<bool(const std::string &member)> SetScanCallback;
typedef std::function<bool(const std::string &field,
                           const std::string &value)> MapScanCallback;
typedef std::function<bool(uint64_t index,
                           const std::string &value)> ListScanCallback;

class WEDB_API Collections {
public:
    explicit Collections(DB *db);
    ~Collections(void);

    Collections(const Collections &) = delete;
    Collections &operator=(const Collections &) = delete;

    // Set
    bool set_add(const std::string &set, const std::string &member);
    bool set_contains(const std::string &set, const std::string &member);
    bool set_remove(const std::string &set, const std::string &member);
    bool set_scan(const std::string &set, const SetScanCallback &callback);

    // List
    bool list_push_back(const std::string &list, const std::string &value,
                        uint64_t *index = nullptr);
    bool list_get(const std::string &list, uint64_t index, std::string *value);
    bool list_set(const std::string &list, uint64_t index, const std::string &value);
    bool list_remove(const std::string &list, uint64_t index);
    bool list_size(const std::string &list, uint64_t *size);
    bool list_scan(const std::string &list, const ListScanCallback &callback);

    // Map
    bool map_put(const std::string &map, const std::string &field,
                 const std::string &value);
    bool map_get(const std::string &map, const std::string &field,
                 std::string *value);
    bool map_remove(const std::string &map, const std::string &field);
    bool map_scan(const std::string &map, const MapScanCallback &callback);

    int last_error_code(void) const;
    const std::string &last_error_message(void) const;

private:
    DB *db_;
    std::mutex mutex_;
    int last_error_code_;
    std::string last_error_message_;
};

} // namespace wedb
```

说明：

- `Collections` 不拥有 `DB`，`DB` 必须比 `Collections` 生命周期长；
- 所有方法返回 `bool`，错误通过 `last_error_code()` / `last_error_message()` 查询；
- `set_scan` / `map_scan` / `list_scan` 的 callback 返回 `false` 提前结束；
- `list_push_back` 返回新 index（可选）；
- `list_scan` 按 index 升序，跳过被删除的空洞；
- 模块不实现跨 key 事务。

## 7. 行为与错误

### 7.1 Set

| 操作 | 行为 |
|---|---|
| `set_add` | 已存在则覆盖为相同空值，幂等 |
| `set_contains` | 存在返回 true |
| `set_remove` | 不存在也返回 true，幂等 |
| `set_scan` | 输出成员，顺序为实现编码顺序（非字典序） |

### 7.2 List

| 操作 | 行为 |
|---|---|
| `list_push_back` | 追加到当前最大 index + 1；空 list 从 0 开始 |
| `list_get` | index 不存在返回 `NotFound` |
| `list_set` | index 不存在返回 `NotFound`，不创建空洞元素 |
| `list_remove` | 不存在也返回 true；删除后该 index 成为空洞 |
| `list_size` | 统计当前存在的元素数量，不是 max index + 1 |
| `list_scan` | index 升序，跳过空洞 |

### 7.3 Map

| 操作 | 行为 |
|---|---|
| `map_put` | 存在则覆盖 |
| `map_get` | 不存在返回 `NotFound` |
| `map_remove` | 不存在也返回 true，幂等 |
| `map_scan` | 输出 field/value，顺序为实现编码顺序 |

### 7.4 错误码

优先透传 `DB` 的错误码：

| 值 | 场景 |
|---:|---|
| 0 | 成功 |
| 200 | IO |
| 201 | Corruption |
| 202 | NotFound（如 `list_get`/`map_get` 不存在） |
| 203 | InvalidArgument（空集合名、超长 key 等） |
| 204 | Locked |
| 205 | Unsupported |
| 206 | AlreadyExists |
| 207 | Internal |

模块自身补充：

- 若 `DB` 未打开，返回 `Internal`（207）；
- 若集合名/成员/字段拼接后 key 超过 65535 字节，返回 `InvalidArgument`；
- `Collections` 对象被多个线程共享时，用内部 `mutex_` 串行化。

## 8. 并发、原子性与崩溃

### 8.1 模块锁

`Collections` 内部持有一把 `std::mutex`：

- 单进程内多个线程使用同一个 `Collections` 对象时，操作串行；
- 不要用多个 `Collections` 对象同时写同一个 DB 的集合命名空间；
- 不要绕过模块直接写保留前缀下的 key。

### 8.2 单 key 原子性

Set/Map 的单次 Put/Delete 是单 key 原子操作：

- `set_add`、`set_remove`、`map_put`、`map_remove` 不会出现半条记录；
- WAL 重放后状态一致。

### 8.3 List 不是跨 key 原子操作

`list_push_back` 需要：

```text
扫描当前最大 index
→ 写 index + 1
```

这是两步操作，**不是事务**：

- 模块内部锁能避免同一进程内并发写的竞争；
- 进程在两步之间崩溃时，最多出现“未写入新元素”或“写入成功但没有额外元数据”的情况；
- 因为不维护单独的 length key，恢复后 `list_size` 通过扫描计算，不会出现 count 与元素不一致；
- 但 `list_push_back` 不是跨进程/跨对象原子操作。

### 8.4 删除整个集合

没有专门的“删除集合”API。需要删除整个 Set/Map/List 时：

1. 扫描该前缀；
2. 逐个 `Delete`；
3. 删除过程中如果崩溃，会留下部分数据。

如果后续需要，可以增加 `drop_set/drop_map/drop_list`，但它仍不是跨 key 原子操作。

## 9. 使用示例

```cpp
#include <wedb/collections.h>
#include <wedb/db.h>

wedb::DB db;
wedb::DBOptions options;
db.open("/tmp/collections_demo", options);

wedb::Collections collections(&db);

// Set
collections.set_add("colors", "red");
collections.set_add("colors", "green");
collections.set_contains("colors", "red");  // true
collections.set_scan("colors", [](const std::string &member) {
    // red / green
    return true;
});

// List
uint64_t index = 0;
collections.list_push_back("tasks", "write code", &index);
collections.list_push_back("tasks", "test code", &index);
std::string task;
collections.list_get("tasks", 0, &task);

// Map
collections.map_put("user:1", "name", "alice");
collections.map_put("user:1", "city", "beijing");
std::string name;
collections.map_get("user:1", "name", &name);
```

## 10. 测试

已新增 `tests/collections_test.cc`（10 个用例）：

- Set：添加、重复添加、判断、删除、扫描、空集合、二进制成员；
- List：连续 push、get、set、remove、空洞、size、scan、越界；
- Map：put/get/remove/scan、覆盖、空字段、二进制值；
- 保留前缀：所有内部 key 均以 `\0WEDB:COL:v1:` 开头；
- 前缀隔离：集合名 `a` 与 `a:b` 不串数据；
- 二进制编码：成员/字段包含 `\0`、`:`、长字符串；
- 重启：关闭 DB 后重新打开，Set/List/Map 内容一致；
- compaction：小 write buffer 触发 flush/compaction 后仍能扫描；
- 错误：空集合名、超长 key、未打开 DB；
- callback 提前结束；
- 不重入：callback 中不调用 DB/Collections。

## 11. 不做的事

Collections 模块不提供：

- 跨 key 事务/原子多步操作；
- 并发多写者的强一致集合操作；
- Set union/intersection/difference；
- List 的 O(1) 随机访问以外的复杂操作（当前是 key 定位 + 扫描）；
- TTL、阻塞 pop、消费位点；
- 嵌套集合；
- Redis 兼容 API；
- SortedSet（后续再单独设计）。

## 12. 实现状态

已完成：

1. `include/wedb/collections.h` + `lsm/collections.cc`（只依赖公共 DB）；
2. `tests/collections_test.cc`，覆盖 Set/List/Map、二进制、前缀隔离、重启和
   compaction；
3. `pack/pack.sh` 通过 `find lsm/*.cc` 和 `include/wedb/*.h` 自动纳入库包；
4. 更新 `doc/api.md`、`README.md` 和 `pack/README.md`；
5. 模块引入版本 `0.3.0`；当前项目版本见 `VERSION`。

如果将来模块变大，再拆成独立 `libwedb_collections` 包。

> 这个模块不改变 LSM 核心，也不改变现有 `DB` API；它只是把常用的“复合 key 模式”固化成一套可复用、可测试的辅助接口。

