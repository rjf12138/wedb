#include "coding.h"
#include "comparator.h"
#include "env.h"
#include "iterator.h"
#include "manifest.h"
#include "table_reader.h"
#include "version.h"
#include "wal.h"

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

const int kDiagLevels = 64;

void usage(const char *program)
{
    std::cout << "usage:" << std::endl;
    std::cout << "  " << program << " <db_dir> info" << std::endl;
    std::cout << "  " << program << " <db_dir> check" << std::endl;
    std::cout << "  " << program << " <db_dir> dump-manifest" << std::endl;
    std::cout << "  " << program << " <db_dir> dump-wal [log_number]" << std::endl;
}

bool parse_table_name(const std::string &name, uint64_t *number)
{
    const std::string suffix = ".sst";
    if (number == nullptr || name.size() <= suffix.size() ||
        name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0) {
        return false;
    }
    const std::string digits = name.substr(0, name.size() - suffix.size());
    if (digits.empty()) {
        return false;
    }
    uint64_t value = 0;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (digits[i] < '0' || digits[i] > '9') {
            return false;
        }
        value = value * 10 + static_cast<uint64_t>(digits[i] - '0');
    }
    *number = value;
    return true;
}

std::string hex_preview(const std::string &data, size_t limit)
{
    if (data.size() <= limit) {
        return wedb::hex_encode(data);
    }
    return wedb::hex_encode(data.substr(0, limit)) + "...";
}

std::string human_size(uint64_t bytes)
{
    if (bytes < 1024) {
        return std::to_string(bytes) + " B";
    }
    if (bytes < 1024 * 1024) {
        return std::to_string(bytes / 1024) + " KiB";
    }
    return std::to_string(bytes / (1024 * 1024)) + " MiB";
}

bool read_manifest(const std::string &root, wedb::Version *version,
                   uint64_t *last_sequence, uint64_t *next_file_number,
                   uint64_t *log_number, std::string *used_path)
{
    const std::string manifest = wedb::path_join(root, "MANIFEST");
    const std::string backup = manifest + ".bak";
    if (wedb::file_exists(manifest) &&
        wedb::load_manifest(manifest, kDiagLevels, version, last_sequence,
                            next_file_number, log_number)) {
        if (used_path != nullptr) {
            *used_path = manifest;
        }
        return true;
    }
    if (wedb::file_exists(backup) &&
        wedb::load_manifest(backup, kDiagLevels, version, last_sequence,
                            next_file_number, log_number)) {
        if (used_path != nullptr) {
            *used_path = backup;
        }
        return true;
    }
    return false;
}

bool table_exists(const std::string &root, const wedb::FileMetaData &file,
                  std::string *path, uint64_t *actual_size, std::string *error)
{
    const std::string level = std::string("L") + std::to_string(file.level);
    *path = wedb::path_join(wedb::path_join(root, level),
                            std::to_string(file.number) + ".sst");
    if (!wedb::file_size(*path, actual_size)) {
        *error = "missing or unreadable: " + *path;
        return false;
    }
    if (*actual_size != file.file_size) {
        *error = "size mismatch: expected " + std::to_string(file.file_size) +
                 ", actual " + std::to_string(*actual_size);
        return false;
    }
    return true;
}

void collect_logs(const std::string &root, std::vector<uint64_t> *logs)
{
    logs->clear();
    std::vector<std::string> names;
    if (!wedb::list_dir(root, &names)) {
        return;
    }
    for (size_t i = 0; i < names.size(); ++i) {
        uint64_t number = 0;
        if (wedb::parse_log_file_name(names[i], &number)) {
            logs->push_back(number);
        }
    }
    std::sort(logs->begin(), logs->end());
}

