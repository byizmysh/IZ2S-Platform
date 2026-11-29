// SPDX-License-Identifier: ISC
// Copyright 2026 OunceHEN contributors
#pragma once

#include <stddef.h>
#include <stdint.h>

typedef int (*RomfsRead)(void* context, uint64_t offset, void* output,
                         size_t size);

typedef struct {
    void* context;
    uint64_t size;
    RomfsRead read;
} RomfsReader;

typedef struct {
    uint64_t directory_hash_offset;
    uint64_t directory_hash_size;
    uint64_t directory_offset;
    uint64_t directory_size;
    uint64_t file_hash_offset;
    uint64_t file_hash_size;
    uint64_t file_offset;
    uint64_t file_size;
    uint64_t data_offset;
} RomfsLayout;

int romfsReadLayout(const RomfsReader* reader, RomfsLayout* layout);

typedef struct {
    uint32_t entry_offset;
    uint32_t child_directory;
    uint32_t child_file;
    uint64_t metadata_offset;
} RomfsDirectoryLocation;

// A trailing slash is accepted. The root directory is "/".
int romfsLocateDirectory(const RomfsReader* reader, const char* path,
                         RomfsDirectoryLocation* location);

typedef struct {
    uint64_t data_offset;
    uint64_t data_size;
    uint64_t data_region_offset;
    uint64_t metadata_offset;
} RomfsFileLocation;

// metadata_offset points to the data_offset and data_size pair in the file
// table. data_offset is absolute in the storage, while the on-disk field is
// relative to data_region_offset.
int romfsLocateFile(const RomfsReader* reader, const char* path,
                    RomfsFileLocation* location);

// Returns zero on success, a positive reader error, -1 for malformed
// RomFS metadata, or -2 when the path does not name an existing file.
int romfsResolvePath(const RomfsReader* reader, const char* path,
                     uint64_t* file_offset, uint64_t* file_size);
