#include "wedb/collections.h"
#include "wedb/db.h"

#include "error_code.h"
#include "test_util.h"

#include "gtest/gtest.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

wedb::DBOptions test_options(void)
{
    wedb::DBOptions options;
    options.create_if_missing = true;
    options.error_if_exists = false;
    options.write_buffer_size = 2048;
    options.block_size = 128;
    options.bits_per_key = 8;
    options.compaction_trigger = 3;
    options.num_levels = 3;
    return options;
}

class CollectionsTest : public ::testing::Test {
protected:
    void SetUp(void) override
    {
        dir_ = wedb_test::temp_path("collections");
        wedb_test::remove_tree(dir_);
        ASSERT_TRUE(db_.open(dir_, test_options())) << db_.last_error_message();
        collections_.reset(new wedb::Collections(&db_));
    }

    void TearDown(void) override
    {
        collections_.reset();
        if (db_.is_open()) {
            db_.close();
        }
        wedb_test::remove_tree(dir_);
    }

protected:
    std::string dir_;
    wedb::DB db_;
    std::unique_ptr<wedb::Collections> collections_;
};

TEST_F(CollectionsTest, SetBasics)
{
    wedb::Collections *set = collections_.get();

    ASSERT_TRUE(set->set_add("tags", "alpha")) << set->last_error_message();
    ASSERT_TRUE(set->set_add("tags", "beta")) << set->last_error_message();
    ASSERT_TRUE(set->set_add("tags", "alpha")) << set->last_error_message();

    EXPECT_TRUE(set->set_contains("tags", "alpha"));
    EXPECT_TRUE(set->set_contains("tags", "beta"));
    EXPECT_FALSE(set->set_contains("tags", "gamma"));
    EXPECT_EQ(set->last_error_code(), ERROR_Code_NotFound);

    std::vector<std::string> members;
    ASSERT_TRUE(set->set_scan("tags", [&members](const std::string &member) {
        members.push_back(member);
        return true;
    })) << set->last_error_message();
    EXPECT_EQ(members.size(), 2U);
    EXPECT_EQ(std::set<std::string>(members.begin(), members.end()),
              std::set<std::string>({"alpha", "beta"}));

    ASSERT_TRUE(set->set_remove("tags", "beta")) << set->last_error_message();
    EXPECT_FALSE(set->set_contains("tags", "beta"));

    members.clear();
    ASSERT_TRUE(set->set_scan("tags", [&members](const std::string &member) {
        members.push_back(member);
        return true;
    }));
    ASSERT_EQ(members.size(), 1U);
    EXPECT_EQ(members[0], "alpha");

    // 删除不存在的成员是幂等操作。
    EXPECT_TRUE(set->set_remove("tags", "beta")) << set->last_error_message();
}

TEST_F(CollectionsTest, SetBinaryMembersAndNameIsolation)
{
    wedb::Collections *set = collections_.get();
    const std::string binary_member("a\0b", 3);

    ASSERT_TRUE(set->set_add("tag", "")) << set->last_error_message();
    ASSERT_TRUE(set->set_add("tag", binary_member)) << set->last_error_message();
    ASSERT_TRUE(set->set_add("tag2", "other")) << set->last_error_message();

    EXPECT_TRUE(set->set_contains("tag", ""));
    EXPECT_TRUE(set->set_contains("tag", binary_member));
    EXPECT_FALSE(set->set_contains("tag", "other"));

    std::vector<std::string> members;
    ASSERT_TRUE(set->set_scan("tag", [&members](const std::string &member) {
        members.push_back(member);
        return true;
    })) << set->last_error_message();
    EXPECT_EQ(members.size(), 2U);
    EXPECT_NE(std::find(members.begin(), members.end(), binary_member), members.end());

    members.clear();
    ASSERT_TRUE(set->set_scan("tag2", [&members](const std::string &member) {
        members.push_back(member);
        return true;
    })) << set->last_error_message();
    ASSERT_EQ(members.size(), 1U);
    EXPECT_EQ(members[0], "other");
}

