// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "romfs_path.h"

#include <stdbool.h>

// This parser also runs in the FS mapped resident, which has no libc.
static size_t pathLength(const char* text) {
    size_t length = 0;
    while (text[length])
        length++;
    return length;
}

static const char* pathSeparator(const char* text) {
    while (*text && *text != '/')
        text++;
    return *text ? text : NULL;
}

static bool equalBytes(const void* left, const void* right, size_t size) {
    const uint8_t* a = left;
    const uint8_t* b = right;
    for (size_t index = 0; index < size; index++) {
        if (a[index] != b[index])
            return false;
    }
    return true;
}

static void copyBytes(void* destination, const void* source, size_t size) {
    uint8_t* output = destination;
    const uint8_t* input = source;
    for (size_t index = 0; index < size; index++)
        output[index] = input[index];
}

enum { NoEntry = 0xffffffffu, InvalidRomfs = -1, NotFound = -2 };

typedef struct {
    uint64_t header_size;
    uint64_t directory_hash_offset;
    uint64_t directory_hash_size;
    uint64_t directory_offset;
    uint64_t directory_size;
    uint64_t file_hash_offset;
    uint64_t file_hash_size;
    uint64_t file_offset;
    uint64_t file_size;
    uint64_t data_offset;
} RomfsHeader;

typedef struct {
    uint32_t parent;
    uint32_t sibling;
    uint32_t child_directory;
    uint32_t child_file;
    uint32_t next_hash;
    uint32_t name_length;
} RomfsDirectory;

typedef struct {
    uint32_t parent;
    uint32_t sibling;
    uint64_t data_offset;
    uint64_t data_size;
    uint32_t next_hash;
    uint32_t name_length;
} RomfsFile;

_Static_assert(sizeof(RomfsHeader) == 0x50, "RomFS header layout");
_Static_assert(sizeof(RomfsLayout) == 0x48, "RomFS layout projection");
_Static_assert(sizeof(RomfsDirectory) == 0x18, "RomFS directory layout");
_Static_assert(sizeof(RomfsFile) == 0x20, "RomFS file layout");

static bool inRange(const RomfsReader* reader, uint64_t offset,
                    uint64_t size) {
    return offset <= reader->size && size <= reader->size - offset;
}

static uint32_t pathHash(uint32_t parent, const char* name, size_t length) {
    uint32_t hash = parent ^ 123456789u;
    for (size_t index = 0; index < length; index++) {
        hash = (hash >> 5) | (hash << 27);
        hash ^= (uint8_t)name[index];
    }
    return hash;
}

static int readEntry(const RomfsReader* reader, uint64_t table_offset,
                     uint64_t table_size, uint32_t entry_offset,
                     void* output, size_t fixed_size) {
    if (!inRange(reader, table_offset, table_size) ||
        entry_offset > table_size || fixed_size > table_size - entry_offset)
        return InvalidRomfs;
    return reader->read(reader->context, table_offset + entry_offset,
                        output, fixed_size);
}

// Some patch-content storages reject reads of their directory-hash range
// while still serving the directory table. The child/sibling links are
// sufficient for a checked directory lookup in that case.
static int findDirectoryBySibling(const RomfsReader* reader,
                                  const RomfsHeader* header,
                                  uint32_t parent_offset,
                                  const char* component,
                                  size_t component_size,
                                  uint32_t* found_offset) {
    RomfsDirectory parent = {0};
    int result = readEntry(reader, header->directory_offset,
                           header->directory_size, parent_offset, &parent,
                           sizeof(parent));
    if (result)
        return result;

    uint32_t cursor = parent.child_directory;
    const uint64_t max_entries =
        header->directory_size / sizeof(RomfsDirectory);
    for (uint64_t visited = 0;
         cursor != NoEntry && visited < max_entries; visited++) {
        RomfsDirectory child = {0};
        result = readEntry(reader, header->directory_offset,
                           header->directory_size, cursor, &child,
                           sizeof(child));
        if (result)
            return result;
        if (cursor > header->directory_size ||
            sizeof(child) > header->directory_size - cursor ||
            child.name_length > header->directory_size - cursor -
                                sizeof(child) ||
            child.name_length > 240)
            return InvalidRomfs;
        if (child.parent == parent_offset &&
            child.name_length == component_size) {
            char name[240];
            result = reader->read(reader->context,
                header->directory_offset + cursor + sizeof(child),
                name, child.name_length);
            if (result)
                return result;
            if (equalBytes(name, component, component_size)) {
                *found_offset = cursor;
                return 0;
            }
        }
        cursor = child.sibling;
    }
    return cursor == NoEntry ? NotFound : InvalidRomfs;
}

