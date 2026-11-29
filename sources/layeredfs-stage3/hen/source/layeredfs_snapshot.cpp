// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_snapshot.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "layeredfs_install_plan.hpp"
#include "../../layeredfs/romfs_compose.hpp"
#include "../../layeredfs/romfs_list.hpp"
#include "../../layeredfs/storage_bindings.hpp"

namespace {

constexpr Result InvalidInput =
    MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result NoMemory =
    MAKERESULT(Module_Libnx, LibnxError_OutOfMemory);
constexpr Result ShortRead = MAKERESULT(Module_Libnx, LibnxError_IoError);

/// Reads size bytes at offset from a source: the game's RomFS storage or a
/// RomFS image file on SD.
using SourceRead = Result (*)(void* source, u64 offset, void* output,
                              size_t size);

Result readStorage(void* source, u64 offset, void* output, size_t size) {
    return fsStorageRead(static_cast<FsStorage*>(source),
                         static_cast<s64>(offset), output, size);
}

Result readFile(void* source, u64 offset, void* output, size_t size) {
    u64 read = 0;
    const Result result = fsFileRead(static_cast<FsFile*>(source),
                                     static_cast<s64>(offset), output, size,
                                     FsReadOption_None, &read);
    if (R_FAILED(result)) return result;
    return read == size ? 0 : ShortRead;
}

/// Reads a RomFS for the composer or the image lister. Each path lookup
/// reads several small pieces of the same metadata tables, and each read is
/// an FS call; a few cached blocks serve most of them from HEN's memory.
class CachedReader {
  public:
    CachedReader(void* source, SourceRead read_source, u64 size)
        : source_(source), read_source_(read_source), size_(size) {
        blocks_ = static_cast<u8*>(std::malloc(BlockSize * BlockCount));
    }
    ~CachedReader() { std::free(blocks_); }
    CachedReader(const CachedReader&) = delete;
    CachedReader& operator=(const CachedReader&) = delete;

    RomfsReader romfs() { return {this, size_, readCached}; }

    /// Returns zero, or one after a failed or out-of-range read.
    int read(u64 offset, void* output, size_t size) {
        if (offset > size_ || size > size_ - offset) return 1;
        // Large reads, and every read when the cache could not be
        // allocated, go to FS directly.
        if (!blocks_ || size >= BlockSize)
            return readStorage(offset, output, size);

        auto* bytes = static_cast<u8*>(output);
        while (size) {
            const u64 block_start = offset - offset % BlockSize;
            const u8* block = cachedBlock(block_start);
            if (!block) return 1;
            const size_t within = static_cast<size_t>(offset - block_start);
            const size_t count = std::min(size, BlockSize - within);
            std::memcpy(bytes, block + within, count);
            bytes += count;
            offset += count;
            size -= count;
        }
        return 0;
    }

    Result lastResult() const { return last_result_; }

  private:
    static constexpr size_t BlockSize = 0x8000;
    static constexpr size_t BlockCount = 16;
    static constexpr u64 NoBlock = UINT64_MAX;

    static int readCached(void* context, u64 offset, void* output,
                          size_t size) {
        return static_cast<CachedReader*>(context)->read(offset, output, size);
    }

    int readStorage(u64 offset, void* output, size_t size) {
        last_result_ = read_source_(source_, offset, output, size);
        return R_FAILED(last_result_) ? 1 : 0;
    }

    /// The cached block that starts at block_start, loading it into the
    /// least recently used slot when it is not cached.
    const u8* cachedBlock(u64 block_start) {
        size_t victim = 0;
        for (size_t slot = 0; slot < BlockCount; slot++) {
            if (starts_[slot] == block_start) {
                last_use_[slot] = ++clock_;
                return blocks_ + slot * BlockSize;
            }
            if (last_use_[slot] < last_use_[victim]) victim = slot;
        }
        u8* block = blocks_ + victim * BlockSize;
        const size_t count = static_cast<size_t>(
            std::min<u64>(BlockSize, size_ - block_start));
        starts_[victim] = NoBlock;
        if (readStorage(block_start, block, count)) return nullptr;
        starts_[victim] = block_start;
        last_use_[victim] = ++clock_;
        return block;
    }

