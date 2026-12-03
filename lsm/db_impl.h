#ifndef __WEDB_DB_IMPL_H__
#define __WEDB_DB_IMPL_H__

#include "manifest.h"
#include "memtable.h"
#include "table_builder.h"
#include "table_reader.h"
#include "version.h"
#include "wal.h"

#include "basic/err_handle.h"
#include "wedb/options.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace wedb {

// 内部实现。公共接口是 include/wedb/db.h 中的 wedb::DB（Pimpl）。
class DBImpl : public basic::ErrHandle {
public:
    DBImpl(void);
    virtual ~DBImpl(void);

    bool open(const std::string &path, const DBOptions &options = DBOptions());
    bool close(void);
    bool is_open(void) const { return opened_; }

    bool put(const std::string &key, const std::string &value, bool sync = false);
    bool get(const std::string &key, std::string *value);
    bool remove(const std::string &key, bool sync = false);
    bool scan(const std::string &start_key, const std::string &end_key,
              const ScanCallback &callback);

    bool flush(void);
    bool compact(void);

    const std::string &last_error_message(void) const { return last_error_; }

private:
    DBImpl(const DBImpl &);
    DBImpl &operator=(const DBImpl &);

    bool fail(int code, const std::string &message, int system_error = -1);

    std::string manifest_path(void) const;
    std::string lock_path(void) const;
    std::string level_dir(int level) const;
    std::string table_path(int level, uint64_t number) const;
    std::string wal_path(uint64_t number) const;

    bool open_readers_locked(void);
    bool open_reader_locked(const FileMetaData &file);
    bool save_manifest_locked(void);
    bool create_wal_locked(uint64_t number, std::unique_ptr<WalWriter> *writer);
    bool remove_logs_except_locked(uint64_t keep_number);
    bool cleanup_tmp_files_locked(void);
    bool cleanup_orphan_tables_locked(void);
    void close_readers_locked(void);
    void release_lock_locked(void);

    bool replay_logs_locked(void);
    bool flush_locked(void);
    bool compact_locked(void);
    bool maybe_compact_locked(void);
    bool write_active_table_locked(FileMetaData *meta);
    bool write_merged_table_locked(std::vector<std::unique_ptr<Iterator> > *children,
                                   int level, uint64_t number, bool drop_tombstones,
                                   FileMetaData *meta);

private:
    mutable std::mutex mutex_;
    bool opened_;
    std::string root_path_;
    DBOptions options_;
    std::string last_error_;
    int lock_fd_;

    Version version_;
    MemTable active_;
    std::map<uint64_t, std::unique_ptr<TableReader> > readers_;
    std::unique_ptr<WalWriter> wal_writer_;

    uint64_t last_sequence_;
    uint64_t next_file_number_;
    uint64_t log_number_;
};

} // namespace wedb

#endif
