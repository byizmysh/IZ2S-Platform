// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "storage_identity.hpp"

namespace LayeredFs {

bool storageProgramId(const void* storage, const StorageIdentityLayout& layout,
                      std::uint64_t* out) {
    if (!storage || !out || !layout.wrapper_vtable ||
        !layout.program_backing_vtable)
        return false;

    // The outer 0x20-byte wrapper owns the intermediate object at +0x10,
    // which owns the backing at +0x50.
    const auto* wrapper = static_cast<const std::uint64_t*>(storage);
    if (wrapper[0] != layout.wrapper_vtable || !wrapper[2])
        return false;
    const auto* intermediate = reinterpret_cast<const std::uint64_t*>(
        static_cast<std::uintptr_t>(wrapper[2]));
    if (!intermediate[10])
        return false;
    const auto* backing = reinterpret_cast<const std::uint64_t*>(
        static_cast<std::uintptr_t>(intermediate[10]));
    // FS has three program-backed variants, whose vtables lie 0, 0x80 and
    // 0xc0 past the first. The path-backed vtable is excluded.
    const std::uint64_t vtable_offset =
        backing[0] - layout.program_backing_vtable;
    if (vtable_offset != 0 && vtable_offset != 0x80 &&
        vtable_offset != 0xc0)
        return false;

    // The constructors copy the entire record word to backing+0x28. FS masks
    // its top byte for a range check, but that does not establish that the
    // byte can be discarded from the caller's ID.
    const std::uint64_t program_id = backing[5];
    if (!(program_id & 0x00ffffffffffffffull))
        return false;
    *out = program_id;
    return true;
}

} // namespace LayeredFs
