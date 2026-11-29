// SPDX-License-Identifier: GPL-2.0-only
// Adapted from the virtual NSO algorithm in SebaaMG/ns2jb-modloader,
// native/lazy-nso.c at 777dc48076e3 (GPL-2.0). This implementation keeps
// its layout and decoder independent of FS object ownership.
#include "codefs_nso.hpp"

namespace LayeredFs {
namespace {

uint32_t read32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           static_cast<uint32_t>(bytes[1]) << 8 |
           static_cast<uint32_t>(bytes[2]) << 16 |
           static_cast<uint32_t>(bytes[3]) << 24;
}

void write32(uint8_t* bytes, uint32_t value) {
    for (size_t index = 0; index < 4; index++)
        bytes[index] = static_cast<uint8_t>(value >> (index * 8));
}

void copyBytes(void* output, const void* input, size_t size) {
    auto* destination = static_cast<uint8_t*>(output);
    const auto* source = static_cast<const uint8_t*>(input);
    for (size_t index = 0; index < size; index++)
        destination[index] = source[index];
}

void clearBytes(void* output, size_t size) {
    auto* bytes = static_cast<uint8_t*>(output);
    for (size_t index = 0; index < size; index++)
        bytes[index] = 0;
}

bool readSource(const NsoSource& source, uint64_t offset,
                void* output, size_t size) {
    if (offset > source.size || size > source.size - offset)
        return false;
    return !size || source.read(source.context, offset, output, size);
}

bool align16(uint64_t value, uint64_t* output) {
    if (value > UINT64_MAX - 15) return false;
    *output = (value + 15) & ~uint64_t(15);
    return true;
}

bool isNso(const uint8_t* bytes) {
    return bytes[0] == 'N' && bytes[1] == 'S' &&
           bytes[2] == 'O' && bytes[3] == '0';
}

bool extendForPatch(NsoVirtualView* view, const NsoPatchRecord& patch) {
    if (patch.address > UINT64_MAX - patch.size) return false;
    uint64_t cursor = patch.address;
    const uint64_t end = cursor + patch.size;
    while (cursor < end) {
        bool covered = false;
        for (size_t index = 0; index < 3; index++) {
            NsoSegment& segment = view->segments[index];
            const uint64_t limit = index < 2
                ? view->segments[index + 1].memory_offset
                : segment.memory_offset + segment.original_size +
                  read32(view->header + 0x3c);
            if (cursor < segment.memory_offset || cursor >= limit)
                continue;
            const uint64_t stop = end < limit ? end : limit;
            const uint64_t needed = stop - segment.memory_offset;
            if (needed > segment.virtual_size)
                segment.virtual_size = needed;
            cursor = stop;
            covered = true;
            break;
        }
        if (!covered) return false;
    }
    return true;
}

bool nextPackedByte(const NsoVirtualView& view, NsoLz4Decoder* decoder,
                    const NsoSegment& segment, uint8_t* output) {
    if (decoder->packed_cursor >= segment.packed_size) return false;
    if (decoder->packed_cursor < decoder->input_begin ||
        decoder->packed_cursor >=
            decoder->input_begin + decoder->input_size) {
        uint64_t count = segment.packed_size - decoder->packed_cursor;
        if (count > NsoLz4WindowSize) count = NsoLz4WindowSize;
        if (!readSource(view.source,
                        segment.file_offset + decoder->packed_cursor,
                        decoder->input, static_cast<size_t>(count)))
            return false;
        decoder->input_begin = decoder->packed_cursor;
        decoder->input_size = count;
    }
    *output = decoder->input[
        decoder->packed_cursor++ - decoder->input_begin];
    return true;
}

bool extendedLength(const NsoVirtualView& view, NsoLz4Decoder* decoder,
                    const NsoSegment& segment, uint64_t* length) {
    uint8_t extra = 0;
    do {
        if (!nextPackedByte(view, decoder, segment, &extra) ||
            *length > UINT64_MAX - extra)
            return false;
        *length += extra;
    } while (extra == 255);
    return true;
}

bool decodeByte(const NsoVirtualView& view, NsoLz4Decoder* decoder,
                const NsoSegment& segment, uint8_t* output) {
    if (decoder->output_position >= segment.original_size)
        return false;
    for (;;) {
        if (decoder->literals) {
            if (!nextPackedByte(view, decoder, segment, output))
                return false;
            decoder->literals--;
            break;
        }
        if (decoder->matches) {
            if (!decoder->distance ||
                decoder->distance > decoder->output_position)
                return false;
            *output = decoder->dictionary[
                (decoder->output_position - decoder->distance) & 0xffff];
            decoder->matches--;
            break;
        }
        if (!decoder->phase) {
            uint8_t token = 0;
            if (!nextPackedByte(view, decoder, segment, &token))
                return false;
            decoder->token = token;
            decoder->literals = token >> 4;
            if (decoder->literals == 15 &&
                !extendedLength(view, decoder, segment, &decoder->literals))
                return false;
            if (decoder->literals >
                segment.original_size - decoder->output_position)
                return false;
            decoder->phase = 1;
        } else {
            uint8_t low = 0;
            uint8_t high = 0;
            if (!nextPackedByte(view, decoder, segment, &low) ||
                !nextPackedByte(view, decoder, segment, &high))
                return false;
            decoder->distance = static_cast<uint32_t>(low) |
                                static_cast<uint32_t>(high) << 8;
            decoder->matches = decoder->token & 15;
            if (decoder->matches == 15 &&
                !extendedLength(view, decoder, segment, &decoder->matches))
                return false;
            decoder->matches += 4;
            if (decoder->matches >
                segment.original_size - decoder->output_position)
                return false;
            decoder->phase = 0;
        }
    }
    decoder->dictionary[decoder->output_position++ & 0xffff] = *output;
    return true;
}

bool readLz4(const NsoVirtualView& view, NsoLz4Decoder* decoder,
             size_t index, uint64_t offset, uint8_t* output, size_t size) {
    if (!decoder) return false;
    if (decoder->segment_index != index ||
        offset < decoder->output_position) {
        decoder->input_begin = 0;
        decoder->input_size = 0;
        decoder->packed_cursor = 0;
        decoder->output_position = 0;
        decoder->literals = 0;
        decoder->matches = 0;
        decoder->distance = 0;
        decoder->token = 0;
        decoder->phase = 0;
        decoder->segment_index = static_cast<uint32_t>(index);
    }
    const NsoSegment& segment = view.segments[index];
    uint8_t ignored = 0;
    while (decoder->output_position < offset) {
        if (!decodeByte(view, decoder, segment, &ignored))
            return false;
    }
    for (size_t byte = 0; byte < size; byte++) {
        if (!decodeByte(view, decoder, segment, output + byte))
            return false;
    }
    return true;
}

void applyPatches(const NsoVirtualView& view,
                  uint64_t mapped_offset, uint8_t* output, size_t size) {
    const uint64_t end = mapped_offset + size;
    for (const NsoPatchRecord* patch = view.patches;
         patch; patch = patch->next) {
        const uint64_t start = patch->address > mapped_offset
            ? patch->address : mapped_offset;
        const uint64_t patch_end = patch->address + patch->size;
        const uint64_t stop = patch_end < end ? patch_end : end;
        if (stop <= start) continue;
        for (uint64_t position = start; position < stop; position++) {
            const uint64_t source = patch->repeat
                ? 0 : position - patch->address;
            output[position - mapped_offset] = patch->data[source];
        }
    }
}

NsoViewStatus readSegment(const NsoVirtualView& view,
                          NsoVirtualReader* reader, size_t index,
                          uint64_t offset, uint8_t* output, size_t size) {
    const NsoSegment& segment = view.segments[index];
    const uint64_t original_available = offset < segment.original_size
        ? segment.original_size - offset : 0;
    const size_t original_size = original_available < size
        ? static_cast<size_t>(original_available) : size;
    if (original_size) {
        if (view.original_flags & (1u << index)) {
            if (view.original_flags & 0x80)
                return NsoViewStatus::UnsupportedCompression;
            if (!reader || !readLz4(view, reader->lz4, index, offset,
                                    output, original_size))
                return NsoViewStatus::ReadFailed;
        } else if (!readSource(view.source, segment.file_offset + offset,
                               output, original_size)) {
            return NsoViewStatus::ReadFailed;
        }
    }
    clearBytes(output + original_size, size - original_size);
    applyPatches(view, segment.memory_offset + offset, output, size);
    return NsoViewStatus::Success;
}

} // namespace

