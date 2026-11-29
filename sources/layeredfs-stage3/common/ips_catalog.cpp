// SPDX-License-Identifier: GPL-2.0-only
#include "ips_catalog.hpp"

#include <cstring>
#include "ips_patch.hpp"

namespace Kaihen {
namespace {

constexpr Result InvalidPatch =
    MAKERESULT(Module_Libnx, LibnxError_BadInput);
constexpr Result MissingPath = MAKERESULT(2, 1);

bool appendPath(char (&path)[FS_MAX_PATH], size_t prefix,
                const char* component) {
    size_t length = 0;
    while (length < FS_MAX_PATH && component[length]) length++;
    if (length == FS_MAX_PATH || prefix + 1 + length >= FS_MAX_PATH)
        return false;
    path[prefix] = '/';
    std::memcpy(path + prefix + 1, component, length + 1);
    return true;
}

bool readPatch(void* context, uint64_t offset, void* output,
               size_t size) {
    if (offset > INT64_MAX || size > INT64_MAX - offset)
        return false;
    u64 received = 0;
    return R_SUCCEEDED(fsFileRead(static_cast<FsFile*>(context),
                                  static_cast<s64>(offset), output, size,
                                  FsReadOption_None, &received)) &&
           received == size;
}

Result applyFile(FsFileSystem* sd, const char* path,
                 u8* image, size_t image_size,
                 size_t protected_size, size_t image_offset) {
    FsFile file = {};
    Result result = fsFsOpenFile(sd, path, FsOpenMode_Read, &file);
    if (R_FAILED(result)) return result;

    s64 file_size = 0;
    result = fsFileGetSize(&file, &file_size);
    if (R_SUCCEEDED(result)) {
        if (file_size < 8) {
            result = InvalidPatch;
        } else {
            const IpsReader reader = {&file, readPatch,
                                      static_cast<u64>(file_size)};
            const IpsResult patch_result = applyIpsPatch(
                reader, image, image_size, protected_size, image_offset);
            if (patch_result != IpsResult::Success)
                result = InvalidPatch;
        }
    }
    fsFileClose(&file);
    return result;
}

Result applyPatchset(FsFileSystem* sd, char (&path)[FS_MAX_PATH],
                     size_t prefix, const u8 build_id[32],
                     u8* image, size_t image_size,
                     size_t protected_size, size_t image_offset) {
    FsDir directory = {};
    Result result = fsFsOpenDirectory(sd, path, FsDirOpenMode_ReadFiles,
                                      &directory);
    if (R_FAILED(result)) return result == MissingPath ? 0 : result;

    for (;;) {
        FsDirectoryEntry entry = {};
        s64 count = 0;
        result = fsDirRead(&directory, &count, 1, &entry);
        if (R_FAILED(result) || !count) break;
        if (!ipsNameMatchesBuildId(entry.name, build_id)) continue;
        if (!appendPath(path, prefix, entry.name)) {
            result = InvalidPatch;
            break;
        }
        result = applyFile(sd, path, image, image_size,
                           protected_size, image_offset);
        path[prefix] = '\0';
        if (R_FAILED(result)) break;
    }
    fsDirClose(&directory);
    return result;
}

} // namespace

Result applyIpsCatalog(FsFileSystem* sd, const char* directory,
                       const u8 build_id[32], u8* image,
                       size_t image_size, size_t protected_size,
                       size_t image_offset) {
    if (!sd || !directory || !build_id || !image)
        return InvalidPatch;
    char path[FS_MAX_PATH] = {};
    size_t root_length = 0;
    while (root_length < sizeof(path) && directory[root_length])
        root_length++;
    if (!root_length || root_length >= sizeof(path)) return InvalidPatch;
    std::memcpy(path, directory, root_length + 1);

    FsDir patchsets = {};
    Result result = fsFsOpenDirectory(sd, path,
                                      FsDirOpenMode_ReadDirs, &patchsets);
    if (R_FAILED(result)) return result == MissingPath ? 0 : result;

    for (;;) {
        FsDirectoryEntry entry = {};
        s64 count = 0;
        result = fsDirRead(&patchsets, &count, 1, &entry);
        if (R_FAILED(result) || !count) break;
        if (!appendPath(path, root_length, entry.name)) {
            result = InvalidPatch;
            break;
        }
        const size_t patchset_length = std::strlen(path);
        result = applyPatchset(sd, path, patchset_length, build_id,
                               image, image_size, protected_size,
                               image_offset);
        path[root_length] = '\0';
        if (R_FAILED(result)) break;
    }
    fsDirClose(&patchsets);
    return result;
}

} // namespace Kaihen
