// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "tail_image.hpp"

#include <cstring>
#include <limits>

namespace LayeredFs {

bool buildTailImage(std::uint8_t output[TailImageSize],
                    const ResidentImage& resident,
                    const std::uint8_t* resident_bytes,
                    const TailPlacement& placement,
                    const SingleOverlaySpec& spec, TailAddresses* out) {
    const std::size_t resident_size = resident.size();
    const std::size_t data_offset = (resident_size + 15) & ~std::size_t(15);
    if (!output || !resident_bytes || !out || !resident_size ||
        !resident.hasEntry(ResidentEntry::Read) ||
        !resident.hasEntry(ResidentEntry::Size) ||
        !resident.hasEntry(ResidentEntry::MemoryRead) ||
        !resident.hasSlot(ResidentSlot::Context) ||
        data_offset >= TailUsableSize ||
        placement.resident > std::numeric_limits<std::uint64_t>::max() -
                                 TailImageSize) {
        return false;
    }

    const std::uint64_t resident_address = placement.resident;
    const std::uint64_t data_address = resident_address + data_offset;
    const std::uint64_t memory_read =
        resident_address + resident.entry(ResidentEntry::MemoryRead);

    std::memset(output, 0, TailImageSize);
    std::memcpy(output, resident_bytes, resident_size);
    if (!resident.relocate(output, resident_address) ||
        !resident.setSlot(output, ResidentSlot::Context, data_address))
        return false;

    if (!buildSingleOverlay(output + data_offset, TailImageSize - data_offset,
                            data_address, placement.original_read,
                            placement.original_size,
                            memory_read, spec)) {
        return false;
    }
    if (data_offset + sizeof(SingleOverlayHeader) + spec.replacement_size >
        TailUsableSize)
        return false;
    out->resident = resident_address;
    out->context = data_address;
    return true;
}

} // namespace LayeredFs
