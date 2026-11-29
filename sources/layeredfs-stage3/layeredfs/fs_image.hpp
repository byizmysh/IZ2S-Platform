// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

#include "fs_plan.hpp"

namespace LayeredFs {

/// How much HEN grows FS's heap for LayeredFS: the resident's code, its
/// tables and the published views (see hen/source/layeredfs_heap_layout.hpp).
/// Qualification requires FS's memory budget to have this much free.
inline constexpr u64 FsHeapExpansion = 0x600000;

struct QualifiedFsImage {
    u64 text_base;
    u64 heap_base;
    u64 heap_size;
    u64 heap_capacity;
    /// The plan of the FS build that qualified (fs_plan.hpp).
    const FsPlan* plan;
};

enum class FsImageStep : u32 {
    ProgramId = 11,
    TextMapping = 12,
    HookBytes = 13,
    HeapLayout = 14,
    MemoryBudget = 15,
    HeapEnd = 16,
};

/// Read-only qualification before any FS heap or code patch is attempted.
/// The FS text must be one of the builds with a plan in fs_plan.cpp, and
/// match its fingerprints and every word its hooks displace.
Result qualifyFsImage(Service* ro, Handle fs_process,
                      QualifiedFsImage* output, FsImageStep* step);

/// Finds an unmapped ASLR span for the executable alias of FS-owned heap
/// pages. The reserved heap and alias regions are excluded explicitly.
Result findFsCodeDestination(Service* ro, Handle fs_process,
                             u64 future_heap_begin, u64 future_heap_end,
                             u64 code_size, u64* destination);

} // namespace LayeredFs
