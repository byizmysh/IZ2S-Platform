// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <kaihen/patch.h>

#include "tail_image.hpp"

namespace LayeredFs {

struct StagedTail {
    OuncehenCodePatch patches[TailImageSize / 16];
    std::size_t count;
};

// Checks that the tail at `address` (the plan's resident_start in FS) is
// empty, stages the prepared resident and context, and reads back the
// entire span. No entry hook is installed here.
Result stageTail(Service* ro, Handle fs_process, std::uint64_t address,
                 const std::uint8_t image[TailImageSize], StagedTail* staged);

// Call only before entry hooks are installed, or after removing them and
// proving that no FS worker remains inside the resident or its gateways.
Result removeStagedTail(Service* ro, StagedTail* staged);

} // namespace LayeredFs
