// SPDX-License-Identifier: GPL-2.0-only
#include "sd_tree_scan.hpp"

#include <cassert>
#include <cstring>
#include <string>
#include <vector>

using namespace LayeredFs;

namespace {

struct FakeDirectory {
    CodeFsDirectoryEntry entries[2] = {};
    size_t entry_count = 0;
    size_t cursor = 0;
    size_t release_count = 0;
    uint32_t read_error = 0;
};

FakeDirectory root;
FakeDirectory nested;
uint32_t nested_open_error = 0;

void addEntry(FakeDirectory& directory, const char* name, int8_t type,
              int64_t size = 0) {
    auto& entry = directory.entries[directory.entry_count++];
    std::strcpy(entry.name, name);
    entry.type = type;
    entry.file_size = size;
}

uint32_t openDirectory(void*, CodeFsDirectoryOutput* out,
                       const char* path, uint32_t mode) {
    assert(mode == 3);
    if (std::strcmp(path, "/mods") == 0 || std::strcmp(path, "/") == 0) {
        *out->value = &root;
        return 0;
    }
    assert(std::strcmp(path, "/mods/nested") == 0);
    if (nested_open_error) return nested_open_error;
    *out->value = &nested;
    return 0;
}

uint32_t readDirectory(void* object, uint64_t* out_count,
                       const CodeFsDirectoryBuffer* buffer) {
    auto& directory = *static_cast<FakeDirectory*>(object);
    assert(buffer->capacity == sizeof(CodeFsDirectoryEntry));
    if (directory.read_error) return directory.read_error;
    if (directory.cursor == directory.entry_count) {
        *out_count = 0;
        return 0;
    }
    std::memcpy(buffer->data, &directory.entries[directory.cursor++],
                sizeof(CodeFsDirectoryEntry));
    *out_count = 1;
    return 0;
}

void releaseDirectory(void* object) {
    static_cast<FakeDirectory*>(object)->release_count++;
}

struct SeenFile {
    std::string full_path;
    std::string path;
    uint64_t size;
};

bool collectFile(void* context, const char* full_path, const char* path,
                 uint64_t size) {
    auto& files = *static_cast<std::vector<SeenFile>*>(context);
    files.push_back({full_path, path, size});
    return true;
}

void reset() {
    root = {};
    nested = {};
    nested_open_error = 0;
    addEntry(root, "base.bin", 1, 12);
    addEntry(root, "nested", 0);
    addEntry(nested, "asset.bin", 1, 50);
}

} // namespace

int main() {
    const CodeFsDirectoryMethods methods = {
        openDirectory, readDirectory, releaseDirectory,
    };
    CodeFsDirectoryEntry entry = {};
    char path[SdTreePathCapacity] = {};
    std::vector<SeenFile> files;

    reset();
    auto result = scanSdTree(&root, "/mods", methods, &entry, path, 3,
                             collectFile, &files);
    assert(result.status == SdTreeScanStatus::Success);
    assert(result.file_count == 2 && result.directory_count == 1);
    assert(files.size() == 2);
    assert(files[0].full_path == "/mods/base.bin");
    assert(files[1].full_path == "/mods/nested/asset.bin");
    assert(files[0].path == "/base.bin" && files[0].size == 12);
    assert(files[1].path == "/nested/asset.bin" && files[1].size == 50);
    assert(root.release_count == 1 && nested.release_count == 1);

    reset();
    files.clear();
    nested.read_error = 0x1234;
    result = scanSdTree(&root, "/mods", methods, &entry, path, 3,
                        collectFile, &files);
    assert(result.status == SdTreeScanStatus::ReadFailed);
    assert(result.fs_result == 0x1234);
    assert(root.release_count == 1 && nested.release_count == 1);

    reset();
    files.clear();
    nested_open_error = 0x4321;
    result = scanSdTree(&root, "/mods", methods, &entry, path, 3,
                        collectFile, &files);
    assert(result.status == SdTreeScanStatus::OpenFailed);
    assert(result.fs_result == 0x4321);
    assert(root.release_count == 1 && nested.release_count == 0);

    reset();
    files.clear();
    result = scanSdTree(&root, "/mods", methods, &entry, path, 1,
                        collectFile, &files);
    assert(result.status == SdTreeScanStatus::EntryLimitReached);
    assert(root.release_count == 1 && nested.release_count == 0);

    reset();
    files.clear();
    std::strcpy(root.entries[0].name, "..");
    result = scanSdTree(&root, "/mods", methods, &entry, path, 3,
                        collectFile, &files);
    assert(result.status == SdTreeScanStatus::InvalidEntry);
    assert(root.release_count == 1);

    reset();
    files.clear();
    root.entry_count = 1;
    result = scanSdTree(&root, "/", methods, &entry, path, 3,
                        collectFile, &files);
    assert(result.status == SdTreeScanStatus::Success);
    assert(files.size() == 1 && files[0].path == "/base.bin");
    assert(files[0].full_path == "/base.bin");
    assert(root.release_count == 1);
}
