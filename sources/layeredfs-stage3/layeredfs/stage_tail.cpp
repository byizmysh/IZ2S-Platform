// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "stage_tail.hpp"

#include <cstring>

namespace LayeredFs {

namespace {

constexpr Result UnexpectedState = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr std::size_t PatchSize = 16;

} // namespace

Result removeStagedTail(Service* ro, StagedTail* staged) {
    if (!ro || !staged || staged->count > TailImageSize / PatchSize)
        return UnexpectedState;
    while (staged->count) {
        OuncehenCodePatch& patch = staged->patches[staged->count - 1];
        Result rc = ouncehenRemoveFsCodePatch(ro, &patch);
        if (R_FAILED(rc))
            return rc;
        staged->count--;
    }
    return 0;
}

Result stageTail(Service* ro, Handle fs_process, std::uint64_t address,
                 const std::uint8_t image[TailImageSize], StagedTail* staged) {
    if (!ro || fs_process == INVALID_HANDLE || !address ||
        !image || !staged || staged->count)
        return UnexpectedState;

    std::uint8_t observed[TailImageSize] = {};
    Result rc = ouncehenReadFsCode(ro, fs_process, address,
                                    observed, sizeof(observed));
    if (R_FAILED(rc))
        return rc;
    for (std::uint8_t byte : observed) {
        if (byte)
            return UnexpectedState;
    }

    const std::uint8_t zero[PatchSize] = {};
    for (std::size_t offset = 0; offset < TailImageSize; offset += PatchSize) {
        bool has_data = false;
        for (std::size_t index = 0; index < PatchSize; index++) {
            if (image[offset + index]) {
                has_data = true;
                break;
            }
        }
        if (!has_data)
            continue;

        OuncehenCodePatch& patch = staged->patches[staged->count];
        rc = ouncehenInstallFsStagingPatch(ro, fs_process,
                                            address + offset, zero,
                                            image + offset, PatchSize, &patch);
        if (R_FAILED(rc)) {
            // The instruction store may have succeeded before RO returned
            // an unmap or publication error. Recover any retained span.
            if (patch.active)
                ouncehenRemoveFsCodePatch(ro, &patch);
            break;
        }
        staged->count++;
    }
    if (R_SUCCEEDED(rc)) {
        rc = ouncehenReadFsCode(ro, fs_process, address,
                                 observed, sizeof(observed));
        if (R_SUCCEEDED(rc) && std::memcmp(observed, image, sizeof(observed)))
            rc = UnexpectedState;
    }
    if (R_FAILED(rc)) {
        const Result restore = removeStagedTail(ro, staged);
        return R_FAILED(restore) ? restore : rc;
    }
    return 0;
}

} // namespace LayeredFs
