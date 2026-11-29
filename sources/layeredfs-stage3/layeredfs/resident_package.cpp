// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "resident_package.hpp"

#include <cstring>
#include <limits>

namespace LayeredFs {

namespace {

struct OverlaySetPrefix {
    ResidentContext context;
    MountedView mount;
    IdentitySample sample;
    std::uint8_t signature[SignatureCapacity];
};

union OverlaySource {
    MemorySource memory;
    PathSource path;
};

bool addSize(std::size_t* size, std::size_t addition) {
    if (addition > std::numeric_limits<std::size_t>::max() - *size)
        return false;
    *size += addition;
    return true;
}

/// The distinct directory strings of a view, in first-use order, and where
/// each was copied in FS memory.
struct DirectoryTable {
    const char* strings[MaxOverlayDirectories];
    std::uint64_t addresses[MaxOverlayDirectories];
    std::size_t count = 0;

    /// The index of directory, or count when it is not in the table.
    std::size_t find(const char* directory) const {
        for (std::size_t index = 0; index < count; index++) {
            if (strings[index] == directory) return index;
        }
        return count;
    }
};

bool hasName(const OverlayRangeSpec& range) {
    return range.name && range.name[0];
}

/// A path range's own constraints: an SD file offset the resident can pass
/// to FS, and a joined path that fits an FS path buffer.
bool validPathRange(const OverlayRangeSpec& range,
                    const OverlaySetSpec& spec) {
    constexpr std::uint64_t MaximumOffset = static_cast<std::uint64_t>(
        std::numeric_limits<std::int64_t>::max());
    if (range.bytes || !spec.path_source_read_address ||
        range.file_offset > MaximumOffset ||
        range.size > MaximumOffset - range.file_offset)
        return false;
    const std::size_t directory_length = std::strlen(range.directory);
    const std::size_t name_length = range.name ? std::strlen(range.name) : 0;
    return directory_length && directory_length < PathSourceCapacity &&
           name_length < PathSourceCapacity - directory_length;
}

} // namespace

std::size_t overlaySetSize(const OverlaySetSpec& spec) {
    if (spec.virtual_size < spec.original_size ||
        !spec.signature || !spec.signature_size ||
        spec.signature_size > SignatureCapacity ||
        !spec.ranges || !spec.range_count ||
        spec.signature_offset > spec.original_size ||
        spec.signature_size > spec.original_size - spec.signature_offset ||
        spec.range_count > std::numeric_limits<std::size_t>::max() /
                               (sizeof(Segment) + sizeof(OverlaySource)))
        return 0;

    std::size_t size = sizeof(OverlaySetPrefix);
    if (!addSize(&size, spec.range_count * sizeof(Segment)) ||
        !addSize(&size, spec.range_count * sizeof(OverlaySource)))
        return 0;
    DirectoryTable directories;
    std::uint64_t previous_end = 0;
    for (std::size_t index = 0; index < spec.range_count; index++) {
        const OverlayRangeSpec& range = spec.ranges[index];
        if (!range.size || range.offset < previous_end ||
            range.offset > spec.virtual_size ||
            range.size > spec.virtual_size - range.offset ||
            range.file_object)
            return 0;
        previous_end = range.offset + range.size;

        if (range.directory) {
            if (!validPathRange(range, spec)) return 0;
            if (directories.find(range.directory) == directories.count) {
                if (directories.count == MaxOverlayDirectories ||
                    !addSize(&size, std::strlen(range.directory) + 1))
                    return 0;
                directories.strings[directories.count++] = range.directory;
            }
            if (hasName(range) &&
                !addSize(&size, std::strlen(range.name) + 1))
                return 0;
        } else if (range.bytes) {
            if (!addSize(&size, range.size)) return 0;
        } else if (range.original_offset > spec.original_size ||
                   range.size > spec.original_size - range.original_offset) {
            return 0;
        }
    }
    return size;
}

bool buildOverlaySet(void* output, std::size_t output_size,
                     std::uint64_t fs_data_base,
                     std::uint64_t original_read_address,
                     std::uint64_t original_size_address,
                     std::uint64_t memory_read_address,
                     const OverlaySetSpec& spec) {
    const std::size_t required = overlaySetSize(spec);
    if (!output || !required || output_size < required ||
        !fs_data_base || !original_read_address ||
        !original_size_address || !memory_read_address ||
        (fs_data_base & (alignof(OverlaySetPrefix) - 1)) ||
        fs_data_base > std::numeric_limits<std::uint64_t>::max() - required)
        return false;

    auto* bytes = static_cast<std::uint8_t*>(output);
    std::memset(bytes, 0, required);
    auto* prefix = reinterpret_cast<OverlaySetPrefix*>(bytes);
    const std::size_t segments_offset = sizeof(OverlaySetPrefix);
    const std::size_t sources_offset =
        segments_offset + spec.range_count * sizeof(Segment);
    std::size_t payload_offset =
        sources_offset + spec.range_count * sizeof(OverlaySource);

    prefix->context.original_read = reinterpret_cast<OriginalReadFunction>(
        static_cast<std::uintptr_t>(original_read_address));
    prefix->context.original_size = reinterpret_cast<OriginalSizeFunction>(
        static_cast<std::uintptr_t>(original_size_address));
    prefix->context.mounts = reinterpret_cast<const MountedView*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(OverlaySetPrefix, mount)));
    prefix->context.mount_count = 1;

    prefix->mount.view.original_size = spec.original_size;
    prefix->mount.view.virtual_size = spec.virtual_size;
    prefix->mount.view.segments = reinterpret_cast<const Segment*>(
        static_cast<std::uintptr_t>(fs_data_base + segments_offset));
    prefix->mount.view.segment_count = spec.range_count;
    prefix->mount.samples = reinterpret_cast<const IdentitySample*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(OverlaySetPrefix, sample)));
    prefix->mount.sample_count = 1;
    prefix->sample.offset = spec.signature_offset;
    prefix->sample.bytes = reinterpret_cast<const std::uint8_t*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(OverlaySetPrefix, signature)));
    prefix->sample.size = spec.signature_size;
    std::memcpy(prefix->signature, spec.signature, spec.signature_size);

    // Copies text into the payload and returns its FS address.
    const auto copyString = [&](const char* text) {
        const std::size_t length = std::strlen(text) + 1;
        const std::uint64_t address = fs_data_base + payload_offset;
        std::memcpy(bytes + payload_offset, text, length);
        payload_offset += length;
        return address;
    };
    // The FS address of directory's string, copied at its first use.
    DirectoryTable directories;
    const auto directoryAddress = [&](const char* directory) {
        const std::size_t index = directories.find(directory);
        if (index < directories.count) return directories.addresses[index];
        directories.strings[index] = directory;
        directories.addresses[index] = copyString(directory);
        directories.count++;
        return directories.addresses[index];
    };

    auto* segments = reinterpret_cast<Segment*>(bytes + segments_offset);
    auto* sources = reinterpret_cast<OverlaySource*>(bytes + sources_offset);
    for (std::size_t index = 0; index < spec.range_count; index++) {
        const OverlayRangeSpec& range = spec.ranges[index];
        segments[index].offset = range.offset;
        segments[index].size = range.size;
        if (range.bytes) {
            segments[index].source = reinterpret_cast<void*>(
                static_cast<std::uintptr_t>(fs_data_base + sources_offset +
                                            index * sizeof(OverlaySource)));
            segments[index].read = reinterpret_cast<ReadFunction>(
                static_cast<std::uintptr_t>(memory_read_address));
            sources[index].memory.bytes = reinterpret_cast<const std::uint8_t*>(
                static_cast<std::uintptr_t>(fs_data_base + payload_offset));
            sources[index].memory.size = range.size;
            std::memcpy(bytes + payload_offset, range.bytes, range.size);
            payload_offset += range.size;
        } else if (range.directory) {
            segments[index].source = reinterpret_cast<void*>(
                static_cast<std::uintptr_t>(fs_data_base + sources_offset +
                                            index * sizeof(OverlaySource)));
            segments[index].read = reinterpret_cast<ReadFunction>(
                static_cast<std::uintptr_t>(spec.path_source_read_address));
            sources[index].path.directory = reinterpret_cast<const char*>(
                static_cast<std::uintptr_t>(directoryAddress(range.directory)));
            sources[index].path.name = hasName(range)
                ? reinterpret_cast<const char*>(static_cast<std::uintptr_t>(
                      copyString(range.name)))
                : nullptr;
            sources[index].path.base_offset = range.file_offset;
            sources[index].path.size = range.size;
        } else {
            segments[index].source_offset = range.original_offset;
        }
    }
    return true;
}

