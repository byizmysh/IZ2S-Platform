// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_scan.hpp"

namespace LayeredFs {

constexpr size_t SdTreePathCapacity = 0x301;
constexpr size_t SdTreeMaximumDepth = 32;

enum class SdTreeScanStatus {
    Success,
    InvalidInput,
    OpenFailed,
    ReadFailed,
    InvalidEntry,
    PathTooLong,
    DepthExceeded,
    EntryLimitReached,
    ConsumerRejected,
};

struct SdTreeScanResult {
    SdTreeScanStatus status;
    uint32_t fs_result;
    size_t file_count;
    size_t directory_count;
};

// The callback receives full and root-relative paths. The relative path
// includes a leading slash. It must copy either path to keep it afterward.
using SdTreeFileVisitor = bool (*)(void* context, const char* full_path,
                                   const char* relative_path, uint64_t size);

// Walk an FS-owned directory through its internal methods. No fsp-srv IPC is
// sent from the FS worker. The caller owns the 0x310-byte entry scratch and
// path buffer, keeping both off the worker's stack. Every opened directory is
// released before return, including on errors and visitor rejection.
SdTreeScanResult scanSdTree(void* filesystem, const char* root_path,
                            const CodeFsDirectoryMethods& methods,
                            CodeFsDirectoryEntry* entry_scratch,
                            char (&path_scratch)[SdTreePathCapacity],
                            size_t entry_limit, SdTreeFileVisitor visitor,
                            void* visitor_context);

} // namespace LayeredFs
