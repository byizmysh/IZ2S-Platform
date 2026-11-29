// SPDX-License-Identifier: GPL-2.0-only
#include "sd_tree_scan.hpp"

namespace LayeredFs {
namespace {

struct DirectoryFrame {
    void* object;
    size_t path_length;
};

bool copyRootPath(const char* source,
                  char (&destination)[SdTreePathCapacity], size_t* length) {
    if (!source || source[0] != '/') return false;

    size_t index = 0;
    while (index < SdTreePathCapacity && source[index]) {
        destination[index] = source[index];
        index++;
    }
    if (!index || index == SdTreePathCapacity) return false;
    if (index > 1 && destination[index - 1] == '/') return false;
    destination[index] = '\0';
    *length = index;
    return true;
}

SdTreeScanStatus appendEntryName(char (&path)[SdTreePathCapacity],
                                 size_t parent_length,
                                 const char (&name)[CodeFsNameCapacity],
                                 size_t* full_length) {
    if (!name[0]) return SdTreeScanStatus::InvalidEntry;
    if (parent_length >= SdTreePathCapacity - 1)
        return SdTreeScanStatus::PathTooLong;

    size_t name_length = 0;
    while (name_length < CodeFsNameCapacity && name[name_length]) {
        if (name[name_length] == '/' || name[name_length] == '\\')
            return SdTreeScanStatus::InvalidEntry;
        name_length++;
    }
    if (!name_length || name_length == CodeFsNameCapacity ||
        (name_length == 1 && name[0] == '.') ||
        (name_length == 2 && name[0] == '.' && name[1] == '.'))
        return SdTreeScanStatus::InvalidEntry;

    const size_t separator_length = parent_length == 1 ? 0 : 1;
    if (separator_length + name_length >=
        SdTreePathCapacity - parent_length)
        return SdTreeScanStatus::PathTooLong;

    size_t position = parent_length;
    if (separator_length) path[position++] = '/';
    for (size_t index = 0; index < name_length; index++) {
        path[position++] = name[index];
    }
    path[position] = '\0';
    *full_length = position;
    return SdTreeScanStatus::Success;
}

void releaseFrames(const CodeFsDirectoryMethods& methods,
                   DirectoryFrame* frames, size_t depth) {
    while (depth) {
        methods.release(frames[--depth].object);
    }
}

} // namespace

SdTreeScanResult scanSdTree(void* filesystem, const char* root_path,
                            const CodeFsDirectoryMethods& methods,
                            CodeFsDirectoryEntry* entry_scratch,
                            char (&path_scratch)[SdTreePathCapacity],
                            size_t entry_limit, SdTreeFileVisitor visitor,
                            void* visitor_context) {
    SdTreeScanResult result = {SdTreeScanStatus::InvalidInput, 0, 0, 0};
    if (!filesystem || !methods.open || !methods.read || !methods.release ||
        !entry_scratch || !visitor || !entry_limit)
        return result;

    size_t root_length = 0;
    if (!copyRootPath(root_path, path_scratch, &root_length)) return result;

    // Only frames below depth are read. Avoid a compiler-emitted memset in
    // the freestanding FS resident.
    DirectoryFrame frames[SdTreeMaximumDepth];
    size_t depth = 0;
    void* root = nullptr;
    CodeFsDirectoryOutput root_output = {&root};
    const uint32_t open_result = methods.open(filesystem, &root_output,
                                              path_scratch, 3);
    if (open_result || !root) {
        if (root) methods.release(root);
        result.status = SdTreeScanStatus::OpenFailed;
        result.fs_result = open_result;
        return result;
    }

    frames[depth++] = {root, root_length};
    result.status = SdTreeScanStatus::Success;
    const CodeFsDirectoryBuffer buffer = {entry_scratch,
                                          sizeof(*entry_scratch)};
    while (depth && result.status == SdTreeScanStatus::Success) {
        DirectoryFrame& frame = frames[depth - 1];
        path_scratch[frame.path_length] = '\0';

        uint64_t read_count = 0;
        const uint32_t read_result = methods.read(frame.object, &read_count,
                                                  &buffer);
        if (read_result) {
            result.status = SdTreeScanStatus::ReadFailed;
            result.fs_result = read_result;
            break;
        }
        if (!read_count) {
            methods.release(frame.object);
            depth--;
            continue;
        }
        if (read_count != 1 || (entry_scratch->type != 0 &&
                                entry_scratch->type != 1) ||
            (entry_scratch->type == 1 && entry_scratch->file_size < 0)) {
            result.status = SdTreeScanStatus::InvalidEntry;
            break;
        }
        if (result.file_count + result.directory_count == entry_limit) {
            result.status = SdTreeScanStatus::EntryLimitReached;
            break;
        }

        size_t child_length = 0;
        const SdTreeScanStatus path_status = appendEntryName(
            path_scratch, frame.path_length, entry_scratch->name,
            &child_length);
        if (path_status != SdTreeScanStatus::Success) {
            result.status = path_status;
            break;
        }
        if (entry_scratch->type == 1) {
            result.file_count++;
            const char* relative_path = root_length == 1
                                            ? path_scratch
                                            : path_scratch + root_length;
            if (!visitor(visitor_context, path_scratch, relative_path,
                         static_cast<uint64_t>(entry_scratch->file_size))) {
                result.status = SdTreeScanStatus::ConsumerRejected;
            }
            continue;
        }

        if (depth == SdTreeMaximumDepth) {
            result.status = SdTreeScanStatus::DepthExceeded;
            break;
        }

        void* child = nullptr;
        CodeFsDirectoryOutput child_output = {&child};
        const uint32_t child_result = methods.open(filesystem, &child_output,
                                                   path_scratch, 3);
        if (child_result || !child) {
            if (child) methods.release(child);
            result.status = SdTreeScanStatus::OpenFailed;
            result.fs_result = child_result;
            break;
        }
        result.directory_count++;
        frames[depth++] = {child, child_length};
    }

    releaseFrames(methods, frames, depth);
    return result;
}

} // namespace LayeredFs
