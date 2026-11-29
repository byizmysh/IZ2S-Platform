// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_identity.hpp"
#include "fs_arena.hpp"
#include "sd_tree_scan.hpp"

namespace LayeredFs {

struct SdFileRecord {
    SdFileRecord* next;
    void* file;
    uint64_t size;
    char path[1];
};

struct SdFileCatalog {
    SdFileRecord* first;
    size_t count;
};

enum class SdFileCatalogStatus {
    Ready,
    InvalidInput,
    ScanFailed,
    OpenFailed,
    SizeFailed,
    SizeChanged,
    OutOfMemory,
};

struct SdFileCatalogResult {
    SdFileCatalogStatus status;
    SdTreeScanStatus scan_status;
    uint32_t fs_result;
};

// Opens each loose file through FS's internal SD filesystem object. The
// directory walk is bounded and all file objects stay open until release.
// Record memory belongs to arena; releaseSdFileCatalog only closes files.
SdFileCatalogResult buildSdFileCatalog(
    SdFileCatalog* output, void* sd_filesystem, const char* root_path,
    const CodeFsDirectoryMethods& directory_methods,
    const CodeFsFileMethods& file_methods, FsArena* arena,
    CodeFsDirectoryEntry* entry_scratch,
    char (&path_scratch)[SdTreePathCapacity], size_t entry_limit);

void releaseSdFileCatalog(SdFileCatalog* catalog,
                          const CodeFsFileMethods& file_methods);

} // namespace LayeredFs