TEST_F(CollectionsTest, SetScanCanStopEarly)
{
    wedb::Collections *set = collections_.get();
    for (int i = 0; i < 10; ++i) {
        ASSERT_TRUE(set->set_add("early", std::string("m") + std::to_string(i)))
            << set->last_error_message();
    }

    int visited = 0;
    ASSERT_TRUE(set->set_scan("early", [&visited](const std::string &) {
        ++visited;
        return visited < 3;
    })) << set->last_error_message();
    EXPECT_EQ(visited, 3);
}

TEST_F(CollectionsTest, ReservedPrefixIsUsed)
{
    const std::string prefix("\0WEDB:COL:v1:", 13);
    ASSERT_TRUE(collections_->set_add("set", "member"))
        << collections_->last_error_message();
    ASSERT_TRUE(collections_->list_push_back("list", "value"))
        << collections_->last_error_message();
    ASSERT_TRUE(collections_->map_put("map", "field", "value"))
        << collections_->last_error_message();

    std::size_t count = 0;
    ASSERT_TRUE(db_.scan("", "", [&prefix, &count](const std::string &key,
                                                   const std::string &) {
        EXPECT_EQ(key.compare(0, prefix.size(), prefix), 0) << key;
        ++count;
        return true;
    })) << db_.last_error_message();
    EXPECT_EQ(count, 3U);
}

TEST_F(CollectionsTest, ListBasicsAndNumericOrder)
{
    wedb::Collections *list = collections_.get();
    for (int i = 0; i < 12; ++i) {
        uint64_t index = 0;
        ASSERT_TRUE(list->list_push_back("numbers", std::string("v") + std::to_string(i),
                                         &index))
            << list->last_error_message();
        EXPECT_EQ(index, static_cast<uint64_t>(i));
    }

    uint64_t size = 0;
    ASSERT_TRUE(list->list_size("numbers", &size)) << list->last_error_message();
    EXPECT_EQ(size, 12U);

    std::string value;
    ASSERT_TRUE(list->list_get("numbers", 0, &value));
    EXPECT_EQ(value, "v0");
    ASSERT_TRUE(list->list_get("numbers", 11, &value));
    EXPECT_EQ(value, "v11");

    ASSERT_TRUE(list->list_set("numbers", 2, "updated")) << list->last_error_message();
    ASSERT_TRUE(list->list_get("numbers", 2, &value));
    EXPECT_EQ(value, "updated");

    ASSERT_TRUE(list->list_remove("numbers", 3)) << list->last_error_message();
    EXPECT_FALSE(list->list_get("numbers", 3, &value));
    EXPECT_EQ(list->last_error_code(), ERROR_Code_NotFound);

    uint64_t next_index = 0;
    ASSERT_TRUE(list->list_push_back("numbers", "tail", &next_index))
        << list->last_error_message();
    EXPECT_EQ(next_index, 12U);

    std::vector<uint64_t> indices;
    std::vector<std::string> values;
    ASSERT_TRUE(list->list_scan("numbers", [&](uint64_t index, const std::string &item) {
        indices.push_back(index);
        values.push_back(item);
        return true;
    })) << list->last_error_message();
    ASSERT_EQ(indices.size(), 12U);
    ASSERT_EQ(values.size(), 12U);
    EXPECT_EQ(values[2], "updated");
    EXPECT_EQ(values.back(), "tail");
    for (size_t i = 1; i < indices.size(); ++i) {
        EXPECT_LT(indices[i - 1], indices[i]);
    }
    EXPECT_EQ(std::find(indices.begin(), indices.end(), 3U), indices.end());

    EXPECT_FALSE(list->list_set("numbers", 99, "missing"));
    EXPECT_EQ(list->last_error_code(), ERROR_Code_NotFound);
    EXPECT_TRUE(list->list_remove("numbers", 99)) << list->last_error_message();
}

