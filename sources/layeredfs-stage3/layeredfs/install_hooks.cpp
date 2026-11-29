// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "install_hooks.hpp"

#include <cstring>

namespace LayeredFs {

namespace {

constexpr Result UnexpectedState = MAKERESULT(Module_Libnx, LibnxError_BadInput);

template <typename Hooks>
Result installSpan(Service* ro, Handle fs_process, u64 address,
                   const void* expected, const void* replacement,
                   size_t size, bool staging, Hooks* hooks) {
    if (hooks->count == sizeof(hooks->patches) / sizeof(hooks->patches[0]))
        return UnexpectedState;

    OuncehenCodePatch& patch = hooks->patches[hooks->count];
    // The server may have written a branch even if publishing or unmapping
    // later fails and the IPC Result is an error. Treat the attempt as live.
    if (!staging)
        hooks->entry_may_be_visible = true;
    Result rc = staging ?
        ouncehenInstallFsStagingPatch(ro, fs_process, address,
                                      expected, replacement, size, &patch) :
        ouncehenInstallFsCodePatch(ro, fs_process, address,
                                   expected, replacement, size, &patch);
    if (R_SUCCEEDED(rc)) {
        hooks->count++;
    } else if (patch.active) {
        // RO owns the bytes despite an error reply. Try to restore this
        // span before the caller unwinds the earlier patches.
        ouncehenRemoveFsCodePatch(ro, &patch);
    }
    return rc;
}

Result stageHook(Service* ro, Handle fs_process, u64 fs_text_base,
                 u64 resident_entry, const FsRomFsHook& hook,
                 InstalledHooks* hooks) {
    u8 gateway[sizeof(hook.gatewayImage)] = {};
    std::memcpy(gateway, hook.gatewayImage, sizeof(gateway));
    std::memcpy(gateway + hook.gatewayTargetOffset,
                &resident_entry, sizeof(resident_entry));

    const u8 zero[16] = {};
    for (size_t offset = 0; offset < sizeof(gateway); offset += sizeof(zero)) {
        Result rc = installSpan(ro, fs_process,
                                fs_text_base + hook.gateway + offset,
                                zero, gateway + offset, sizeof(zero), true, hooks);
        if (R_FAILED(rc))
            return rc;
    }
    return installSpan(ro, fs_process, fs_text_base + hook.trampoline,
                       zero, hook.trampolineImage,
                       sizeof(hook.trampolineImage), true, hooks);
}

} // namespace

Result installOpenHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                        u64 fs_text_base, u64 mapped_base,
                        const MappedEntryOffsets& offsets,
                        OpenHooks* hooks) {
    if (!ro || fs_process == INVALID_HANDLE || !fs_text_base ||
        !mapped_base || !hooks || hooks->count || hooks->entry_may_be_visible)
        return UnexpectedState;

    const u64 entries[] = {
        mapped_base + offsets.open_current,
        mapped_base + offsets.open_program,
        mapped_base + offsets.open_indexed,
        mapped_base + offsets.retire,
    };
    const u8 zero[16] = {};
    Result rc = 0;
    for (unsigned index = 0; index < FsOpenHookCount && R_SUCCEEDED(rc);
         index++) {
        const FsContinuationHook& hook = plan.open_hooks[index];
        u8 gateway[sizeof(hook.gatewayImage)] = {};
        std::memcpy(gateway, hook.gatewayImage, sizeof(gateway));
        std::memcpy(gateway + hook.gatewayTargetOffset,
                    &entries[index], sizeof(entries[index]));
        for (unsigned span = 0; span < 2 && R_SUCCEEDED(rc); span++) {
            rc = installSpan(ro, fs_process,
                fs_text_base + hook.gateway + span * sizeof(zero),
                zero, gateway + span * sizeof(zero), sizeof(zero), true,
                hooks);
        }
        if (R_SUCCEEDED(rc)) {
            rc = installSpan(ro, fs_process,
                fs_text_base + hook.continuation, zero,
                hook.continuationImage, sizeof(hook.continuationImage),
                true, hooks);
        }
    }
    if (R_FAILED(rc)) {
        // No entry can reach these spans yet. Restore every stage that RO
        // recorded before returning the error.
        while (hooks->count) {
            OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
            const Result restore = ouncehenRemoveFsCodePatch(ro, &patch);
            if (R_FAILED(restore))
                return restore;
            hooks->count--;
        }
        return rc;
    }

    // The release hook must be live before a newly bound object can close.
    const unsigned entry_order[] = {3, 0, 1, 2};
    for (unsigned order : entry_order) {
        const FsContinuationHook& hook = plan.open_hooks[order];
        rc = installSpan(ro, fs_process, fs_text_base + hook.target,
                         hook.original, hook.entryPatch,
                         sizeof(hook.original), false, hooks);
        if (R_FAILED(rc))
            break;
    }
    if (R_FAILED(rc)) {
        while (hooks->count > 12) {
            OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
            const Result restore = ouncehenRemoveFsCodePatch(ro, &patch);
            if (R_FAILED(restore))
                return restore;
            hooks->count--;
        }
    }
    return rc;
}

