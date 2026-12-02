// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_snapshot.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "layeredfs_install_plan.hpp"
#include "../../layeredfs/romfs_compose.hpp"
#include "../../layeredfs/romfs_image.hpp"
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

/// Reads a title's RomFS image on SD, across its parts when it has them. One
/// part is open at a time.
class ImageSource {
  public:
    ImageSource(LayeredFsInstallation& installation, u64 program_id,
                const LayeredFs::RomfsImageLayout& layout)
        : installation_(installation), program_id_(program_id),
          layout_(layout) {}
    ~ImageSource() { close(); }
    ImageSource(const ImageSource&) = delete;
    ImageSource& operator=(const ImageSource&) = delete;

    /// A SourceRead whose source is an ImageSource.
    static Result read(void* source, u64 offset, void* output, size_t size) {
        auto* self = static_cast<ImageSource*>(source);
        self->last_result_ = 0;
        if (!LayeredFs::readRomfsImage(self->layout_, readPart, self, offset,
                                       output, size))
            return 0;
        return R_FAILED(self->last_result_) ? self->last_result_ : ShortRead;
    }

  private:
    static int readPart(void* context, size_t part, u64 part_offset,
                        void* output, size_t size) {
        auto* self = static_cast<ImageSource*>(context);
        if (!self->open_ || self->open_part_ != part) {
            self->close();
            self->last_result_ = self->installation_.openRomfsImagePart(
                self->program_id_, self->layout_, part, &self->file_);
            if (R_FAILED(self->last_result_)) return 1;
            self->open_ = true;
            self->open_part_ = part;
        }
        self->last_result_ = readFile(&self->file_, part_offset, output, size);
        return R_FAILED(self->last_result_) ? 1 : 0;
    }

    void close() {
        if (open_) fsFileClose(&file_);
        open_ = false;
    }

    LayeredFsInstallation& installation_;
    u64 program_id_;
    const LayeredFs::RomfsImageLayout& layout_;
    FsFile file_ = {};
    bool open_ = false;
    size_t open_part_ = 0;
    Result last_result_ = 0;
};

/// An image is used only when its header fits its size. Nothing else reads
/// an image that replaces the game's RomFS without loose files over it.
Result checkRomfsImage(LayeredFsInstallation& installation, u64 program_id,
                       const LayeredFs::RomfsImageLayout& layout) {
    ImageSource source(installation, program_id, layout);
    u8 header[LayeredFs::RomfsHeaderSize] = {};
    const Result result = ImageSource::read(&source, 0, header, sizeof(header));
    if (R_FAILED(result)) return result;
    return LayeredFs::romfsHeaderFits(header, layout.size) ? 0 : InvalidInput;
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
    /// Empty when the title has no image, and when its image replaces the
    /// game's RomFS: the image is then the composer's base, not an input.
    const LayeredFsLooseCatalog& image;
    /// The image's file, or its folder when it is in parts. Empty when the
    /// title has no image.
    char image_path[LayeredFs::SdTreePathCapacity] = {};

    u64 imageSource() const { return loose.count() + 1; }
};

bool addImageFile(void* context, const char* path, u64 data_offset,
                  u64 size) {
    return static_cast<LayeredFsLooseCatalog*>(context)->add(
        path, size, data_offset);
}

/// Lists the files of the title's romfs.bin into image.
Result listRomfsImage(LayeredFsInstallation& installation, u64 program_id,
                      const LayeredFs::RomfsImageLayout& layout,
                      LayeredFsLooseCatalog& image) {
    LayeredFs::RomfsListResult listed = {};
    Result read_result = 0;
    {
        ImageSource source(installation, program_id, layout);
        CachedReader reader(&source, ImageSource::read, layout.size);
        const RomfsReader romfs = reader.romfs();
        listed = LayeredFs::listRomfsFiles(romfs, addImageFile, &image);
        read_result = reader.lastResult();
    }

    switch (listed.status) {
    case LayeredFs::RomfsListStatus::Success:
        return 0;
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
/// loose file under the romfs folder, or the cache. The view stores each of
/// those paths once. The composition's ranges are renamed in place; those
/// that read the RomFS image keep its identifier for nameImageRanges.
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
        } else if (range.file_object) {
            range.directory = sources.romfs_root;
            range.name = sources.loose.path(range.file_object - 1);
            range.file_object = 0;
        }
    }
    return 0;
}

/// The ranges of a view whose title has a RomFS image, with the image named
/// by path: its file, or each of its parts. The caller frees ranges.
struct ImageRanges {
    LayeredFs::OverlayRangeSpec* ranges = nullptr;
    size_t count = 0;
};

