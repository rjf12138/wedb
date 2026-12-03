#include "wedb/db.h"
#include "wedb/error.h"

#include "env.h"
#include "test_util.h"
#include "wal.h"

#include "gtest/gtest.h"

#include <csignal>
#include <cstdlib>
#include <functional>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace {

wedb::DBOptions small_options(void)
{
    wedb::DBOptions options;
    options.create_if_missing = true;
    options.error_if_exists = false;
    options.write_buffer_size = 256;
    options.block_size = 64;
    options.bits_per_key = 8;
    options.compaction_trigger = 2;
    options.num_levels = 3;
    return options;
}

class ScopedFault {
public:
    ScopedFault(const std::string &point, const std::string &action)
    {
        ::setenv("WEDB_FAULT_POINT", point.c_str(), 1);
        ::setenv("WEDB_FAULT_ACTION", action.c_str(), 1);
    }

    ~ScopedFault(void)
    {
        ::unsetenv("WEDB_FAULT_POINT");
        ::unsetenv("WEDB_FAULT_ACTION");
    }
};

class FaultInjectionTest : public ::testing::Test {
protected:
    void SetUp(void) override
    {
        dir_ = wedb_test::temp_path("fault_injection");
        wedb_test::remove_tree(dir_);
    }

    void TearDown(void) override
    {
        ::unsetenv("WEDB_FAULT_POINT");
        ::unsetenv("WEDB_FAULT_ACTION");
        wedb_test::remove_tree(dir_);
    }

    // 子进程正常返回 0；被 SIGKILL 杀死时返回 128+SIGKILL。
    int run_kill_child(const std::string &fault_point,
                       const std::function<void(wedb::DB *)> &operation,
                       const wedb::DBOptions &open_options)
    {
        const pid_t pid = ::fork();
        if (pid < 0) {
            return -1;
        }
        if (pid == 0) {
            wedb::DB db;
            if (!db.open(dir_, open_options)) {
                ::_exit(10);
            }
            ::setenv("WEDB_FAULT_POINT", fault_point.c_str(), 1);
            ::setenv("WEDB_FAULT_ACTION", "kill9", 1);
            operation(&db);
            ::_exit(11);
        }

        int status = 0;
        if (::waitpid(pid, &status, 0) < 0) {
            return -1;
        }
        if (WIFSIGNALED(status)) {
            return 128 + WTERMSIG(status);
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    int run_kill_child(const std::string &fault_point,
                       const std::function<void(wedb::DB *)> &operation)
    {
        return run_kill_child(fault_point, operation, small_options());
    }

protected:
    std::string dir_;
};

TEST_F(FaultInjectionTest, SimulatedPowerLossTruncatedWalTail)
{
    {
        wedb::DB db;
        ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
        for (int i = 0; i < 20; ++i) {
            ASSERT_TRUE(db.put(std::string("power-key-") + std::to_string(i),
                               "power-value"))
                << db.last_error_message();
        }
        ASSERT_TRUE(db.close());
    }

    std::vector<std::string> names;
    ASSERT_TRUE(wedb::list_dir(dir_, &names));
    std::string wal_path;
    uint64_t max_log = 0;
    for (size_t i = 0; i < names.size(); ++i) {
        uint64_t number = 0;
        if (wedb::parse_log_file_name(names[i], &number) && number >= max_log) {
            max_log = number;
            wal_path = wedb::path_join(dir_, names[i]);
        }
    }
    ASSERT_FALSE(wal_path.empty());

    std::string data;
    ASSERT_TRUE(wedb::read_file(wal_path, &data));
    ASSERT_GT(data.size(), 8U);
    // 截掉最后几个字节，模拟掉电/崩溃造成的 torn tail。
    ASSERT_TRUE(wedb::write_file_atomic(wal_path, data.substr(0, data.size() - 4)));

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    std::size_t count = 0;
    ASSERT_TRUE(db.scan("", "", [&count](const std::string &, const std::string &) {
        ++count;
        return true;
    })) << db.last_error_message();
    EXPECT_GT(count, 0U);
    EXPECT_LE(count, 20U);
}

TEST_F(FaultInjectionTest, WalAppendBeforeError)
{
    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();

    {
        ScopedFault fault("wal_append_before", "error");
        EXPECT_FALSE(db.put("key", "value"));
        EXPECT_EQ(db.last_error_code(), wedb::kIO);
    }

    std::string value;
    EXPECT_FALSE(db.get("key", &value));
    EXPECT_TRUE(db.close());
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    EXPECT_FALSE(db.get("key", &value));
}

TEST_F(FaultInjectionTest, SsTableRenameBeforeError)
{
    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    ASSERT_TRUE(db.put("key", "value")) << db.last_error_message();

    {
        ScopedFault fault("sstable_rename_before", "error");
        EXPECT_FALSE(db.flush());
        EXPECT_EQ(db.last_error_code(), wedb::kIO);
    }

    std::string value;
    EXPECT_TRUE(db.get("key", &value));
    EXPECT_EQ(value, "value");
    EXPECT_TRUE(db.close());
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    EXPECT_TRUE(db.get("key", &value));
    EXPECT_EQ(value, "value");
}

TEST_F(FaultInjectionTest, ManifestCommitBeforeError)
{
    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    ASSERT_TRUE(db.put("key", "value")) << db.last_error_message();

    {
        ScopedFault fault("manifest_commit_before", "error");
        EXPECT_FALSE(db.flush());
        EXPECT_EQ(db.last_error_code(), wedb::kIO);
    }

    std::string value;
    EXPECT_TRUE(db.get("key", &value));
    EXPECT_EQ(value, "value");
    EXPECT_TRUE(db.close());
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    EXPECT_TRUE(db.get("key", &value));
    EXPECT_EQ(value, "value");
}

TEST_F(FaultInjectionTest, CompactionCommitBeforeError)
{
    // 先用高 trigger 产生两个 L0 文件，避免写入过程中自动 compaction；
    // 再用正常 trigger 打开，显式触发 compaction。
    wedb::DBOptions write_options = small_options();
    write_options.compaction_trigger = 100;
    {
        wedb::DB db;
        ASSERT_TRUE(db.open(dir_, write_options)) << db.last_error_message();
        for (int i = 0; i < 12; ++i) {
            ASSERT_TRUE(db.put(std::string("key-") + std::to_string(i), "v1"))
                << db.last_error_message();
        }
        ASSERT_TRUE(db.flush()) << db.last_error_message();
        for (int i = 0; i < 12; ++i) {
            ASSERT_TRUE(db.put(std::string("key-") + std::to_string(i), "v2"))
                << db.last_error_message();
        }
        ASSERT_TRUE(db.flush()) << db.last_error_message();
        ASSERT_TRUE(db.close());
    }

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    {
        ScopedFault fault("compaction_commit_before", "error");
        EXPECT_FALSE(db.compact());
        EXPECT_EQ(db.last_error_code(), wedb::kIO);
    }

    std::string value;
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(db.get(std::string("key-") + std::to_string(i), &value)) << i;
        EXPECT_EQ(value, "v2") << i;
    }
    EXPECT_TRUE(db.close());
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(db.get(std::string("key-") + std::to_string(i), &value)) << i;
        EXPECT_EQ(value, "v2") << i;
    }
}