Result removeOpenEntryHooks(Service* ro, OpenHooks* hooks) {
    if (!ro || !hooks || hooks->count < 12 || hooks->count > 16)
        return UnexpectedState;
    while (hooks->count > 12) {
        OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
        const Result result = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(result)) return result;
        hooks->count--;
    }
    return 0;
}

Result switchToMappedHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                           u64 fs_text_base, u64 mapped_base,
                           const MappedEntryOffsets& offsets,
                           InstalledHooks* tail, MappedHooks* mapped) {
    if (!ro || fs_process == INVALID_HANDLE || !fs_text_base ||
        !mapped_base || !tail || tail->count != 10 || !mapped ||
        mapped->count || mapped->entry_may_be_visible)
        return UnexpectedState;

    const u64 targets[] = {
        mapped_base + offsets.read,
        mapped_base + offsets.size,
    };
    const u8 zero[32] = {};
    for (unsigned index = 0; index < 2; index++) {
        u8 gateway[32] = {};
        const FsRomFsHook& hook = plan.romfs_hooks[index];
        const u64 mapped_gateway = plan.tail.mapped_gateways[index];
        std::memcpy(gateway, hook.gatewayImage, sizeof(gateway));
        std::memcpy(gateway + hook.gatewayTargetOffset,
                    &targets[index], sizeof(targets[index]));

        u8 observed[32] = {};
        Result rc = ouncehenReadFsCode(ro, fs_process,
            fs_text_base + mapped_gateway, observed, sizeof(observed));
        if (R_SUCCEEDED(rc) && std::memcmp(observed, zero, sizeof(zero)))
            rc = UnexpectedState;
        if (R_FAILED(rc))
            return rc;
        for (unsigned span = 0; span < 2; span++) {
            OuncehenCodePatch& patch = mapped->patches[mapped->count];
            rc = ouncehenInstallFsStagingPatch(ro, fs_process,
                fs_text_base + mapped_gateway + span * 16,
                zero, gateway + span * 16, 16, &patch);
            if (R_FAILED(rc)) {
                if (patch.active)
                    ouncehenRemoveFsCodePatch(ro, &patch);
                return rc;
            }
            mapped->count++;
        }
    }

    // Each old four-byte entry is restored to its original instruction.
    // A worker already in the old gateway can finish using the tail image.
    Result rc = removeEntryHooks(ro, tail);
    if (R_FAILED(rc))
        return rc;

    for (unsigned index = 0; index < 2; index++) {
        const FsRomFsHook& hook = plan.romfs_hooks[index];
        const s64 delta = static_cast<s64>(plan.tail.mapped_gateways[index]) -
                          static_cast<s64>(hook.target);
        if ((delta & 3) || delta < -(s64(1) << 27) ||
            delta >= (s64(1) << 27))
            return UnexpectedState;
        const u32 branch = 0x14000000u |
            (static_cast<u32>(delta >> 2) & 0x03ffffffu);
        OuncehenCodePatch& patch = mapped->patches[mapped->count];
        mapped->entry_may_be_visible = true;
        rc = ouncehenInstallFsCodePatch(ro, fs_process,
            fs_text_base + hook.target, hook.original, &branch, sizeof(branch),
            &patch);
        if (R_FAILED(rc)) {
            if (patch.active)
                ouncehenRemoveFsCodePatch(ro, &patch);
            const Result restore = removeMappedEntryHooks(ro, mapped);
            return R_FAILED(restore) ? restore : rc;
        }
        mapped->count++;
    }
    return 0;
}

