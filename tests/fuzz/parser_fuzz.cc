// 独立的解析器随机输入驱动。用 g++ + ASAN/UBSAN 编译即可运行；
// 如果环境有 clang，也可以把这个函数改成 LLVMFuzzerTestOneInput。
#include "block.h"
#include "entry.h"
#include "env.h"
#include "manifest.h"
#include "table_reader.h"
#include "version.h"
#include "wal.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <memory>
#include <random>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

std::string temp_path_(int index)
{
    return "/tmp/wedb_parser_fuzz_" + std::to_string(static_cast<long long>(::getpid())) +
           "_" + std::to_string(index);
}

bool write_bytes(const std::string &path, const std::string &data)
{
    const int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        return false;
    }
    size_t written = 0;
    while (written < data.size()) {
        const ssize_t n = ::write(fd, data.data() + written, data.size() - written);
        if (n <= 0) {
            ::close(fd);
            return false;
        }
        written += static_cast<size_t>(n);
    }
    ::close(fd);
    return true;
}

void fuzz_one(const std::string &data, int index)
{
    // 纯内存解析器。
    wedb::Entry entry;
    size_t consumed = 0;
    entry.decode(data.data(), data.size(), &consumed);

    wedb::BlockReader block;
    block.parse(data);

    const std::string path = temp_path_(index);
    if (!write_bytes(path, data)) {
        return;
    }

    // 文件格式解析器。所有失败都只应体现为返回值，不应崩溃。
    wedb::Version version;
    uint64_t last_sequence = 0;
    uint64_t next_file_number = 0;
    uint64_t log_number = 0;
    wedb::load_manifest(path, 6, &version, &last_sequence, &next_file_number,
                        &log_number);

    std::vector<wedb::Entry> entries;
    bool truncated = false;
    wedb::read_wal(path, &entries, &truncated);

    {
        wedb::TableReader reader;
        if (reader.open(path, 1)) {
            std::unique_ptr<wedb::Iterator> iter = reader.new_iterator();
            iter->seek("");
            while (iter->valid()) {
                iter->entry();
                iter->next();
            }
            wedb::Entry value;
            reader.get(data.substr(0, data.size() > 64 ? 64 : data.size()), &value);
        }
    }

    ::unlink(path.c_str());
}

} // namespace

int main(int argc, char **argv)
{
    int iterations = 5000;
    if (argc > 1) {
        iterations = std::atoi(argv[1]);
        if (iterations <= 0) {
            std::fprintf(stderr, "invalid iterations\n");
            return 1;
        }
    }

    std::mt19937 rng(0xC0FFEEU);
    std::uniform_int_distribution<int> length_dist(0, 512);
    std::uniform_int_distribution<int> byte_dist(0, 255);
    std::vector<std::string> seeds;
    seeds.push_back(std::string());
    seeds.push_back(std::string(64, '\0'));
    seeds.push_back(std::string(64, static_cast<char>(0xFF)));
    for (int i = 0; i < iterations; ++i) {
        std::string input;
        if (!seeds.empty() && (i % 97) == 0) {
            input = seeds[static_cast<size_t>(i / 97) % seeds.size()];
        } else {
            const int length = length_dist(rng);
            input.resize(static_cast<size_t>(length));
            for (int j = 0; j < length; ++j) {
                input[static_cast<size_t>(j)] =
                    static_cast<char>(byte_dist(rng));
            }
        }
        fuzz_one(input, i);
    }

    std::printf("parser fuzz passed: %d inputs\n", iterations);
    return 0;
}
