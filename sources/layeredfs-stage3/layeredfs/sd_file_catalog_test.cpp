// SPDX-License-Identifier: GPL-2.0-only
#include "sd_file_catalog.hpp"

#include <cassert>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace LayeredFs;

namespace {

struct FakeDirectory {
    CodeFsDirectoryEntry entries[2] = {};
    size_t count = 0;
    size_t cursor = 0;
    size_t releases = 0;
};

struct FakeFile {
    const char* path;
    int64_t size;
    size_t releases = 0;
};

FakeDirectory root;
FakeDirectory nested;
FakeFile first = {"/mods/base.bin", 12};
FakeFile second = {"/mods/nested/asset.bin", 50};
bool fail_second_open = false;

void addEntry(FakeDirectory& directory, const char* name, int8_t type,
              int64_t size = 0) {
    auto& entry = directory.entries[directory.count++];
    std::strcpy(entry.name, name);
    entry.type = type;
    entry.file_size = size;
}

uint32_t openDirectory(void*, CodeFsDirectoryOutput* output,
                       const char* path, uint32_t mode) {
    assert(mode == 3);
    if (std::strcmp(path, "/mods") == 0) {
        *output->value = &root;
        return 0;
    }
    assert(std::strcmp(path, "/mods/nested") == 0);
    *output->value = &nested;
    return 0;
}

uint32_t readDirectory(void* object, uint64_t* count,
                       const CodeFsDirectoryBuffer* buffer) {
    auto& directory = *static_cast<FakeDirectory*>(object);
    if (directory.cursor == directory.count) {
        *count = 0;
        return 0;
    }
    assert(buffer->capacity == sizeof(CodeFsDirectoryEntry));
    std::memcpy(buffer->data, &directory.entries[directory.cursor++],
                sizeof(CodeFsDirectoryEntry));
    *count = 1;
    return 0;
}

void releaseDirectory(void* object) {
    static_cast<FakeDirectory*>(object)->releases++;
}

uint32_t openFile(void*, CodeFsFileOutput* output,
                  const char* path, uint32_t mode) {
    assert(mode == 1);
    if (std::strcmp(path, first.path) == 0) {
        *output->value = &first;
        return 0;
    }
    assert(std::strcmp(path, second.path) == 0);
    if (fail_second_open) return 0x4321;
    *output->value = &second;
    return 0;
}

uint32_t getFileSize(void* object, int64_t* size) {
    *size = static_cast<FakeFile*>(object)->size;
    return 0;
}

void releaseFile(void* object) {
    static_cast<FakeFile*>(object)->releases++;
}

uint32_t allocateBlock(void*, void** output, uint64_t size) {
    *output = std::malloc(size);
    return *output ? 0 : 0x1234;
}

uint32_t releaseBlock(void*, void* block, uint64_t) {
    std::free(block);
    return 0;
}

void reset() {
    root = {};
    nested = {};
    first.releases = 0;
    first.size = 12;
    second.releases = 0;
    second.size = 50;
    fail_second_open = false;
    addEntry(root, "base.bin", 1, 12);
    addEntry(root, "nested", 0);
    addEntry(nested, "asset.bin", 1, 50);
}

} // namespace

int main() {
    const CodeFsDirectoryMethods directories = {
        openDirectory, readDirectory, releaseDirectory,
    };
    const CodeFsFileMethods files = {
        openFile, nullptr, getFileSize, releaseFile,
    };
    const FsBlockMethods blocks = {nullptr, allocateBlock, releaseBlock};
    CodeFsDirectoryEntry scratch = {};
    char path[SdTreePathCapacity] = {};
    SdFileCatalog catalog = {};

    reset();
    FsArena arena(blocks, 0x10000);
    auto result = buildSdFileCatalog(&catalog, &root, "/mods", directories,
                                     files, &arena, &scratch, path, 3);
    assert(result.status == SdFileCatalogStatus::Ready);
    assert(catalog.count == 2);
    assert(std::string(catalog.first->path) == "/nested/asset.bin");
    assert(std::string(catalog.first->next->path) == "/base.bin");
    assert(root.releases == 1 && nested.releases == 1);
    releaseSdFileCatalog(&catalog, files);
    assert(first.releases == 1 && second.releases == 1);
    assert(arena.releaseAll() == 0);

    reset();
    FsArena changed_arena(blocks, 0x10000);
    second.size = 49;
    result = buildSdFileCatalog(&catalog, &root, "/mods", directories,
                                files, &changed_arena, &scratch, path, 3);
    assert(result.status == SdFileCatalogStatus::SizeChanged);
    assert(catalog.count == 0 && !catalog.first);
    assert(first.releases == 1 && second.releases == 1);
    assert(root.releases == 1 && nested.releases == 1);
    assert(changed_arena.releaseAll() == 0);

    reset();
    FsArena failed_arena(blocks, 0x10000);
    fail_second_open = true;
    result = buildSdFileCatalog(&catalog, &root, "/mods", directories,
                                files, &failed_arena, &scratch, path, 3);
    assert(result.status == SdFileCatalogStatus::OpenFailed);
    assert(result.fs_result == 0x4321);
    assert(catalog.count == 0 && first.releases == 1);
    assert(root.releases == 1 && nested.releases == 1);
    assert(failed_arena.releaseAll() == 0);

    reset();
    FsArena full_arena(blocks, 0);
    result = buildSdFileCatalog(&catalog, &root, "/mods", directories,
                                files, &full_arena, &scratch, path, 3);
    assert(result.status == SdFileCatalogStatus::OutOfMemory);
    assert(catalog.count == 0 && first.releases == 1);
    assert(root.releases == 1 && nested.releases == 0);
    assert(full_arena.releaseAll() == 0);
}
