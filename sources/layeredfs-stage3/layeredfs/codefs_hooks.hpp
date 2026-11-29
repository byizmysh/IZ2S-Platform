// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <kaihen/patch.h>
#include "fs_plan.hpp"

namespace LayeredFs {

constexpr size_t CodeFsHookCount = FsCodeFsHookCount;
constexpr size_t CodeFsStagingPatchCount = CodeFsHookCount * 3;
constexpr size_t CodeFsPatchCapacity = CodeFsHookCount * 4;

struct CodeFsHooks {
    OuncehenCodePatch patches[CodeFsPatchCapacity];
    unsigned count;
    bool entry_may_be_visible;
};

/// Stage gateways and callable originals, then publish the
/// entry branches. The mapped image's original-pointer slots must already
/// point to the four staged continuations before this function is called.
/// A failure after an entry attempt keeps the staging spans reserved until
/// the caller has proved that no FS worker can be executing them.
Result installCodeFsHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                          u64 fs_text_base,
                          const u64 mapped_entries[CodeFsHookCount],
                          CodeFsHooks* hooks);

/// Restore entry branches; staged gateways and mapped code remain live.
Result removeCodeFsEntryHooks(Service* ro, CodeFsHooks* hooks);

} // namespace LayeredFs
