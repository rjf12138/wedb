# wedb 库包

`pack.sh` 把 `lsm/*.cc` 编译成静态库，拷贝 `include/wedb/` 公共头文件，发布到本地 PM 仓库：

```bash
./pack/pack.sh          # 生成 ~/.project_manager/repo/wedb-<version>.pm
./pack/pack.sh -f       # 强制覆盖同名同版本
```

包内结构：

```text
wedb/
├── manifest.json
├── include/
│   ├── db.h
│   ├── options.h
│   ├── collections.h
│   ├── error.h
│   └── export.h
└── lib/
    ├── debug/libwedb.a
    └── release/libwedb.a
```

安装后头文件位于 `extern_inc/wedb/*.h`，使用 `#include <wedb/db.h>`。

## 安装

```bash
# 在 wedb 仓库中生成并发布库包
./pack/pack.sh

# 在其它 PM 项目中安装
pm deps add wedb@0.3.1 -p my_app
```

## 接口速查

公共 API 包含五个头文件：

```cpp
#include <wedb/db.h>          // DB
#include <wedb/options.h>     // DBOptions / ScanCallback
#include <wedb/collections.h> // Collections（Set / List / Map）
#include <wedb/error.h>       // 公共错误码
#include <wedb/export.h>      // WEDB_API
```

### DB

| 方法 | 说明 |
|---|---|
| `bool open(path, options)` | 打开/创建 DB |
| `bool close()` | 关闭 DB（析构也会关闭） |
| `bool is_open()` | 是否已打开 |
| `bool put(key, value, sync=false)` | 写入/覆盖 |
| `bool get(key, std::string *value)` | 读取最新值 |
| `bool remove(key, sync=false)` | 写入 tombstone |
| `bool scan(start, end, callback)` | 范围扫描 `[start, end)` |
| `bool flush()` | 把 MemTable flush 成 L0 SSTable |
| `bool compact()` | 执行整层合并 |
| `int last_error_code()` | 最近一次失败错误码 |
| `const std::string &last_error_message()` | 最近一次失败消息 |

### 简单示例

```cpp
#include <wedb/db.h>

#include <iostream>

int main()
{
    wedb::DB db;
    wedb::DBOptions options;
    options.create_if_missing = true;

    if (!db.open("/tmp/my_db", options)) {
        std::cerr << db.last_error_message() << std::endl;
        return 1;
    }

    db.put("name", "alice");
    db.put("city", "beijing");

    std::string value;
    if (db.get("name", &value)) {
        std::cout << value << std::endl;
    }

    // [start, end)，空字符串表示不限制
    db.scan("", "", [](const std::string &key, const std::string &value) {
        std::cout << key << "=" << value << std::endl;
        return true; // 返回 false 可提前结束
    });

    db.remove("name");
    db.flush();
    db.compact();
    db.close();
    return 0;
}
```

### DBOptions（常用字段）

| 字段 | 默认值 | 说明 |
|---|---:|---|
| `create_if_missing` | `true` | 目录不存在时创建 |
| `error_if_exists` | `false` | 已存在时是否返回错误 |
| `sync` | `false` | 默认写同步策略 |
| `write_buffer_size` | 5 MB | MemTable flush 阈值 |
| `block_size` | 4096 | SSTable block 大小 |
| `bits_per_key` | 10 | BloomFilter 参数 |
| `compaction_trigger` | 4 | 某层文件数触发整层合并 |
| `num_levels` | 6 | 磁盘层数 |

### Scan 语义

- `[start, end)`，按 key 字节序升序；
- `start` 为空从头开始，`end` 为空扫描到末尾；
- 自动跳过删除的 key；
- callback 返回 `false` 可提前结束；
- callback 中不要再次调用同一个 DB（`scan` 持有内部锁）。

### 错误码

| 值 | 含义 |
|---:|---|
| 0 | OK |
| 200 | IO |
| 201 | Corruption |
| 202 | NotFound |
| 203 | InvalidArgument |
| 204 | Locked |
| 205 | Unsupported |
| 206 | AlreadyExists |
| 207 | Internal |

### 集合辅助模块

`Collections` 在普通 KV 上提供 Set / List / Map，不改变 LSM 文件格式：

```cpp
#include <wedb/collections.h>

wedb::Collections collections(&db);

collections.set_add("colors", "red");
collections.set_contains("colors", "red");

uint64_t index = 0;
collections.list_push_back("tasks", "write code", &index);

collections.map_put("user:1", "name", "alice");
```

| 类别 | 方法 |
|---|---|
| Set | `set_add` / `set_contains` / `set_remove` / `set_scan` |
| List | `list_push_back` / `list_get` / `list_set` / `list_remove` / `list_size` / `list_scan` |
| Map | `map_put` / `map_get` / `map_remove` / `map_scan` |

- `Collections` 不拥有 `DB`；
- Set / Map 扫描顺序是编码顺序，不是字典序；List 按数字 index 升序；
- `list_push_back` 不是跨 key 原子操作；
- 完整编码、错误和并发语义见 [`../doc/collections.md`](../doc/collections.md)。

### 注意

- C++14，Linux；
- 单进程、单写锁；
- `DB` 不可拷贝/移动；
- `close()` 不强制 flush，未 flush 数据在 WAL 中，下次 `open()` 会重放；
- `sync=false` 时进程崩溃可恢复，掉电可能丢最后一段写入；
- 完整接口说明见 [`../doc/api.md`](../doc/api.md)。