    void* source_;
    SourceRead read_source_;
    u64 size_;
    Result last_result_ = 0;
    u8* blocks_ = nullptr;
    u64 starts_[BlockCount] = {
        NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock,
        NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock, NoBlock,
    };
    u64 last_use_[BlockCount] = {};
    u64 clock_ = 0;
};

Result composeResult(const LayeredFs::ComposeResult& composed,
                     const CachedReader& reader) {
    switch (composed.status) {
    case LayeredFs::ComposeStatus::Ready:
        return 0;
    case LayeredFs::ComposeStatus::NoMemory:
        return NoMemory;
    case LayeredFs::ComposeStatus::ReadFailed:
        return R_FAILED(reader.lastResult()) ? reader.lastResult()
                                             : InvalidInput;
    default:
        return InvalidInput;
    }
}

/// Where a title's mod files come from: the loose files of its romfs folder
/// and the files inside its romfs.bin. A composer input names a loose file
/// by its catalog index plus one, and every image file by imageSource().
struct ModSources {
    const LayeredFsLooseCatalog& loose;
    char romfs_root[LayeredFs::SdTreePathCapacity] = {};
    const LayeredFsLooseCatalog& image;
    /// Empty when the title has no image.
    char image_path[LayeredFs::SdTreePathCapacity] = {};

