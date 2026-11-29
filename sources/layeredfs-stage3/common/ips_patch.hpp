// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <cstddef>
#include <cstdint>

namespace Kaihen {

// The reader must return exactly size bytes or false. The patch is read twice:
// first to validate every record, then to change the image.
struct IpsReader {
    void* context;
    bool (*read)(void* context, uint64_t offset, void* output, size_t size);
    uint64_t size;
};

enum class IpsResult {
    Success,
    InvalidInput,
    InvalidFormat,
    Truncated,
    OutOfRange,
    ReadFailed,
};

// IPS addresses for NSOs include the 0x100-byte NSO header, which is absent
// from the mapped image. NRO addresses refer directly to the mapped image.
// protected_size forbids writes to either format's header.
IpsResult applyIpsPatch(const IpsReader& patch, uint8_t* image,
                        size_t image_size, size_t protected_size,
                        size_t image_offset);

// Atmosphere-style names contain 2 to 64 hex digits (an even count). Missing
// trailing build-ID bytes are zero. The extension is ".ips" or ".ips32".
bool ipsNameMatchesBuildId(const char* name, const uint8_t build_id[32]);

} // namespace Kaihen