NsoViewStatus buildNsoVirtualView(NsoVirtualView* output,
                                  const NsoSource& source,
                                  const NsoPatchRecord* patches) {
    if (!output || !source.read || source.size < NsoHeaderSize)
        return NsoViewStatus::InvalidInput;
    // The mapped resident does not link libc's memset.
    volatile uint8_t* cleared = reinterpret_cast<volatile uint8_t*>(output);
    for (size_t index = 0; index < sizeof(*output); index++)
        cleared[index] = 0;
    output->source = source;
    output->patches = patches;
    if (!readSource(source, 0, output->header, NsoHeaderSize))
        return NsoViewStatus::ReadFailed;
    if (!isNso(output->header)) return NsoViewStatus::InvalidNso;

    output->original_flags = read32(output->header + 0x0c);
    // A ZBIC segment needs the separate Zstd frame decoder. Do not publish
    // a virtual header that this resident cannot serve in full.
    if ((output->original_flags & 0x80) &&
        (output->original_flags & 7))
        return NsoViewStatus::UnsupportedCompression;
    output->name_offset = read32(output->header + 0x1c);
    output->name_size = read32(output->header + 0x2c);
    if (output->name_size &&
        (output->name_offset < NsoHeaderSize ||
         output->name_offset > source.size ||
         output->name_size > source.size - output->name_offset))
        return NsoViewStatus::InvalidNso;

    for (size_t index = 0; index < 3; index++) {
        NsoSegment& segment = output->segments[index];
        const size_t header_offset = 0x10 + index * 0x10;
        segment.file_offset = read32(output->header + header_offset);
        segment.memory_offset = read32(output->header + header_offset + 4);
        segment.original_size = read32(output->header + header_offset + 8);
        segment.virtual_size = segment.original_size;
        segment.packed_size = output->original_flags & (1u << index)
            ? read32(output->header + 0x60 + index * 4)
            : segment.original_size;
        if (segment.file_offset > source.size ||
            segment.packed_size > source.size - segment.file_offset ||
            (segment.original_size &&
             segment.file_offset < NsoHeaderSize) ||
            (index && output->segments[index - 1].memory_offset +
                       output->segments[index - 1].original_size >
                       segment.memory_offset))
            return NsoViewStatus::InvalidNso;
    }

    for (const NsoPatchRecord* patch = patches;
         patch; patch = patch->next) {
        if (!patch->data || !extendForPatch(output, *patch))
            return NsoViewStatus::PatchOutOfRange;
    }

    uint64_t next_offset = NsoHeaderSize;
    for (size_t index = 0; index < 3; index++) {
        NsoSegment& segment = output->segments[index];
        if (!align16(next_offset, &segment.virtual_offset) ||
            segment.virtual_offset > UINT32_MAX ||
            segment.virtual_size > UINT32_MAX ||
            segment.virtual_size > UINT32_MAX - segment.virtual_offset)
            return NsoViewStatus::InvalidNso;
        const size_t header_offset = 0x10 + index * 0x10;
        write32(output->header + header_offset,
                static_cast<uint32_t>(segment.virtual_offset));
        write32(output->header + header_offset + 8,
                static_cast<uint32_t>(segment.virtual_size));
        write32(output->header + 0x60 + index * 4,
                static_cast<uint32_t>(segment.virtual_size));
        next_offset = segment.virtual_offset + segment.virtual_size;
    }

    const NsoSegment& data = output->segments[2];
    const uint64_t growth = data.virtual_size - data.original_size;
    const uint32_t bss_size = read32(output->header + 0x3c);
    if (growth > bss_size) return NsoViewStatus::PatchOutOfRange;
    write32(output->header + 0x3c,
            bss_size - static_cast<uint32_t>(growth));

    output->virtual_name_offset = next_offset;
    if (output->name_size) {
        if (next_offset > UINT32_MAX ||
            output->name_size > UINT64_MAX - next_offset)
            return NsoViewStatus::InvalidNso;
        write32(output->header + 0x1c,
                static_cast<uint32_t>(next_offset));
        next_offset += output->name_size;
    } else {
        write32(output->header + 0x1c, 0);
    }
    output->virtual_size = next_offset;
    // The synthetic file exposes decoded segments and disables stale hashes.
    write32(output->header + 0x0c,
            output->original_flags & ~uint32_t(0xbf));
    return NsoViewStatus::Success;
}

