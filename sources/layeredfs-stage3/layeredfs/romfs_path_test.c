// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#include "romfs_path.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { ImageSize = 0x200, None = 0xffffffffu };
static uint8_t image[ImageSize];

static void write32(size_t offset, uint32_t value) {
    memcpy(image + offset, &value, sizeof(value));
}

static void write64(size_t offset, uint64_t value) {
    memcpy(image + offset, &value, sizeof(value));
}

static void directory(size_t offset, uint32_t parent, uint32_t sibling,
                      uint32_t child_directory, uint32_t child_file,
                      const char* name) {
    write32(offset, parent);
    write32(offset + 4, sibling);
    write32(offset + 8, child_directory);
    write32(offset + 12, child_file);
    write32(offset + 16, None);
    write32(offset + 20, (uint32_t)strlen(name));
    memcpy(image + offset + 24, name, strlen(name));
}

static void file(size_t offset, uint32_t parent, uint32_t sibling,
                 uint64_t data_offset, uint64_t data_size,
                 const char* name) {
    write32(offset, parent);
    write32(offset + 4, sibling);
    write64(offset + 8, data_offset);
    write64(offset + 16, data_size);
    write32(offset + 24, None);
    write32(offset + 28, (uint32_t)strlen(name));
    memcpy(image + offset + 32, name, strlen(name));
}

static int readImage(void* context, uint64_t offset, void* output,
                     size_t length) {
    const uint8_t* bytes = context;
    if (offset > ImageSize || length > ImageSize - offset)
        return 9;
    memcpy(output, bytes + offset, length);
    return 0;
}

static int readFailure(void* context, uint64_t offset, void* output,
                       size_t length) {
    (void)context;
    (void)offset;
    (void)output;
    (void)length;
    return 9;
}

static int readWithoutDirectoryHash(void* context, uint64_t offset,
                                    void* output, size_t length) {
    if (offset >= 0x50 && offset < 0x5c)
        return 9;
    return readImage(context, offset, output, length);
}

int main(void) {
    write64(0, 0x50);
    write64(8, 0x50);
    write64(16, 0x0c);
    write64(24, 0x80);
    write64(32, 0x80);
    write64(40, 0x68);
    write64(48, 0x0c);
    write64(56, 0x100);
    write64(64, 0x80);
    write64(72, 0x180);
    for (size_t offset = 0x50; offset < 0x74; offset += 4)
        write32(offset, None);
    write32(0x50, 0x18); // /other
    write32(0x54, 0x38); // /data
    write32(0x68, 0);    // /data/skip -> /data/test
    directory(0x80, 0, None, 0x18, None, "");
    directory(0x98, 0, 0x38, None, None, "other");
    directory(0xb8, 0, None, None, 0, "data");
    file(0x100, 0x38, 0x28, 0, 4, "skip");
    file(0x128, 0x38, None, 4, 4, "test");
    write32(0x100 + 24, 0x28);
    memcpy(image + 0x184, "OLD!", 4);

    RomfsReader reader = {image, ImageSize, readImage};
    uint64_t offset = 0;
    uint64_t size = 0;
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == 0);
    assert(offset == 0x184 && size == 4);
    RomfsFileLocation location = {0};
    assert(romfsLocateFile(&reader, "/data/test", &location) == 0);
    assert(location.data_offset == 0x184 && location.data_size == 4);
    assert(location.data_region_offset == 0x180);
    assert(location.metadata_offset == 0x130);
    RomfsLayout layout = {0};
    assert(romfsReadLayout(&reader, &layout) == 0);
    assert(layout.directory_offset == 0x80);
    assert(layout.file_offset == 0x100);
    RomfsDirectoryLocation parent = {0};
    assert(romfsLocateDirectory(&reader, "/data", &parent) == 0);
    assert(parent.entry_offset == 0x38 && parent.child_file == 0);
    assert(parent.metadata_offset == 0xb8);
    assert(romfsLocateDirectory(&reader, "/", &parent) == 0);
    assert(parent.entry_offset == 0 && parent.child_directory == 0x18);
    assert(romfsResolvePath(&reader, "/data/missing", &offset, &size) == -2);
    assert(romfsResolvePath(&reader, "/data/../test", &offset, &size) == -2);

    reader.read = readWithoutDirectoryHash;
    assert(romfsLocateDirectory(&reader, "/data", &parent) == 0);
    assert(parent.entry_offset == 0x38);
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == 0);
    assert(offset == 0x184 && size == 4);
    assert(romfsLocateDirectory(&reader, "/missing", &parent) == -2);
    reader.read = readImage;

    write32(0x100 + 24, 0); // A hash-chain cycle must terminate.
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == -1);
    write32(0x100 + 24, 0x28);
    write64(0x128 + 8, ImageSize); // Data outside the image is rejected.
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == -1);
    write64(0x128 + 8, 4);
    write64(0, 0x40); // Unknown header layout is rejected.
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == -1);
    write64(0, 0x50);
    reader.read = readFailure;
    assert(romfsResolvePath(&reader, "/data/test", &offset, &size) == 9);

    puts("RomFS native path walker: OK");
    return 0;
}
