// SPDX-License-Identifier: GPL-2.0-only
#include <cstdlib>
#include <cstring>
#include <new>

#include "layeredfs_service_catalog.hpp"
#include "../../layeredfs/storage_bindings.hpp"

namespace {

constexpr char ModRootPrefix[] = "/kaihen/contents/";
constexpr char RomfsSuffix[] = "/romfs";
constexpr char HexDigits[] = "0123456789abcdef";
constexpr Result PathNotFound = MAKERESULT(2, 1);

static_assert(sizeof(FsDirectoryEntry) ==
              sizeof(LayeredFs::CodeFsDirectoryEntry));
static_assert(offsetof(FsDirectoryEntry, type) ==
              offsetof(LayeredFs::CodeFsDirectoryEntry, type));
static_assert(offsetof(FsDirectoryEntry, file_size) ==
              offsetof(LayeredFs::CodeFsDirectoryEntry, file_size));

bool formatRootPath(u64 program_id,
                    char (&path)[LayeredFs::SdTreePathCapacity]) {
    const u64 folder_id = LayeredFs::contentsFolderId(program_id);
    if (!folder_id) return false;

    constexpr size_t prefix_size = sizeof(ModRootPrefix) - 1;
    constexpr size_t suffix_size = sizeof(RomfsSuffix) - 1;
    static_assert(prefix_size + 16 + suffix_size <
                  LayeredFs::SdTreePathCapacity);

    std::memcpy(path, ModRootPrefix, prefix_size);
    for (size_t index = 0; index < 16; index++) {
        const unsigned shift = static_cast<unsigned>((15 - index) * 4);
        path[prefix_size + index] =
            HexDigits[(folder_id >> shift) & 15];
    }
    std::memcpy(path + prefix_size + 16, RomfsSuffix, suffix_size);
    path[prefix_size + 16 + suffix_size] = '\0';
    return true;
}

/// An open SD directory and the entries read from it ahead of the scan, so
/// that one FS call returns many entries. The scan takes them one at a time.
struct BufferedDirectory {
    static constexpr s64 Capacity = 16;
    FsDir directory;
    FsDirectoryEntry entries[Capacity];
    s64 count = 0;
    s64 next = 0;
};

u32 openDirectory(void* filesystem, LayeredFs::CodeFsDirectoryOutput* output,
                  const char* path, u32 mode) {
    auto* directory = new (std::nothrow) BufferedDirectory;
    if (!directory)
        return MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);

    const Result result = fsFsOpenDirectory(
        static_cast<FsFileSystem*>(filesystem), path, mode,
        &directory->directory);
    if (R_FAILED(result)) {
        delete directory;
        return result;
    }
    *output->value = directory;
    return 0;
}

u32 readDirectory(void* object, u64* count,
                  const LayeredFs::CodeFsDirectoryBuffer* buffer) {
    if (buffer->capacity < sizeof(FsDirectoryEntry))
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    auto* directory = static_cast<BufferedDirectory*>(object);
    if (directory->next == directory->count) {
        s64 read_count = 0;
        const Result result = fsDirRead(&directory->directory, &read_count,
                                        BufferedDirectory::Capacity,
                                        directory->entries);
        if (R_FAILED(result)) return result;
        directory->count = read_count;
        directory->next = 0;
    }
    if (!directory->count) {
        *count = 0;
        return 0;
    }
    std::memcpy(buffer->data, &directory->entries[directory->next++],
                sizeof(FsDirectoryEntry));
    *count = 1;
    return 0;
}

void closeDirectory(void* object) {
    auto* directory = static_cast<BufferedDirectory*>(object);
    fsDirClose(&directory->directory);
    delete directory;
}

bool recordFile(void* opaque, const char*, const char* relative_path,
                u64 size) {
    return static_cast<LayeredFsLooseCatalog*>(opaque)->add(relative_path, size);
}

