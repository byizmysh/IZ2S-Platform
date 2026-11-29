// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <cstdint>

namespace LayeredFs {

// FS's current-process and program-ID RomFS opens construct the same
// storage wrapper. The path-open variant uses another backing vtable and is
// excluded here.
struct StorageIdentityLayout {
    std::uint64_t wrapper_vtable;
    std::uint64_t program_backing_vtable;
};

// Reads the current-process, explicit-ID and program-index variants.
// The caller must hold a live FS storage object. A false result leaves out
// unchanged and requires the ordinary storage fallback.
bool storageProgramId(const void* storage, const StorageIdentityLayout& layout,
                      std::uint64_t* out);

} // namespace LayeredFs
