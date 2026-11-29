// SPDX-License-Identifier: GPL-2.0-only
#include "ips_patch.hpp"

#include <cstring>

namespace Kaihen {
namespace {

constexpr size_t CopyChunk = 0x1000;

uint32_t readBigEndian(const uint8_t* bytes, size_t count) {
    uint32_t value = 0;
    for (size_t index = 0; index < count; index++)
        value = (value << 8) | bytes[index];
    return value;
}

bool readBytes(const IpsReader& patch, uint64_t* cursor,
               void* output, size_t count) {
    if (*cursor > patch.size || count > patch.size - *cursor)
        return false;
    if (!patch.read(patch.context, *cursor, output, count))
        return false;
    *cursor += count;
    return true;
}

int hexDigit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

IpsResult visitRecords(const IpsReader& patch, uint8_t* image,
                       size_t image_size, size_t protected_size,
                       size_t image_offset, bool write) {
    uint8_t header[5];
    uint64_t cursor = 0;
    if (!readBytes(patch, &cursor, header, sizeof(header)))
        return IpsResult::Truncated;
    const bool ips32 = !std::memcmp(header, "IPS32", sizeof(header));
    if (!ips32 && std::memcmp(header, "PATCH", sizeof(header)))
        return IpsResult::InvalidFormat;

    const size_t address_bytes = ips32 ? 4 : 3;
    const char* end_marker = ips32 ? "EEOF" : "EOF";
    uint8_t data[CopyChunk];
    while (cursor < patch.size) {
        uint8_t address[4] = {};
        if (!readBytes(patch, &cursor, address, address_bytes))
            return IpsResult::Truncated;
        if (!std::memcmp(address, end_marker, address_bytes))
            return IpsResult::Success;

        uint8_t length_bytes[2];
        if (!readBytes(patch, &cursor, length_bytes, sizeof(length_bytes)))
            return IpsResult::Truncated;
        const uint32_t address_value = readBigEndian(address, address_bytes);
        const size_t payload_size = readBigEndian(length_bytes, 2);
        size_t count = payload_size;
        uint8_t fill = 0;
        if (!payload_size) {
            uint8_t run[3];
            if (!readBytes(patch, &cursor, run, sizeof(run)))
                return IpsResult::Truncated;
            count = readBigEndian(run, 2);
            fill = run[2];
        }

        if (payload_size > patch.size - cursor)
            return IpsResult::Truncated;
        const uint64_t end = static_cast<uint64_t>(address_value) + count;
        if (end > static_cast<uint64_t>(image_offset) + image_size)
            return IpsResult::OutOfRange;

        // Protected header bytes are ignored, like Atmosphere's patcher.
        const size_t skipped = address_value < protected_size
            ? (end < protected_size ? count : protected_size - address_value)
            : 0;
        if (count > skipped && address_value + skipped < image_offset)
            return IpsResult::OutOfRange;

        if (write && count > skipped) {
            const size_t destination = address_value + skipped - image_offset;
            const size_t written = count - skipped;
            if (!payload_size) {
                std::memset(image + destination, fill, written);
            } else {
                uint64_t source = cursor + skipped;
                for (size_t copied = 0; copied < written;) {
                    const size_t chunk = written - copied < sizeof(data)
                        ? written - copied : sizeof(data);
                    if (!patch.read(patch.context, source, data, chunk))
                        return IpsResult::ReadFailed;
                    std::memcpy(image + destination + copied, data, chunk);
                    source += chunk;
                    copied += chunk;
                }
            }
        }
        cursor += payload_size;
    }
    return IpsResult::Truncated;
}

} // namespace

IpsResult applyIpsPatch(const IpsReader& patch, uint8_t* image,
                        size_t image_size, size_t protected_size,
                        size_t image_offset) {
    if (!patch.read || !image || !image_size ||
        image_offset > protected_size ||
        protected_size > image_offset + image_size)
        return IpsResult::InvalidInput;
    IpsResult result = visitRecords(patch, image, image_size,
                                    protected_size, image_offset, false);
    if (result != IpsResult::Success) return result;
    return visitRecords(patch, image, image_size,
                        protected_size, image_offset, true);
}

bool ipsNameMatchesBuildId(const char* name, const uint8_t build_id[32]) {
    if (!name || !build_id) return false;
    size_t length = 0;
    while (length <= 70 && name[length]) length++;
    if (length < 6 || length > 70) return false;
    size_t suffix_length = 0;
    if (length >= 6 && !std::memcmp(name + length - 6, ".ips32", 6))
        suffix_length = 6;
    else if (!std::memcmp(name + length - 4, ".ips", 4))
        suffix_length = 4;
    if (!suffix_length) return false;
    const size_t digits = length - suffix_length;
    if (digits < 2 || digits > 64) return false;
    if (digits & 1) return false;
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

} // namespace Kaihen