Result nameImageRanges(const LayeredFs::RomfsComposition& composition,
                       const LayeredFs::RomfsImageLayout& layout,
                       const LayeredFs::RomfsImageNames& names,
                       u64 image_source, LayeredFs::RomfsImageRole role,
                       ImageRanges* output) {
    const size_t count = LayeredFs::nameRomfsImageRanges(
        composition.ranges(), composition.rangeCount(), layout, names,
        image_source, role, nullptr, 0);
    if (!count || count == LayeredFs::InvalidRomfsImageRanges)
        return InvalidInput;
    output->ranges = static_cast<LayeredFs::OverlayRangeSpec*>(
        std::calloc(count, sizeof(LayeredFs::OverlayRangeSpec)));
    if (!output->ranges) return NoMemory;
    output->count = LayeredFs::nameRomfsImageRanges(
        composition.ranges(), composition.rangeCount(), layout, names,
        image_source, role, output->ranges, count);
    return output->count == count ? 0 : InvalidInput;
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
                              const LayeredFs::RomfsImageLayout* image_layout,
                              bool image_replaces,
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
    // Without an image nothing replaces the game's RomFS.
    const bool replaces = image_layout && image_replaces;
    LayeredFsLooseCatalog image;
    ModSources sources = {catalog, {}, image, {}};
    Result result = snapshot->program_id ? 0 : InvalidInput;
    if (R_SUCCEEDED(result) &&
        !formatLayeredFsRomfsRoot(program_id, sources.romfs_root))
        result = InvalidInput;
    if (R_SUCCEEDED(result) && image_layout &&
        !formatLayeredFsRomfsImagePath(program_id, sources.image_path))
        result = InvalidInput;
    if (R_SUCCEEDED(result) && image_layout)
        result = checkRomfsImage(installation, program_id, *image_layout);
    if (R_SUCCEEDED(result) && image_layout && !replaces)
        result = listRomfsImage(installation, program_id, *image_layout,
                                image);

    // The composer carries each input's source identifier; the ranges name
    // the file by path afterwards.
    LayeredFs::ComposeInput* inputs = nullptr;
    size_t input_count = 0;
    if (R_SUCCEEDED(result))
        result = gatherInputs(sources, &inputs, &input_count);
    // An image that replaces the game's RomFS is a view by itself.
    if (R_SUCCEEDED(result) && !input_count && !replaces)
        result = InvalidInput;
    LayeredFs::RomfsComposition composition;
    if (R_SUCCEEDED(result) && input_count && replaces) {
        ImageSource source(installation, program_id, *image_layout);
        CachedReader reader(&source, ImageSource::read, image_layout->size);
        const RomfsReader romfs = reader.romfs();
        result = composeResult(
            composition.compose(romfs, inputs, input_count), reader);
    } else if (R_SUCCEEDED(result) && input_count) {
        CachedReader reader(base, readStorage, prepared.original_size);
        const RomfsReader romfs = reader.romfs();
        result = composeResult(
            composition.compose(romfs, inputs, input_count), reader);
    }

    // The inputs only point into the catalogs; the ranges name them directly.
    std::free(inputs);
    snapshot->input_count = input_count;
    if (R_SUCCEEDED(result) && input_count)
        result = nameRangeFiles(installation, program_id, composition,
                                sources, *snapshot);

    const LayeredFs::OverlayRangeSpec* ranges = composition.ranges();
    size_t range_count = composition.rangeCount();
    u64 virtual_size = composition.virtualSize();
    LayeredFs::RomfsImageNames names;
    ImageRanges named;
    if (R_SUCCEEDED(result) && image_layout) {
        if (!LayeredFs::formatRomfsImageNames(*image_layout,
                                              sources.image_path, &names))
            result = InvalidInput;
        if (R_SUCCEEDED(result))
            result = nameImageRanges(
                composition, *image_layout, names, sources.imageSource(),
                replaces ? LayeredFs::RomfsImageRole::Base
                         : LayeredFs::RomfsImageRole::Overlay,
                &named);
        ranges = named.ranges;
        range_count = named.count;
    }
    if (replaces) {
        // The view is as long as the image, or as its composition. The
        // packer takes no view shorter than the game's RomFS, so a shorter
        // image leaves the game's bytes beyond its end, where the image's
        // header sends no reader.
        virtual_size = std::max(virtual_size, image_layout->size);
        virtual_size = std::max(virtual_size, prepared.original_size);
    }
    if (R_SUCCEEDED(result)) {
        result = packView(installation, prepared, virtual_size, ranges,
                          range_count, fs_data_address, *snapshot);
    }
    std::free(named.ranges);
    if (R_FAILED(result)) {
        installation.discardSnapshot(snapshot);
        return result;
    }
    snapshot->mount.program_id = snapshot->program_id;
    *output = snapshot;
    return 0;
}
