// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <kaihen/patch.h>

#include "fs_plan.hpp"

namespace LayeredFs {

struct InstalledHooks {
    OuncehenCodePatch patches[10];
    unsigned count;
    bool entry_may_be_visible;
};

struct MappedHooks {
    OuncehenCodePatch patches[6];
    unsigned count;
    bool entry_may_be_visible;
};

struct OpenHooks {
    OuncehenCodePatch patches[16];
    unsigned count;
    bool entry_may_be_visible;
};

/// Entry offsets in the mapped resident image being installed, taken from
/// the built-in image's generated layout.
struct MappedEntryOffsets {
    u64 read;
    u64 size;
    u64 open_current;
    u64 open_program;
    u64 open_indexed;
    u64 retire;
};

// The caller owns the RO session and FS process handle. It has already
// qualified the live FS text image and found its plan, staged the resident
// context and code,
// and mapped the resident image executable; read_entry and size_entry are
// its Read and Size entries.
// If installing the second entry fails after the first became visible, this
// function restores that first entry but leaves staging patches recorded.
// The caller then proves quiescence and calls removeStagingHooks.
Result installHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                    u64 fs_text_base, u64 read_entry, u64 size_entry,
                    InstalledHooks* hooks);

// Restores the two entry branches. A failed removal leaves its patch record
// active for retry. Calls already in a gateway may still be running.
Result removeEntryHooks(Service* ro, InstalledHooks* hooks);

// Removes the gateways, trampolines and callable originals after the caller
// has proved no FS thread can still be using them. The resident mapping and
// its context must remain alive until that same quiescence point.
Result removeStagingHooks(Service* ro, InstalledHooks* hooks);

// Stage two new near gateways in the empty gap before the tail resident.
// Restore the old entry branches to stock, then publish four-byte branches
// to the mapped resident. Both resident images remain alive in FS afterward.
Result switchToMappedHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                           u64 fs_text_base, u64 mapped_base,
                           const MappedEntryOffsets& entries,
                           InstalledHooks* tail, MappedHooks* mapped);

// Restore mapped entry branches, including a partially installed pair.
// Keep the mapped gateways and resident alive until FS workers are quiescent.
Result removeMappedEntryHooks(Service* ro, MappedHooks* mapped);

// Stage four gateway/continuation pairs, then publish final release first
// and the three successful-open branches. A failed entry attempt leaves the
// staging spans alive until quiescence can be proved.
Result installOpenHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                        u64 fs_text_base, u64 mapped_base,
                        const MappedEntryOffsets& entries, OpenHooks* hooks);

/// Restores the four successful-open/release entry branches. Staging spans
/// remain until the FS workers are quiescent.
Result removeOpenEntryHooks(Service* ro, OpenHooks* hooks);

} // namespace LayeredFs
