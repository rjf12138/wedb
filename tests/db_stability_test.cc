#include "wedb/db.h"
#include "wedb/error.h"

#include "env.h"
#include "manifest.h"
#include "table_reader.h"
#include "test_util.h"
#include "version.h"

#include "gtest/gtest.h"

#include <cstdint>
#include <string>
#include <vector>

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

std::string key_of(int i)
{
    return std::string("key-") + std::to_string(10000 + i);
}

class DBStabilityTest : public ::testing::Test {
protected:
    void SetUp(void) override
    {
        dir_ = wedb_test::temp_path("db_stability");
        wedb_test::remove_tree(dir_);
        ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    }

    void TearDown(void) override
    {
        if (db_.is_open()) {
            db_.close();
        }
        wedb_test::remove_tree(dir_);
    }

    std::string manifest_path(void) const
    {
        return wedb::path_join(dir_, "MANIFEST");
    }

protected:
    std::string dir_;
    wedb::DB db_;
};

TEST_F(DBStabilityTest, BoundaryArgumentsAndWalReplay)
{
    const std::string max_key(0xFFFFU, 'k');
    ASSERT_TRUE(db_.put(max_key, "max-key-value")) << db_.last_error_message();
    std::string value;
    ASSERT_TRUE(db_.get(max_key, &value));
    EXPECT_EQ(value, "max-key-value");

    const std::string too_long_key(0x10000U, 'k');
    EXPECT_FALSE(db_.put(too_long_key, "value"));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);

    const std::string too_large_value(0x1000000U, 'v');
    EXPECT_FALSE(db_.put("large-value", too_large_value));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);

    EXPECT_FALSE(db_.put("", "value"));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);
    EXPECT_FALSE(db_.remove(""));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);
    EXPECT_FALSE(db_.get("", &value));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);
    EXPECT_FALSE(db_.scan("", "", nullptr));
    EXPECT_EQ(db_.last_error_code(), wedb::kInvalidArgument);
    EXPECT_FALSE(db_.get("missing", &value));
    EXPECT_EQ(db_.last_error_code(), wedb::kNotFound);

    ASSERT_TRUE(db_.put("wal-replay-key", "wal-replay-value"));
    ASSERT_TRUE(db_.close());
    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    ASSERT_TRUE(db_.get("wal-replay-key", &value));
    EXPECT_EQ(value, "wal-replay-value");
    ASSERT_TRUE(db_.get(max_key, &value));
}

TEST_F(DBStabilityTest, CompactionKeepsLatestVersion)
{
    const int count = 24;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.put(key_of(i), "v1")) << db_.last_error_message();
    }
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();

    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.put(key_of(i), "v2")) << db_.last_error_message();
    }
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.compact()) << db_.last_error_message();

    std::string value;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.get(key_of(i), &value)) << i;
        EXPECT_EQ(value, "v2") << i;
    }

    ASSERT_TRUE(db_.close());
    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.get(key_of(i), &value)) << i;
        EXPECT_EQ(value, "v2") << i;
    }
}

TEST_F(DBStabilityTest, AllTombstonesCompaction)
{
    const int count = 20;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.put(key_of(i), "value")) << db_.last_error_message();
    }
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.remove(key_of(i))) << db_.last_error_message();
    }
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.compact()) << db_.last_error_message();

    std::size_t scanned = 0;
    ASSERT_TRUE(db_.scan("", "", [&scanned](const std::string &,
                                            const std::string &) {
        ++scanned;
        return true;
    })) << db_.last_error_message();
    EXPECT_EQ(scanned, 0U);

    ASSERT_TRUE(db_.close());
    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    scanned = 0;
    ASSERT_TRUE(db_.scan("", "", [&scanned](const std::string &,
                                            const std::string &) {
        ++scanned;
        return true;
    }));
    EXPECT_EQ(scanned, 0U);
}

TEST_F(DBStabilityTest, OrphanTablesAndTempFilesAreCleanedOnOpen)
{
    ASSERT_TRUE(db_.put("persist", "value")) << db_.last_error_message();
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.close());

    const std::string orphan = wedb::path_join(
        wedb::path_join(dir_, "L0"), "999.sst");
    const std::string temp = orphan + ".tmp";
    ASSERT_TRUE(wedb::write_file_atomic(orphan, "orphan-data"));
    ASSERT_TRUE(wedb::write_file_atomic(temp, "temp-data"));

    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    EXPECT_FALSE(wedb::file_exists(orphan));
    EXPECT_FALSE(wedb::file_exists(temp));
    std::string value;
    ASSERT_TRUE(db_.get("persist", &value));
    EXPECT_EQ(value, "value");
}

TEST_F(DBStabilityTest, ManifestBackupIsUsedWhenMainIsCorrupt)
{
    ASSERT_TRUE(db_.put("backup-key", "backup-value")) << db_.last_error_message();
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.put("newer-key", "newer-value")) << db_.last_error_message();
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.close());

    ASSERT_TRUE(wedb::file_exists(manifest_path() + ".bak"));
    ASSERT_TRUE(wedb::write_file_atomic(manifest_path(), "broken manifest\n"));

    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    std::string value;
    ASSERT_TRUE(db_.get("backup-key", &value)) << db_.last_error_message();
    EXPECT_EQ(value, "backup-value");
}

TEST_F(DBStabilityTest, CorruptTableBlockPropagatesToScan)
{
    const int count = 40;
    for (int i = 0; i < count; ++i) {
        ASSERT_TRUE(db_.put(key_of(i), std::string("value-") + std::to_string(i)))
            << db_.last_error_message();
    }
    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.close());

    wedb::Version version;
    uint64_t last_sequence = 0;
    uint64_t next_file_number = 0;
    uint64_t log_number = 0;
    ASSERT_TRUE(wedb::load_manifest(manifest_path(), small_options().num_levels,
                                    &version, &last_sequence, &next_file_number,
                                    &log_number));
    bool found = false;
    wedb::FileMetaData meta;
    for (int level = 0; level < version.num_levels() && !found; ++level) {
        if (!version.files(level).empty()) {
            meta = version.files(level)[0];
            found = true;
        }
    }
    ASSERT_TRUE(found);
    const std::string table_path = wedb::path_join(
        wedb::path_join(dir_, std::string("L") + std::to_string(meta.level)),
        std::to_string(meta.number) + ".sst");

    wedb::TableReader reader;
    ASSERT_TRUE(reader.open(table_path, meta.number));
    ASSERT_FALSE(reader.index().empty());
    const uint64_t block_offset = reader.index()[0].offset;

    std::string table_data;
    ASSERT_TRUE(wedb::read_file(table_path, &table_data));
    ASSERT_LT(block_offset, table_data.size());
    table_data[static_cast<size_t>(block_offset)] ^= 0x5A;
    ASSERT_TRUE(wedb::write_file_atomic(table_path, table_data));

    ASSERT_TRUE(db_.open(dir_, small_options())) << db_.last_error_message();
    bool scan_ok = db_.scan("", "", [](const std::string &, const std::string &) {
        return true;
    });
    EXPECT_FALSE(scan_ok);
    EXPECT_EQ(db_.last_error_code(), wedb::kCorruption);
}

} // namespace

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
