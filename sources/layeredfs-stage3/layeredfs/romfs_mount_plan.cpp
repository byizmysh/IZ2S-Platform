// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_mount_plan.hpp"
#include "storage_bindings.hpp"

#include <new>
#include <stdint.h>

extern "C" {
#include "romfs_path.h"
}

namespace LayeredFs {
namespace {

constexpr uint64_t PlanBlockSize = 0x1000;
constexpr char ModRootPrefix[] = "/kaihen/contents/";
constexpr char ModRootSuffix[] = "/romfs";

struct BaseReader {
    void* storage;
    OriginalReadFunction read;
    uint32_t last_result;
};

struct FileLocationPatch {
    uint64_t data_offset;
    uint64_t data_size;
};

int readBase(void* opaque, uint64_t offset, void* output, size_t size) {
    auto& reader = *static_cast<BaseReader*>(opaque);
    if (offset > INT64_MAX || size > INT64_MAX - offset) return 1;
    const Buffer buffer = {output, size};
    reader.last_result = reader.read(reader.storage,
                                     static_cast<int64_t>(offset),
                                     &buffer, static_cast<int64_t>(size));
    return reader.last_result ? 1 : 0;
}

uint32_t readOriginalForView(void* opaque, uint64_t offset,
                             void* output, uint64_t size) {
    if (size > SIZE_MAX) return 1;
    return static_cast<uint32_t>(readBase(
        opaque, offset, output, static_cast<size_t>(size)));
}

bool formatModRoot(char* output, size_t capacity, uint64_t folder_id) {
    constexpr size_t PrefixLength = sizeof(ModRootPrefix) - 1;
    constexpr size_t SuffixLength = sizeof(ModRootSuffix) - 1;
    if (!output || capacity <= PrefixLength + 16 + SuffixLength)
        return false;
    for (size_t index = 0; index < PrefixLength; index++)
        output[index] = ModRootPrefix[index];
    constexpr char HexDigits[] = "0123456789abcdef";
    for (size_t index = 0; index < 16; index++) {
        const unsigned shift = static_cast<unsigned>((15 - index) * 4);
        output[PrefixLength + index] =
            HexDigits[(folder_id >> shift) & 15];
    }
    for (size_t index = 0; index < SuffixLength; index++)
        output[PrefixLength + 16 + index] = ModRootSuffix[index];
    output[PrefixLength + 16 + SuffixLength] = '\0';
    return true;
}

void sortSegments(Segment* segments, size_t count) {
    for (size_t index = 1; index < count; index++) {
        const Segment selected = segments[index];
        size_t position = index;
        while (position && segments[position - 1].offset > selected.offset) {
            segments[position] = segments[position - 1];
            position--;
        }
        segments[position] = selected;
    }
}

bool alignUp(uint64_t value, uint64_t alignment, uint64_t* result) {
    if (value > UINT64_MAX - (alignment - 1)) return false;
    *result = (value + alignment - 1) & ~(alignment - 1);
    return true;
}

} // namespace

struct RomfsMountPlan {
    RomfsMountOwner owner;
    MountedView mount;
    FsArena arena;
    SdFileCatalog catalog;
    FsBlockMethods blocks;
    CodeFsFileMethods files;
    BaseReader base;
    CodeFsDirectoryEntry directory_entry;
    char root_path[64];
    char scan_path[SdTreePathCapacity];

