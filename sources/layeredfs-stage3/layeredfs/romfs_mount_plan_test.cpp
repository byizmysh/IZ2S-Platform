// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_mount_plan.hpp"

#include <array>
#include <cassert>
#include <cstdlib>
#include <cstring>

using namespace LayeredFs;

namespace {

constexpr uint32_t NoEntry = 0xffffffffu;
constexpr uint64_t NativeProgram = 0x0400f2c0115b6001ull;
constexpr char ModRoot[] =
    "/kaihen/contents/0400f2c0115b6000/romfs";

std::array<uint8_t, 0x200> base;
CodeFsDirectoryEntry loose_entry = {};
char loose_name[16] = "test";
uint64_t loose_size = 4;
size_t directory_cursor = 0;
size_t directory_releases = 0;
size_t file_releases = 0;
size_t allocations = 0;
size_t frees = 0;
bool directory_missing = false;

void write32(size_t offset, uint32_t value) {
    std::memcpy(base.data() + offset, &value, sizeof(value));
}

void write64(size_t offset, uint64_t value) {
    std::memcpy(base.data() + offset, &value, sizeof(value));
}

void makeBase() {
    base = {};
    write64(0, 0x50);
    write64(8, 0x50);
    write64(16, 0x0c);
    write64(24, 0x80);
    write64(32, 0x18);
    write64(40, 0x68);
    write64(48, 0x0c);
    write64(56, 0x100);
    write64(64, 0x24);
    write64(72, 0x180);
    for (size_t offset = 0x50; offset < 0x74; offset += 4)
        write32(offset, NoEntry);
    write32(0x68, 0);
    write32(0x80 + 4, NoEntry);
    write32(0x80 + 8, NoEntry);
    write32(0x80 + 12, 0);
    write32(0x80 + 16, NoEntry);
    write32(0x100 + 4, NoEntry);
    write64(0x100 + 8, 4);
    write64(0x100 + 16, 4);
    write32(0x100 + 24, NoEntry);
    write32(0x100 + 28, 4);
    std::memcpy(base.data() + 0x120, "test", 4);
    std::memcpy(base.data() + 0x184, "OLD!", 4);
}

uint32_t originalRead(void* storage, int64_t offset,
                      const Buffer* buffer, int64_t size) {
    assert(storage == base.data());
    if (!buffer || !buffer->data || offset < 0 || size < 0 ||
        static_cast<uint64_t>(offset) > base.size() ||
        static_cast<uint64_t>(size) > base.size() - offset)
        return 0xd401;
    std::memcpy(buffer->data, base.data() + offset, size);
    return 0;
}

uint32_t originalSize(void* storage, uint64_t* size) {
    assert(storage == base.data());
    *size = base.size();
    return 0;
}

uint32_t openDirectory(void*, CodeFsDirectoryOutput* output,
                       const char* path, uint32_t mode) {
    assert(std::strcmp(path, ModRoot) == 0 && mode == 3);
    if (directory_missing) return 0x202;
    *output->value = &directory_cursor;
    return 0;
}

uint32_t readDirectory(void*, uint64_t* count,
                       const CodeFsDirectoryBuffer* buffer) {
    if (directory_cursor++) {
        *count = 0;
        return 0;
    }
    std::memcpy(buffer->data, &loose_entry, sizeof(loose_entry));
    *count = 1;
    return 0;
}

void releaseDirectory(void*) { directory_releases++; }

uint32_t openFile(void*, CodeFsFileOutput* output,
                  const char* path, uint32_t mode) {
    char expected[sizeof(ModRoot) + 16] = {};
    std::strcpy(expected, ModRoot);
    std::strcat(expected, "/");
    std::strcat(expected, loose_name);
    assert(std::strcmp(path, expected) == 0 && mode == 1);
    *output->value = &loose_size;
    return 0;
}

uint32_t readFile(void*, uint64_t* read, int64_t offset,
                  const CodeFsFileBuffer* buffer, int64_t size,
                  uint32_t option) {
    assert(option == 0 && offset >= 0 && size >= 0);
    const char replacement[] = "NEW!";
    assert(static_cast<uint64_t>(offset + size) <= loose_size);
    std::memcpy(buffer->data, replacement + offset, size);
    *read = size;
    return 0;
}

uint32_t getFileSize(void*, int64_t* size) {
    *size = static_cast<int64_t>(loose_size);
    return 0;
}

void releaseFile(void*) { file_releases++; }

uint32_t allocateBlock(void*, void** output, uint64_t size) {
    *output = std::malloc(size);
    if (!*output) return 0xd401;
    allocations++;
    return 0;
}

uint32_t releaseBlock(void*, void* block, uint64_t) {
    std::free(block);
    frees++;
    return 0;
}

void reset() {
    makeBase();
    loose_entry = {};
    std::strcpy(loose_name, "test");
    std::strcpy(loose_entry.name, loose_name);
    loose_entry.type = 1;
    loose_entry.file_size = 4;
    loose_size = 4;
    directory_cursor = 0;
    directory_releases = 0;
    file_releases = 0;
    allocations = 0;
    frees = 0;
    directory_missing = false;
}

} // namespace

