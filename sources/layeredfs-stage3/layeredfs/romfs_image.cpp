// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_image.hpp"

#include <limits>

namespace LayeredFs {

namespace {

constexpr std::uint64_t MaximumImageSize = static_cast<std::uint64_t>(
    std::numeric_limits<std::int64_t>::max());

/// Finds the part that holds the image's byte at offset, and the offset of
/// that byte inside the part. The caller keeps offset below layout.size.
void locatePart(const RomfsImageLayout& layout, std::uint64_t offset,
                std::size_t* part, std::uint64_t* part_offset) {
    std::size_t index = 0;
    while (offset >= layout.part_sizes[index]) {
        offset -= layout.part_sizes[index];
        index++;
    }
    *part = index;
    *part_offset = offset;
}

/// Collects the ranges of nameRomfsImageRanges, counting those that do not
/// fit the output.
struct RangeWriter {
    const RomfsImageLayout& layout;
    const RomfsImageNames& names;
    OverlayRangeSpec* output;
    std::size_t capacity;
    std::size_t count = 0;

    void add(const OverlayRangeSpec& range) {
        if (count < capacity) output[count] = range;
        count++;
    }

    /// Adds the ranges that read size bytes of the image at image_offset
    /// into the view at view_offset. False for bytes outside the image.
    bool addImage(std::uint64_t view_offset, std::uint64_t size,
                  std::uint64_t image_offset) {
        if (image_offset > layout.size || size > layout.size - image_offset)
            return false;
        if (!layout.part_count) {
            OverlayRangeSpec range = {};
            range.offset = view_offset;
            range.size = static_cast<std::size_t>(size);
            range.file_offset = image_offset;
            range.directory = names.path;
            add(range);
            return true;
        }
        while (size) {
            std::size_t part = 0;
            std::uint64_t part_offset = 0;
            locatePart(layout, image_offset, &part, &part_offset);
            const std::uint64_t available =
                layout.part_sizes[part] - part_offset;
            const std::uint64_t count_here = size < available ? size
                                                              : available;
            OverlayRangeSpec range = {};
            range.offset = view_offset;
            range.size = static_cast<std::size_t>(count_here);
            range.file_offset = part_offset;
            range.directory = names.path;
            range.name = names.parts[part];
            add(range);
            view_offset += count_here;
            image_offset += count_here;
            size -= count_here;
        }
        return true;
    }
};

bool mapsOriginal(const OverlayRangeSpec& range) {
    return !range.bytes && !range.file_object && !range.directory;
}

} // namespace

bool setRomfsImageFile(RomfsImageLayout* layout, std::uint64_t size) {
    if (!layout || !size || size > MaximumImageSize) return false;
    *layout = {};
    layout->size = size;
    return true;
}

bool addRomfsImagePart(RomfsImageLayout* layout, std::uint64_t size) {
    if (!layout || !size || layout->part_count == MaxRomfsImageParts ||
        size > MaximumImageSize - layout->size)
        return false;
    layout->part_sizes[layout->part_count++] = size;
    layout->size += size;
    return true;
}

bool formatRomfsImagePartName(std::size_t index,
                              char (&name)[RomfsImagePartNameSize]) {
    if (index >= MaxRomfsImageParts) return false;
    name[0] = '/';
    name[1] = static_cast<char>('0' + index / 10);
    name[2] = static_cast<char>('0' + index % 10);
    name[3] = '\0';
    return true;
}

bool romfsHeaderFits(const std::uint8_t (&header)[RomfsHeaderSize],
                     std::uint64_t image_size) {
    std::uint64_t fields[RomfsHeaderSize / 8];
    for (std::size_t index = 0; index < RomfsHeaderSize / 8; index++) {
        fields[index] = 0;
        for (std::size_t byte = 0; byte < 8; byte++)
            fields[index] |= static_cast<std::uint64_t>(
                header[index * 8 + byte]) << (byte * 8);
    }
    // The header's size, four tables as offset and size, the data's offset.
    if (fields[0] != RomfsHeaderSize) return false;
    for (std::size_t table = 1; table < 9; table += 2) {
        const std::uint64_t offset = fields[table];
        const std::uint64_t size = fields[table + 1];
        if (offset < RomfsHeaderSize || offset > image_size ||
            size > image_size - offset)
            return false;
    }
    return fields[9] >= RomfsHeaderSize && fields[9] <= image_size;
}

int readRomfsImage(const RomfsImageLayout& layout,
                   RomfsImagePartRead read_part, void* context,
                   std::uint64_t offset, void* output, std::size_t size) {
    if (!read_part || (!output && size) || offset > layout.size ||
        size > layout.size - offset)
        return 1;
    if (!layout.part_count)
        return size ? read_part(context, 0, offset, output, size) : 0;

    auto* bytes = static_cast<std::uint8_t*>(output);
    while (size) {
        std::size_t part = 0;
        std::uint64_t part_offset = 0;
        locatePart(layout, offset, &part, &part_offset);
        const std::uint64_t available = layout.part_sizes[part] - part_offset;
        const std::size_t count = size < available
            ? size : static_cast<std::size_t>(available);
        const int result = read_part(context, part, part_offset, bytes, count);
        if (result) return result;
        bytes += count;
        offset += count;
        size -= count;
    }
    return 0;
}

bool formatRomfsImageNames(const RomfsImageLayout& layout, const char* path,
                           RomfsImageNames* names) {
    if (!path || !path[0] || !names || !layout.size ||
        layout.part_count > MaxRomfsImageParts)
        return false;
    *names = {};
    names->path = path;
    for (std::size_t index = 0; index < layout.part_count; index++) {
        if (!formatRomfsImagePartName(index, names->parts[index]))
            return false;
    }
    return true;
}

std::size_t nameRomfsImageRanges(const OverlayRangeSpec* ranges,
                                 std::size_t range_count,
                                 const RomfsImageLayout& layout,
                                 const RomfsImageNames& names,
                                 std::uint64_t image_object,
                                 RomfsImageRole role,
                                 OverlayRangeSpec* output,
                                 std::size_t capacity) {
    if ((!ranges && range_count) || (!output && capacity) || !names.path ||
        !layout.size || !image_object)
        return InvalidRomfsImageRanges;

    const bool base = role == RomfsImageRole::Base;
    RangeWriter writer = {layout, names, output, capacity};
    // The end of the last range: everything below it is named.
    std::uint64_t covered = 0;
    for (std::size_t index = 0; index < range_count; index++) {
        const OverlayRangeSpec& range = ranges[index];
        if (range.offset < covered ||
            range.size > std::numeric_limits<std::uint64_t>::max() -
                             range.offset)
            return InvalidRomfsImageRanges;
        if (base && covered < layout.size && range.offset > covered) {
            const std::uint64_t gap_end =
                range.offset < layout.size ? range.offset : layout.size;
            if (!writer.addImage(covered, gap_end - covered, covered))
                return InvalidRomfsImageRanges;
        }
        if (range.file_object == image_object) {
            if (range.bytes || range.directory ||
                !writer.addImage(range.offset, range.size, range.file_offset))
                return InvalidRomfsImageRanges;
        } else if (base && mapsOriginal(range)) {
            if (!writer.addImage(range.offset, range.size,
                                 range.original_offset))
                return InvalidRomfsImageRanges;
        } else {
            writer.add(range);
        }
        covered = range.offset + range.size;
    }
    if (base && covered < layout.size &&
        !writer.addImage(covered, layout.size - covered, covered))
        return InvalidRomfsImageRanges;
    return writer.count;
}

} // namespace LayeredFs
