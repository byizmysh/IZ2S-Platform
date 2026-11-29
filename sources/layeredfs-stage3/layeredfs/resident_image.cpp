// SPDX-License-Identifier: GPL-2.0-only
#include "resident_image.hpp"

#include <cstring>

namespace LayeredFs {
namespace {

constexpr std::uint32_t RelocationRelative = 1027; // R_AARCH64_RELATIVE

struct Rela {
    std::uint64_t offset;
    std::uint64_t info;
    std::int64_t addend;
};
static_assert(sizeof(Rela) == 24);

std::uint64_t read64(const std::uint8_t* bytes) {
    std::uint64_t value = 0;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

} // namespace

bool ResidentImage::load(const std::uint8_t* image, std::size_t size) {
    image_ = nullptr;
    size_ = 0;
    if (!image || size < sizeof(header_)) return false;
    std::memcpy(&header_, image, sizeof(header_));
    const std::size_t table_size = sizeof(header_) +
        (std::size_t(header_.entry_count) + header_.slot_count) *
            sizeof(std::uint32_t);
    if (header_.magic != ResidentImageMagic ||
        header_.version != ResidentImageVersion ||
        header_.image_size != size || table_size > size ||
        header_.entry_count > std::uint32_t(ResidentEntry::Count) ||
        header_.slot_count > std::uint32_t(ResidentSlot::Count) ||
        header_.relocations_start > header_.relocations_end ||
        header_.relocations_end > size ||
        (header_.relocations_end - header_.relocations_start) % sizeof(Rela) ||
        header_.relocations_start % 8)
        return false;
    image_ = image;
    size_ = size;

    // Entries lie in the image; slots are aligned, in the image and empty.
    for (std::uint32_t index = 0; index < header_.entry_count; index++) {
        const std::uint32_t offset = tableWord(index);
        if (offset >= size || offset % 4) return false;
    }
    for (std::uint32_t index = 0; index < header_.slot_count; index++) {
        const std::uint32_t offset = tableWord(header_.entry_count + index);
        if (!offset) continue;
        if (offset % 8 || offset > size - 8 || read64(image + offset))
            return false;
    }
    return true;
}

std::uint32_t ResidentImage::tableWord(std::size_t index) const {
    std::uint32_t value = 0;
    std::memcpy(&value, image_ + sizeof(header_) + index * sizeof(value),
                sizeof(value));
    return value;
}

bool ResidentImage::hasEntry(ResidentEntry entry) const {
    return this->entry(entry) != 0;
}

std::uint32_t ResidentImage::entry(ResidentEntry entry) const {
    const std::uint32_t index = static_cast<std::uint32_t>(entry);
    return image_ && index < header_.entry_count ? tableWord(index) : 0;
}

bool ResidentImage::hasSlot(ResidentSlot slot) const {
    const std::uint32_t index = static_cast<std::uint32_t>(slot);
    return image_ && index < header_.slot_count &&
           tableWord(header_.entry_count + index) != 0;
}

bool ResidentImage::relocate(std::uint8_t* copy,
                             std::uint64_t load_address) const {
    if (!image_ || !copy) return false;
    for (std::uint32_t at = header_.relocations_start;
         at < header_.relocations_end; at += sizeof(Rela)) {
        Rela rela = {};
        std::memcpy(&rela, image_ + at, sizeof(rela));
        if ((rela.info & 0xffffffffu) != RelocationRelative ||
            (rela.info >> 32) != 0 || rela.offset % 8 ||
            rela.offset > size_ - 8)
            return false;
        const std::uint64_t value =
            load_address + static_cast<std::uint64_t>(rela.addend);
        std::memcpy(copy + rela.offset, &value, sizeof(value));
    }
    return true;
}

bool ResidentImage::setSlot(std::uint8_t* copy, ResidentSlot slot,
                            std::uint64_t value) const {
    if (!copy || !hasSlot(slot)) return false;
    const std::uint32_t offset =
        tableWord(header_.entry_count + static_cast<std::uint32_t>(slot));
    if (read64(copy + offset)) return false;
    std::memcpy(copy + offset, &value, sizeof(value));
    return true;
}

} // namespace LayeredFs
