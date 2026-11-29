// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_view_prep.hpp"

namespace {

constexpr Result InvalidInput =
    MAKERESULT(Module_Libnx, LibnxError_BadInput);

} // namespace

Result planLayeredFsRomfs(FsStorage* base, LayeredFsPreparedRomfs* output) {
    if (!base || !serviceIsActive(&base->s) || !output) return InvalidInput;

    *output = {};
    s64 size = 0;
    Result result = fsStorageGetSize(base, &size);
    if (R_FAILED(result)) return result;
    if (size < static_cast<s64>(sizeof(output->signature)))
        return InvalidInput;
    result = fsStorageRead(base, 0, output->signature,
                           sizeof(output->signature));
    if (R_FAILED(result)) return result;
    output->original_size = static_cast<u64>(size);
    return 0;
}
