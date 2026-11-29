// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>
#include "../../layeredfs/fs_image.hpp"
#include "../../layeredfs/storage_bindings.hpp"
#include "../../layeredfs/codefs_bindings.hpp"
#include "../../layeredfs/romfs_mount_bindings.hpp"

/// The region that LayeredFsInstallation adds to FS's heap, shared by its
/// installation (layeredfs_install_plan.cpp) and view (layeredfs_views.cpp)
/// halves. The first pulse grows FS's heap by HeapExpansion; the region
/// starts at the old heap end (LayeredFsInstallPlan::heap_source):
///
/// - [0, BuiltinCodeSize): the built-in resident's code. HEN stages it here
///   and RO maps it as executable at the plan's executable_destination,
///   which locks these source pages.
/// - DataOffset: the forwarding-only resident context, with the resident
///   root at VersionRootOffset within the page. The page after it is the
///   probe control page.
/// - StorageBindingsOffset, CodeFsBindingsOffset, RomfsBindingsOffset: the
///   resident's mutable binding tables, each page aligned.
/// - [VersionStartOffset, HeapExpansion): published views and their overlay
///   tables, appended in order and reclaimed when all views retire.
namespace LayeredFsHeapLayout {

inline constexpr u64 HeapExpansion = LayeredFs::FsHeapExpansion;
/// The resident's code pages: BUILTIN_CODE_SIZE in ../../layeredfs/Makefile.
inline constexpr u64 BuiltinCodeSize = 0x8000;
inline constexpr u64 DataOffset = BuiltinCodeSize;
inline constexpr u64 StorageBindingsOffset = BuiltinCodeSize + 0x2000;
inline constexpr u64 CodeFsBindingsOffset = StorageBindingsOffset + 0x1000;
inline constexpr u64 RomfsBindingsOffset =
    (CodeFsBindingsOffset + sizeof(LayeredFs::CodeFsBindingTable) + 0xfff) &
    ~u64(0xfff);
inline constexpr u64 VersionStartOffset =
    (RomfsBindingsOffset + sizeof(LayeredFs::RomfsMountBindingTable) +
     0xfff) & ~u64(0xfff);
/// The resident root's offset within the page at DataOffset.
inline constexpr u64 VersionRootOffset = 0xf60;

static_assert(sizeof(LayeredFs::StorageBindingTable) <=
              CodeFsBindingsOffset - StorageBindingsOffset);
static_assert(sizeof(LayeredFs::CodeFsBindingTable) <=
              HeapExpansion - CodeFsBindingsOffset);
static_assert(RomfsBindingsOffset +
              sizeof(LayeredFs::RomfsMountBindingTable) <= HeapExpansion);
static_assert(VersionStartOffset < HeapExpansion);

/// What an installation call returns when made in the wrong state or with
/// unusable input.
inline constexpr Result InvalidState =
    MAKERESULT(Module_Libnx, LibnxError_BadInput);

} // namespace LayeredFsHeapLayout
