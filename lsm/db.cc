#include "wedb/db.h"
#include "db_impl.h"

namespace wedb {

// 公共 DB 的 Pimpl：把 DBImpl 和所有内部头文件隐藏起来。
class DB::Impl {
public:
    DBImpl db;
};

DB::DB(void)
: impl_(new Impl())
{
}

DB::~DB(void)
{
}

bool DB::open(const std::string &path, const DBOptions &options)
{
    return impl_->db.open(path, options);
}

bool DB::close(void)
{
    return impl_->db.close();
}

bool DB::is_open(void) const
{
    return impl_->db.is_open();
}

bool DB::put(const std::string &key, const std::string &value, bool sync)
{
    return impl_->db.put(key, value, sync);
}

bool DB::get(const std::string &key, std::string *value)
{
    return impl_->db.get(key, value);
}

bool DB::remove(const std::string &key, bool sync)
{
    return impl_->db.remove(key, sync);
}

bool DB::scan(const std::string &start_key, const std::string &end_key,
              const ScanCallback &callback)
{
    return impl_->db.scan(start_key, end_key, callback);
}

bool DB::flush(void)
{
    return impl_->db.flush();
}

bool DB::compact(void)
{
    return impl_->db.compact();
}

int DB::last_error_code(void) const
{
    return impl_->db.new_errno();
}

const std::string &DB::last_error_message(void) const
{
    return impl_->db.last_error_message();
}

} // namespace wedb
