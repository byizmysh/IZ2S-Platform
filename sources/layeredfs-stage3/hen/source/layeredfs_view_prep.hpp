// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

/// What identifies the game's RomFS storage to the FS resident: a view binds
/// to a storage of this size whose first bytes are this signature.
struct LayeredFsPreparedRomfs {
    u8 signature[32];
    u64 original_size;
};

/// Reads the storage's size and signature from HEN, never from an FS hook.
Result planLayeredFsRomfs(FsStorage* base, LayeredFsPreparedRomfs* output);