    RomfsMountPlan(const FsBlockMethods& block_methods,
                   uint64_t metadata_byte_limit)
        : arena(block_methods, metadata_byte_limit), blocks(block_methods) {}
};
static_assert(sizeof(RomfsMountPlan) <= PlanBlockSize);

namespace {

bool destroyPlan(RomfsMountOwner* owner) {
    auto* plan = reinterpret_cast<RomfsMountPlan*>(owner);
    if (plan->catalog.first)
        releaseSdFileCatalog(&plan->catalog, plan->files);
    if (plan->arena.releaseAll()) return false;
    const FsBlockMethods blocks = plan->blocks;
    return blocks.release(blocks.manager, plan, PlanBlockSize) == 0;
}

RomfsMountPlanResult fail(RomfsMountPlan** output,
                          RomfsMountPlanStatus status, uint32_t fs_result,
                          SdFileCatalogStatus catalog_status) {
    if (!destroyPlan(&(*output)->owner)) {
        // A failed FS release cannot be discarded. The caller retains the
        // plan pointer and can retry releaseRomfsMountPlan.
        return {RomfsMountPlanStatus::CleanupFailed, fs_result,
                catalog_status};
    }
    *output = nullptr;
    return {status, fs_result, catalog_status};
}

} // namespace

RomfsMountPlanResult buildRomfsMountPlan(
    RomfsMountPlan** output, void* storage, uint64_t program_id,
    void* sd_filesystem, OriginalReadFunction original_read,
    OriginalSizeFunction original_size,
    const CodeFsDirectoryMethods& directory_methods,
    const CodeFsFileMethods& file_methods,
    const FsBlockMethods& block_methods,
    uint64_t metadata_byte_limit, size_t file_limit) {
    RomfsMountPlanResult result = {RomfsMountPlanStatus::InvalidInput, 0,
                                   SdFileCatalogStatus::InvalidInput};
    if (!output || !storage || !sd_filesystem || !original_read ||
        !original_size || !block_methods.allocate ||
        !block_methods.release || !file_methods.read || !file_limit)
        return result;
    *output = nullptr;

    const uint64_t folder_id = contentsFolderId(program_id);
    if (!folder_id)
        return {RomfsMountPlanStatus::InvalidProgram, 0,
                SdFileCatalogStatus::InvalidInput};

    void* memory = nullptr;
    const uint32_t allocation_result = block_methods.allocate(
        block_methods.manager, &memory, PlanBlockSize);
    if (allocation_result || !memory)
        return {RomfsMountPlanStatus::OutOfMemory, allocation_result,
                SdFileCatalogStatus::InvalidInput};
    auto* plan = new (memory) RomfsMountPlan(block_methods,
                                             metadata_byte_limit);
    plan->owner = {nullptr, destroyPlan};
    plan->files = file_methods;
    plan->base = {storage, original_read, 0};
    *output = plan;

    if (!formatModRoot(plan->root_path, sizeof(plan->root_path),
                       folder_id))
        return fail(output, RomfsMountPlanStatus::InvalidInput, 0,
                    SdFileCatalogStatus::InvalidInput);

    uint64_t original_size_bytes = 0;
    const uint32_t size_result = original_size(storage, &original_size_bytes);
    if (size_result)
        return fail(output, RomfsMountPlanStatus::OriginalSizeFailed,
                    size_result, SdFileCatalogStatus::InvalidInput);

    const SdFileCatalogResult catalog_result = buildSdFileCatalog(
        &plan->catalog, sd_filesystem, plan->root_path, directory_methods,
        file_methods, &plan->arena, &plan->directory_entry,
        plan->scan_path, file_limit);
    if (catalog_result.status != SdFileCatalogStatus::Ready)
        return fail(output, RomfsMountPlanStatus::OpenFailed,
                    catalog_result.fs_result, catalog_result.status);
    if (!plan->catalog.count)
        return fail(output, RomfsMountPlanStatus::NoLooseFiles, 0,
                    SdFileCatalogStatus::Ready);

    const size_t count = plan->catalog.count;
    if (count > SIZE_MAX / (2 * sizeof(Segment)) ||
        count > SIZE_MAX / sizeof(FileSource) ||
        count > SIZE_MAX / sizeof(FileLocationPatch) ||
        count > SIZE_MAX / sizeof(MemorySource))
        return fail(output, RomfsMountPlanStatus::OutOfMemory, 0,
                    SdFileCatalogStatus::Ready);
    auto* segments = static_cast<Segment*>(
        plan->arena.allocate(count * 2 * sizeof(Segment)));
    auto* sources = static_cast<FileSource*>(
        plan->arena.allocate(count * sizeof(FileSource)));
    auto* patches = static_cast<FileLocationPatch*>(
        plan->arena.allocate(count * sizeof(FileLocationPatch)));
    auto* patch_sources = static_cast<MemorySource*>(
        plan->arena.allocate(count * sizeof(MemorySource)));
    if (!segments || !sources || !patches || !patch_sources)
        return fail(output, RomfsMountPlanStatus::OutOfMemory,
                    plan->arena.lastResult(), SdFileCatalogStatus::Ready);

    RomfsReader reader = {&plan->base, original_size_bytes, readBase};
    RomfsLayout layout = {};
    if (romfsReadLayout(&reader, &layout))
        return fail(output, RomfsMountPlanStatus::InvalidRomfs,
                    plan->base.last_result, SdFileCatalogStatus::Ready);
    uint64_t virtual_size = original_size_bytes;
    size_t segment_count = 0;
    size_t file_index = 0;
    for (SdFileRecord* file = plan->catalog.first; file;
         file = file->next) {
        RomfsFileLocation location = {};
        const int located = romfsLocateFile(&reader, file->path, &location);
        if (located == -2)
            return fail(output, RomfsMountPlanStatus::UnsupportedChange, 0,
                        SdFileCatalogStatus::Ready);
        if (located)
            return fail(output, RomfsMountPlanStatus::InvalidRomfs,
                        plan->base.last_result, SdFileCatalogStatus::Ready);
        sources[file_index] = {
            file->file,
            reinterpret_cast<FileReadFunction>(file_methods.read),
            0, file->size,
        };
        if (location.data_size == file->size) {
            if (file->size)
                segments[segment_count++] = {
                    location.data_offset, file->size, 0,
                    &sources[file_index], readFileSource,
                };
        } else {
            uint64_t appended_offset = 0;
            if (file->size &&
                (!alignUp(virtual_size, 16, &appended_offset) ||
                 appended_offset < layout.data_offset ||
                 file->size > UINT64_MAX - appended_offset))
                return fail(output, RomfsMountPlanStatus::OutOfMemory, 0,
                            SdFileCatalogStatus::Ready);
            patches[file_index] = {
                file->size ? appended_offset - layout.data_offset : 0,
                file->size,
            };
            patch_sources[file_index] = {
                reinterpret_cast<const uint8_t*>(&patches[file_index]),
                sizeof(FileLocationPatch),
            };
            segments[segment_count++] = {
                location.metadata_offset, sizeof(FileLocationPatch), 0,
                &patch_sources[file_index], readMemorySource,
            };
            if (file->size) {
                segments[segment_count++] = {
                    appended_offset, file->size, 0,
                    &sources[file_index], readFileSource,
                };
                virtual_size = appended_offset + file->size;
            }
        }
        file_index++;
    }
    sortSegments(segments, segment_count);
    plan->mount.view = {
        original_size_bytes, virtual_size, segments, segment_count,
        &plan->base, readOriginalForView,
    };
    plan->mount.program_id = folder_id;
    if (!validateView(plan->mount.view))
        return fail(output, RomfsMountPlanStatus::InvalidRomfs, 0,
                    SdFileCatalogStatus::Ready);
    *output = plan;
    return {RomfsMountPlanStatus::Ready, 0, SdFileCatalogStatus::Ready};
}

const MountedView* romfsMountView(const RomfsMountPlan* plan) {
    return plan ? &plan->mount : nullptr;
}

RomfsMountOwner* romfsMountOwner(RomfsMountPlan* plan) {
    return plan ? &plan->owner : nullptr;
}

bool releaseRomfsMountPlan(RomfsMountPlan* plan) {
    return plan && destroyPlan(&plan->owner);
}

} // namespace LayeredFs
