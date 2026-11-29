// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <cstdint>

namespace LayeredFs {

/// Whether a program ID is a game's: the Switch 2 analogue of Atmosphère's
/// ncm::IsApplicationId. Switch 2 games and Switch 2 Editions run with 04
/// program IDs, and Switch 1 games with their 01 application IDs. System
/// programs of either namespace have zeros above their low 16 bits.
inline constexpr bool isApplicationProgramId(std::uint64_t program_id) {
    const std::uint64_t space = program_id >> 56;
    const std::uint64_t id = program_id & 0x00ffffffffffffffull;
    return (space == 0x01 || space == 0x04) && id >= 0x10000;
}

static_assert(isApplicationProgramId(0x0400486024dec000));
static_assert(isApplicationProgramId(0x0100b8e016f76000));
static_assert(!isApplicationProgramId(0x0400000000000000)); // FS
static_assert(!isApplicationProgramId(0x010000000000100d)); // a system applet
static_assert(!isApplicationProgramId(0x0200000000010000));

} // namespace LayeredFs
