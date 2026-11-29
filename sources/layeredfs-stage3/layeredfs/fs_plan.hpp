// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <switch.h>

namespace LayeredFs {

// Everything LayeredFS needs from one FS text image, as offsets from FS's
// text base. Each supported image's plan is generated into
// plans/fs-<target>.h.

/// A RomFS entry hook. Its gateway jumps to the resident entry stored at
/// gatewayTargetOffset; its trampoline runs the displaced word and resumes
/// the native method.
struct FsRomFsHook {
    const char* name;
    u64 target;
    u64 gateway;
    u64 trampoline;
    u8 original[4];
    u8 entryPatch[4];
    u8 gatewayImage[32];
    u8 trampolineImage[16];
    u32 gatewayTargetOffset;
};

/// A CodeFS method or RomFS open hook. The resident returns through the
/// continuation, which starts with BTI JC, runs the displaced word and
/// branches back to the native method.
struct FsContinuationHook {
    u64 target;
    u64 gateway;
    u64 continuation;
    u8 original[4];
    u8 entryPatch[4];
    u8 gatewayImage[32];
    u8 continuationImage[16];
    u32 gatewayTargetOffset;
};

/// A thunk that lets a resident call a hooked method's original code.
struct FsCallableOriginal {
    u64 entry;
    u8 image[16];
};

/// The staged spans at the end of the text after the CodeFS, RomFS and
/// callable-original spans: the mapped resident's Read and Size gateways,
/// the temporary tail resident, and the open/retire gateway pairs.
struct FsTailLayout {
    u64 mapped_gateways[2];
    u64 resident_start;
    u64 open_start;
    u64 end;
};

/// The FS functions the resident calls and the FS objects HEN recognizes.
/// HEN fills the resident's slots from it, so the resident holds no FS
/// address.
struct FsProfile {
    /// The file wrapper's Read, GetSize, Release and add-reference.
    u64 file_read;
    u64 file_size;
    u64 file_release;
    u64 file_add_reference;
    /// The directory wrapper's Release.
    u64 directory_release;
    /// FS's block allocator and its manager object.
    u64 block_allocate;
    u64 block_release;
    u64 block_manager;
    /// The vtables that identify a program-backed RomFS storage
    /// (storage_identity.cpp).
    u64 storage_wrapper_vtable;
    u64 program_backing_vtable;
    /// The SD filesystem object's two vtables (fs_sd_capture.cpp).
    u64 sd_vtable;
    u64 sd_interface_vtable;
};

/// Code that qualifies the live image: the block allocator, the SD object's
/// AddRef and Release, CodeFS Mount and the two RomFS entries.
struct FsFingerprint {
    u64 offset;
    u8 bytes[32];
};

inline constexpr size_t FsRomFsHookCount = 2;
inline constexpr size_t FsCodeFsHookCount = 11;
inline constexpr size_t FsOpenHookCount = 4;
inline constexpr size_t FsFingerprintCount = 7;

struct FsPlan {
    const char* name;
    u64 text_size;
    /// Read, then GetSize.
    FsRomFsHook romfs_hooks[FsRomFsHookCount];
    FsCallableOriginal callable_original_size;
    FsCallableOriginal callable_original_read;
    /// GetEntryType, OpenFile, OpenDirectory, Mount, Release,
    /// DirectoryRead, DirectoryCount, DirectoryRelease, FileRead, FileSize
    /// and FileRelease.
    FsContinuationHook codefs_hooks[FsCodeFsHookCount];
    /// OpenCurrent, OpenProgram, OpenIndexed, then the storage's final
    /// release.
    FsContinuationHook open_hooks[FsOpenHookCount];
    FsTailLayout tail;
    FsProfile profile;
    FsFingerprint fingerprints[FsFingerprintCount];
};

/// The plan for the FS text mapping of this size, or null. Text sizes tell
/// the supported images apart; the fingerprints then qualify the image.
const FsPlan* findFsPlan(u64 text_size);

} // namespace LayeredFs
