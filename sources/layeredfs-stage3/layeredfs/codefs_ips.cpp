// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_ips.hpp"

namespace LayeredFs {
namespace {

uint64_t readBigEndian(const uint8_t* bytes, size_t size) {
    uint64_t value = 0;
    for (size_t index = 0; index < size; index++)
        value = (value << 8) | bytes[index];
    return value;
}

bool equalBytes(const uint8_t* bytes, const char* literal, size_t size) {
    for (size_t index = 0; index < size; index++) {
        if (bytes[index] != static_cast<uint8_t>(literal[index]))
            return false;
    }
    return true;
}

int hexDigit(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    return -1;
}

bool suffixEquals(const char* value, size_t size, const char* suffix,
                  size_t suffix_size) {
    if (size < suffix_size) return false;
    for (size_t index = 0; index < suffix_size; index++) {
        if (value[size - suffix_size + index] != suffix[index])
            return false;
    }
    return true;
}

bool append(NsoIpsList* list, NsoIpsAllocate allocate, void* context,
            const uint8_t* data, uint64_t address, uint64_t size,
            bool repeat, size_t limit) {
    if (list->count >= limit) return false;
    auto* record = static_cast<NsoPatchRecord*>(
        allocate(context, sizeof(NsoPatchRecord)));
    if (!record) return false;
    *record = {nullptr, data, address, size, repeat};
    if (list->last) list->last->next = record;
    else list->first = record;
    list->last = record;
    list->count++;
    return true;
}

} // namespace

bool nsoIpsNameMatchesBuildId(const char* path, const uint8_t build_id[32]) {
    if (!path || !build_id) return false;
    const char* name = path;
    size_t length = 0;
    for (const char* cursor = path; *cursor && length <= 256;
         cursor++, length++) {
        if (*cursor == '/') name = cursor + 1;
    }
    if (length > 256) return false;
    size_t name_length = 0;
    while (name[name_length] && name_length <= 70) name_length++;
    if (name_length > 70) return false;
    size_t suffix_length = 0;
    if (suffixEquals(name, name_length, ".ips32", 6)) suffix_length = 6;
    else if (suffixEquals(name, name_length, ".ips", 4)) suffix_length = 4;
    if (!suffix_length) return false;
    const size_t digits = name_length - suffix_length;
    if (digits < 2 || digits > 64 || (digits & 1)) return false;
    for (size_t index = 0; index < digits / 2; index++) {
        const int high = hexDigit(name[index * 2]);
        const int low = hexDigit(name[index * 2 + 1]);
        if (high < 0 || low < 0 ||
            static_cast<uint8_t>((high << 4) | low) != build_id[index])
            return false;
    }
    for (size_t index = digits / 2; index < 32; index++) {
        if (build_id[index]) return false;
    }
    return true;
}

NsoIpsStatus appendNsoIpsRecords(NsoIpsList* list,
                                 const uint8_t* bytes, size_t size,
                                 NsoIpsAllocate allocate, void* context,
                                 size_t record_limit) {
    if (!list || !bytes || !allocate || size < 8)
        return NsoIpsStatus::InvalidInput;
    const bool ips32 = equalBytes(bytes, "IPS32", 5);
    if (!ips32 && !equalBytes(bytes, "PATCH", 5))
        return NsoIpsStatus::InvalidPatch;

    const size_t width = ips32 ? 4 : 3;
    const char* terminator = ips32 ? "EEOF" : "EOF";
    size_t cursor = 5;
    while (cursor <= size && width <= size - cursor) {
        if (equalBytes(bytes + cursor, terminator, width)) {
            cursor += width;
            if (cursor == size || size - cursor == width)
                return NsoIpsStatus::Success;
            return NsoIpsStatus::InvalidPatch;
        }
        const uint64_t offset = readBigEndian(bytes + cursor, width);
        cursor += width;
        if (size - cursor < 2) return NsoIpsStatus::InvalidPatch;
        uint64_t length = readBigEndian(bytes + cursor, 2);
        cursor += 2;
        const bool repeat = !length;
        const uint8_t* data = bytes + cursor;
        if (repeat) {
            if (size - cursor < 3) return NsoIpsStatus::InvalidPatch;
            length = readBigEndian(bytes + cursor, 2);
            data = bytes + cursor + 2;
            cursor += 3;
        } else {
            if (size - cursor < length) return NsoIpsStatus::InvalidPatch;
            cursor += length;
        }
        if (!length || offset + length <= NsoHeaderSize) continue;
        uint64_t mapped_offset = offset;
        if (mapped_offset < NsoHeaderSize) {
            const uint64_t skipped = NsoHeaderSize - mapped_offset;
            mapped_offset += skipped;
            length -= skipped;
            if (!repeat) data += skipped;
        }
        if (list->count >= record_limit)
            return NsoIpsStatus::TooManyRecords;
        if (!append(list, allocate, context, data,
                    mapped_offset - NsoHeaderSize, length, repeat,
                    record_limit)) return NsoIpsStatus::OutOfMemory;
    }
    return NsoIpsStatus::InvalidPatch;
}

} // namespace LayeredFs
