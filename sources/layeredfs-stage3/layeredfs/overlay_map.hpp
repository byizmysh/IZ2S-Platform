// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <cstddef>
#include <cstdint>

namespace LayeredFs {

// A successful callback fills all requested bytes. Short reads return error.
using ReadFunction = std::uint32_t (*)(void* context, std::uint64_t offset,
                                       void* destination, std::uint64_t size);

struct Segment {
    std::uint64_t offset;
    std::uint64_t size;
    std::uint64_t source_offset;
    void* source;
    ReadFunction read;
};

struct View {
    std::uint64_t original_size;
    std::uint64_t virtual_size;
    const Segment* segments;
    std::size_t segment_count;
    void* original;
    ReadFunction read_original;
};

// The caller owns the view, its segments, and every source for the entire
// lifetime of any read. Segments are sorted and cannot overlap.
bool validateView(const View& view);

// Returns false when this request needs no overlay handling. In that case
// the caller invokes its original Read method with the original arguments.
// A handled request writes its read Result to out_result unchanged.
bool readOverlay(const View& view, std::uint64_t offset, void* destination,
                 std::uint64_t size, std::uint32_t* out_result);

} // namespace LayeredFs
