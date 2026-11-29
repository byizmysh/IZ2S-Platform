// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "overlay_map.hpp"

#include <limits>

namespace LayeredFs {

bool validateView(const View& view) {
    if (view.virtual_size < view.original_size || !view.read_original ||
        (view.segment_count && !view.segments)) {
        return false;
    }

    std::uint64_t previous_end = 0;
    for (std::size_t index = 0; index < view.segment_count; index++) {
        const Segment& segment = view.segments[index];
        if (!segment.size || (!segment.read && segment.source) ||
            segment.offset < previous_end ||
            segment.offset > view.virtual_size ||
            segment.size > view.virtual_size - segment.offset ||
            segment.source_offset >
                std::numeric_limits<std::uint64_t>::max() - segment.size ||
            (!segment.read &&
             (segment.source_offset > view.original_size ||
              segment.size > view.original_size - segment.source_offset))) {
            return false;
        }
        previous_end = segment.offset + segment.size;
    }
    return true;
}

bool readOverlay(const View& view, std::uint64_t offset, void* destination,
                 std::uint64_t size, std::uint32_t* out_result) {
    if (!destination || !out_result || !size || offset > view.virtual_size ||
        size > view.virtual_size - offset) {
        return false;
    }

    const std::uint64_t end = offset + size;
    std::size_t segment_index = 0;
    while (segment_index < view.segment_count &&
           view.segments[segment_index].offset +
               view.segments[segment_index].size <= offset) {
        segment_index++;
    }
    if (end <= view.original_size &&
        (segment_index == view.segment_count ||
         view.segments[segment_index].offset >= end)) {
        return false;
    }

    std::uint8_t* output = static_cast<std::uint8_t*>(destination);
    std::uint64_t cursor = offset;
    while (cursor < end) {
        while (segment_index < view.segment_count &&
               view.segments[segment_index].offset +
                   view.segments[segment_index].size <= cursor) {
            segment_index++;
        }

        if (segment_index < view.segment_count &&
            view.segments[segment_index].offset <= cursor) {
            const Segment& segment = view.segments[segment_index];
            const std::uint64_t stop = end < segment.offset + segment.size
                                           ? end : segment.offset + segment.size;
            const std::uint64_t source_offset =
                segment.source_offset + cursor - segment.offset;
            *out_result = segment.read
                ? segment.read(segment.source, source_offset,
                               output + cursor - offset, stop - cursor)
                : view.read_original(view.original, source_offset,
                                     output + cursor - offset, stop - cursor);
            if (*out_result)
                return true;
            cursor = stop;
            continue;
        }

        std::uint64_t stop = end;
        if (segment_index < view.segment_count &&
            view.segments[segment_index].offset < stop) {
            stop = view.segments[segment_index].offset;
        }

        if (cursor < view.original_size) {
            const std::uint64_t original_end = stop < view.original_size
                                                   ? stop : view.original_size;
            *out_result = view.read_original(view.original, cursor,
                                             output + cursor - offset,
                                             original_end - cursor);
            if (*out_result)
                return true;
            cursor = original_end;
        } else {
            // The resident has no libc linkage inside FS. Keep this as
            // stores rather than a compiler-generated memset call.
            volatile std::uint8_t* empty = output + cursor - offset;
            for (std::uint64_t index = 0; index < stop - cursor; index++)
                empty[index] = 0;
            cursor = stop;
        }
    }

    *out_result = 0;
    return true;
}

} // namespace LayeredFs
