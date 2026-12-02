// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace LayeredFs {

struct CodeFsFileOutput {
    void** value;
};

struct CodeFsFileBuffer {
    void* data;
    uint64_t capacity;
};

struct CodeFsFileMethods {
    // Direct FS-owned methods of the qualified image: OpenFile, Read,
    // GetSize and Release.
    uint32_t (*open)(void* filesystem, CodeFsFileOutput* out,
                     const char* path, uint32_t mode);
    uint32_t (*read)(void* file, uint64_t* out_count, int64_t offset,
                     const CodeFsFileBuffer* buffer, int64_t size,
                     uint32_t option);
    uint32_t (*get_size)(void* file, int64_t* out_size);
    void (*release)(void* file);
};

enum class CodeFsIdentityStatus {
    Success,
    NotChecked,
    InvalidInput,
    OpenFailed,
    SizeFailed,
    ReadFailed,
    InvalidPolicy,
    UnsupportedProgram,
    RequestedProgramMismatch,
};

struct CodeFsIdentityResult {
    CodeFsIdentityStatus status;
    uint32_t fs_result;
    uint64_t program_id;
    /// The policy's META flags mark a 64-bit process.
    bool is_64bit;
};

/// Read the signed policy's ACI0 program ID from this CodeFS object.
/// The returned ID is only an identity candidate. Callers must separately
/// qualify the native CodeFS object and exclude kaiHEN's package donor.
CodeFsIdentityResult readCodeFsIdentity(void* filesystem,
                                        const CodeFsFileMethods& methods);

} // namespace LayeredFs
