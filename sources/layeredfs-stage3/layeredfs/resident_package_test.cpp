// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "resident_package.hpp"

#include <array>
#include <cassert>
#include <cstring>

int main() {
    constexpr std::uint64_t base = 0x40000000;
    const std::uint8_t signature[] = {0x52, 0x4f, 0x4d, 0x46};
    const std::uint8_t replacement[] = {0x11, 0x22, 0x33};
    LayeredFs::SingleOverlaySpec spec = {
        0x100, 0x40, signature, sizeof(signature),
        0x120, replacement, sizeof(replacement), 0x4a00000,
        0x50000000, 0x60001204, 0x50001000, 0x60000000,
    };
    std::array<std::uint8_t, 0x1000> bytes = {};
    assert(LayeredFs::buildSingleOverlay(bytes.data(), bytes.size(), base,
                                         0x11110000, 0x11120000, 0x22220000,
                                         spec));

    LayeredFs::SingleOverlayHeader header = {};
    std::memcpy(&header, bytes.data(), sizeof(header));
    assert(header.context.mount_count == 1);
    assert(header.context.heap_target_size == spec.heap_target_size);
    assert(header.context.probe_source == spec.probe_source);
    assert(header.context.probe_mapping_base == spec.probe_mapping_base);
    assert(header.context.executable_probe == spec.executable_probe);
    assert(header.context.probe_control == spec.probe_control);
    assert(reinterpret_cast<std::uintptr_t>(header.context.mounts) ==
           base + offsetof(LayeredFs::SingleOverlayHeader, mount));
    assert(header.mount.view.virtual_size == 0x123);
    assert(reinterpret_cast<std::uintptr_t>(header.mount.view.segments) ==
           base + offsetof(LayeredFs::SingleOverlayHeader, segment));
    assert(reinterpret_cast<std::uintptr_t>(header.segment.read) == 0x22220000);
    assert(reinterpret_cast<std::uintptr_t>(header.sample.bytes) ==
           base + offsetof(LayeredFs::SingleOverlayHeader, signature));
    assert(std::memcmp(header.signature, signature, sizeof(signature)) == 0);
    assert(reinterpret_cast<std::uintptr_t>(header.source.bytes) ==
           base + sizeof(LayeredFs::SingleOverlayHeader));
    assert(std::memcmp(bytes.data() + sizeof(header), replacement,
                       sizeof(replacement)) == 0);

    spec.signature_size = LayeredFs::SignatureCapacity + 1;
    assert(!LayeredFs::buildSingleOverlay(bytes.data(), bytes.size(), base,
                                          0x11110000, 0x11120000, 0x22220000,
                                          spec));

    const std::uint8_t second[] = {0x44, 0x55};
    const LayeredFs::OverlayRangeSpec ranges[] = {
        {0x10, replacement, sizeof(replacement)},
        {0x80, second, sizeof(second)},
    };
    LayeredFs::OverlaySetSpec set = {
        0x100, 0x100, 0, signature, sizeof(signature), ranges, 2,
    };
    const std::size_t packed_size = LayeredFs::overlaySetSize(set);
    assert(packed_size && packed_size < bytes.size());
    assert(LayeredFs::buildOverlaySet(bytes.data(), bytes.size(), base,
                                     0x11110000, 0x11120000, 0x22220000,
                                     set));
    LayeredFs::ResidentContext packed_context = {};
    std::memcpy(&packed_context, bytes.data(), sizeof(packed_context));
    assert(packed_context.mount_count == 1);
    const auto mount_offset = reinterpret_cast<std::uintptr_t>(
        packed_context.mounts) - base;
    LayeredFs::MountedView packed_mount = {};
    std::memcpy(&packed_mount, bytes.data() + mount_offset,
                sizeof(packed_mount));
    assert(packed_mount.view.segment_count == 2);
    const auto segment_offset = reinterpret_cast<std::uintptr_t>(
        packed_mount.view.segments) - base;
    LayeredFs::Segment first = {};
    LayeredFs::Segment last = {};
    std::memcpy(&first, bytes.data() + segment_offset, sizeof(first));
    std::memcpy(&last, bytes.data() + segment_offset + sizeof(first),
                sizeof(last));
    assert(first.offset == 0x10 && last.offset == 0x80);
    assert(reinterpret_cast<std::uintptr_t>(first.read) == 0x22220000);
    const auto first_source_offset = reinterpret_cast<std::uintptr_t>(
        first.source) - base;
    LayeredFs::MemorySource first_source = {};
    std::memcpy(&first_source, bytes.data() + first_source_offset,
                sizeof(first_source));
    const auto first_bytes_offset = reinterpret_cast<std::uintptr_t>(
        first_source.bytes) - base;
    assert(std::memcmp(bytes.data() + first_bytes_offset, replacement,
                       sizeof(replacement)) == 0);
    set.range_count = 1;
    set.ranges = &ranges[1];
    assert(LayeredFs::overlaySetSize(set));
    set.ranges = ranges;
    set.range_count = 2;
    const LayeredFs::OverlayRangeSpec overlapping[] = {
        ranges[0], {0x11, second, sizeof(second)},
    };
    set.ranges = overlapping;
    assert(!LayeredFs::overlaySetSize(set));

    const LayeredFs::OverlayRangeSpec alias_ranges[] = {
        {0x10, nullptr, 4, 0x40},
    };
    set.ranges = alias_ranges;
    set.range_count = 1;
    assert(LayeredFs::buildOverlaySet(bytes.data(), bytes.size(), base,
                                     0x11110000, 0x11120000, 0x22220000,
                                     set));
    std::memcpy(&packed_context, bytes.data(), sizeof(packed_context));
    const auto alias_mount_offset = reinterpret_cast<std::uintptr_t>(
        packed_context.mounts) - base;
    std::memcpy(&packed_mount, bytes.data() + alias_mount_offset,
                sizeof(packed_mount));
    const auto alias_segment_offset = reinterpret_cast<std::uintptr_t>(
        packed_mount.view.segments) - base;
    LayeredFs::Segment alias_segment = {};
    std::memcpy(&alias_segment, bytes.data() + alias_segment_offset,
                sizeof(alias_segment));
    assert(alias_segment.source_offset == 0x40);
    assert(alias_segment.source == nullptr && alias_segment.read == nullptr);
    const LayeredFs::OverlayRangeSpec invalid_alias[] = {
        {0x10, nullptr, 4, 0xff},
    };
    set.ranges = invalid_alias;
    assert(!LayeredFs::overlaySetSize(set));

    // A large SD replacement contributes only a descriptor and its name to
    // FS heap; the resident opens the file at each read. Files in one folder
    // share its string, and a whole-file path (the metadata cache) needs no
    // name.
    constexpr std::size_t large_file_size = 50 * 1024 * 1024;
    static const char romfs_root[] = "/kaihen/contents/0400f2c0115b6000/romfs";
    static const char cache_file[] =
        "/kaihen/layeredfs/cache/0100f2c0115b6000-52cb6d4000.bin";
    LayeredFs::OverlayRangeSpec path_ranges[3] = {
        {0x40, nullptr, 0x10, 0, 0, 0x8},
        {0x100, nullptr, large_file_size, 0, 0, 0x20},
        {0x100 + large_file_size, nullptr, 0x30},
    };
    path_ranges[0].directory = cache_file;
    path_ranges[1].directory = romfs_root;
    path_ranges[1].name = "/Model/a.bin";
    path_ranges[2].directory = romfs_root;
    path_ranges[2].name = "/Model/b.bin";
    set.virtual_size = 0x130 + large_file_size;
    set.ranges = path_ranges;
    set.range_count = 3;
    assert(!LayeredFs::overlaySetSize(set));
    set.path_source_read_address = 0x22240000;
    const std::size_t shared_size = LayeredFs::overlaySetSize(set);
    assert(shared_size && shared_size < bytes.size());
    assert(LayeredFs::buildOverlaySet(bytes.data(), bytes.size(), base,
                                     0x11110000, 0x11120000, 0x22220000,
                                     set));
    std::memcpy(&packed_context, bytes.data(), sizeof(packed_context));
    std::memcpy(&packed_mount,
                bytes.data() + reinterpret_cast<std::uintptr_t>(
                    packed_context.mounts) - base, sizeof(packed_mount));
    const auto fsString = [&](const char* address) {
        return reinterpret_cast<const char*>(
            bytes.data() + reinterpret_cast<std::uintptr_t>(address) - base);
    };
    LayeredFs::PathSource packed_paths[3] = {};
    for (std::size_t index = 0; index < 3; index++) {
        LayeredFs::Segment segment = {};
        std::memcpy(&segment,
                    bytes.data() + reinterpret_cast<std::uintptr_t>(
                        packed_mount.view.segments) - base +
                        index * sizeof(segment), sizeof(segment));
        assert(segment.size == path_ranges[index].size &&
               reinterpret_cast<std::uintptr_t>(segment.read) == 0x22240000);
        std::memcpy(&packed_paths[index],
                    bytes.data() + reinterpret_cast<std::uintptr_t>(
                        segment.source) - base, sizeof(packed_paths[index]));
        assert(packed_paths[index].base_offset ==
                   path_ranges[index].file_offset &&
               packed_paths[index].size == path_ranges[index].size);
    }
    assert(std::strcmp(fsString(packed_paths[0].directory), cache_file) == 0);
    assert(!packed_paths[0].name);
    assert(packed_paths[1].directory == packed_paths[2].directory);
    assert(std::strcmp(fsString(packed_paths[1].directory), romfs_root) == 0);
    assert(std::strcmp(fsString(packed_paths[1].name), "/Model/a.bin") == 0);
    assert(std::strcmp(fsString(packed_paths[2].name), "/Model/b.bin") == 0);

    // A second copy of the folder string is stored again: sharing is by
    // pointer, which is how the snapshot passes it.
    static const char romfs_root_copy[] =
        "/kaihen/contents/0400f2c0115b6000/romfs";
    path_ranges[2].directory = romfs_root_copy;
    assert(LayeredFs::overlaySetSize(set) ==
           shared_size + sizeof(romfs_root_copy));
    path_ranges[2].directory = romfs_root;

    // The joined path must fit an FS path buffer.
    static char long_name[LayeredFs::PathSourceCapacity] = {};
    std::memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[0] = '/';
    path_ranges[2].name = long_name;
    assert(!LayeredFs::overlaySetSize(set));
    path_ranges[2].name = "/Model/b.bin";

    // A range that still carries the caller's file source is refused.
    path_ranges[1].file_object = 1;
    assert(!LayeredFs::overlaySetSize(set));
    path_ranges[1].file_object = 0;

    packed_mount.program_id = 0x0100f2c0115b6000ull;
    LayeredFs::MountedView other_program_mount = packed_mount;
    other_program_mount.program_id = 0x0100c9100b06a000ull;
    const LayeredFs::MountedView mounted[] = {
        packed_mount, other_program_mount,
    };
    const std::size_t table_size = LayeredFs::overlayTableSize(2);
    assert(table_size == sizeof(LayeredFs::ResidentContext) +
                             2 * sizeof(LayeredFs::MountedView));
    assert(LayeredFs::buildOverlayTable(bytes.data(), bytes.size(), base,
                                        0x11110000, 0x11120000, mounted, 2));
    LayeredFs::ResidentContext table = {};
    std::memcpy(&table, bytes.data(), sizeof(table));
    assert(table.mount_count == 2);
    assert(reinterpret_cast<std::uintptr_t>(table.mounts) ==
           base + sizeof(LayeredFs::ResidentContext));
    LayeredFs::MountedView second_mount = {};
    std::memcpy(&second_mount,
                bytes.data() + sizeof(table) + sizeof(mounted[0]),
                sizeof(second_mount));
    assert(second_mount.view.segments == packed_mount.view.segments);
    assert(second_mount.samples == packed_mount.samples);
    assert(second_mount.program_id == other_program_mount.program_id);

    assert(!LayeredFs::buildOverlayTable(bytes.data(), bytes.size(), base,
                                         0x11110000, 0x11120000, nullptr, 1));
    assert(LayeredFs::overlayTableSize(17) == 0);
    assert(LayeredFs::buildOverlayTable(bytes.data(), bytes.size(), base,
                                        0x11110000, 0x11120000, nullptr, 0));
    std::memcpy(&table, bytes.data(), sizeof(table));
    assert(table.mount_count == 0 && table.mounts == nullptr);
}