static int findChild(const RomfsReader* reader, const RomfsHeader* header,
                     uint32_t parent_offset, const char* component,
                     size_t component_size, bool want_file,
                     uint32_t* found_offset, RomfsFile* found_file) {
    const uint64_t hash_offset = want_file ? header->file_hash_offset
                                           : header->directory_hash_offset;
    const uint64_t hash_size = want_file ? header->file_hash_size
                                         : header->directory_hash_size;
    if (hash_size < sizeof(uint32_t) || hash_size % sizeof(uint32_t) ||
        !inRange(reader, hash_offset, hash_size))
        return InvalidRomfs;
    const uint32_t bucket = pathHash(parent_offset, component,
        component_size) % (hash_size / sizeof(uint32_t));
    uint32_t cursor = NoEntry;
    int result = reader->read(reader->context,
        hash_offset + (uint64_t)bucket * sizeof(uint32_t), &cursor,
        sizeof(cursor));
    if (result && !want_file)
        return findDirectoryBySibling(reader, header, parent_offset,
                                      component, component_size,
                                      found_offset);
    if (result)
        return result;
    const uint64_t table_offset = want_file ? header->file_offset
                                            : header->directory_offset;
    const uint64_t table_size = want_file ? header->file_size
                                          : header->directory_size;
    const size_t fixed_size = want_file ? sizeof(RomfsFile)
                                        : sizeof(RomfsDirectory);
    const uint64_t max_entries = table_size / fixed_size;
    for (uint64_t visited = 0;
         cursor != NoEntry && visited < max_entries; visited++) {
        RomfsFile file = {0};
        RomfsDirectory directory = {0};
        void* entry = want_file ? (void*)&file : (void*)&directory;
        result = readEntry(reader, table_offset, table_size, cursor,
                           entry, fixed_size);
        if (result)
            return result;
        const uint32_t entry_parent = want_file ? file.parent : directory.parent;
        const uint32_t next_hash = want_file ? file.next_hash
                                             : directory.next_hash;
        const uint32_t name_length = want_file ? file.name_length
                                               : directory.name_length;
        if (cursor > table_size || fixed_size > table_size - cursor ||
            name_length > table_size - cursor - fixed_size)
            return InvalidRomfs;
        if (entry_parent == parent_offset && name_length == component_size) {
            char name[240];
            if (name_length > sizeof(name))
                return InvalidRomfs;
            result = reader->read(reader->context,
                table_offset + cursor + fixed_size, name, name_length);
            if (result)
                return result;
            if (equalBytes(name, component, component_size)) {
                *found_offset = cursor;
                if (want_file)
                    *found_file = file;
                return 0;
            }
        }
        cursor = next_hash;
    }
    return cursor == NoEntry ? NotFound : InvalidRomfs;
}

int romfsReadLayout(const RomfsReader* reader, RomfsLayout* layout) {
    if (!reader || !reader->read || !layout ||
        !inRange(reader, 0, sizeof(RomfsHeader)))
        return InvalidRomfs;
    RomfsHeader header = {0};
    const int result = reader->read(reader->context, 0, &header,
                                    sizeof(header));
    if (result)
        return result;
    if (header.header_size != sizeof(header) ||
        !inRange(reader, header.directory_hash_offset,
                 header.directory_hash_size) ||
        !inRange(reader, header.directory_offset, header.directory_size) ||
        !inRange(reader, header.file_hash_offset, header.file_hash_size) ||
        !inRange(reader, header.file_offset, header.file_size) ||
        header.data_offset > reader->size)
        return InvalidRomfs;
    copyBytes(layout, (const uint8_t*)&header + sizeof(header.header_size),
              sizeof(*layout));
    return 0;
}

