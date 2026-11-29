// SPDX-License-Identifier: GPL-2.0-only
// Virtual NSO layout follows the lazy CodeFS design in
// SebaaMG/ns2jb-modloader, native/lazy-nso.c at 777dc48076e3 (GPL-2.0).
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace LayeredFs {

constexpr size_t NsoHeaderSize = 0x100;
constexpr size_t NsoLz4WindowSize = 0x10000;

struct NsoSource {
    void* context;
    bool (*read)(void* context, uint64_t offset, void* output, size_t size);
    uint64_t size;
};

// Records contain mapped-image offsets, after the 0x100-byte NSO header.
// The caller retains the record and its data until the view is retired.
struct NsoPatchRecord {
    const NsoPatchRecord* next;
    const uint8_t* data;
    uint64_t address;
    uint64_t size;
    bool repeat;
};

struct NsoSegment {
    uint64_t file_offset;
    uint64_t memory_offset;
    uint64_t original_size;
    uint64_t packed_size;
    uint64_t virtual_offset;
    uint64_t virtual_size;
};

struct NsoVirtualView {
    NsoSource source;
    const NsoPatchRecord* patches;
    NsoSegment segments[3];
    uint8_t header[NsoHeaderSize];
    uint64_t name_offset;
    uint64_t name_size;
    uint64_t virtual_name_offset;
    uint64_t virtual_size;
    uint32_t original_flags;
};

enum class NsoViewStatus {
    Success,
    InvalidInput,
    ReadFailed,
    InvalidNso,
    PatchOutOfRange,
    UnsupportedCompression,
};

// The source remains native and immutable. The view rewrites only its own
// header; no NSO bytes are copied or written to SD during preparation.
NsoViewStatus buildNsoVirtualView(NsoVirtualView* output,
                                  const NsoSource& source,
                                  const NsoPatchRecord* patches);

struct NsoLz4Decoder {
    uint8_t input[NsoLz4WindowSize];
    uint8_t dictionary[NsoLz4WindowSize];
    uint64_t input_begin;
    uint64_t input_size;
    uint64_t packed_cursor;
    uint64_t output_position;
    uint64_t literals;
    uint64_t matches;
    uint32_t segment_index;
    uint32_t distance;
    uint32_t token;
    uint32_t phase;
};

// One reader owns the mutable decoder. Callers must not use the same reader
// from concurrent FS requests. A fresh reader can seek to any offset.
struct NsoVirtualReader {
    NsoLz4Decoder* lz4;
};

NsoViewStatus readNsoVirtualView(const NsoVirtualView& view,
                                 NsoVirtualReader* reader,
                                 uint64_t offset, void* output,
                                 size_t size, size_t* read_count);

} // namespace LayeredFs