std::size_t overlayTableSize(std::size_t mount_count) {
    if (mount_count > MaxMountedViews ||
        mount_count > (std::numeric_limits<std::size_t>::max() -
                       sizeof(ResidentContext)) / sizeof(MountedView))
        return 0;
    return sizeof(ResidentContext) + mount_count * sizeof(MountedView);
}

bool buildOverlayTable(void* output, std::size_t output_size,
                       std::uint64_t fs_data_base,
                       std::uint64_t original_read_address,
                       std::uint64_t original_size_address,
                       const MountedView* mounts, std::size_t mount_count) {
    const std::size_t required = overlayTableSize(mount_count);
    if (!output || !required || output_size < required ||
        !fs_data_base || !original_read_address || !original_size_address ||
        (fs_data_base & (alignof(ResidentContext) - 1)) ||
        fs_data_base > std::numeric_limits<std::uint64_t>::max() - required ||
        (mount_count && !mounts))
        return false;

    for (std::size_t index = 0; index < mount_count; index++) {
        const MountedView& mount = mounts[index];
        if (!mount.view.segments || !mount.view.segment_count ||
            !mount.samples || !mount.sample_count)
            return false;
    }

    auto* bytes = static_cast<std::uint8_t*>(output);
    std::memset(bytes, 0, required);
    auto* context = reinterpret_cast<ResidentContext*>(bytes);
    context->original_read = reinterpret_cast<OriginalReadFunction>(
        static_cast<std::uintptr_t>(original_read_address));
    context->original_size = reinterpret_cast<OriginalSizeFunction>(
        static_cast<std::uintptr_t>(original_size_address));
    context->mount_count = mount_count;
    if (mount_count) {
        context->mounts = reinterpret_cast<const MountedView*>(
            static_cast<std::uintptr_t>(fs_data_base + sizeof(*context)));
        std::memcpy(bytes + sizeof(*context), mounts,
                    mount_count * sizeof(MountedView));
    }
    return true;
}

