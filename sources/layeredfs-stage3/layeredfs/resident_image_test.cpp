// SPDX-License-Identifier: GPL-2.0-only
// Host test of ResidentImage over synthetic images.
#include "resident_image.hpp"

#include <cassert>
#include <cstring>
#include <vector>

using namespace LayeredFs;

namespace {

constexpr std::uint32_t RelocationRelative = 1027;

void put32(std::vector<std::uint8_t>& image, std::size_t offset,
           std::uint32_t value) {
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

void put64(std::vector<std::uint8_t>& image, std::size_t offset,
           std::uint64_t value) {
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

std::uint64_t get64(const std::vector<std::uint8_t>& image, std::size_t offset) {
    std::uint64_t value = 0;
    std::memcpy(&value, image.data() + offset, sizeof(value));
    return value;
}

/// A 0x200-byte image with two entries (Read at 0x40, Size absent) and two
/// slots (Context at 0x100, SdFilesystem at 0x108), a pointer at 0x110 to
/// link-time address 0x48, and one relocation for it at 0x180.
std::vector<std::uint8_t> sampleImage() {
    std::vector<std::uint8_t> image(0x200);
    put32(image, 0, ResidentImageMagic);
    put32(image, 4, ResidentImageVersion);
    put32(image, 8, 0x200);
    put32(image, 12, 0x180);
    put32(image, 16, 0x198);
    put32(image, 20, 2 | (2u << 16));
    put32(image, 24, 0x40);
    put32(image, 28, 0);
    put32(image, 32, 0x100);
    put32(image, 36, 0x108);
    put64(image, 0x110, 0x48);
    put64(image, 0x180, 0x110);
    put64(image, 0x188, RelocationRelative);
    put64(image, 0x190, 0x48);
    return image;
}

bool loads(const std::vector<std::uint8_t>& image) {
    ResidentImage resident;
    return resident.load(image.data(), image.size());
}

} // namespace

int main() {
    std::vector<std::uint8_t> image = sampleImage();
    ResidentImage resident;
    assert(resident.load(image.data(), image.size()));
    assert(resident.size() == 0x200);
    assert(resident.hasEntry(ResidentEntry::Read) &&
           resident.entry(ResidentEntry::Read) == 0x40);
    assert(!resident.hasEntry(ResidentEntry::Size));
    assert(!resident.hasEntry(ResidentEntry::MemoryRead)); // past the count
    assert(resident.hasSlot(ResidentSlot::Context) &&
           resident.hasSlot(ResidentSlot::SdFilesystem) &&
           !resident.hasSlot(ResidentSlot::CodeFsBindings));

    // Relocation and slots apply to a copy placed at 0x7700001000.
    std::vector<std::uint8_t> copy = image;
    constexpr std::uint64_t load_address = 0x7700001000;
    assert(resident.relocate(copy.data(), load_address));
    assert(get64(copy, 0x110) == load_address + 0x48);
    assert(resident.setSlot(copy.data(), ResidentSlot::Context, 0x1234));
    assert(get64(copy, 0x100) == 0x1234);
    assert(!resident.setSlot(copy.data(), ResidentSlot::Context, 0x5678));
    assert(!resident.setSlot(copy.data(), ResidentSlot::CodeFsBindings, 1));

    // Malformed tables.
    image = sampleImage();
    put32(image, 0, 0x12345678);
    assert(!loads(image));
    image = sampleImage();
    put32(image, 8, 0x1f0); // the size disagrees with the image
    assert(!loads(image));
    image = sampleImage();
    put32(image, 24, 0x200); // an entry outside the image
    assert(!loads(image));
    image = sampleImage();
    put32(image, 32, 0x104); // an unaligned slot
    assert(!loads(image));
    image = sampleImage();
    put64(image, 0x100, 7); // a slot that is not empty
    assert(!loads(image));
    image = sampleImage();
    put32(image, 16, 0x190); // a partial relocation record
    assert(!loads(image));
    image = sampleImage();
    put32(image, 20, 99 | (2u << 16)); // more entries than exist
    assert(!loads(image));

    // Only R_AARCH64_RELATIVE relocations inside the image are applied.
    image = sampleImage();
    put64(image, 0x188, 257); // R_AARCH64_ABS64
    assert(resident.load(image.data(), image.size()));
    copy = image;
    assert(!resident.relocate(copy.data(), load_address));
    image = sampleImage();
    put64(image, 0x180, 0x1fc);
    assert(resident.load(image.data(), image.size()));
    copy = image;
    assert(!resident.relocate(copy.data(), load_address));
}