namespace LayeredFs {
uint32_t readMemorySource(void* source, uint64_t offset,
                          void* destination, uint64_t size) {
    auto& memory = *static_cast<MemorySource*>(source);
    if (offset > memory.size || size > memory.size - offset)
        return 0xd401;
    std::memcpy(destination, memory.bytes + offset, size);
    return 0;
}

uint32_t readFileSource(void* source, uint64_t offset,
                        void* destination, uint64_t size) {
    auto& file = *static_cast<FileSource*>(source);
    uint64_t read = 0;
    const FileBuffer buffer = {destination, size};
    return file.read(file.file, &read, offset, &buffer, size, 0);
}
} // namespace LayeredFs

int main() {
    const CodeFsDirectoryMethods directories = {
        openDirectory, readDirectory, releaseDirectory,
    };
    const CodeFsFileMethods files = {
        openFile, readFile, getFileSize, releaseFile,
    };
    const FsBlockMethods blocks = {nullptr, allocateBlock, releaseBlock};
    RomfsMountPlan* plan = nullptr;

    reset();
    auto result = buildRomfsMountPlan(
        &plan, base.data(), NativeProgram, &directory_cursor,
        originalRead, originalSize, directories, files, blocks,
        0x10000, 8);
    assert(result.status == RomfsMountPlanStatus::Ready && plan);
    const MountedView* mounted = romfsMountView(plan);
    assert(mounted->view.segment_count == 1);
    assert(mounted->view.segments[0].offset == 0x184);
    char observed[4] = {};
    uint32_t read_result = 0;
    assert(readOverlay(mounted->view, 0x184, observed, 4, &read_result));
    assert(read_result == 0 && std::memcmp(observed, "NEW!", 4) == 0);
    RomfsMountBindingTable bindings = {};
    uint64_t active_entries = 1;
    assert(bindRomfsMount(&bindings, base.data(), mounted,
                          romfsMountOwner(plan)));
    assert(lookupRomfsMount(&bindings, base.data()) == mounted);
    assert(retireRomfsMount(&bindings, base.data()));
    assert(!lookupRomfsMount(&bindings, base.data()));
    assert(!drainRetiredRomfsMounts(&bindings, &active_entries));
    assert(file_releases == 0);
    active_entries = 0;
    assert(drainRetiredRomfsMounts(&bindings, &active_entries));
    assert(file_releases == 1 && directory_releases == 1);
    assert(allocations == frees);

    reset();
    loose_entry.file_size = loose_size = 3;
    result = buildRomfsMountPlan(
        &plan, base.data(), NativeProgram, &directory_cursor,
        originalRead, originalSize, directories, files, blocks,
        0x10000, 8);
    assert(result.status == RomfsMountPlanStatus::Ready && plan);
    mounted = romfsMountView(plan);
    assert(mounted->view.segment_count == 2);
    assert(mounted->view.virtual_size > base.size());
    uint64_t entry[2] = {};
    assert(readOverlay(mounted->view, 0x108, entry, sizeof(entry),
                       &read_result));
    assert(!read_result && entry[1] == 3);
    assert(entry[0] + 0x180 >= base.size());
    char resized[3] = {};
    assert(readOverlay(mounted->view, 0x180 + entry[0], resized,
                       sizeof(resized), &read_result));
    assert(!read_result && std::memcmp(resized, "NEW", 3) == 0);
    assert(releaseRomfsMountPlan(plan));
    assert(file_releases == 1 && allocations == frees);

    reset();
    loose_entry.file_size = loose_size = 0;
    result = buildRomfsMountPlan(
        &plan, base.data(), NativeProgram, &directory_cursor,
        originalRead, originalSize, directories, files, blocks,
        0x10000, 8);
    assert(result.status == RomfsMountPlanStatus::Ready && plan);
    mounted = romfsMountView(plan);
    assert(mounted->view.segment_count == 1);
    assert(mounted->view.virtual_size == base.size());
    entry[0] = entry[1] = UINT64_MAX;
    assert(readOverlay(mounted->view, 0x108, entry, sizeof(entry),
                       &read_result));
    assert(!read_result && entry[0] == 0 && entry[1] == 0);
    assert(releaseRomfsMountPlan(plan));
    assert(file_releases == 1 && allocations == frees);

    reset();
    directory_missing = true;
    result = buildRomfsMountPlan(
        &plan, base.data(), NativeProgram, &directory_cursor,
        originalRead, originalSize, directories, files, blocks,
        0x10000, 8);
    assert(result.status == RomfsMountPlanStatus::OpenFailed);
    assert(!plan && allocations == frees);
}