int command_info(const std::string &root)
{
    std::cout << "db: " << root << std::endl;
    const std::string manifest = wedb::path_join(root, "MANIFEST");
    const std::string backup = manifest + ".bak";
    std::cout << "manifest: " << (wedb::file_exists(manifest) ? "present" : "missing")
              << " (" << manifest << ")" << std::endl;
    std::cout << "manifest_backup: " << (wedb::file_exists(backup) ? "present" : "missing")
              << " (" << backup << ")" << std::endl;

    wedb::Version version;
    uint64_t last_sequence = 0;
    uint64_t next_file_number = 0;
    uint64_t log_number = 0;
    std::string used_path;
    const bool loaded = read_manifest(root, &version, &last_sequence,
                                      &next_file_number, &log_number, &used_path);
    if (!loaded) {
        std::cout << "manifest_status: invalid or missing" << std::endl;
    } else {
        std::cout << "manifest_status: ok" << std::endl;
        if (used_path == backup) {
            std::cout << "manifest_source: backup" << std::endl;
        }
        std::cout << "last_sequence: " << last_sequence << std::endl;
        std::cout << "next_file_number: " << next_file_number << std::endl;
        std::cout << "log_number: " << log_number << std::endl;
    }

    if (loaded) {
        for (int level = 0; level < version.num_levels(); ++level) {
            const std::vector<wedb::FileMetaData> &files = version.files(level);
            if (files.empty()) {
                continue;
            }
            std::cout << "L" << level << ": files=" << files.size()
                      << " bytes=" << version.level_bytes(level) << std::endl;
            for (size_t i = 0; i < files.size(); ++i) {
                std::cout << "  file=" << files[i].number
                          << " size=" << files[i].file_size
                          << " max_seq=" << files[i].max_seq
                          << " smallest=" << hex_preview(files[i].smallest_key, 16)
                          << " largest=" << hex_preview(files[i].largest_key, 16)
                          << std::endl;
            }
        }
    }

    std::vector<uint64_t> logs;
    collect_logs(root, &logs);
    std::cout << "wal_count: " << logs.size() << std::endl;
    for (size_t i = 0; i < logs.size(); ++i) {
        const std::string path = wedb::path_join(root, wedb::log_file_name(logs[i]));
        uint64_t size = 0;
        wedb::file_size(path, &size);
        std::cout << "  " << wedb::log_file_name(logs[i]) << ": " << human_size(size)
                  << std::endl;
    }

    std::string lock_path = wedb::path_join(root, "LOCK");
    std::cout << "lock_file: " << (wedb::file_exists(lock_path) ? "present" : "missing")
              << std::endl;
    if (!loaded) {
        return 1;
    }
    return 0;
}

bool check_table(const std::string &root, const wedb::FileMetaData &file)
{
    std::string path;
    std::string error;
    uint64_t size = 0;
    if (!table_exists(root, file, &path, &size, &error)) {
        std::cout << "  [FAIL] L" << file.level << "/" << file.number
                  << ".sst: " << error << std::endl;
        return false;
    }

    wedb::TableReader reader;
    if (!reader.open(path, file.number)) {
        std::cout << "  [FAIL] " << path << ": cannot open/validate table" << std::endl;
        return false;
    }

    wedb::BytewiseComparator compare;
    std::unique_ptr<wedb::Iterator> iter = reader.new_iterator();
    iter->seek("");
    uint64_t count = 0;
    std::string previous;
    std::string first_key;
    bool first = true;
    bool ordered = true;
    while (iter->valid()) {
        const wedb::Entry &entry = iter->entry();
        if (first) {
            first_key = entry.key();
            first = false;
        } else if (compare.compare(previous, entry.key()) >= 0) {
            ordered = false;
        }
        previous = entry.key();
        ++count;
        iter->next();
    }

    if (iter->corrupted() || reader.corrupted()) {
        std::cout << "  [FAIL] " << path << ": corrupted data block" << std::endl;
        return false;
    }
    if (!ordered) {
        std::cout << "  [FAIL] " << path << ": keys are not strictly ordered" << std::endl;
        return false;
    }
    if (!first && compare.compare(first_key, file.smallest_key) != 0) {
        std::cout << "  [WARN] " << path << ": smallest key metadata mismatch" << std::endl;
    }
    if (!first && compare.compare(previous, file.largest_key) != 0) {
        std::cout << "  [WARN] " << path << ": largest key metadata mismatch" << std::endl;
    }
    std::cout << "  [OK] " << path << ": bytes=" << size << " entries=" << count
              << std::endl;
    return true;
}

