// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_identity.hpp"
#include "codefs_view.hpp"

namespace LayeredFs {

/// One member of an ExeFS package (a PFS0 such as exefs.nsp): its name and
/// where its bytes lie in the package file.
struct CodeFsPackageFile {
    char name[CodeFsNameCapacity];
    uint64_t offset;
    uint64_t size;
};

enum class CodeFsPackageStatus {
    Success,
    /// The package file could not be opened: the title has none.
    Absent,
    /// The file is not a well-formed PFS0, or a member lies outside it.
    Invalid,
    ReadFailed,
    /// The package has more members than the caller's capacity.
    CapacityExceeded,
};

/// Reads the member list of the PFS0 at path. Only the header, the entries
/// and the names are read; members are read later through their offsets.
CodeFsPackageStatus readCodeFsPackage(void* filesystem, const char* path,
                                      const CodeFsFileMethods& methods,
                                      CodeFsPackageFile* files,
                                      size_t capacity, size_t* count);

} // namespace LayeredFs
