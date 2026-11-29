// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "game_arm.hpp"

/// The fsp-srv command that opens a paused game's RomFS as the game sees it,
/// with its update applied by FS.
enum class LayeredFsGameRomfsRoute : u32 {
    /// OpenDataStorageWithProgramIndex(0): the application's main program.
    /// A game whose process is another program index (Tears of the Kingdom
    /// runs as index 1) still gets the RomFS that it opens.
    ProgramIndexZero = 205,
    /// OpenDataStorageByCurrentProcess: the process's own program.
    CurrentProcess = 200,
};

/// Opens the RomFS of a paused game through an isolated clone of HEN's
/// initialized FS root, by giving the clone the game's process identity for
/// one call. The caller keeps root alive until storage closes. The root and
/// NCA resolver identities are restored before return.
Result layeredFsOpenRetainedGameRomfs(Service* root, GameMemory& memory,
                                     Service* ro, Handle fs_process,
                                     const ounce::RetainedMemoryConfig& channel,
                                     u64 domain_table, u64 process_id,
                                     LayeredFsGameRomfsRoute route,
                                     FsStorage* storage);