TEST_F(FaultInjectionTest, Kill9AfterWalAppend)
{
    const int status = run_kill_child("wal_append_after", [](wedb::DB *db) {
        db->put("killed-key", "killed-value");
    });
    EXPECT_EQ(status, 128 + SIGKILL);

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    std::string value;
    ASSERT_TRUE(db.get("killed-key", &value)) << db.last_error_message();
    EXPECT_EQ(value, "killed-value");
}

TEST_F(FaultInjectionTest, Kill9AfterSSTableRename)
{
    const int status = run_kill_child("sstable_rename_after", [](wedb::DB *db) {
        db->put("persist-key", "persist-value");
        db->flush();
    });
    EXPECT_EQ(status, 128 + SIGKILL);

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    std::string value;
    ASSERT_TRUE(db.get("persist-key", &value)) << db.last_error_message();
    EXPECT_EQ(value, "persist-value");
}

TEST_F(FaultInjectionTest, Kill9AfterManifestCommit)
{
    const int status = run_kill_child("manifest_commit_after", [](wedb::DB *db) {
        db->put("manifest-key", "manifest-value");
        db->flush();
    });
    EXPECT_EQ(status, 128 + SIGKILL);

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    std::string value;
    ASSERT_TRUE(db.get("manifest-key", &value)) << db.last_error_message();
    EXPECT_EQ(value, "manifest-value");
}

TEST_F(FaultInjectionTest, Kill9AfterCompactionCommit)
{
    wedb::DBOptions write_options = small_options();
    write_options.compaction_trigger = 100;
    const int status = run_kill_child(
        "compaction_commit_after",
        [this](wedb::DB *db) {
            for (int i = 0; i < 12; ++i) {
                db->put(std::string("compact-key-") + std::to_string(i), "v1");
            }
            db->flush();
            for (int i = 0; i < 12; ++i) {
                db->put(std::string("compact-key-") + std::to_string(i), "v2");
            }
            db->flush();
            db->close();
            db->open(dir_, small_options());
            db->compact();
        },
        write_options);
    EXPECT_EQ(status, 128 + SIGKILL);

    wedb::DB db;
    ASSERT_TRUE(db.open(dir_, small_options())) << db.last_error_message();
    std::string value;
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(db.get(std::string("compact-key-") + std::to_string(i), &value))
            << i;
        EXPECT_EQ(value, "v2") << i;
    }
}

} // namespace

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
