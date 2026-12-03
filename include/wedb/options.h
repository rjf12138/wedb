#ifndef __WEDB_OPTIONS_H__
#define __WEDB_OPTIONS_H__

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

namespace wedb {

struct DBOptions {
    bool create_if_missing;
    bool error_if_exists;
    bool sync;
    std::size_t write_buffer_size;
    std::size_t block_size;
    std::uint32_t bits_per_key;
    std::size_t compaction_trigger;
    int num_levels;

    DBOptions(void)
    : create_if_missing(true),
      error_if_exists(false),
      sync(false),
      write_buffer_size(5 * 1024 * 1024),
      block_size(4096),
      bits_per_key(10),
      compaction_trigger(4),
      num_levels(6) {}
};

typedef std::function<bool(const std::string &key, const std::string &value)> ScanCallback;

} // namespace wedb

#endif
