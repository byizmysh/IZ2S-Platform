// SPDX-License-Identifier: GPL-2.0-only
#include "fs_sd_capture.hpp"

namespace LayeredFs {
namespace {

// The caller passes the SD filesystem's two vtables from the FS plan. The
// AddRef and Release code they reach is separately fingerprinted by
// qualifyFsImage. A domain row holds the owner at +0x18 and the object at
// +0x20; the object's reference count is at +0x28.
constexpr std::uint64_t DomainEntrySize = 0x30;
constexpr std::uint64_t MinimumFsPointer = 0x100000000;
constexpr std::uint64_t MaximumFsPointer = 0x8000000000;

bool validPointer(std::uint64_t address) {
    return address >= MinimumFsPointer && address < MaximumFsPointer &&
           (address & 7) == 0;
}

bool readWord(FsSdMemoryRead read, void* context, std::uint64_t address,
              std::uint64_t* output) {
    return validPointer(address) &&
           read(context, address, output, sizeof(*output));
}

} // namespace

bool captureFsSdFilesystem(FsSdMemoryRead read, void* context,
                           std::uint64_t domain_table,
                           std::uint32_t object_id,
                           const FsSdVtables& vtables,
                           CapturedFsSdFilesystem* output,
                           std::uint32_t* failure_step) {
    const auto fail = [failure_step](std::uint32_t step) {
        if (failure_step) *failure_step = step;
        return false;
    };
    if (failure_step) *failure_step = 0;
    if (!read || !output || !validPointer(domain_table) ||
        !validPointer(vtables.vtable) ||
        !validPointer(vtables.interface_vtable) || !object_id ||
        object_id > 0x10000) return fail(641);

    const std::uint64_t entry = domain_table +
        (static_cast<std::uint64_t>(object_id) - 1) * DomainEntrySize;
    if (!validPointer(entry) || entry > MaximumFsPointer - DomainEntrySize)
        return fail(642);

    std::uint64_t owner = 0;
    std::uint64_t object = 0;
    if (!readWord(read, context, entry + 0x18, &owner) ||
        !readWord(read, context, entry + 0x20, &object)) return fail(643);
    if (!validPointer(owner) || !validPointer(object)) return fail(644);

    std::uint64_t vtable = 0;
    std::uint64_t interface_vtable = 0;
    std::uint32_t references = 0;
    if (!readWord(read, context, object, &vtable) ||
        !readWord(read, context, object + 8, &interface_vtable) ||
        !read(context, object + 0x28, &references, sizeof(references)))
        return fail(645);
    if (vtable != vtables.vtable ||
        interface_vtable != vtables.interface_vtable)
        return fail(646);
    if (references < 2 || references > 16) return fail(647);

    *output = {object, object + 8, references};
    return true;
}

bool confirmFsSdFilesystemLease(FsSdMemoryRead read, void* context,
                                const CapturedFsSdFilesystem& sd,
                                const FsSdVtables& vtables) {
    if (!read || !validPointer(sd.object) ||
        sd.interface != sd.object + 8 ||
        sd.clone_references < 2 ||
        !validPointer(vtables.vtable)) return false;

    std::uint64_t vtable = 0;
    std::uint64_t interface_vtable = 0;
    std::uint32_t references = 0;
    return readWord(read, context, sd.object, &vtable) &&
           readWord(read, context, sd.interface, &interface_vtable) &&
           read(context, sd.object + 0x28,
                &references, sizeof(references)) &&
           vtable == vtables.vtable &&
           interface_vtable == vtables.interface_vtable &&
           references + 1 == sd.clone_references;
}

} // namespace LayeredFs
