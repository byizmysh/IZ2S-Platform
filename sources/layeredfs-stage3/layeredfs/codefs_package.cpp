// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_package.hpp"

namespace LayeredFs {
namespace {

constexpr uint32_t Pfs0Magic = 0x30534650; // "PFS0"
constexpr uint64_t HeaderSize = 0x10;
constexpr uint64_t EntrySize = 0x18;

struct Pfs0Header {
    uint32_t magic;
    uint32_t file_count;
    uint32_t string_table_size;
    uint32_t reserved;
};
static_assert(sizeof(Pfs0Header) == HeaderSize);

struct Pfs0Entry {
    uint64_t data_offset;
    uint64_t size;
    uint32_t string_offset;
    uint32_t reserved;
};
static_assert(sizeof(Pfs0Entry) == EntrySize);

bool readExact(const CodeFsFileMethods& methods, void* file, uint64_t offset,
               void* output, uint64_t size) {
    uint64_t done = 0;
    while (done < size) {
        const CodeFsFileBuffer buffer = {
            static_cast<uint8_t*>(output) + done, size - done};
        uint64_t count = 0;
        if (methods.read(file, &count, static_cast<int64_t>(offset + done),
                         &buffer, static_cast<int64_t>(size - done), 0) ||
            !count || count > size - done)
            return false;
        done += count;
    }
    return true;
}

/// Reads one member's entry and name and checks that its bytes lie in the
/// package.
CodeFsPackageStatus readMember(const CodeFsFileMethods& methods, void* file,
                               const Pfs0Header& header, uint64_t data_start,
                               uint64_t file_size, uint32_t index,
                               CodeFsPackageFile* member) {
    Pfs0Entry entry = {};
    if (!readExact(methods, file, HeaderSize + index * EntrySize, &entry,
                   sizeof(entry)))
        return CodeFsPackageStatus::ReadFailed;
    if (entry.string_offset >= header.string_table_size)
        return CodeFsPackageStatus::Invalid;

    // The name ends at its terminator, within the string table and within
    // an FS name.
    uint64_t name_room = header.string_table_size - entry.string_offset;
    if (name_room > CodeFsNameCapacity) name_room = CodeFsNameCapacity;
    const uint64_t strings = HeaderSize + header.file_count * EntrySize;
    if (!readExact(methods, file, strings + entry.string_offset,
                   member->name, name_room))
        return CodeFsPackageStatus::ReadFailed;
    bool terminated = false;
    for (uint64_t position = 0; position < name_room; position++) {
        if (!member->name[position]) {
            terminated = true;
            break;
        }
    }
    if (!terminated) return CodeFsPackageStatus::Invalid;

    if (entry.data_offset > file_size - data_start ||
        entry.size > file_size - data_start - entry.data_offset)
        return CodeFsPackageStatus::Invalid;
    member->offset = data_start + entry.data_offset;
    member->size = entry.size;
    return CodeFsPackageStatus::Success;
}

} // namespace

CodeFsPackageStatus readCodeFsPackage(void* filesystem, const char* path,
                                      const CodeFsFileMethods& methods,
                                      CodeFsPackageFile* files,
                                      size_t capacity, size_t* count) {
    if (!filesystem || !path || !methods.open || !methods.read ||
        !methods.get_size || !methods.release || !files || !count)
        return CodeFsPackageStatus::Invalid;

    void* file = nullptr;
    CodeFsFileOutput output = {&file};
    if (methods.open(filesystem, &output, path, 1) || !file)
        return CodeFsPackageStatus::Absent;

    CodeFsPackageStatus status = CodeFsPackageStatus::Success;
    int64_t signed_size = 0;
    Pfs0Header header = {};
    if (methods.get_size(file, &signed_size) || signed_size < 0 ||
        !readExact(methods, file, 0, &header, sizeof(header))) {
        status = CodeFsPackageStatus::ReadFailed;
    } else if (header.magic != Pfs0Magic) {
        status = CodeFsPackageStatus::Invalid;
    } else if (header.file_count > capacity) {
        status = CodeFsPackageStatus::CapacityExceeded;
    }

    const uint64_t file_size = static_cast<uint64_t>(signed_size);
    const uint64_t data_start = HeaderSize +
        uint64_t(header.file_count) * EntrySize + header.string_table_size;
    if (status == CodeFsPackageStatus::Success && data_start > file_size)
        status = CodeFsPackageStatus::Invalid;
    for (uint32_t index = 0;
         status == CodeFsPackageStatus::Success && index < header.file_count;
         index++) {
        status = readMember(methods, file, header, data_start, file_size,
                            index, &files[index]);
    }
    methods.release(file);
    if (status == CodeFsPackageStatus::Success) *count = header.file_count;
    return status;
}

} // namespace LayeredFs