NsoViewStatus readNsoVirtualView(const NsoVirtualView& view,
                                 NsoVirtualReader* reader,
                                 uint64_t offset, void* output,
                                 size_t size, size_t* read_count) {
    if (!output || !read_count || offset > view.virtual_size)
        return NsoViewStatus::InvalidInput;
    const uint64_t available = view.virtual_size - offset;
    const size_t amount = available < size
        ? static_cast<size_t>(available) : size;
    auto* bytes = static_cast<uint8_t*>(output);
    uint64_t cursor = offset;
    const uint64_t end = cursor + amount;
    while (cursor < end) {
        const size_t output_offset = static_cast<size_t>(cursor - offset);
        if (cursor < NsoHeaderSize) {
            const uint64_t stop = end < NsoHeaderSize ? end : NsoHeaderSize;
            copyBytes(bytes + output_offset, view.header + cursor,
                      static_cast<size_t>(stop - cursor));
            cursor = stop;
            continue;
        }
        if (view.name_size && cursor >= view.virtual_name_offset) {
            if (!readSource(view.source,
                            view.name_offset + cursor -
                                view.virtual_name_offset,
                            bytes + output_offset,
                            static_cast<size_t>(end - cursor)))
                return NsoViewStatus::ReadFailed;
            cursor = end;
            continue;
        }
        size_t selected = 3;
        uint64_t next = end;
        for (size_t index = 0; index < 3; index++) {
            const NsoSegment& segment = view.segments[index];
            if (cursor >= segment.virtual_offset &&
                cursor < segment.virtual_offset +
                             segment.virtual_size) {
                selected = index;
                next = segment.virtual_offset + segment.virtual_size;
                if (next > end) next = end;
                break;
            }
            if (segment.virtual_offset > cursor &&
                segment.virtual_offset < next)
                next = segment.virtual_offset;
        }
        if (selected == 3) {
            clearBytes(bytes + output_offset,
                       static_cast<size_t>(next - cursor));
        } else {
            const NsoViewStatus status = readSegment(
                view, reader, selected,
                cursor - view.segments[selected].virtual_offset,
                bytes + output_offset,
                static_cast<size_t>(next - cursor));
            if (status != NsoViewStatus::Success) return status;
        }
        cursor = next;
    }
    *read_count = amount;
    return NsoViewStatus::Success;
}

} // namespace LayeredFs