Result removeMappedEntryHooks(Service* ro, MappedHooks* mapped) {
    if (!ro || !mapped || mapped->count < 4 || mapped->count > 6)
        return UnexpectedState;
    while (mapped->count > 4) {
        OuncehenCodePatch& patch = mapped->patches[mapped->count - 1];
        Result rc = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(rc))
            return rc;
        mapped->count--;
    }
    return 0;
}

Result removeEntryHooks(Service* ro, InstalledHooks* hooks) {
    if (!ro || !hooks)
        return UnexpectedState;
    if (hooks->count < 8 || hooks->count > 10)
        return UnexpectedState;
    while (hooks->count > 8) {
        OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
        Result rc = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(rc))
            return rc;
        hooks->count--;
    }
    return 0;
}

Result removeStagingHooks(Service* ro, InstalledHooks* hooks) {
    if (!ro || !hooks || hooks->count > 8)
        return UnexpectedState;
    while (hooks->count) {
        OuncehenCodePatch& patch = hooks->patches[hooks->count - 1];
        Result rc = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(rc))
            return rc;
        hooks->count--;
    }
    hooks->entry_may_be_visible = false;
    return 0;
}

Result installHooks(Service* ro, Handle fs_process, const FsPlan& plan,
                    u64 fs_text_base, u64 read_entry, u64 size_entry,
                    InstalledHooks* hooks) {
    if (!ro || fs_process == INVALID_HANDLE || !fs_text_base ||
        !read_entry || !size_entry || !hooks || hooks->count ||
        hooks->entry_may_be_visible)
        return UnexpectedState;

    Result rc = stageHook(ro, fs_process, fs_text_base,
                          read_entry, plan.romfs_hooks[0], hooks);
    if (R_SUCCEEDED(rc)) {
        rc = stageHook(ro, fs_process, fs_text_base,
                       size_entry, plan.romfs_hooks[1], hooks);
    }

    const u8 zero[16] = {};
    const FsCallableOriginal* callables[] = {
        &plan.callable_original_size, &plan.callable_original_read,
    };
    for (const FsCallableOriginal* callable : callables) {
        if (R_FAILED(rc))
            break;
        rc = installSpan(ro, fs_process, fs_text_base + callable->entry,
                         zero, callable->image, sizeof(callable->image),
                         true, hooks);
    }

    // The callable originals and resident must be visible before either
    // entry branch can send an FS worker into them.
    for (const FsRomFsHook& hook : plan.romfs_hooks) {
        if (R_FAILED(rc))
            break;
        rc = installSpan(ro, fs_process, fs_text_base + hook.target,
                         hook.original, hook.entryPatch,
                         sizeof(hook.original), false, hooks);
    }

    if (R_FAILED(rc)) {
        if (hooks->entry_may_be_visible) {
            if (hooks->count > 8) {
                const Result restore = removeEntryHooks(ro, hooks);
                return R_FAILED(restore) ? restore : rc;
            }
            // A failed entry request may still have reached the instruction
            // store. RO owns its patch record and restores it on close.
            return rc;
        }
        const Result restore = removeStagingHooks(ro, hooks);
        return R_FAILED(restore) ? restore : rc;
    }
    return 0;
}

} // namespace LayeredFs
