// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
// Checks the built resident images' tables and the tail image built from
// the linked temporary resident. Run from the layeredfs folder.
#include "tail_image.hpp"

#include <array>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

namespace {

using LayeredFs::ResidentEntry;
using LayeredFs::ResidentSlot;

std::vector<std::uint8_t> readImage(const char* path) {
    std::ifstream file(path, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file), {});
}

/// The built-in image lists every entry and slot.
void checkBuiltinImage() {
    const std::vector<std::uint8_t> bytes = readImage("build/builtin-resident.bin");
    LayeredFs::ResidentImage image;
    assert(image.load(bytes.data(), bytes.size()));
    for (std::uint32_t index = 0;
         index < std::uint32_t(ResidentEntry::Count); index++)
        assert(image.hasEntry(static_cast<ResidentEntry>(index)));
    for (std::uint32_t index = 0; index < std::uint32_t(ResidentSlot::Count);
         index++)
        assert(image.hasSlot(static_cast<ResidentSlot>(index)));
}

} // namespace

int main() {
    checkBuiltinImage();

    const std::vector<std::uint8_t> bytes = readImage("build/builtin-tail.bin");
    LayeredFs::ResidentImage resident;
    assert(resident.load(bytes.data(), bytes.size()));
    assert(resident.hasEntry(ResidentEntry::Read) &&
           resident.hasEntry(ResidentEntry::Size) &&
           resident.hasEntry(ResidentEntry::MemoryRead) &&
           resident.hasSlot(ResidentSlot::Context));
    assert(!resident.hasEntry(ResidentEntry::PathRead) &&
           !resident.hasSlot(ResidentSlot::SdFilesystem));

    // The exFAT plan's placement for FS text at 0x5600000000.
    constexpr std::uint64_t fs_base = 0x5600000000;
    const LayeredFs::TailPlacement placement = {
        fs_base + 0x24d500, fs_base + 0x24d4a0, fs_base + 0x24d480,
    };
    const std::uint8_t signature[] = {0x52, 0x4f, 0x4d, 0x46};
    const std::uint8_t replacement[] = {1, 2, 3, 4};
    LayeredFs::SingleOverlaySpec spec = {
        0x100, 0x20, signature, sizeof(signature),
        0x40, replacement, sizeof(replacement), 0x4a00000, 0, 0, 0,
    };
    std::array<std::uint8_t, LayeredFs::TailImageSize> tail = {};
    LayeredFs::TailAddresses addresses = {};
    assert(LayeredFs::buildTailImage(tail.data(), resident, bytes.data(),
                                    placement, spec, &addresses));
    assert(addresses.resident == placement.resident);
    const std::size_t data_offset = (bytes.size() + 15) & ~std::size_t(15);
    assert(addresses.context == addresses.resident + data_offset);

    // The image itself is unchanged except for its context slot.
    LayeredFs::ResidentImage placed;
    std::vector<std::uint8_t> emptied(tail.begin(), tail.begin() + bytes.size());
    std::uint64_t pointer = 0;
    bool found_context = false;
    for (std::size_t offset = 0; offset + 8 <= bytes.size(); offset += 8) {
        std::memcpy(&pointer, tail.data() + offset, sizeof(pointer));
        if (pointer == addresses.context) {
            found_context = true;
            std::memset(emptied.data() + offset, 0, sizeof(pointer));
        }
    }
    assert(found_context && emptied == bytes);
    assert(placed.load(emptied.data(), emptied.size()));

    LayeredFs::SingleOverlayHeader header = {};
    std::memcpy(&header, tail.data() + data_offset, sizeof(header));
    assert(header.context.heap_target_size == spec.heap_target_size);
    assert(reinterpret_cast<std::uintptr_t>(header.context.mounts) ==
           addresses.context + offsetof(LayeredFs::SingleOverlayHeader, mount));
    assert(reinterpret_cast<std::uintptr_t>(header.segment.read) ==
           addresses.resident + resident.entry(ResidentEntry::MemoryRead));
    assert(reinterpret_cast<std::uintptr_t>(header.context.original_read) ==
           placement.original_read);
    assert(std::memcmp(tail.data() + data_offset + sizeof(header),
                       replacement, sizeof(replacement)) == 0);

    // The text-tail image reserves the gateways after its end. It needs room
    // only for the temporary one-byte view; the complete replacement lives in
    // a separate FS heap data page.
    std::array<std::uint8_t, 32> full_signature = {};
    spec.signature = full_signature.data();
    spec.signature_size = full_signature.size();
    spec.replacement_size = 1;
    assert(LayeredFs::buildTailImage(tail.data(), resident, bytes.data(),
                                    placement, spec, &addresses));
    for (std::size_t offset = LayeredFs::TailUsableSize; offset < tail.size();
         offset++) {
        assert(tail[offset] == 0);
    }

    const std::size_t reserved_limit = LayeredFs::TailUsableSize -
        data_offset - sizeof(LayeredFs::SingleOverlayHeader);
    std::vector<std::uint8_t> crossing(reserved_limit + 1);
    spec.replacement = crossing.data();
    spec.replacement_size = crossing.size();
    assert(!LayeredFs::buildTailImage(tail.data(), resident, bytes.data(),
                                     placement, spec, &addresses));

    std::array<std::uint8_t, LayeredFs::TailImageSize> too_large = {};
    spec.replacement = too_large.data();
    spec.replacement_size = too_large.size();
    assert(!LayeredFs::buildTailImage(tail.data(), resident, bytes.data(),
                                     placement, spec, &addresses));
}
