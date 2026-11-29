// SPDX-License-Identifier: GPL-2.0-only
#include "layeredfs_trigger.hpp"

namespace {

constexpr Result NotFound = MAKERESULT(Module_Libnx, LibnxError_NotFound);
constexpr Result InvalidInput = MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr NcmStorageId StorageIds[] = {
    NcmStorageId_BuiltInUser,
    NcmStorageId_SdCard,
    NcmStorageId_GameCard,
};
constexpr s32 MaxApplications = 128;
constexpr s32 MaxContentRecords = 16;

Result openDatabase(Service* ncm, NcmStorageId storage_id,
                    NcmContentMetaDatabase* database) {
    const u8 id = static_cast<u8>(storage_id);
    return serviceDispatchIn(ncm, 5, id,
        .out_num_objects = 1,
        .out_objects = &database->s);
}

Result openStorage(Service* ncm, NcmStorageId storage_id,
                   NcmContentStorage* storage) {
    const u8 id = static_cast<u8>(storage_id);
    return serviceDispatchIn(ncm, 4, id,
        .out_num_objects = 1,
        .out_objects = &storage->s);
}

Result openRomfs(Handle root_handle, const char* path, u8 attributes,
                 FsStorage* output) {
    Service root = {};
    serviceCreate(&root, root_handle);
    root.own_handle = false;
    const struct {
        u8 attributes;
        u8 padding[3];
        u32 filesystem_type;
    } input = {attributes, {}, 1};
    // FS command 206 on the already initialized root. This is the same
    // read-only content-open route used by the live RomFS probe.
    return serviceDispatchIn(&root, 206, input,
        .buffer_attrs = {SfBufferAttr_HipcPointer | SfBufferAttr_In},
        .buffers = {{path, FS_MAX_PATH}},
        .out_num_objects = 1,
        .out_objects = &output->s);
}

} // namespace

LayeredFsTrigger::LayeredFsTrigger(Handle filesystem_root)
    : filesystem_root_(filesystem_root) {}

