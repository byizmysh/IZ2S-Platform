// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <cstdint>

namespace LayeredFs {

using FsSdMemoryRead = bool (*)(void* context, std::uint64_t address,
                                void* output, std::size_t size);

/// The SD filesystem object's two vtables as addresses in FS: the text base
/// plus FsProfile::sd_vtable and sd_interface_vtable (fs_plan.hpp).
struct FsSdVtables {
    std::uint64_t vtable;
    std::uint64_t interface_vtable;
};

struct CapturedFsSdFilesystem {
    std::uint64_t object;
    std::uint64_t interface;
    std::uint32_t clone_references;
};

// Inspect the domain ID of a converted clone of an open command-18 SD child.
// The original child session remains open while the clone is closed.
bool captureFsSdFilesystem(FsSdMemoryRead read, void* context,
                           std::uint64_t domain_table,
                           std::uint32_t object_id,
                           const FsSdVtables& vtables,
                           CapturedFsSdFilesystem* output,
                           std::uint32_t* failure_step = nullptr);

// After closing the converted clone, prove exactly one reference disappeared
// and the original SD child still owns the same FS object.
bool confirmFsSdFilesystemLease(FsSdMemoryRead read, void* context,
                                const CapturedFsSdFilesystem& sd,
                                const FsSdVtables& vtables);

} // namespace LayeredFs
