# Changelog

## [0.3.2] - 2026-12-03

故障演练与持续验证；不修改 WAL/SSTable/MANIFEST 数据格式。

### Added

- 测试专用故障注入点（`WEDB_FAULT_POINT` / `WEDB_FAULT_ACTION`）：
  - WAL append 前/后；
  - SSTable rename 前/后；
  - MANIFEST commit 前/后；
  - compaction commit 前/后。
- `fault_injection_test`：错误注入 + `SIGKILL` 子进程恢复测试。
- `stress_test`：随机读写、flush/compact、反复 open/close。
- `tests/fuzz/parser_fuzz.cc` + `scripts/fuzz.sh`：Entry/Block/MANIFEST/WAL/SSTable
  解析器随机输入 fuzz。
- `scripts/recovery_drill.sh`：备份 → 损坏 MANIFEST → 只读检查 → 恢复；
  以及 SSTable 截断检测演练。
- `scripts/ci.sh` + `.github/workflows/ci.yml`：自托管 runner 的完整验证流程。
- CLI 运维命令：`wedb <db> flush`、`wedb <db> compact`。

### Changed

- 版本升到 `0.3.2`。

### Notes

- 故障注入仅在显式设置环境变量时生效，生产环境不要设置。
- `kill9` 测试覆盖进程强杀，不等同于真实断电；掉电仍受 `sync=false` 语义影响。

## [0.3.1] - 2026-12-03

稳定性与诊断补强；不修改 WAL/SSTable/MANIFEST 数据格式。

### Added

- 公共错误码头文件 `include/wedb/error.h`（`wedb::kIO` / `kCorruption` 等）。
- 只读诊断工具 `wedb_diag`：
  - `info`：MANIFEST、层级、文件、WAL 概览；
  - `check`：MANIFEST/WAL/SSTable、孤儿文件和临时文件校验；
  - `dump-manifest` / `dump-wal`：故障现场查看。
- `scripts/sanitize.sh`：ASAN + UBSAN 编译并运行全部测试。
- `tests/db_stability_test.cc`：边界参数、WAL 重放、compaction、全 tombstone、
  孤儿文件、MANIFEST 备份、损坏 block 传播。
- `doc/troubleshooting.md`：排查流程、错误码、数据目录和常用命令。

### Changed

- MANIFEST 主文件提交后会镜像 `MANIFEST.bak`；启动时主文件损坏可回退备份。
- 启动加载 MANIFEST 后清理未被引用的孤儿 `.sst`。
- `TableReader` 损坏状态通过 `Iterator` 传播到 Scan/Compaction，不再静默跳过。
- table 读取增加整数溢出边界检查；错误消息补充路径/errno 上下文。
- 版本升到 `0.3.1`。

### Notes

- 无磁盘格式变化，v0.3.0 创建的 DB 可直接由 v0.3.1 打开。
- 诊断工具只读，不自动 repair、不修改 MANIFEST/SSTable/WAL。

## [0.3.0] - 2026-12-03

Collections 辅助模块：在普通 KV 之上提供 Set / List / Map，不改变 LSM 文件格式。

### Added

- 公共头文件 `include/wedb/collections.h`，实现 `lsm/collections.cc`。
- `Collections` API：
  - Set：`set_add` / `set_contains` / `set_remove` / `set_scan`；
  - List：`list_push_back` / `list_get` / `list_set` / `list_remove` /
    `list_size` / `list_scan`；
  - Map：`map_put` / `map_get` / `map_remove` / `map_scan`。
- 二进制安全的复合 key：`NS + kind + be32(len)+name + ...`，保留前缀
  `\x00WEDB:COL:v1:`。
- List 使用 `be64(index)` 编码，扫描按数字升序；删除产生空洞。
- `tests/collections_test.cc`：Set / List / Map、二进制成员、前缀隔离、扫描提前结束、
  flush/compaction、重启恢复、非法参数和未打开 DB。