TEST_F(CollectionsTest, ListIsolationEmptyAndEarlyStop)
{
    wedb::Collections *list = collections_.get();

    uint64_t size = 123;
    ASSERT_TRUE(list->list_size("empty", &size)) << list->last_error_message();
    EXPECT_EQ(size, 0U);

    uint64_t index = 123;
    ASSERT_TRUE(list->list_push_back("empty", "first", &index))
        << list->last_error_message();
    EXPECT_EQ(index, 0U);

    ASSERT_TRUE(list->list_push_back("other", "other-value")) << list->last_error_message();
    std::string value;
    ASSERT_TRUE(list->list_get("empty", 0, &value));
    EXPECT_EQ(value, "first");
    ASSERT_TRUE(list->list_get("other", 0, &value));
    EXPECT_EQ(value, "other-value");

    for (int i = 0; i < 5; ++i) {
        ASSERT_TRUE(list->list_push_back("early", std::string("e") + std::to_string(i)))
            << list->last_error_message();
    }

    int visited = 0;
    ASSERT_TRUE(list->list_scan("early", [&visited](uint64_t, const std::string &) {
        ++visited;
        return visited < 2;
    })) << list->last_error_message();
    EXPECT_EQ(visited, 2);
}

TEST_F(CollectionsTest, MapBasicsBinaryAndIsolation)
{
    wedb::Collections *map = collections_.get();
    const std::string binary_value("v\0alue", 6);

    ASSERT_TRUE(map->map_put("config", "host", "localhost"))
        << map->last_error_message();
    ASSERT_TRUE(map->map_put("config", "port", "8080")) << map->last_error_message();
    ASSERT_TRUE(map->map_put("config", "host", "127.0.0.1"))
        << map->last_error_message();
    ASSERT_TRUE(map->map_put("config", "", binary_value)) << map->last_error_message();
    ASSERT_TRUE(map->map_put("config2", "host", "other"))
        << map->last_error_message();

    std::string value;
    ASSERT_TRUE(map->map_get("config", "host", &value));
    EXPECT_EQ(value, "127.0.0.1");
    ASSERT_TRUE(map->map_get("config", "", &value));
    EXPECT_EQ(value, binary_value);
    ASSERT_TRUE(map->map_get("config2", "host", &value));
    EXPECT_EQ(value, "other");

    EXPECT_FALSE(map->map_get("config", "missing", &value));
    EXPECT_EQ(map->last_error_code(), ERROR_Code_NotFound);

    std::size_t count = 0;
    ASSERT_TRUE(map->map_scan("config", [&count, &binary_value](const std::string &field,
                                                               const std::string &item) {
        ++count;
        if (field == "host") {
            EXPECT_EQ(item, "127.0.0.1");
        } else if (field == "port") {
            EXPECT_EQ(item, "8080");
        } else if (field.empty()) {
            EXPECT_EQ(item, binary_value);
        } else {
            ADD_FAILURE() << "unexpected field: " << field;
        }
        return true;
    })) << map->last_error_message();
    EXPECT_EQ(count, 3U);

    ASSERT_TRUE(map->map_remove("config", "port")) << map->last_error_message();
    EXPECT_FALSE(map->map_get("config", "port", &value));
    EXPECT_TRUE(map->map_remove("config", "port")) << map->last_error_message();
}

TEST_F(CollectionsTest, MapScanCanStopEarly)
{
    wedb::Collections *map = collections_.get();
    for (int i = 0; i < 10; ++i) {
        ASSERT_TRUE(map->map_put("early", std::string("f") + std::to_string(i), "v"))
            << map->last_error_message();
    }

    int visited = 0;
    ASSERT_TRUE(map->map_scan("early", [&visited](const std::string &,
                                                  const std::string &) {
        ++visited;
        return visited < 4;
    })) << map->last_error_message();
    EXPECT_EQ(visited, 4);
}

