#include "wedb/collections.h"

#include "error_code.h"

#include <cstdint>
#include <limits>
#include <vector>

namespace wedb {

namespace {

const char kCollectionPrefix[] = "\x00WEDB:COL:v1:";
const size_t kMaxKeySize = 0xFFFFU;

void put_be32(std::string *out, uint32_t value)
{
    out->push_back(static_cast<char>((value >> 24) & 0xFFU));
    out->push_back(static_cast<char>((value >> 16) & 0xFFU));
    out->push_back(static_cast<char>((value >> 8) & 0xFFU));
    out->push_back(static_cast<char>(value & 0xFFU));
}

void put_be64(std::string *out, uint64_t value)
{
    for (int shift = 56; shift >= 0; shift -= 8) {
        out->push_back(static_cast<char>((value >> shift) & 0xFFU));
    }
}

bool get_be32(const std::string &data, size_t *pos, uint32_t *value)
{
    if (*pos > data.size() || data.size() - *pos < 4) {
        return false;
    }
    const unsigned char *p = reinterpret_cast<const unsigned char *>(data.data() + *pos);
    *value = (static_cast<uint32_t>(p[0]) << 24) |
             (static_cast<uint32_t>(p[1]) << 16) |
             (static_cast<uint32_t>(p[2]) << 8) |
             static_cast<uint32_t>(p[3]);
    *pos += 4;
    return true;
}

bool get_be64(const std::string &data, size_t *pos, uint64_t *value)
{
    if (*pos > data.size() || data.size() - *pos < 8) {
        return false;
    }
    const unsigned char *p = reinterpret_cast<const unsigned char *>(data.data() + *pos);
    *value = (static_cast<uint64_t>(p[0]) << 56) |
             (static_cast<uint64_t>(p[1]) << 48) |
             (static_cast<uint64_t>(p[2]) << 40) |
             (static_cast<uint64_t>(p[3]) << 32) |
             (static_cast<uint64_t>(p[4]) << 24) |
             (static_cast<uint64_t>(p[5]) << 16) |
             (static_cast<uint64_t>(p[6]) << 8) |
             static_cast<uint64_t>(p[7]);
    *pos += 8;
    return true;
}

bool append_component(std::string *out, const std::string &component)
{
    if (component.size() > std::numeric_limits<uint32_t>::max()) {
        return false;
    }
    put_be32(out, static_cast<uint32_t>(component.size()));
    out->append(component);
    return true;
}

bool make_prefix(char kind, const std::string &name, std::string *prefix)
{
    // kCollectionPrefix 以 '\0' 开头，必须显式指定长度，不能用 const char* 版本。
    prefix->assign(kCollectionPrefix, sizeof(kCollectionPrefix) - 1);
    prefix->push_back(kind);
    if (!append_component(prefix, name) || prefix->size() > kMaxKeySize) {
        return false;
    }
    return true;
}

bool make_component_key(const std::string &prefix, const std::string &component,
                        std::string *key)
{
    key->assign(prefix);
    if (!append_component(key, component) || key->size() > kMaxKeySize) {
        key->clear();
        return false;
    }
    return true;
}

bool make_list_key(const std::string &prefix, uint64_t index, std::string *key)
{
    if (prefix.size() + 8 > kMaxKeySize) {
        return false;
    }
    key->assign(prefix);
    put_be64(key, index);
    return true;
}

bool starts_with(const std::string &key, const std::string &prefix)
{
    return key.size() >= prefix.size() &&
           key.compare(0, prefix.size(), prefix) == 0;
}

bool read_component(const std::string &key, size_t *pos, std::string *component)
{
    uint32_t length = 0;
    if (!get_be32(key, pos, &length)) {
        return false;
    }
    if (length > key.size() - *pos) {
        return false;
    }
    component->assign(key.data() + *pos, length);
    *pos += length;
    return true;
}

bool parse_set_member(const std::string &key, const std::string &prefix,
                      std::string *member)
{
    if (!starts_with(key, prefix)) {
        return false;
    }
    size_t pos = prefix.size();
    return read_component(key, &pos, member) && pos == key.size();
}

bool parse_map_field(const std::string &key, const std::string &prefix,
                     std::string *field)
{
    if (!starts_with(key, prefix)) {
        return false;
    }
    size_t pos = prefix.size();
    return read_component(key, &pos, field) && pos == key.size();
}

bool parse_list_index(const std::string &key, const std::string &prefix,
                      uint64_t *index)
{
    if (!starts_with(key, prefix) || key.size() - prefix.size() != 8) {
        return false;
    }
    size_t pos = prefix.size();
    return get_be64(key, &pos, index) && pos == key.size();
}

bool scan_prefix(DB *db, const std::string &prefix,
                 std::vector<std::string> *keys,
                 std::vector<std::string> *values,
                 int *error_code, std::string *error_message)
{
    keys->clear();
    values->clear();

    const bool ok = db->scan(prefix, "", [&](const std::string &key, const std::string &value) {
        if (!starts_with(key, prefix)) {
            return false;
        }
        keys->push_back(key);
        values->push_back(value);
        return true;
    });
    if (!ok) {
        *error_code = db->last_error_code();
        *error_message = db->last_error_message();
        return false;
    }
    return true;
}

} // namespace

Collections::Collections(DB *db)
: db_(db),
  last_error_code_(ERROR_OK)
{
}

Collections::~Collections(void)
{
}

void Collections::set_error(int code, const std::string &message)
{
    last_error_code_ = code;
    last_error_message_ = message;
}

void Collections::clear_error(void)
{
    last_error_code_ = ERROR_OK;
    last_error_message_.clear();
}

bool Collections::check_db(void)
{
    if (db_ == nullptr || !db_->is_open()) {
        set_error(ERROR_Code_Internal, "db not open");
        return false;
    }
    return true;
}

bool Collections::fail_db(void)
{
    if (db_ == nullptr) {
        set_error(ERROR_Code_Internal, "db not open");
    } else {
        set_error(db_->last_error_code(), db_->last_error_message());
    }
    return false;
}

bool Collections::set_add(const std::string &set_name, const std::string &member)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (set_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty set name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('S', set_name, &prefix) ||
        !make_component_key(prefix, member, &key)) {
        set_error(ERROR_Code_InvalidArgument, "set key too long");
        return false;
    }
    return db_->put(key, "") ? true : fail_db();
}

