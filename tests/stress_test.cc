#include "wedb/db.h"

#include "test_util.h"

#include "gtest/gtest.h"

#include <cstdlib>
#include <map>
#include <string>

namespace {

wedb::DBOptions stress_options(void)
{
    wedb::DBOptions options;
    options.create_if_missing = true;
    options.error_if_exists = false;
    options.write_buffer_size = 512;
    options.block_size = 128;
    options.bits_per_key = 8;
    options.compaction_trigger = 2;
    options.num_levels = 3;
    return options;
}

std::string stress_key(int i)
{
    return std::string("stress-key-") + std::to_string(1000 + i);
}

TEST(StressTest, RandomWritesReopenCompaction)
{
    const std::string dir = wedb_test::temp_path("stress");
    wedb_test::remove_tree(dir);

    wedb::DB db;
    ASSERT_TRUE(db.open(dir, stress_options())) << db.last_error_message();

    std::map<std::string, std::string> expected;
    std::srand(0x5EED1234);
    const int key_count = 64;
    int operations = 1500;
    const char *operations_env = std::getenv("WEDB_STRESS_OPS");
    if (operations_env != nullptr) {
        const int parsed = std::atoi(operations_env);
        if (parsed > 0) {
            operations = parsed;
        }
    }
    for (int step = 0; step < operations; ++step) {
        const int key_index = std::rand() % key_count;
        const std::string key = stress_key(key_index);
        const int op = std::rand() % 10;
        if (op < 7) {
            const std::string value = std::string("value-") + std::to_string(step);
            ASSERT_TRUE(db.put(key, value)) << db.last_error_message();
            expected[key] = value;
        } else if (op < 9) {
            ASSERT_TRUE(db.remove(key)) << db.last_error_message();
            expected.erase(key);
        } else {
            std::string value;
            std::map<std::string, std::string>::const_iterator iter = expected.find(key);
            if (iter == expected.end()) {
                EXPECT_FALSE(db.get(key, &value));
            } else {
                ASSERT_TRUE(db.get(key, &value)) << db.last_error_message();
                EXPECT_EQ(value, iter->second);
            }
        }

        if ((step % 250) == 249) {
            ASSERT_TRUE(db.flush()) << db.last_error_message();
            ASSERT_TRUE(db.compact()) << db.last_error_message();
            ASSERT_TRUE(db.close());
            ASSERT_TRUE(db.open(dir, stress_options())) << db.last_error_message();

            for (std::map<std::string, std::string>::const_iterator iter = expected.begin();
                 iter != expected.end(); ++iter) {
                std::string value;
                ASSERT_TRUE(db.get(iter->first, &value)) << iter->first;
                EXPECT_EQ(value, iter->second);
            }
        }
    }

    ASSERT_TRUE(db.flush()) << db.last_error_message();
    ASSERT_TRUE(db.compact()) << db.last_error_message();

    std::map<std::string, std::string> actual;
    ASSERT_TRUE(db.scan("", "", [&actual](const std::string &key,
                                          const std::string &value) {
        actual[key] = value;
        return true;
    })) << db.last_error_message();

    ASSERT_EQ(actual.size(), expected.size());
    for (std::map<std::string, std::string>::const_iterator iter = expected.begin();
         iter != expected.end(); ++iter) {
        std::map<std::string, std::string>::const_iterator found = actual.find(iter->first);
        ASSERT_TRUE(found != actual.end()) << iter->first;
        EXPECT_EQ(found->second, iter->second);
    }

    ASSERT_TRUE(db.close());
    ASSERT_TRUE(db.open(dir, stress_options())) << db.last_error_message();
    for (std::map<std::string, std::string>::const_iterator iter = expected.begin();
         iter != expected.end(); ++iter) {
        std::string value;
        ASSERT_TRUE(db.get(iter->first, &value)) << iter->first;
        EXPECT_EQ(value, iter->second);
    }
    ASSERT_TRUE(db.close());

    wedb_test::remove_tree(dir);
}

} // namespace

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
