// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <cstdint>

#include "resident_package.hpp"

namespace LayeredFs {

/// The most parts a RomFS image may be stored in.
constexpr std::size_t MaxRomfsImageParts = 64;

/// How a title's RomFS image, romfs.bin, is stored on SD: as one file, or as
/// a folder of that name whose files "00", "01" and so on hold the image's
/// bytes in that order. A FAT32 card holds no file of 4 GiB or more, so a
/// larger image needs parts. Every part holds at least one byte.
struct RomfsImageLayout {
    /// Zero for an image in one file.
    std::size_t part_count = 0;
    std::uint64_t part_sizes[MaxRomfsImageParts] = {};
    /// The image's size: the file's, or the sum of the parts'.
    std::uint64_t size = 0;
};

/// Makes layout an image in one file of that size. False for an empty file.
bool setRomfsImageFile(RomfsImageLayout* layout, std::uint64_t size);

/// Appends a part to an image in parts. False for an empty part, for one
/// more than MaxRomfsImageParts, and when the image's size would overflow
/// an FS offset.
bool addRomfsImagePart(RomfsImageLayout* layout, std::uint64_t size);

/// The size of a part's name with its separator and terminating zero.
constexpr std::size_t RomfsImagePartNameSize = 4;

/// Formats a part's name as its path below the image's folder: "/00" for
/// part 0. False for an index that no layout can have.
bool formatRomfsImagePartName(std::size_t index,
                              char (&name)[RomfsImagePartNameSize]);

/// The size of a RomFS header.
constexpr std::size_t RomfsHeaderSize = 0x50;

/// True when a RomFS header's four tables and the start of its file data
/// lie inside an image of image_size bytes. A file that is not a RomFS
/// fails this, and so does an image that lost its end, where the tables
/// usually are. The files' data is not checked.
bool romfsHeaderFits(const std::uint8_t (&header)[RomfsHeaderSize],
                     std::uint64_t image_size);

/// Reads size bytes at part_offset of a part; part is zero for an image in
/// one file. Returns zero on success.
using RomfsImagePartRead = int (*)(void* context, std::size_t part,
                                   std::uint64_t part_offset, void* output,
                                   std::size_t size);

/// Reads size bytes of the image at offset, from each part that holds some
/// of them. Returns zero on success, read_part's result when a part's read
/// failed, and one for a range outside the image.
int readRomfsImage(const RomfsImageLayout& layout,
                   RomfsImagePartRead read_part, void* context,
                   std::uint64_t offset, void* output, std::size_t size);

/// The SD paths that a view's ranges read an image by. They stay alive
/// until the view is packed.
struct RomfsImageNames {
    /// The image's file, or its folder for an image in parts.
    const char* path = nullptr;
    char parts[MaxRomfsImageParts][RomfsImagePartNameSize] = {};
};

/// Fills names for an image at path, which the caller keeps alive.
bool formatRomfsImageNames(const RomfsImageLayout& layout, const char* path,
                           RomfsImageNames* names);

/// Whether a view's ranges lie over the game's RomFS or over the image.
enum class RomfsImageRole {
    /// The image's files are laid over the game's RomFS. Only the ranges
    /// that carry image_object read the image.
    Overlay,
    /// The image replaces the game's RomFS: the ranges were composed over
    /// the image, or there are none. A range that maps the original storage
    /// reads the image at its original_offset instead, and every byte below
    /// the image's size that no range covers reads the image at the same
    /// offset.
    Base,
};

/// Marks the result of nameRomfsImageRanges for ranges it cannot name.
constexpr std::size_t InvalidRomfsImageRanges = SIZE_MAX;

/// Names the image by SD path in a composition's sorted ranges, into output.
///
/// A range whose file_object is image_object reads the image from its
/// file_offset. For an image in one file it becomes one range that reads
/// names.path. For an image in parts it becomes one range for each part it
/// touches, which reads names.path followed by that part's name, from the
/// range's offset inside the part. Every other range is copied unchanged,
/// except as RomfsImageRole::Base describes.
///
/// Returns the number of ranges of the result. No more than capacity are
/// written, so a caller sizes output with a first call that passes none.
/// Returns InvalidRomfsImageRanges for ranges that are unsorted or overlap,
/// and for one that reads outside the image.
std::size_t nameRomfsImageRanges(const OverlayRangeSpec* ranges,
                                 std::size_t range_count,
                                 const RomfsImageLayout& layout,
                                 const RomfsImageNames& names,
                                 std::uint64_t image_object,
                                 RomfsImageRole role,
                                 OverlayRangeSpec* output,
                                 std::size_t capacity);

} // namespace LayeredFs