    u64 imageSource() const { return loose.count() + 1; }
};

bool addImageFile(void* context, const char* path, u64 data_offset,
                  u64 size) {
    return static_cast<LayeredFsLooseCatalog*>(context)->add(
        path, size, data_offset);
}

/// Lists the files of the title's romfs.bin into image, and formats its
/// path. A title without an image gets an empty catalog and path.
Result listRomfsImage(LayeredFsInstallation& installation, u64 program_id,
                      LayeredFsLooseCatalog& image,
                      char (&image_path)[LayeredFs::SdTreePathCapacity]) {
    image_path[0] = 0;
    if (!installation.hasRomfsImage(program_id)) return 0;

    FsFile file = {};
    s64 size = 0;
    Result result = installation.openRomfsImage(program_id, &file, &size);
    if (R_FAILED(result)) return result;
    LayeredFs::RomfsListResult listed = {};
    Result read_result = 0;
    {
        CachedReader reader(&file, readFile, static_cast<u64>(size));
        const RomfsReader romfs = reader.romfs();
        listed = LayeredFs::listRomfsFiles(romfs, addImageFile, &image);
        read_result = reader.lastResult();
    }
    fsFileClose(&file);

    switch (listed.status) {
    case LayeredFs::RomfsListStatus::Success:
        return formatLayeredFsRomfsImagePath(program_id, image_path)
            ? 0 : InvalidInput;
    case LayeredFs::RomfsListStatus::ReadFailed:
        return R_FAILED(read_result) ? read_result : InvalidInput;
    case LayeredFs::RomfsListStatus::VisitorStopped:
        // The catalog refused a file: HEN is out of memory, or an image path
        // is longer than an FS path.
        return NoMemory;
    default:
        return InvalidInput;
    }
}

/// The composer's inputs: every loose file, then each image file that no
/// loose file of the same path shadows. The caller frees the array.
Result gatherInputs(const ModSources& sources,
                    LayeredFs::ComposeInput** output, size_t* count) {
    const LayeredFsLooseCatalog& loose = sources.loose;
    const LayeredFsLooseCatalog& image = sources.image;
    auto* inputs = static_cast<LayeredFs::ComposeInput*>(std::calloc(
        loose.count() + image.count() + 1, sizeof(LayeredFs::ComposeInput)));
    auto* sorted_loose = static_cast<size_t*>(
        std::calloc(loose.count() + 1, sizeof(size_t)));
    if (!inputs || !sorted_loose) {
        std::free(inputs);
        std::free(sorted_loose);
        return NoMemory;
    }

    size_t used = 0;
    for (size_t index = 0; index < loose.count(); index++) {
        inputs[used++] = {loose.path(index), loose.size(index),
                          loose.size(index) ? index + 1 : 0};
        sorted_loose[index] = index;
    }
    std::sort(sorted_loose, sorted_loose + loose.count(),
              [&](size_t left, size_t right) {
                  return std::strcmp(loose.path(left), loose.path(right)) < 0;
              });
    for (size_t index = 0; index < image.count(); index++) {
        const char* path = image.path(index);
        const size_t* begin = sorted_loose;
        const size_t* end = begin + loose.count();
        const size_t* found = std::lower_bound(
            begin, end, path, [&](size_t loose_index, const char* value) {
                return std::strcmp(loose.path(loose_index), value) < 0;
            });
        if (found != end && !std::strcmp(loose.path(*found), path)) continue;
        inputs[used++] = {path, image.size(index),
                          image.size(index) ? sources.imageSource() : 0,
                          image.sourceOffset(index)};
    }
    std::free(sorted_loose);
    *output = inputs;
    *count = used;
    return 0;
}

/// Writes the composition's memory (header, new entries, patches) to the
/// view's cache file, and points every range at the SD file it reads: a
/// loose file under the romfs folder, the RomFS image at the file's data
/// offset, or the cache. The view stores each of those paths once. The
/// composition's ranges are renamed in place.
Result nameRangeFiles(LayeredFsInstallation& installation, u64 program_id,
                      LayeredFs::RomfsComposition& composition,
                      const ModSources& sources, LayeredFsSnapshot& snapshot) {
    const int length = std::snprintf(
        snapshot.cache_path, sizeof(snapshot.cache_path), "%s/%016lx-%lx.bin",
        LayeredFsMetadataCacheDirectory, program_id, snapshot.remote_address);
    if (length <= 0 || static_cast<size_t>(length) >= sizeof(snapshot.cache_path))
        return InvalidInput;
    const Result result = installation.writeMetadataCache(
        snapshot.cache_path, composition.memory(), composition.memorySize());
    if (R_FAILED(result)) {
        snapshot.cache_path[0] = 0;
        return result;
    }

    const u8* memory = composition.memory();
    LayeredFs::OverlayRangeSpec* ranges = composition.ranges();
    for (size_t index = 0; index < composition.rangeCount(); index++) {
        LayeredFs::OverlayRangeSpec& range = ranges[index];
        if (range.bytes) {
            range.directory = snapshot.cache_path;
            range.file_offset = static_cast<u64>(range.bytes - memory);
            range.bytes = nullptr;
        } else if (range.file_object == sources.imageSource()) {
            // file_offset is already the file's data offset in the image.
            range.directory = sources.image_path;
            range.file_object = 0;
        } else if (range.file_object) {
            range.directory = sources.romfs_root;
            range.name = sources.loose.path(range.file_object - 1);
            range.file_object = 0;
        }
    }
    return 0;
}

bool copyMount(const u8* bytes, size_t byte_count, u64 remote_address,
               LayeredFs::MountedView* output) {
    LayeredFs::ResidentContext context = {};
    if (byte_count < sizeof(context) ||
        byte_count < sizeof(LayeredFs::MountedView)) return false;
    std::memcpy(&context, bytes, sizeof(context));
    const u64 mount_address = reinterpret_cast<u64>(context.mounts);
    if (context.mount_count != 1 || mount_address < remote_address ||
        mount_address - remote_address >
            byte_count - sizeof(LayeredFs::MountedView))
        return false;
    std::memcpy(output, bytes + (mount_address - remote_address),
                sizeof(*output));
    return true;
}

/// Packs the ranges into the FS-addressed view bytes.
Result packView(const LayeredFsInstallation& installation,
                const LayeredFsPreparedRomfs& prepared, u64 virtual_size,
                const LayeredFs::OverlayRangeSpec* ranges, size_t range_count,
                u64 fs_data_address, LayeredFsSnapshot& snapshot) {
    const LayeredFs::QualifiedFsImage& image = installation.plan()->image;
    const LayeredFs::OverlaySetSpec spec = {
        prepared.original_size,
        virtual_size,
        0, prepared.signature, sizeof(prepared.signature),
        ranges, range_count,
        installation.residentEntry(LayeredFs::ResidentEntry::PathRead),
    };
    snapshot.byte_count = LayeredFs::overlaySetSize(spec);
    if (!snapshot.byte_count) return InvalidInput;
    snapshot.bytes = static_cast<u8*>(std::malloc(snapshot.byte_count));
    if (!snapshot.bytes) return NoMemory;
    if (!LayeredFs::buildOverlaySet(
            snapshot.bytes, snapshot.byte_count, fs_data_address,
            image.text_base + image.plan->callable_original_read.entry,
            image.text_base + image.plan->callable_original_size.entry,
            installation.residentEntry(LayeredFs::ResidentEntry::MemoryRead),
            spec))
        return InvalidInput;
    if (!copyMount(snapshot.bytes, snapshot.byte_count, fs_data_address,
                   &snapshot.mount))
        return InvalidInput;
    return 0;
}

} // namespace

