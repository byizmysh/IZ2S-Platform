/* SPDX-License-Identifier: ISC
 * Copyright 2026 OunceHEN contributors
 */
#pragma once

#include <switch/types.h>

enum {
    OuncehenRoProcessReadCodeCommand = 0x524f0016,
    OuncehenRoProcessPatchCodeCommand = 0x524f0018,
    OuncehenRoProcessUnpatchCodeCommand = 0x524f0019,
    OuncehenRoQueryFsMemoryCommand = 0x524f001a,
    OuncehenRoReadFsHeapCommand = 0x524f001b,
    OuncehenRoReplaceFsHeapCommand = 0x524f001c,
    OuncehenRoMapFsCodeCommand = 0x524f001d,
    OuncehenRoUnmapFsCodeCommand = 0x524f001e,
    OuncehenRoReplaceFsMutableCommand = 0x524f001f,
    OuncehenRoSetFsTextPermissionCommand = 0x524f0020,
    OuncehenRoPublishFsContextCommand = 0x524f0021,
};

typedef struct {
    u64 process_id;
    u64 address;
    u64 size;
    u64 reserved; // OuncehenCodePatchFlag_* for patch requests only.
} OuncehenCodePatchRange;

typedef enum {
    OuncehenCodePatchFlag_RetainOnClose = 1,
} OuncehenCodePatchFlag;

typedef struct {
    OuncehenCodePatchRange range;
    u8 expected[16];
    u8 replacement[16];
} OuncehenCodePatchRequest;

// ProcessPatchCode uses a one-byte output buffer. RO writes 1 if it retained
// a patch record, including when the instruction store succeeded but later
// cache publication or alias cleanup returned an error.

typedef struct {
    u64 process_id;
    u64 source;
    u64 destination;
    u64 size;
} OuncehenFsCodeMapping;

typedef struct {
    u64 process_id;
    u64 address;
    u64 size;
    u64 permission;
} OuncehenFsTextPermission;

typedef struct {
    u64 process_id;
    u64 address;
    u64 expected;
    u64 replacement;
} OuncehenFsContextPublication;

