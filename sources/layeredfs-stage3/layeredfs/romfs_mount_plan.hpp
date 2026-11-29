// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "romfs_mount_bindings.hpp"
#include "sd_file_catalog.hpp"

namespace LayeredFs {

enum class RomfsMountPlanStatus {
    Ready,
    InvalidInput,
    InvalidProgram,
    NoLooseFiles,
    OpenFailed,
    OriginalSizeFailed,
    UnsupportedChange,
    InvalidRomfs,
    OutOfMemory,
    CleanupFailed,
    BindFailed,
};

struct RomfsMountPlanResult {
    RomfsMountPlanStatus status;
    uint32_t fs_result;
    SdFileCatalogStatus catalog_status;
};

struct RomfsMountPlan;

// This composer accepts existing files, including replacements with a
// different size. New paths require rebuilt directory and hash tables, and
// leave the native storage selected until that metadata composer is ready.
RomfsMountPlanResult buildRomfsMountPlan(
    RomfsMountPlan** output, void* storage, uint64_t program_id,
    void* sd_filesystem, OriginalReadFunction original_read,
    OriginalSizeFunction original_size,
    const CodeFsDirectoryMethods& directory_methods,
    const CodeFsFileMethods& file_methods,
    const FsBlockMethods& block_methods,
    uint64_t metadata_byte_limit, size_t file_limit);

const MountedView* romfsMountView(const RomfsMountPlan* plan);
RomfsMountOwner* romfsMountOwner(RomfsMountPlan* plan);

// For a prepared plan that was never bound. The return value is false when a
// release failed; keep the plan pointer and retry later in that case.
bool releaseRomfsMountPlan(RomfsMountPlan* plan);

} // namespace LayeredFs