int command_check(const std::string &root)
{
    bool ok = true;
    const std::string manifest = wedb::path_join(root, "MANIFEST");
    const std::string backup = manifest + ".bak";
    wedb::Version version;
    uint64_t last_sequence = 0;
    uint64_t next_file_number = 0;
    uint64_t log_number = 0;
    std::string used_path;
    const bool loaded = read_manifest(root, &version, &last_sequence,
                                      &next_file_number, &log_number, &used_path);

    std::cout << "db: " << root << std::endl;
    if (!loaded) {
        std::cout << "  [FAIL] MANIFEST invalid or missing: " << manifest << std::endl;
        if (wedb::file_exists(backup)) {
            std::cout << "         backup also invalid: " << backup << std::endl;
        }
        ok = false;
    } else {
        std::cout << "  [OK] manifest: " << used_path << std::endl;
        if (used_path == backup) {
            std::cout << "  [WARN] using MANIFEST.bak; main manifest is invalid"
                      << std::endl;
        }
        std::cout << "       last_sequence=" << last_sequence
                  << " next_file_number=" << next_file_number
                  << " log_number=" << log_number << std::endl;
    }

    if (loaded) {
        for (int level = 0; level < version.num_levels(); ++level) {
            const std::vector<wedb::FileMetaData> &files = version.files(level);
            for (size_t i = 0; i < files.size(); ++i) {
                if (!check_table(root, files[i])) {
                    ok = false;
                }
            }
        }
    }

    std::vector<uint64_t> logs;
    collect_logs(root, &logs);
    for (size_t i = 0; i < logs.size(); ++i) {
        const std::string path = wedb::path_join(root, wedb::log_file_name(logs[i]));
        std::vector<wedb::Entry> entries;
        bool truncated = false;
        if (!wedb::read_wal(path, &entries, &truncated)) {
            std::cout << "  [FAIL] " << path << ": invalid WAL checksum/format"
                      << std::endl;
            ok = false;
        } else if (truncated) {
            std::cout << "  [WARN] " << path << ": torn tail, entries="
                      << entries.size() << std::endl;
        } else {
            std::cout << "  [OK] " << path << ": entries=" << entries.size()
                      << std::endl;
        }
    }

    // 只读检查孤儿文件；不自动删除。
    for (int level = 0; level < kDiagLevels; ++level) {
        const std::string dir = wedb::path_join(root, std::string("L") +
                                                         std::to_string(level));
        std::vector<std::string> names;
        if (!wedb::list_dir(dir, &names)) {
            continue;
        }
        for (size_t i = 0; i < names.size(); ++i) {
            if (names[i].size() >= 4 &&
                names[i].compare(names[i].size() - 4, 4, ".tmp") == 0) {
                std::cout << "  [WARN] leftover temp: " << wedb::path_join(dir, names[i])
                          << std::endl;
                continue;
            }
            uint64_t number = 0;
            if (parse_table_name(names[i], &number) && loaded &&
                !version.has_file(level, number)) {
                std::cout << "  [WARN] orphan table: " << wedb::path_join(dir, names[i])
                          << std::endl;
                ok = false;
            }
        }
    }

    std::vector<std::string> root_names;
    if (wedb::list_dir(root, &root_names)) {
        for (size_t i = 0; i < root_names.size(); ++i) {
            if (root_names[i].size() >= 4 &&
                root_names[i].compare(root_names[i].size() - 4, 4, ".tmp") == 0) {
                std::cout << "  [WARN] leftover temp: "
                          << wedb::path_join(root, root_names[i]) << std::endl;
            }
        }
    }

    std::cout << (ok ? "result: OK" : "result: ISSUES FOUND") << std::endl;
    return ok ? 0 : 1;
}

bool parse_number(const std::string &text, uint64_t *value)
{
    if (text.empty() || value == nullptr) {
        return false;
    }
    uint64_t result = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        result = result * 10 + static_cast<uint64_t>(text[i] - '0');
    }
    *value = result;
    return true;
}

int command_dump_manifest(const std::string &root)
{
    const std::string path = wedb::path_join(root, "MANIFEST");
    std::string data;
    if (!wedb::read_file(path, &data)) {
        std::cout << "manifest missing or unreadable: " << path << std::endl;
        return 1;
    }
    std::cout << data;
    if (!data.empty() && data[data.size() - 1] != '\n') {
        std::cout << std::endl;
    }
    return 0;
}

int command_dump_wal(const std::string &root, const std::string *requested)
{
    std::vector<uint64_t> logs;
    collect_logs(root, &logs);
    if (requested != nullptr) {
        uint64_t requested_number = 0;
        if (!parse_number(*requested, &requested_number)) {
            std::cout << "invalid log number: " << *requested << std::endl;
            return 1;
        }
        logs.clear();
        const std::string name = wedb::log_file_name(requested_number);
        if (wedb::file_exists(wedb::path_join(root, name))) {
            logs.push_back(requested_number);
        }
    }

    if (logs.empty()) {
        std::cout << "no WAL files found" << std::endl;
        return 0;
    }

    int result = 0;
    for (size_t i = 0; i < logs.size(); ++i) {
        const std::string path = wedb::path_join(root, wedb::log_file_name(logs[i]));
        std::vector<wedb::Entry> entries;
        bool truncated = false;
        if (!wedb::read_wal(path, &entries, &truncated)) {
            std::cout << path << ": invalid WAL" << std::endl;
            result = 1;
            continue;
        }
        std::cout << path << ": entries=" << entries.size()
                  << " truncated_tail=" << (truncated ? "yes" : "no") << std::endl;
        for (size_t j = 0; j < entries.size(); ++j) {
            const wedb::Entry &entry = entries[j];
            std::cout << "  seq=" << entry.seq()
                      << " op=" << (entry.is_delete() ? "DEL" : "PUT")
                      << " key=" << hex_preview(entry.key(), 64)
                      << " value_size=" << entry.value().size()
                      << " value=" << hex_preview(entry.value(), 64)
                      << std::endl;
        }
    }
    return result;
}

} // namespace

int main(int argc, char **argv)
{
    if (argc < 3) {
        usage(argv[0]);
        return 1;
    }

    const std::string root = argv[1];
    const std::string command = argv[2];
    if (command == "info") {
        return command_info(root);
    }
    if (command == "check") {
        return command_check(root);
    }
    if (command == "dump-manifest") {
        return command_dump_manifest(root);
    }
    if (command == "dump-wal") {
        std::string requested;
        const std::string *requested_ptr = nullptr;
        if (argc >= 4) {
            requested = argv[3];
            requested_ptr = &requested;
        }
        return command_dump_wal(root, requested_ptr);
    }

    usage(argv[0]);
    return 1;
}