struct ScanScratch {
    LayeredFs::CodeFsDirectoryEntry entry;
    char path[LayeredFs::SdTreePathCapacity];
};

} // namespace

LayeredFsLooseCatalog::~LayeredFsLooseCatalog() {
    std::free(files_);
    std::free(paths_);
}

void LayeredFsLooseCatalog::clear() {
    count_ = 0;
    paths_used_ = 0;
}

bool LayeredFsLooseCatalog::add(const char* path, u64 size,
                                u64 source_offset) {
    size_t length = 0;
    while (length < FS_MAX_PATH && path[length]) length++;
    if (!length || length == FS_MAX_PATH) return false;

    if (count_ == capacity_) {
        const size_t capacity = capacity_ ? capacity_ * 2 : 64;
        auto* files = static_cast<Entry*>(
            std::realloc(files_, capacity * sizeof(Entry)));
        if (!files) return false;
        files_ = files;
        capacity_ = capacity;
    }
    if (paths_capacity_ - paths_used_ < length + 1) {
        size_t capacity = paths_capacity_ ? paths_capacity_ : 4096;
        while (capacity - paths_used_ < length + 1) capacity *= 2;
        auto* paths = static_cast<char*>(std::realloc(paths_, capacity));
        if (!paths) return false;
        paths_ = paths;
        paths_capacity_ = capacity;
    }
    std::memcpy(paths_ + paths_used_, path, length + 1);
    files_[count_++] = {paths_used_, size, source_offset};
    paths_used_ += length + 1;
    return true;
}

LayeredFs::SdTreeScanResult scanLayeredFsLooseFiles(
    FsFileSystem* sd, u64 program_id, LayeredFsLooseCatalog* catalog) {
    if (!sd || !catalog)
        return {LayeredFs::SdTreeScanStatus::InvalidInput, 0, 0, 0};
    catalog->clear();

    char root[LayeredFs::SdTreePathCapacity] = {};
    if (!formatRootPath(program_id, root))
        return {LayeredFs::SdTreeScanStatus::InvalidInput, 0, 0, 0};
    auto* scratch = new (std::nothrow) ScanScratch;
    if (!scratch)
        return {LayeredFs::SdTreeScanStatus::EntryLimitReached,
                MAKERESULT(Module_Libnx, LibnxError_OutOfMemory), 0, 0};

    const LayeredFs::CodeFsDirectoryMethods methods = {
        openDirectory, readDirectory, closeDirectory,
    };
    // No entry limit: the catalog grows until HEN runs out of memory.
    LayeredFs::SdTreeScanResult result = LayeredFs::scanSdTree(
        sd, root, methods, &scratch->entry, scratch->path, SIZE_MAX,
        recordFile, catalog);
    delete scratch;

    if (result.status == LayeredFs::SdTreeScanStatus::OpenFailed &&
        result.fs_result == PathNotFound) {
        return {LayeredFs::SdTreeScanStatus::Success, 0, 0, 0};
    }
    if (result.status != LayeredFs::SdTreeScanStatus::Success)
        catalog->clear();
    return result;
}

bool formatLayeredFsRomfsRoot(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]) {
    return formatRootPath(program_id, output);
}

namespace {

/// Formats a path beside the romfs folder: ".../romfs" + suffix.
template <size_t SuffixSize>
bool formatBesideRoot(u64 program_id, const char (&suffix)[SuffixSize],
                      char (&output)[LayeredFs::SdTreePathCapacity]) {
    if (!formatRootPath(program_id, output)) return false;
    const size_t length = std::strlen(output);
    if (length + SuffixSize > sizeof(output)) return false;
    std::memcpy(output + length, suffix, SuffixSize);
    return true;
}

} // namespace

bool formatLayeredFsRomfsImagePath(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]) {
    return formatBesideRoot(program_id, ".bin", output);
}

bool formatLayeredFsRomfsReplacePath(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]) {
    return formatBesideRoot(program_id, ".replace", output);
}
