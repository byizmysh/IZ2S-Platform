// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_hooks.hpp"

#include <cstring>

namespace LayeredFs {
namespace {

constexpr Result InvalidState = MAKERESULT(Module_Libnx,
                                           LibnxError_BadInput);
constexpr u8 ZeroSpan[16] = {};

Result stageSpan(Service* ro, Handle process, u64 address,
                 const void* bytes, CodeFsHooks* hooks) {
    OuncehenCodePatch& patch = hooks->patches[hooks->count];
    Result result = ouncehenInstallFsStagingPatch(
        ro, process, address, ZeroSpan, bytes, sizeof(ZeroSpan), &patch);
    if (R_SUCCEEDED(result) || patch.active) {
        hooks->count++;
    }
    return result;
}

Result restoreEntries(Service* ro, CodeFsHooks* hooks) {
    while (hooks->count > CodeFsStagingPatchCount) {
        OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
        const Result result = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(result)) return result;
        hooks->count--;
    }
    return 0;
}

Result restoreStaging(Service* ro, CodeFsHooks* hooks) {
    while (hooks->count) {
        OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
        const Result result = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(result)) return result;
        hooks->count--;
    }
    return 0;
}

} // namespace

Result installCodeFsHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                          u64 fs_text_base,
                          const u64 mapped_entries[CodeFsHookCount],
                          CodeFsHooks* hooks) {
    if (!ro || fs_process == INVALID_HANDLE || !fs_text_base ||
        !mapped_entries || !hooks || hooks->count ||
        hooks->entry_may_be_visible) return InvalidState;

    Result result = 0;
    for (size_t index = 0; index < CodeFsHookCount &&
                           R_SUCCEEDED(result); index++) {
        const FsContinuationHook& hook = plan.codefs_hooks[index];
        u8 gateway[sizeof(hook.gatewayImage)] = {};
        std::memcpy(gateway, hook.gatewayImage, sizeof(gateway));
        std::memcpy(gateway + hook.gatewayTargetOffset,
                    &mapped_entries[index], sizeof(u64));
        result = stageSpan(ro, fs_process,
                           fs_text_base + hook.gateway, gateway, hooks);
        if (R_SUCCEEDED(result)) {
            result = stageSpan(ro, fs_process,
                               fs_text_base + hook.gateway + 16,
                               gateway + 16, hooks);
        }
        if (R_SUCCEEDED(result)) {
            result = stageSpan(ro, fs_process,
                               fs_text_base + hook.continuation,
                               hook.continuationImage, hooks);
        }
    }
    if (R_FAILED(result)) {
        const Result restore = restoreStaging(ro, hooks);
        return R_FAILED(restore) ? restore : result;
    }

    // Publish final-release paths before openings. Loader mount is last so
    // no native caller sees a bound CodeFS without its file/directory hooks.
    constexpr size_t entry_order[] = {7, 4, 10, 5, 6, 8, 9, 0, 1, 2, 3};
    static_assert(sizeof(entry_order) / sizeof(entry_order[0]) ==
                  CodeFsHookCount);
    for (const size_t index : entry_order) {
        const FsContinuationHook& hook = plan.codefs_hooks[index];
        OuncehenCodePatch& patch = hooks->patches[hooks->count];
        hooks->entry_may_be_visible = true;
        result = ouncehenInstallFsCodePatch(
            ro, fs_process, fs_text_base + hook.target,
            hook.original, hook.entryPatch, sizeof(hook.original), &patch);
        if (R_SUCCEEDED(result) || patch.active) hooks->count++;
        if (R_FAILED(result)) {
            const Result restore = restoreEntries(ro, hooks);
            return R_FAILED(restore) ? restore : result;
        }
    }
    return 0;
}

Result removeCodeFsEntryHooks(Service* ro, CodeFsHooks* hooks) {
    if (!ro || !hooks || hooks->count < CodeFsStagingPatchCount ||
        hooks->count > CodeFsPatchCapacity)
        return InvalidState;
    return restoreEntries(ro, hooks);
}

} // namespace LayeredFs