bool buildSingleOverlay(void* output, std::size_t output_size,
                        std::uint64_t fs_data_base,
                        std::uint64_t original_read_address,
                        std::uint64_t original_size_address,
                        std::uint64_t memory_read_address,
                        const SingleOverlaySpec& spec) {
    constexpr std::size_t header_size = sizeof(SingleOverlayHeader);
    if (!output || !fs_data_base || !original_read_address ||
        !original_size_address || !memory_read_address ||
        !spec.signature || !spec.signature_size ||
        spec.signature_size > SignatureCapacity ||
        !spec.replacement || !spec.replacement_size ||
        (fs_data_base & (alignof(SingleOverlayHeader) - 1)) ||
        output_size < header_size ||
        spec.replacement_size > output_size - header_size ||
        spec.signature_offset > spec.original_size ||
        spec.signature_size > spec.original_size - spec.signature_offset ||
        spec.replacement_offset >
            std::numeric_limits<std::uint64_t>::max() - spec.replacement_size ||
        spec.replacement_size >
            std::numeric_limits<std::uint64_t>::max() - header_size ||
        fs_data_base >
            std::numeric_limits<std::uint64_t>::max() -
                (header_size + spec.replacement_size)) {
        return false;
    }

    SingleOverlayHeader header = {};
    const std::uint64_t virtual_end =
        spec.replacement_offset + spec.replacement_size;
    const std::uint64_t virtual_size =
        virtual_end > spec.original_size ? virtual_end : spec.original_size;

    header.context.original_read = reinterpret_cast<OriginalReadFunction>(
        static_cast<std::uintptr_t>(original_read_address));
    header.context.original_size = reinterpret_cast<OriginalSizeFunction>(
        static_cast<std::uintptr_t>(original_size_address));
    header.context.mounts = reinterpret_cast<MountedView*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(SingleOverlayHeader, mount)));
    header.context.mount_count = 1;
    header.context.heap_target_size = spec.heap_target_size;
    header.context.probe_source = spec.probe_source;
    header.context.executable_probe = spec.executable_probe;
    header.context.probe_control = spec.probe_control;
    header.context.probe_mapping_base = spec.probe_mapping_base;

    header.mount.view.original_size = spec.original_size;
    header.mount.view.virtual_size = virtual_size;
    header.mount.view.segments = reinterpret_cast<Segment*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(SingleOverlayHeader, segment)));
    header.mount.view.segment_count = 1;
    header.mount.samples = reinterpret_cast<IdentitySample*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(SingleOverlayHeader, sample)));
    header.mount.sample_count = 1;

    header.segment.offset = spec.replacement_offset;
    header.segment.size = spec.replacement_size;
    header.segment.source = reinterpret_cast<MemorySource*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(SingleOverlayHeader, source)));
    header.segment.read = reinterpret_cast<ReadFunction>(
        static_cast<std::uintptr_t>(memory_read_address));

    header.sample.offset = spec.signature_offset;
    header.sample.bytes = reinterpret_cast<const std::uint8_t*>(
        static_cast<std::uintptr_t>(fs_data_base +
                                    offsetof(SingleOverlayHeader, signature)));
    header.sample.size = spec.signature_size;
    std::memcpy(header.signature, spec.signature, spec.signature_size);

    header.source.bytes = reinterpret_cast<const std::uint8_t*>(
        static_cast<std::uintptr_t>(fs_data_base + header_size));
    header.source.size = spec.replacement_size;
    std::memcpy(output, &header, header_size);
    std::memcpy(static_cast<std::uint8_t*>(output) + header_size,
                spec.replacement, spec.replacement_size);
    return true;
}

} // namespace LayeredFs
