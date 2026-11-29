// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_identity.hpp"
#include "codefs_package.hpp"
#include "codefs_scan.hpp"
#include "sd_tree_scan.hpp"

namespace LayeredFs {

constexpr size_t CodeFsMaxFiles = 64;
constexpr size_t CodeFsModPathCapacity = 80;
constexpr size_t CodeFsMaxPatches = 64;

struct CodeFsPatchFile {
    char path[SdTreePathCapacity];
    uint64_t size;
};

/// One title's ExeFS view and what it was built from. loose_path is the
/// title's exefs folder and package_path its exefs.nsp beside it.
struct CodeFsMountWorkspace {
    CodeFsDirectoryEntry directory_entry;
    CodeFsScannedFile native_files[CodeFsMaxFiles];
    /// The exefs folder's files; a .stub file's name is cut to the name it
    /// hides.
    CodeFsScannedFile loose_files[CodeFsMaxFiles];
    CodeFsPackageFile package_files[CodeFsMaxFiles];
    CodeFsFileSpec native_specs[CodeFsMaxFiles];
    CodeFsFileSpec loose_specs[CodeFsMaxFiles];
    CodeFsFileSpec package_specs[CodeFsMaxFiles];
    const char* stub_names[CodeFsMaxFiles];
    CodeFsViewEntry view[CodeFsMaxFiles];
    CodeFsPatchFile patches[CodeFsMaxPatches];
    char loose_path[CodeFsModPathCapacity];
    char package_path[CodeFsModPathCapacity];
    char patch_scan_path[SdTreePathCapacity];
    size_t loose_count;
    size_t package_count;
    bool has_package;
    size_t patch_count;
    size_t native_count;
    size_t view_count;
    uint64_t program_id;
};

enum class CodeFsMountStatus {
    Ready,
    NativeOnly,
    InvalidInput,
};

struct CodeFsMountResult {
    CodeFsMountStatus status;
    CodeFsIdentityStatus identity_status;
    CodeFsScanResult scan;
    CodeFsViewResult view_result;
};

/// Prepare an ExeFS view for one *already qualified native* CodeFS object.
/// This function does not install a hook or publish the workspace to readers.
/// The caller owns its FS-heap allocation and must retain it for the object's
/// full lifetime. It must call the unhooked FS methods to avoid recursion.
CodeFsMountResult prepareCodeFsMount(void* native_filesystem,
                                     void* sd_filesystem,
                                     uint64_t requested_program_id,
                                     const CodeFsFileMethods& file_methods,
                                     const CodeFsDirectoryMethods& directory_methods,
                                     CodeFsMountWorkspace* workspace);

} // namespace LayeredFs
