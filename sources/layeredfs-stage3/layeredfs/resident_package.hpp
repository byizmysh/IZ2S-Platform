// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include "resident_adapter.hpp"

namespace LayeredFs {

constexpr std::size_t SignatureCapacity = 32;
constexpr std::size_t MaxMountedViews = 16;

// The replacement bytes follow this header in the same FS-owned allocation.
// Every pointer is rebased to its eventual address inside FS, not the
// temporary caller-side buffer used to stage it.
struct SingleOverlayHeader {
    ResidentContext context;
    MountedView mount;
    Segment segment;
    IdentitySample sample;
    MemorySource source;
    std::uint8_t signature[SignatureCapacity];
};

struct SingleOverlaySpec {
    std::uint64_t original_size;
    std::uint64_t signature_offset;
    const std::uint8_t* signature;
    std::size_t signature_size;
    std::uint64_t replacement_offset;
    const std::uint8_t* replacement;
    std::size_t replacement_size;
    std::uint64_t heap_target_size;
    std::uint64_t probe_source;
    std::uint64_t executable_probe;
    std::uint64_t probe_control;
    std::uint64_t probe_mapping_base = 0;
};

struct OverlayRangeSpec {
    std::uint64_t offset;
    const std::uint8_t* bytes;
    std::size_t size;
    // Null bytes, no file_object and no directory map this range from the
    // original storage.
    std::uint64_t original_offset = 0;
    // A caller's own identifier for the SD file that the range reads, from
    // file_offset. The caller names the file by path before packing; the
    // packer refuses a range that still carries one.
    std::uint64_t file_object = 0;
    std::uint64_t file_offset = 0;
    // A non-null directory reads this range from the SD file directory
    // followed by name (name may be null), from file_offset, opening it at
    // each read. The view stores each distinct directory pointer's string
    // once, so ranges in one folder should pass the same pointer; names are
    // copied per range.
    const char* directory = nullptr;
    const char* name = nullptr;
};

// The most distinct directory strings one view may name.
constexpr std::size_t MaxOverlayDirectories = 8;

// The caller sorts ranges by RomFS byte offset and keeps their bytes alive
// until the packer returns. Every resulting pointer targets FS-owned memory.
struct OverlaySetSpec {
    std::uint64_t original_size;
    std::uint64_t virtual_size;
    std::uint64_t signature_offset;
    const std::uint8_t* signature;
    std::size_t signature_size;
    const OverlayRangeSpec* ranges;
    std::size_t range_count;
    // Only needed when at least one range names a directory.
    std::uint64_t path_source_read_address = 0;
};

std::size_t overlaySetSize(const OverlaySetSpec& spec);

bool buildOverlaySet(void* output, std::size_t output_size,
                     std::uint64_t fs_data_base,
                     std::uint64_t original_read_address,
                     std::uint64_t original_size_address,
                     std::uint64_t memory_read_address,
                     const OverlaySetSpec& spec);

// Each mount points into an immutable overlay set already staged in FS-owned
// memory. The table owns only the mount array and can replace one game's view
// without copying the replacement bytes of other games.
std::size_t overlayTableSize(std::size_t mount_count);

bool buildOverlayTable(void* output, std::size_t output_size,
                       std::uint64_t fs_data_base,
                       std::uint64_t original_read_address,
                       std::uint64_t original_size_address,
                       const MountedView* mounts, std::size_t mount_count);

// Builds a relocatable-by-construction context for one replaced byte range.
// output holds at least sizeof(SingleOverlayHeader) + replacement_size bytes.
// No caller-side pointer is retained in the staged result.
bool buildSingleOverlay(void* output, std::size_t output_size,
                        std::uint64_t fs_data_base,
                        std::uint64_t original_read_address,
                        std::uint64_t original_size_address,
                        std::uint64_t memory_read_address,
                        const SingleOverlaySpec& spec);

} // namespace LayeredFs
