// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include "resident_image.hpp"
#include "resident_package.hpp"

namespace LayeredFs {

// The tail image fills the end of FS's text from the plan's resident_start
// (fs_plan.hpp). Its final 0x100 bytes are reserved for the mapped
// resident's open/release gateways, so the temporary resident and its data
// must stop before them.
constexpr std::size_t TailImageSize = 0xb00;
constexpr std::size_t TailOpenGatewaySize = 0x100;
constexpr std::size_t TailUsableSize = TailImageSize - TailOpenGatewaySize;

struct TailAddresses {
    std::uint64_t resident;
    std::uint64_t context;
};

/// Where the tail image runs in FS, and FS's callable original RomFS Read
/// and GetSize that its resident calls (FsPlan::callable_original_read and
/// callable_original_size), all as addresses in FS.
struct TailPlacement {
    std::uint64_t resident;
    std::uint64_t original_read;
    std::uint64_t original_size;
};

// Builds immutable resident code, context and a small replacement in the
// verified-empty FS text tail: the tail image, relocated to its place there,
// with its context slot filled. The caller stages each nonzero 16-byte span
// before installing any RomFS entry branch.
bool buildTailImage(std::uint8_t output[TailImageSize],
                    const ResidentImage& resident,
                    const std::uint8_t* resident_bytes,
                    const TailPlacement& placement,
                    const SingleOverlaySpec& spec, TailAddresses* out);

} // namespace LayeredFs
