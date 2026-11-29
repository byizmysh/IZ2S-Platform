// SPDX-License-Identifier: GPL-2.0-only
#include "codefs_directory_view.hpp"

namespace LayeredFs {
namespace {

constexpr uint32_t InvalidInput = 0x401;
constexpr uint32_t FilesMode = 2;
constexpr uint32_t OmitFileSize = 0x80000000u;

void writeEntry(CodeFsDirectoryEntry* output,
                const CodeFsViewEntry& file, uint32_t mode) {
    auto* bytes = reinterpret_cast<uint8_t*>(output);
    for (size_t index = 0; index < sizeof(*output); index++)
        bytes[index] = 0;
    for (size_t index = 0; index < CodeFsNameCapacity; index++) {
        output->name[index] = file.name[index];
        if (!file.name[index]) break;
    }
    output->type = 1;
    if (!(mode & OmitFileSize))
        output->file_size = static_cast<int64_t>(file.size);
}

} // namespace

uint32_t readCodeFsDirectoryView(const CodeFsViewEntry* entries,
                                 size_t entry_count, uint32_t* cursor,
                                 uint32_t mode, uint64_t* read_count,
                                 const CodeFsDirectoryBuffer* buffer) {
    if ((!entries && entry_count) || !cursor || !read_count || !buffer ||
        (!buffer->data && buffer->capacity)) return InvalidInput;

    const size_t capacity = buffer->capacity / sizeof(CodeFsDirectoryEntry);
    size_t written = 0;
    if (mode & FilesMode) {
        auto* rows = static_cast<CodeFsDirectoryEntry*>(buffer->data);
        while (written < capacity) {
            uint32_t index = __atomic_load_n(cursor, __ATOMIC_RELAXED);
            for (;;) {
                if (index >= entry_count) break;
                if (__atomic_compare_exchange_n(cursor, &index, index + 1,
                                                false, __ATOMIC_RELAXED,
                                                __ATOMIC_RELAXED)) break;
            }
            if (index >= entry_count) break;
            writeEntry(&rows[written++], entries[index], mode);
        }
    }
    *read_count = written;
    return 0;
}

uint32_t countCodeFsDirectoryView(size_t entry_count, uint32_t mode,
                                  uint64_t* count) {
    if (!count) return InvalidInput;
    *count = mode & FilesMode ? entry_count : 0;
    return 0;
}

} // namespace LayeredFs