- `doc/api.md` 增加 Collections 章节。

### Changed

- 公共头文件增加 `collections.h`；发布包同时包含 `libwedb.a` 和 Collections API。
- 版本升到 `0.3.0`。

### Notes

- `Collections` 不拥有 `DB`，`DB` 生命周期必须更长。
- Set/Map 扫描顺序由长度前缀编码决定，不是字典序；List 按 index 升序。
- `list_push_back` 是“扫描最大 index + 写 index+1”，不是跨 key 原子操作。
- 不提供跨 key 事务、TTL、SortedSet 或集合级删除 API。

## [0.2.0] - 2026-11-25

库化版本：wedb 从 CLI 工程升级为可被外部项目链接的静态库。

### Added

- 公共 API：`include/wedb/db.h`、`options.h`、`export.h`。
- 接口文档：`doc/api.md`。
- Pimpl：公共 `wedb::DB` 隐藏 `DBImpl` 和全部内部头文件。
- `pack/pack.sh`：编译 `libwedb.a`（debug/release）、打包公共头文件并发布 PM 包。
- 库包依赖：`algorithm 0.1.1`、`basic 0.1.1`、`data_structure 0.1.2`。
- `libwedb.a` release 归档。

### Changed

- 公共 API 只暴露 `DB`、`DBOptions`、`ScanCallback`，不再暴露 MemTable/SSTable/Version/WAL。
- CLI/tests 改为 `#include <wedb/db.h>`。
- `.pmconfig` 增加 `include/` 头文件目录。
- 版本升到 `0.2.0`。

## [0.1.0] - 2026-11-25

首个对外版本（self-use LSM KV）。

### Added

- 嵌入式 KV API：`Put / Get / Delete / Scan / Flush / Compact / Close`。
- WAL 预写日志、重放、torn tail 处理。
- MemTable：基于 `data_structure` 的 `ds::SkipList`（0.1.2）。
- SSTable：data block、index block、BloomFilter、footer。
- 行式文本 `MANIFEST`、`Version`、`FileMetaData`、原子替换与启动恢复。
- 整层合并 compaction；L5 合并时丢弃 tombstone。
- 单进程、单写锁、同步 flush/compaction。
- CLI：`wedb <db_dir> put|get|del|scan`。
- 测试：Entry / Bloom / MemTable / WAL / SSTable / DB。
- 文档：`doc/design.md`、`doc/leveldb-tech-summary.md`、`doc/api.md`、`README.md`、`doc/TODO.md`。

### Fixed

- 修复 `data_structure` SkipList：
  - 头节点层高越界；
  - `random_height` 超出数组范围；
  - `erase()` 返回已释放节点；
  - 节点 `next` 未初始化；
  - 新增 `clear()`。
- 修复 `BlockBuilder` 复写 block 内容（Entry 编码会清空输出 buffer）。
- 修复 `BytewiseComparator` 的 `std::map` bool 比较语义。
- SSTable block 损坏时返回 `Corruption`，不再静默 `NotFound`。
- BloomFilter bit_count 增加上限，避免损坏文件导致超大内存分配。

### Known limitations

- 单进程、单写锁，不支持多进程共享 DB。
- 无 Block Cache / Snapshot / WriteBatch / 压缩。
- 同步 compaction 会造成延迟尖峰。
- 未跑 ASAN/UBSAN、大规模 fuzz 和生产级性能基准。
- 适合自用、工具、离线批处理和小数据量场景。

[0.3.2]: https://github.com/rjf12138/wedb/releases/tag/v0.3.2
[0.3.1]: https://github.com/rjf12138/wedb/releases/tag/v0.3.1
[0.3.0]: https://github.com/rjf12138/wedb/releases/tag/v0.3.0
[0.2.0]: https://github.com/rjf12138/wedb/releases/tag/v0.2.0
[0.1.0]: https://github.com/rjf12138/wedb/releases/tag/v0.1.0