bool Collections::set_contains(const std::string &set_name, const std::string &member)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (set_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty set name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('S', set_name, &prefix) ||
        !make_component_key(prefix, member, &key)) {
        set_error(ERROR_Code_InvalidArgument, "set key too long");
        return false;
    }
    std::string value;
    return db_->get(key, &value) ? true : fail_db();
}

bool Collections::set_remove(const std::string &set_name, const std::string &member)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (set_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty set name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('S', set_name, &prefix) ||
        !make_component_key(prefix, member, &key)) {
        set_error(ERROR_Code_InvalidArgument, "set key too long");
        return false;
    }
    return db_->remove(key) ? true : fail_db();
}

bool Collections::set_scan(const std::string &set_name, const SetScanCallback &callback)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (set_name.empty() || !callback) {
        set_error(ERROR_Code_InvalidArgument, "empty set name or callback");
        return false;
    }

    std::string prefix;
    if (!make_prefix('S', set_name, &prefix)) {
        set_error(ERROR_Code_InvalidArgument, "set name too long");
        return false;
    }

    std::vector<std::string> keys;
    std::vector<std::string> values;
    int code = ERROR_OK;
    std::string message;
    if (!scan_prefix(db_, prefix, &keys, &values, &code, &message)) {
        set_error(code, message);
        return false;
    }

    for (size_t i = 0; i < keys.size(); ++i) {
        std::string member;
        if (!parse_set_member(keys[i], prefix, &member)) {
            set_error(ERROR_Code_Corruption, "malformed set key");
            return false;
        }
        if (!callback(member)) {
            break;
        }
    }
    return true;
}

bool Collections::list_push_back(const std::string &list_name,
                                 const std::string &value,
                                 uint64_t *index)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty list name");
        return false;
    }

    std::string prefix;
    if (!make_prefix('L', list_name, &prefix)) {
        set_error(ERROR_Code_InvalidArgument, "list name too long");
        return false;
    }

    std::vector<std::string> keys;
    std::vector<std::string> values;
    int code = ERROR_OK;
    std::string message;
    if (!scan_prefix(db_, prefix, &keys, &values, &code, &message)) {
        set_error(code, message);
        return false;
    }

    uint64_t next_index = 0;
    if (!keys.empty()) {
        uint64_t max_index = 0;
        for (size_t i = 0; i < keys.size(); ++i) {
            uint64_t current = 0;
            if (!parse_list_index(keys[i], prefix, &current)) {
                set_error(ERROR_Code_Corruption, "malformed list key");
                return false;
            }
            if (current > max_index) {
                max_index = current;
            }
        }
        if (max_index == std::numeric_limits<uint64_t>::max()) {
            set_error(ERROR_Code_InvalidArgument, "list index overflow");
            return false;
        }
        next_index = max_index + 1;
    }

    std::string key;
    if (!make_list_key(prefix, next_index, &key)) {
        set_error(ERROR_Code_InvalidArgument, "list key too long");
        return false;
    }
    if (!db_->put(key, value)) {
        return fail_db();
    }
    if (index != nullptr) {
        *index = next_index;
    }
    return true;
}

bool Collections::list_get(const std::string &list_name, uint64_t index,
                           std::string *value)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty() || value == nullptr) {
        set_error(ERROR_Code_InvalidArgument, "empty list name or null output");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('L', list_name, &prefix) || !make_list_key(prefix, index, &key)) {
        set_error(ERROR_Code_InvalidArgument, "list key too long");
        return false;
    }
    return db_->get(key, value) ? true : fail_db();
}