Result LayeredFsTrigger::select(Handle ncm_session, u64 application_id) {
    if (ncm_session == INVALID_HANDLE ||
        filesystem_root_ == INVALID_HANDLE) return InvalidInput;

    Service ncm = {};
    serviceCreate(&ncm, ncm_session);
    ncm.own_handle = false;
    selected_ = false;
    size_ = 0;
    __builtin_memset(signature_, 0, sizeof(signature_));

    for (NcmStorageId storage_id : StorageIds) {
        NcmContentMetaDatabase database = {};
        if (R_FAILED(openDatabase(&ncm, storage_id, &database))) continue;

        // An installed update replaces the application's Program RomFS.
        // Query its Patch record first so the prepared view uses the same
        // storage that FS opens for the running game.
        NcmApplicationContentMetaKey keys[MaxApplications + 1] = {};
        s32 first = 0;
        if (application_id && application_id <= UINT64_MAX - 0x800) {
            NcmContentMetaKey patch_key = {};
            if (R_SUCCEEDED(ncmContentMetaDatabaseGetLatestContentMetaKey(
                    &database, &patch_key, application_id + 0x800)) &&
                patch_key.type == NcmContentMetaType_Patch) {
                keys[0].application_id = application_id;
                keys[0].key = patch_key;
                first = 1;
            }
        }
        s32 total = 0;
        s32 written = 0;
        const Result list_result = ncmContentMetaDatabaseListApplication(
            &database, &total, &written, keys + first, MaxApplications,
            NcmContentMetaType_Application);
        if (R_FAILED(list_result)) {
            ncmContentMetaDatabaseClose(&database);
            continue;
        }
        if (written < 0 || written > MaxApplications) {
            ncmContentMetaDatabaseClose(&database);
            return InvalidInput;
        }

        NcmContentStorage storage = {};
        if (R_FAILED(openStorage(&ncm, storage_id, &storage))) {
            ncmContentMetaDatabaseClose(&database);
            continue;
        }
        for (s32 index = 0; index < written + first; index++) {
            if (keys[index].key.type != NcmContentMetaType_Application &&
                keys[index].key.type != NcmContentMetaType_Patch)
                continue;
            if (application_id &&
                keys[index].application_id != application_id)
                continue;

            NcmContentInfo infos[MaxContentRecords] = {};
            s32 info_count = 0;
            const Result info_result = ncmContentMetaDatabaseListContentInfo(
                &database, &info_count, infos, MaxContentRecords,
                &keys[index].key, 0);
            if (R_FAILED(info_result) || info_count < 0 ||
                info_count > MaxContentRecords) continue;

            for (s32 content = 0; content < info_count; content++) {
                if (infos[content].content_type != NcmContentType_Program ||
                    infos[content].id_offset != 0) continue;

                char candidate[FS_MAX_PATH] = {};
                Result rc = ncmContentStorageGetPath(
                    &storage, candidate, sizeof(candidate),
                    &infos[content].content_id);
                if (R_FAILED(rc)) continue;
                FsStorage romfs = {};
                rc = openRomfs(filesystem_root_, candidate,
                               infos[content].attr & 15, &romfs);
                if (R_FAILED(rc)) continue;
                s64 size = 0;
                rc = fsStorageGetSize(&romfs, &size);
                u8 signature[sizeof(signature_)] = {};
                if (R_SUCCEEDED(rc) &&
                    size >= static_cast<s64>(sizeof(signature))) {
                    rc = fsStorageRead(&romfs, 0, signature,
                                       sizeof(signature));
                }
                fsStorageClose(&romfs);
                if (R_FAILED(rc) ||
                    size < static_cast<s64>(sizeof(signature))) continue;

                __builtin_memcpy(content_path_, candidate, sizeof(candidate));
                attributes_ = infos[content].attr & 15;
                size_ = static_cast<u64>(size);
                __builtin_memcpy(signature_, signature, sizeof(signature_));
                selected_ = true;
                ncmContentStorageClose(&storage);
                ncmContentMetaDatabaseClose(&database);
                return 0;
            }
        }
        ncmContentStorageClose(&storage);
        ncmContentMetaDatabaseClose(&database);
    }
    return NotFound;
}

Result LayeredFsTrigger::open(FsStorage* output) const {
    if (!selected_ || !output || serviceIsActive(&output->s))
        return InvalidInput;
    Result result = openRomfs(filesystem_root_, content_path_,
                              attributes_, output);
    if (R_FAILED(result)) return result;

    s64 size = 0;
    result = fsStorageGetSize(output, &size);
    u8 signature[sizeof(signature_)] = {};
    if (R_SUCCEEDED(result) && size == static_cast<s64>(size_))
        result = fsStorageRead(output, 0, signature, sizeof(signature));
    if (R_SUCCEEDED(result) &&
        (size != static_cast<s64>(size_) ||
         __builtin_memcmp(signature, signature_, sizeof(signature_))))
        result = InvalidInput;
    if (R_FAILED(result)) fsStorageClose(output);
    return result;
}

Result LayeredFsTrigger::pulse() {
    if (!selected_ || filesystem_root_ == INVALID_HANDLE) return InvalidInput;
    FsStorage romfs = {};
    Result result = openRomfs(filesystem_root_, content_path_, attributes_,
                              &romfs);
    if (R_FAILED(result)) return result;
    s64 size = 0;
    result = fsStorageGetSize(&romfs, &size);
    u8 signature[sizeof(signature_)] = {};
    if (R_SUCCEEDED(result) && size == static_cast<s64>(size_)) {
        result = fsStorageRead(&romfs, 0, signature, sizeof(signature));
    }
    fsStorageClose(&romfs);
    if (R_FAILED(result)) return result;
    return size == static_cast<s64>(size_) &&
                   __builtin_memcmp(signature, signature_, sizeof(signature_)) == 0
               ? 0 : InvalidInput;
}

bool LayeredFsTrigger::identity(u64* size, u8 signature[32]) const {
    if (!selected_ || !size || !signature) return false;
    *size = size_;
    __builtin_memcpy(signature, signature_, sizeof(signature_));
    return true;
}
