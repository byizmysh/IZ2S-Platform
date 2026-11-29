// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch/types.h>
#include "../libkaihen/include/kaihen/patch_protocol.h"

// Private ro:dmnt commands, which kaiHEN uses to read and patch the FS
// process through RO's process-memory mapping capability. The caller copies
// the FS process handle in the request; RO checks that it is FS and that the
// range is FS code memory.
constexpr u32 RoProcessReadCommand = OuncehenRoProcessReadCodeCommand;  ///< Out buffer: the bytes read, at most 4 MiB.
constexpr u32 RoProcessWriteCommand = 0x524f0017; ///< In buffer: the bytes to write, at most 256.
constexpr u32 RoProcessPatchCodeCommand = OuncehenRoProcessPatchCodeCommand;
constexpr u32 RoProcessUnpatchCodeCommand = OuncehenRoProcessUnpatchCodeCommand;
/// Copy an initialized FS root to RO so it can open SD patch files itself.
constexpr u32 RoAdoptPatchFilesystemCommand = 0x524f0023;

/// The input of RoProcessReadCommand and RoProcessWriteCommand.
using RoProcessMemoryRequest = OuncehenCodePatchRange;
using RoProcessCodePatchRequest = OuncehenCodePatchRequest;
