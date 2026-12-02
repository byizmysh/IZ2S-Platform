// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

enum class Iz2sBootMode { Iz2s, Dual, Kaihen };
enum class Iz2sReceiptSource { Override, Defaults, Reject };

inline Iz2sReceiptSource iz2sSelectReceiptSource(bool pin_absent,
                                                 bool compatibility_absent) {
    if (pin_absent && compatibility_absent) return Iz2sReceiptSource::Defaults;
    if (pin_absent || compatibility_absent) return Iz2sReceiptSource::Reject;
    return Iz2sReceiptSource::Override;
}

inline Iz2sBootMode iz2sParseBootMode(const char* text, size_t size) {
    if (!text || !size || size > 32) return Iz2sBootMode::Iz2s;
    if ((size == 5 && !std::memcmp(text, "dual\n", 5)) ||
        (size == 4 && !std::memcmp(text, "dual", 4))) return Iz2sBootMode::Dual;
    if ((size == 16 && !std::memcmp(text, "kaihen-frontend\n", 16)) ||
        (size == 15 && !std::memcmp(text, "kaihen-frontend", 15)))
        return Iz2sBootMode::Kaihen;
    return Iz2sBootMode::Iz2s;
}

inline bool iz2sArmsLaunch(Iz2sBootMode mode, bool left_only) {
    return !left_only || mode == Iz2sBootMode::Dual;
}

inline bool iz2sUseKaihenLoader(Iz2sBootMode mode, bool left_only,
                                bool both_bumpers = false) {
    return (mode == Iz2sBootMode::Kaihen && !both_bumpers) ||
           (mode == Iz2sBootMode::Dual && left_only);
}

inline bool iz2sParseSha256Pin(const char* text, size_t size, uint8_t out[32]) {
    if (!text || !out || size != 65 || text[64] != '\n') return false;
    for (size_t index = 0; index < 32; index++) {
        const char a = text[index * 2], b = text[index * 2 + 1];
        const auto digit = [](char value) -> int {
            if (value >= '0' && value <= '9') return value - '0';
            if (value >= 'a' && value <= 'f') return value - 'a' + 10;
            return -1;
        };
        const int hi = digit(a), lo = digit(b);
        if (hi < 0 || lo < 0) return false;
        out[index] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

inline bool iz2sParseCompatReceipt(const char* text, size_t size,
                                   uint32_t* protocol, uint8_t out[32]) {
    constexpr char Prefix[] = "protocol=";
    constexpr char Middle[] = " sha256=";
    if (!text || !protocol || !out || size < sizeof(Prefix) - 1 + 1 +
        sizeof(Middle) - 1 + 65 || size > 96 ||
        std::memcmp(text, Prefix, sizeof(Prefix) - 1)) return false;
    size_t cursor = sizeof(Prefix) - 1;
    uint32_t value = 0;
    unsigned digits = 0;
    while (cursor < size && text[cursor] >= '0' && text[cursor] <= '9') {
        if (++digits > 2) return false;
        value = value * 10 + static_cast<uint32_t>(text[cursor++] - '0');
    }
    if (!digits || !value || cursor + sizeof(Middle) - 1 + 65 != size ||
        std::memcmp(text + cursor, Middle, sizeof(Middle) - 1)) return false;
    cursor += sizeof(Middle) - 1;
    if (!iz2sParseSha256Pin(text + cursor, 65, out)) return false;
    *protocol = value;
    return true;
}

inline bool iz2sValidNsoHeader(const uint8_t header[0x100], uint64_t size) {
    if (!header || size < 0x100 || size > 32 * 1024 * 1024 ||
        std::memcmp(header, "NSO0", 4)) return false;
    const auto word = [&](size_t offset) -> uint32_t {
        uint32_t value = 0;
        std::memcpy(&value, header + offset, sizeof(value));
        return value;
    };
    uint64_t previous_end = 0x100;
    const uint32_t flags = word(0x0c);
    for (size_t index = 0; index < 3; index++) {
        const uint64_t offset = word(0x10 + index * 0x10);
        const uint64_t length = (flags & (1u << index))
            ? word(0x60 + index * 4) : word(0x18 + index * 0x10);
        if (offset < previous_end || !length || offset > size || length > size - offset)
            return false;
        previous_end = offset + length;
    }
    return true;
}