int romfsLocateDirectory(const RomfsReader* reader, const char* path,
                         RomfsDirectoryLocation* location) {
    if (!path || path[0] != '/' || !location)
        return InvalidRomfs;
    RomfsLayout layout = {0};
    int result = romfsReadLayout(reader, &layout);
    if (result)
        return result;
    RomfsHeader header = {0};
    header.directory_offset = layout.directory_offset;
    header.directory_size = layout.directory_size;
    header.directory_hash_offset = layout.directory_hash_offset;
    header.directory_hash_size = layout.directory_hash_size;
    header.file_offset = layout.file_offset;
    header.file_size = layout.file_size;
    header.file_hash_offset = layout.file_hash_offset;
    header.file_hash_size = layout.file_hash_size;

    uint32_t directory = 0;
    const char* component = path + 1;
    while (*component) {
        const char* separator = pathSeparator(component);
        const size_t length = separator ? (size_t)(separator - component)
                                        : pathLength(component);
        if (!length || length >= 240)
            return InvalidRomfs;
        uint32_t child = 0;
        RomfsFile unused = {0};
        result = findChild(reader, &header, directory, component, length,
                           false, &child, &unused);
        if (result)
            return result;
        directory = child;
        if (!separator)
            break;
        component = separator + 1;
    }

    RomfsDirectory entry = {0};
    result = readEntry(reader, layout.directory_offset,
                       layout.directory_size, directory, &entry,
                       sizeof(entry));
    if (result)
        return result;
    location->entry_offset = directory;
    location->child_directory = entry.child_directory;
    location->child_file = entry.child_file;
    location->metadata_offset = layout.directory_offset + directory;
    return 0;
}

int romfsLocateFile(const RomfsReader* reader, const char* path,
                    RomfsFileLocation* location) {
    if (!reader || !reader->read || !path || path[0] != '/' ||
        !location ||
        !inRange(reader, 0, sizeof(RomfsHeader)))
        return InvalidRomfs;
    RomfsHeader header = {0};
    int result = reader->read(reader->context, 0, &header, sizeof(header));
    if (result)
        return result;
    if (header.header_size != sizeof(header) ||
        !inRange(reader, header.directory_hash_offset,
                 header.directory_hash_size) ||
        !inRange(reader, header.file_hash_offset, header.file_hash_size) ||
        !inRange(reader, header.directory_offset, header.directory_size) ||
        !inRange(reader, header.file_offset, header.file_size))
        return InvalidRomfs;

    uint32_t directory = 0;
    const char* component = path + 1;
    while (*component) {
        const char* separator = pathSeparator(component);
        const size_t length = separator ? (size_t)(separator - component)
                                        : pathLength(component);
        if (!length || length >= 240)
            return InvalidRomfs;
        uint32_t entry_offset = 0;
        RomfsFile file = {0};
        result = findChild(reader, &header, directory, component, length,
                           !separator, &entry_offset, &file);
        if (result)
            return result;
        if (!separator) {
            if (file.data_offset > UINT64_MAX - header.data_offset)
                return InvalidRomfs;
            const uint64_t offset = header.data_offset + file.data_offset;
            if (!inRange(reader, offset, file.data_size))
                return InvalidRomfs;
            const uint64_t metadata_offset =
                header.file_offset + entry_offset +
                offsetof(RomfsFile, data_offset);
            if (!inRange(reader, metadata_offset, 2 * sizeof(uint64_t)))
                return InvalidRomfs;
            location->data_offset = offset;
            location->data_size = file.data_size;
            location->data_region_offset = header.data_offset;
            location->metadata_offset = metadata_offset;
            return 0;
        }
        directory = entry_offset;
        component = separator + 1;
    }
    return InvalidRomfs;
}

int romfsResolvePath(const RomfsReader* reader, const char* path,
                     uint64_t* file_offset, uint64_t* file_size) {
    if (!file_offset || !file_size)
        return InvalidRomfs;
    RomfsFileLocation location = {0};
    const int result = romfsLocateFile(reader, path, &location);
    if (!result) {
        *file_offset = location.data_offset;
        *file_size = location.data_size;
    }
    return result;
}
