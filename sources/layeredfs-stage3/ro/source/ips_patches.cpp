// SPDX-License-Identifier: GPL-2.0-only
#include "ips_patches.hpp"

#include <switch.h>
#include "../../common/ips_catalog.hpp"

namespace {

constexpr size_t NroHeaderSize = 0x80;
FsFileSystem g_patch_sd = {};
Handle g_patch_root = INVALID_HANDLE;

} // namespace

Result roAdoptPatchFilesystem(Handle root) {
    if (root == INVALID_HANDLE)
        return MAKERESULT(Module_Libnx, LibnxError_BadInput);
    if (g_patch_root != INVALID_HANDLE)
        return MAKERESULT(Module_Libnx, LibnxError_AlreadyInitialized);

    Service borrowed = {};
    serviceCreate(&borrowed, root);
    borrowed.own_handle = false;
    const Result result = serviceDispatch(&borrowed, 18,
        .out_num_objects = 1,
        .out_objects = &g_patch_sd.s);
    if (R_SUCCEEDED(result)) {
        g_patch_root = root;
    } else if (serviceIsActive(&g_patch_sd.s)) {
        fsFsClose(&g_patch_sd);
    }
    return result;
}

void roClosePatchFilesystem() {
    if (serviceIsActive(&g_patch_sd.s)) fsFsClose(&g_patch_sd);
    if (g_patch_root != INVALID_HANDLE) {
        svcCloseHandle(g_patch_root);
        g_patch_root = INVALID_HANDLE;
    }
}

Result roApplyNroPatches(const u8 build_id[32], u8* image, size_t size) {
    if (!serviceIsActive(&g_patch_sd.s)) return 0;

    return Kaihen::applyIpsCatalog(
        &g_patch_sd, "/kaihen/nro_patches", build_id,
        image, size, NroHeaderSize, 0);
}
