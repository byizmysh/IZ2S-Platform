// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <cstdint>

#include "resident_package.hpp"
extern "C" {
#include "romfs_path.h"
}

namespace LayeredFs {

/// One file to lay over a RomFS. path is absolute in the RomFS
/// ("/Model/Link.bfres") and stays alive until the composition is destroyed.
/// file_object is the caller's identifier for the source that holds the
/// bytes, which start at file_offset in it: a loose file at offset zero, or
/// a RomFS image at the file's data offset. It may be zero only for an
/// empty file. The data range of the file carries both.
struct ComposeInput {
    const char* path;
    std::uint64_t size;
    std::uint64_t file_object;
    std::uint64_t file_offset = 0;
};

enum class ComposeStatus {
    Ready,
    /// A path is malformed or repeated, or names a directory, or a new
    /// directory would have the name of an existing file.
    InvalidInput,
    /// The base RomFS metadata is malformed.
    InvalidRomfs,
    /// Reading the base RomFS failed; reader_result has the reader's error.
    ReadFailed,
    NoMemory,
    /// The composed tables or storage would not fit RomFS's offsets.
    TooLarge,
};

struct ComposeResult {
    ComposeStatus status;
    /// The reader's error for ReadFailed, or romfs_path's result.
    int reader_result;
    /// The input that the status is about, when it is about one.
    std::size_t input_index;
};

/// Lays loose files over a RomFS in one pass and describes the result as
/// overlay ranges.
///
/// Existing files are replaced in place when their size is unchanged, and
/// otherwise moved to new data at the end of the storage with their size
/// and offset patched. New files, and the directories they need, are added
/// to copies of the directory and file tables at the end of the storage:
/// each copy is the original table, read from the base storage, followed by
/// the new entries. The hash tables keep their place and bucket counts; a
/// new entry joins its bucket's chain at the head, and changed buckets are
/// patched in runs. A directory that gains children gets its child links
/// patched, in the table copy when the table moved.
///
/// The original tables and data are never copied: ranges refer to them by
/// original offset. Only the header, the new entries and small patches are
/// held in memory, which this object owns. Composing reads each hash table
/// once and sorts the inputs once, so its time grows as n log n with the
/// number of inputs.
class RomfsComposition {
  public:
    RomfsComposition() = default;
    ~RomfsComposition();
    RomfsComposition(const RomfsComposition&) = delete;
    RomfsComposition& operator=(const RomfsComposition&) = delete;

    ComposeResult compose(const RomfsReader& base, const ComposeInput* inputs,
                          std::size_t input_count);

    /// Sorted, non-overlapping ranges. Anything they do not cover reads the
    /// base storage at the same offset.
    const OverlayRangeSpec* ranges() const { return ranges_; }
    /// The same ranges, for a caller that renames their sources in place,
    /// such as one that stores memory() in a file.
    OverlayRangeSpec* ranges() { return ranges_; }
    std::size_t rangeCount() const { return range_count_; }
    std::uint64_t virtualSize() const { return virtual_size_; }
    /// The bytes that ranges with non-null bytes point into: the header, the
    /// new entries and the patches. A caller may store them elsewhere, such
    /// as a file, and map those ranges to it at the same offsets.
    const std::uint8_t* memory() const { return memory_; }
    std::size_t memorySize() const { return memory_size_; }

  private:
    struct Directory;
    struct File;
    struct HashTable;
    struct Work;

    void release();

    std::uint8_t* memory_ = nullptr;
    std::size_t memory_size_ = 0;
    OverlayRangeSpec* ranges_ = nullptr;
    std::size_t range_count_ = 0;
    std::uint64_t virtual_size_ = 0;
};

} // namespace LayeredFs
