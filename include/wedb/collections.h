#ifndef __WEDB_COLLECTIONS_H__
#define __WEDB_COLLECTIONS_H__

#include "wedb/db.h"
#include "wedb/export.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace wedb {

typedef std::function<bool(const std::string &member)> SetScanCallback;
typedef std::function<bool(const std::string &field,
                           const std::string &value)> MapScanCallback;
typedef std::function<bool(uint64_t index,
                           const std::string &value)> ListScanCallback;

// 基于普通 KV 的 Set / List / Map 辅助接口。
// 不改变 LSM 文件格式；只使用保留 key 前缀 + 普通 Put/Get/Delete/Scan。
class WEDB_API Collections {
public:
    explicit Collections(DB *db);
    ~Collections(void);

    Collections(const Collections &) = delete;
    Collections &operator=(const Collections &) = delete;

    // Set: value 固定为空字符串。
    bool set_add(const std::string &set_name, const std::string &member);
    bool set_contains(const std::string &set_name, const std::string &member);
    bool set_remove(const std::string &set_name, const std::string &member);
    bool set_scan(const std::string &set_name, const SetScanCallback &callback);

    // List: key = prefix + be64(index)，允许删除产生空洞。
    bool list_push_back(const std::string &list_name, const std::string &value,
                        uint64_t *index = nullptr);
    bool list_get(const std::string &list_name, uint64_t index, std::string *value);
    bool list_set(const std::string &list_name, uint64_t index, const std::string &value);
    bool list_remove(const std::string &list_name, uint64_t index);
    bool list_size(const std::string &list_name, uint64_t *size);
    bool list_scan(const std::string &list_name, const ListScanCallback &callback);

    // Map: field -> value。
    bool map_put(const std::string &map_name, const std::string &field,
                 const std::string &value);
    bool map_get(const std::string &map_name, const std::string &field,
                 std::string *value);
    bool map_remove(const std::string &map_name, const std::string &field);
    bool map_scan(const std::string &map_name, const MapScanCallback &callback);

    int last_error_code(void) const { return last_error_code_; }
    const std::string &last_error_message(void) const { return last_error_message_; }

private:
    void set_error(int code, const std::string &message);
    void clear_error(void);
    bool check_db(void);
    bool fail_db(void);

private:
    DB *db_;
    std::mutex mutex_;
    int last_error_code_;
    std::string last_error_message_;
};

} // namespace wedb

#endif
