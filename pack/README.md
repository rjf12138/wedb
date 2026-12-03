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
│   └── export.h
└── lib/
    ├── debug/libwedb.a
    └── release/libwedb.a
```

安装后头文件位于 `extern_inc/wedb/*.h`，使用 `#include <wedb/db.h>`。

在其他 PM 项目中使用：

```bash
pm deps add wedb@0.2.0 -p my_app
```

```cpp
#include <wedb/db.h>

wedb::DB db;
wedb::DBOptions options;
if (!db.open("/tmp/my_db", options)) {
    // db.last_error_message()
}
db.put("key", "value");
```