bool Collections::list_set(const std::string &list_name, uint64_t index,
                           const std::string &value)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty list name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('L', list_name, &prefix) || !make_list_key(prefix, index, &key)) {
        set_error(ERROR_Code_InvalidArgument, "list key too long");
        return false;
    }

    std::string existing;
    if (!db_->get(key, &existing)) {
        return fail_db();
    }
    if (!db_->put(key, value)) {
        return fail_db();
    }
    return true;
}

bool Collections::list_remove(const std::string &list_name, uint64_t index)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty list name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('L', list_name, &prefix) || !make_list_key(prefix, index, &key)) {
        set_error(ERROR_Code_InvalidArgument, "list key too long");
        return false;
    }
    return db_->remove(key) ? true : fail_db();
}

bool Collections::list_size(const std::string &list_name, uint64_t *size)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty() || size == nullptr) {
        set_error(ERROR_Code_InvalidArgument, "empty list name or null size");
        return false;
    }

    std::string prefix;
    if (!make_prefix('L', list_name, &prefix)) {
        set_error(ERROR_Code_InvalidArgument, "list name too long");
        return false;
    }

    std::vector<std::string> keys;
    std::vector<std::string> values;
    int code = ERROR_OK;
    std::string message;
    if (!scan_prefix(db_, prefix, &keys, &values, &code, &message)) {
        set_error(code, message);
        return false;
    }

    for (size_t i = 0; i < keys.size(); ++i) {
        uint64_t ignored = 0;
        if (!parse_list_index(keys[i], prefix, &ignored)) {
            set_error(ERROR_Code_Corruption, "malformed list key");
            return false;
        }
    }
    *size = static_cast<uint64_t>(keys.size());
    return true;
}

bool Collections::list_scan(const std::string &list_name,
                            const ListScanCallback &callback)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (list_name.empty() || !callback) {
        set_error(ERROR_Code_InvalidArgument, "empty list name or callback");
        return false;
    }

    std::string prefix;
    if (!make_prefix('L', list_name, &prefix)) {
        set_error(ERROR_Code_InvalidArgument, "list name too long");
        return false;
    }

    std::vector<std::string> keys;
    std::vector<std::string> values;
    int code = ERROR_OK;
    std::string message;
    if (!scan_prefix(db_, prefix, &keys, &values, &code, &message)) {
        set_error(code, message);
        return false;
    }

    for (size_t i = 0; i < keys.size(); ++i) {
        uint64_t index = 0;
        if (!parse_list_index(keys[i], prefix, &index)) {
            set_error(ERROR_Code_Corruption, "malformed list key");
            return false;
        }
        if (!callback(index, values[i])) {
            break;
        }
    }
    return true;
}

bool Collections::map_put(const std::string &map_name, const std::string &field,
                           const std::string &value)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (map_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty map name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('M', map_name, &prefix) ||
        !make_component_key(prefix, field, &key)) {
        set_error(ERROR_Code_InvalidArgument, "map key too long");
        return false;
    }
    return db_->put(key, value) ? true : fail_db();
}

bool Collections::map_get(const std::string &map_name, const std::string &field,
                          std::string *value)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (map_name.empty() || value == nullptr) {
        set_error(ERROR_Code_InvalidArgument, "empty map name or null output");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('M', map_name, &prefix) ||
        !make_component_key(prefix, field, &key)) {
        set_error(ERROR_Code_InvalidArgument, "map key too long");
        return false;
    }
    return db_->get(key, value) ? true : fail_db();
}

bool Collections::map_remove(const std::string &map_name, const std::string &field)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (map_name.empty()) {
        set_error(ERROR_Code_InvalidArgument, "empty map name");
        return false;
    }

    std::string prefix;
    std::string key;
    if (!make_prefix('M', map_name, &prefix) ||
        !make_component_key(prefix, field, &key)) {
        set_error(ERROR_Code_InvalidArgument, "map key too long");
        return false;
    }
    return db_->remove(key) ? true : fail_db();
}

bool Collections::map_scan(const std::string &map_name, const MapScanCallback &callback)
{
    std::lock_guard<std::mutex> guard(mutex_);
    clear_error();
    if (!check_db()) {
        return false;
    }
    if (map_name.empty() || !callback) {
        set_error(ERROR_Code_InvalidArgument, "empty map name or callback");
        return false;
    }

    std::string prefix;
    if (!make_prefix('M', map_name, &prefix)) {
        set_error(ERROR_Code_InvalidArgument, "map name too long");
        return false;
    }

    std::vector<std::string> keys;
    std::vector<std::string> values;
    int code = ERROR_OK;
    std::string message;
    if (!scan_prefix(db_, prefix, &keys, &values, &code, &message)) {
        set_error(code, message);
        return false;
    }

    for (size_t i = 0; i < keys.size(); ++i) {
        std::string field;
        if (!parse_map_field(keys[i], prefix, &field)) {
            set_error(ERROR_Code_Corruption, "malformed map key");
            return false;
        }
        if (!callback(field, values[i])) {
            break;
        }
    }
    return true;
}

} // namespace wedb