TEST_F(CollectionsTest, PersistsAcrossFlushCompactionAndReopen)
{
    const int set_count = 300;
    const int list_count = 200;
    const int map_count = 100;

    wedb::Collections *collections = collections_.get();
    for (int i = 0; i < set_count; ++i) {
        ASSERT_TRUE(collections->set_add("persist_set", std::string("member-") +
                                                             std::to_string(i)))
            << collections->last_error_message();
    }
    for (int i = 0; i < list_count; ++i) {
        ASSERT_TRUE(collections->list_push_back("persist_list",
                                                std::string("item-") + std::to_string(i)))
            << collections->last_error_message();
    }
    for (int i = 0; i < map_count; ++i) {
        ASSERT_TRUE(collections->map_put("persist_map", std::string("field-") +
                                                             std::to_string(i),
                                         std::string("value-") + std::to_string(i)))
            << collections->last_error_message();
    }

    ASSERT_TRUE(db_.flush()) << db_.last_error_message();
    ASSERT_TRUE(db_.compact()) << db_.last_error_message();

    collections_.reset();
    ASSERT_TRUE(db_.close());
    ASSERT_TRUE(db_.open(dir_, test_options())) << db_.last_error_message();
    collections_.reset(new wedb::Collections(&db_));

    std::size_t set_size = 0;
    ASSERT_TRUE(collections_->set_scan("persist_set", [&set_size](const std::string &) {
        ++set_size;
        return true;
    })) << collections_->last_error_message();
    EXPECT_EQ(set_size, static_cast<std::size_t>(set_count));

    uint64_t list_size = 0;
    ASSERT_TRUE(collections_->list_size("persist_list", &list_size))
        << collections_->last_error_message();
    EXPECT_EQ(list_size, static_cast<uint64_t>(list_count));

    std::string value;
    ASSERT_TRUE(collections_->list_get("persist_list", 0, &value));
    EXPECT_EQ(value, "item-0");
    ASSERT_TRUE(collections_->list_get("persist_list", list_count - 1, &value));
    EXPECT_EQ(value, std::string("item-") + std::to_string(list_count - 1));

    uint64_t last_index = 0;
    uint64_t scanned = 0;
    ASSERT_TRUE(collections_->list_scan("persist_list",
                                        [&](uint64_t index, const std::string &item) {
        EXPECT_EQ(index, scanned);
        EXPECT_EQ(item, std::string("item-") + std::to_string(scanned));
        last_index = index;
        ++scanned;
        return true;
    })) << collections_->last_error_message();
    EXPECT_EQ(scanned, static_cast<uint64_t>(list_count));
    EXPECT_EQ(last_index, static_cast<uint64_t>(list_count - 1));

    ASSERT_TRUE(collections_->map_get("persist_map", "field-50", &value));
    EXPECT_EQ(value, "value-50");
    EXPECT_FALSE(collections_->map_get("persist_map", "field-100", &value));

    std::size_t map_size = 0;
    ASSERT_TRUE(collections_->map_scan("persist_map", [&map_size](const std::string &,
                                                                   const std::string &) {
        ++map_size;
        return true;
    })) << collections_->last_error_message();
    EXPECT_EQ(map_size, static_cast<std::size_t>(map_count));
}

TEST_F(CollectionsTest, InvalidArgumentsAndClosedDB)
{
    wedb::Collections *collections = collections_.get();
    const std::string huge(70000, 'x');

    EXPECT_FALSE(collections->set_add("", "member"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->set_add(huge, "member"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->set_add("set", huge));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);

    EXPECT_FALSE(collections->list_push_back("", "value"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->list_push_back(huge, "value"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->list_get("list", 0, nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->list_size("list", nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);

    EXPECT_FALSE(collections->map_put("", "field", "value"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->map_put("map", huge, "value"));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->map_get("map", "field", nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);

    EXPECT_FALSE(collections->set_scan("set", nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->list_scan("list", nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);
    EXPECT_FALSE(collections->map_scan("map", nullptr));
    EXPECT_EQ(collections->last_error_code(), ERROR_Code_InvalidArgument);

    // 成功操作会清除上一次错误。
    ASSERT_TRUE(collections->set_add("valid", "member"));
    EXPECT_EQ(collections->last_error_code(), ERROR_OK);
    EXPECT_TRUE(collections->last_error_message().empty());

    wedb::Collections no_db(nullptr);
    EXPECT_FALSE(no_db.set_add("set", "member"));
    EXPECT_EQ(no_db.last_error_code(), ERROR_Code_Internal);

    collections_.reset();
    ASSERT_TRUE(db_.close());
    wedb::Collections closed(&db_);
    EXPECT_FALSE(closed.map_put("map", "field", "value"));
    EXPECT_EQ(closed.last_error_code(), ERROR_Code_Internal);
}

} // namespace

int main(int argc, char **argv)
{
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