LayeredFsSnapshot::~LayeredFsSnapshot() {
    std::free(bytes);
}

Result buildLayeredFsSnapshot(LayeredFsInstallation& installation,
                              u64 program_id,
                              const LayeredFsLooseCatalog& catalog,
                              const LayeredFsPreparedRomfs& prepared,
                              FsStorage* base,
                              u64 fs_data_address,
                              LayeredFsSnapshot** output) {
    if (!output || *output || !fs_data_address || !program_id ||
        !base || !serviceIsActive(&base->s))
        return InvalidInput;
    const LayeredFsInstallPlan* install = installation.plan();
    if (!install) return InvalidInput;

    auto* snapshot = new (std::nothrow) LayeredFsSnapshot;
    if (!snapshot) return NoMemory;
    snapshot->program_id = LayeredFs::baseApplicationId(program_id);
    snapshot->remote_address = fs_data_address;
    LayeredFsLooseCatalog image;
    ModSources sources = {catalog, {}, image, {}};
    Result result = snapshot->program_id ? 0 : InvalidInput;
    if (R_SUCCEEDED(result) &&
        !formatLayeredFsRomfsRoot(program_id, sources.romfs_root))
        result = InvalidInput;
    if (R_SUCCEEDED(result))
        result = listRomfsImage(installation, program_id, image,
                                sources.image_path);

    // The composer carries each input's source identifier; the ranges name
    // the file by path afterwards.
    LayeredFs::ComposeInput* inputs = nullptr;
    size_t input_count = 0;
    if (R_SUCCEEDED(result))
        result = gatherInputs(sources, &inputs, &input_count);
    if (R_SUCCEEDED(result) && !input_count) result = InvalidInput;
    LayeredFs::RomfsComposition composition;
    if (R_SUCCEEDED(result)) {
        CachedReader reader(base, readStorage, prepared.original_size);
        const RomfsReader romfs = reader.romfs();
        result = composeResult(
            composition.compose(romfs, inputs, input_count), reader);
    }

    // The inputs only point into the catalogs; the ranges name them directly.
    std::free(inputs);
    snapshot->input_count = input_count;
    if (R_SUCCEEDED(result))
        result = nameRangeFiles(installation, program_id, composition,
                                sources, *snapshot);
    if (R_SUCCEEDED(result)) {
        result = packView(installation, prepared, composition.virtualSize(),
                          composition.ranges(), composition.rangeCount(),
                          fs_data_address, *snapshot);
    }
    if (R_FAILED(result)) {
        installation.discardSnapshot(snapshot);
        return result;
    }
    snapshot->mount.program_id = snapshot->program_id;
    *output = snapshot;
    return 0;
}
