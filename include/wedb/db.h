#ifndef __WEDB_DB_H__
#define __WEDB_DB_H__

#include "wedb/error.h"
#include "wedb/export.h"
#include "wedb/options.h"

#include <memory>
#include <string>

namespace wedb {

// 嵌入式 LSM KV 数据库。
//
// 生命周期：
//   DB db;
//   if (!db.open(path, options)) { ... }
//   ...
//   db.close();  // 析构也会 close
//
// 同一个 DB 目录同一时间只允许一个进程打开（LOCK）。
class WEDB_API DB {
public:
    DB(void);
    ~DB(void);

    DB(const DB &) = delete;
    DB &operator=(const DB &) = delete;

    bool open(const std::string &path, const DBOptions &options = DBOptions());
    bool close(void);
    bool is_open(void) const;

    bool put(const std::string &key, const std::string &value, bool sync = false);
    bool get(const std::string &key, std::string *value);
    bool remove(const std::string &key, bool sync = false);

    bool scan(const std::string &start_key, const std::string &end_key,
              const ScanCallback &callback);

    bool flush(void);
    bool compact(void);

    // 最近一次失败的错误码/消息。成功操作后错误码为 0。
    int last_error_code(void) const;
    const std::string &last_error_message(void) const;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace wedb

#endif
