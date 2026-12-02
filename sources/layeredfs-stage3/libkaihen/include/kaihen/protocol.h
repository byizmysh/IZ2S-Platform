/* SPDX-License-Identifier: ISC
 * Copyright 2026 kaiHEN contributors
 *
 * The kaiHEN commands that Switch 2 homebrew can use, and their data.
 * kaihen.h has the client functions. This file needs only the libnx
 * types, so the RO and HEN servers and their host tests can include it.
 */
#pragma once

#include <switch/types.h>

/// The version of HEN's protocol, in HenStatus::protocol_version.
#define HEN_PROTOCOL_VERSION 14

#define HEN_PLUGIN_NAME_SIZE 64
#define HEN_MAX_PLUGINS 16

/// Private request on the plugin's control session to create a client session.
#define HEN_PLUGIN_CONTROL_CREATE_SESSION 0

/// What RO and HEN answer for a command ID they do not have, as Horizon's
/// CMIF services do: sf (module 10), UnknownCommandId (221). A client can
/// test for it to detect a command that an older RO or HEN lacks; releases up
/// to 20261129 answered such a command with libnx's BadInput.
#define KAIHEN_RESULT_UNKNOWN_COMMAND 0x1ba0a

/// What KaihenRoCommand_WriteCode answers when the code at a range is not the
/// expected bytes: HomebrewUser (module 348), description 1. RO then wrote
/// none of the request's ranges.
#define KAIHEN_RESULT_CODE_MISMATCH 0x35c

typedef struct {
    char name[HEN_PLUGIN_NAME_SIZE];
} HenPluginName;

/// RO's private commands on the ldr:ro session. hbloader passes this session
/// to each NRO as the "ldr:ro" service override. It is initialized for the
/// NRO's process. Each command sends the caller's PID.
typedef enum {
    /// Returns a new HEN homebrew session by COPY. The caller owns it.
    KaihenRoCommand_GetHomebrewSession = 65004,
    /// Maps code for libounce's Jit API: input destination, source and size.
    KaihenRoCommand_MapJitCode = 65010,
    /// Unmaps code that KaihenRoCommand_MapJitCode mapped: input
    /// destination, source and size.
    KaihenRoCommand_UnmapJitCode = 65011,
    /// Unmaps all JIT code of the session. hbloader sends it when an NRO
    /// returns. The reply value is the number of mappings unmapped.
    KaihenRoCommand_ReleaseJitCode = 65012,
    /// Keeps a writable alias in RO of an already mapped executable JIT
    /// range. Input: destination and size. The reply value is RO's alias.
    KaihenRoCommand_MapJitAlias = 65013,
    /// Copies one input buffer into the retained alias and cleans its data
    /// cache. Input: destination, offset, size; one send buffer of size bytes.
    KaihenRoCommand_PublishJitAlias = 65014,
    /// Publishes several ranges in one request. Input: destination and range
    /// count; send buffers contain KaihenJitRange[] and concatenated bytes.
    KaihenRoCommand_PublishJitRanges = 65015,
    /// Unloads all NROs of the session: the program and the shared libraries
    /// that the loader or the program loaded for it. hbloader sends it when
    /// a program returns. The reply value is the number of NROs unloaded.
    KaihenRoCommand_ReleaseNros = 65016,
    /// Maps an image whose code and data must stay together. Input:
    /// destination, source, size and range count; a send buffer contains
    /// KaihenJitImageRange[]. The pages that no range covers are R.
    /// KaihenRoCommand_UnmapJitCode unmaps the image.
    KaihenRoCommand_MapJitImage = 65017,
    /// Writes into the caller's own code: its executable and read-only
    /// module segments, which the process cannot write itself. Input: range
    /// count; send buffers contain KaihenCodeWrite[] and the bytes of each
    /// range in order, its expected bytes first when it has
    /// KaihenCodeWriteFlag_CheckExpected. The reply value is the number of
    /// ranges written.
    KaihenRoCommand_WriteCode = 65018,
    /// Gives RO the caller's process handle, copied as Initialize copies it,
    /// without making the session the process's NRO context: the process
    /// can still send Initialize on a session of its own, as a game that
    /// loads NROs through nn::ro does. The session can send kaiHEN's
    /// commands but not the NRO and NRR commands, and RO finds the process
    /// for KaihenRoMemoryCommand_GetApplicationProcess while it is open. A
    /// module in a game sends it to attach the game to kaiHEN.
    KaihenRoCommand_AttachProcess = 65019,
} KaihenRoCommand;

/// The most ranges, bytes per range and bytes in all that one
/// KaihenRoCommand_WriteCode request may carry.
#define KAIHEN_CODE_WRITE_MAX_RANGES 64
#define KAIHEN_CODE_WRITE_MAX_RANGE_SIZE 0x1000
#define KAIHEN_CODE_WRITE_MAX_PAYLOAD 0x10000

typedef enum {
    /// The range's expected bytes precede its replacement in the payload.
    /// RO compares every such range before it writes any.
    KaihenCodeWriteFlag_CheckExpected = BIT(0),
} KaihenCodeWriteFlag;

/// A range of KaihenRoCommand_WriteCode: an address in the caller's own
/// code, and KaihenCodeWriteFlag bits. Ranges are written in list order.
typedef struct {
    u64 address;
    u32 size;
    u32 flags;
} KaihenCodeWrite;

/// A byte range within a JIT mapping. Payload bytes follow range order.
typedef struct {
    u64 offset;
    u64 size;
} KaihenJitRange;

/// Pages of an image and their permission: Perm_R, Perm_Rw or Perm_Rx.
/// Ranges are page-aligned and in ascending order, and do not overlap.
typedef struct {
    u64 offset;
    u64 size;
    u32 permission;
    u32 reserved;
} KaihenJitImageRange;

/// RO's local view of a persistent JIT alias, returned by MapJitAlias.
typedef struct {
    u64 address;
    u32 memory_type;
    u32 permission;
    u32 attribute;
    u32 reserved;
} KaihenJitAliasInfo;

#ifdef __cplusplus
static_assert(sizeof(KaihenJitAliasInfo) == 24, "JIT alias info layout");
static_assert(sizeof(KaihenJitImageRange) == 24, "JIT image range layout");
static_assert(sizeof(KaihenCodeWrite) == 16, "code write layout");
#else
_Static_assert(sizeof(KaihenJitAliasInfo) == 24, "JIT alias info layout");
_Static_assert(sizeof(KaihenJitImageRange) == 24, "JIT image range layout");
_Static_assert(sizeof(KaihenCodeWrite) == 16, "code write layout");
#endif

/// RO's commands for the running application's memory, on its ro:dmnt
/// service, as dmnt:cht offers a cheat program on Atmosphère. Each takes a
/// COPY of the application's process handle, except GetApplicationProcess,
/// which returns one. RO answers only for an application process: one with
/// a game's program ID, of which only one runs at a time.
typedef enum {
    /// Input: the application's process ID. Returns a COPY of its process
    /// handle when the application has an ldr:ro session with RO, as a game
    /// that loads NROs, every program that hbloader starts and, while
    /// [modules] attach of kaiHEN's configuration is on, every Switch 2 game
    /// have. Otherwise returns NotFound.
    KaihenRoMemoryCommand_GetApplicationProcess = 0x524f0030,
    /// Input: KaihenApplicationMemoryRange with size 0. Returns MemoryInfo
    /// of the region that holds the address, in a receive buffer.
    KaihenRoMemoryCommand_QueryApplicationMemory = 0x524f0031,
    /// Input: KaihenApplicationMemoryRange. Returns the bytes in a receive
    /// buffer of the range's size.
    KaihenRoMemoryCommand_ReadApplicationMemory = 0x524f0032,
    /// Input: KaihenApplicationMemoryRange, and the bytes in a send buffer of
    /// the range's size. Writes to executable memory are published to every
    /// core's instruction fetch.
    KaihenRoMemoryCommand_WriteApplicationMemory = 0x524f0033,
} KaihenRoMemoryCommand;

/// The most bytes that one read or write of application memory may carry.
/// A range lies within one memory region of the application's code or data,
/// or of code that it generates. The kernel does not let RO map heap memory:
/// code inside the application reaches its heap directly.
#define KAIHEN_APPLICATION_READ_MAX 0x400000
#define KAIHEN_APPLICATION_WRITE_MAX 0x10000

/// A range of the application's memory. process_id must be that of the
/// process handle that the request copies.
typedef struct {
    u64 process_id;
    u64 address;
    u64 size;
} KaihenApplicationMemoryRange;

/// HEN's commands on a homebrew session.
typedef enum {
    /// Returns HenStatus.
    HenHomebrewCommand_GetStatus = 0,
    /// Returns a new clone of HEN's FS proxy root session by COPY.
    HenHomebrewCommand_GetFilesystemRoot = 16,
    /// Returns a new clone of HEN's set:sys session by COPY.
    HenHomebrewCommand_GetSettingsSession = 17,
    /// Returns a COPY of the calling program's process handle.
    HenHomebrewCommand_GetProcessHandle = 18,
    /// Returns a new session on HEN's SM proxy by COPY. The caller owns it.
    HenHomebrewCommand_GetServiceManager = 19,
    /// Returns the number of plugins that opted into IPC publication.
    HenHomebrewCommand_GetPluginCount = 20,
    /// Takes a u32 index and returns HenPluginName.
    HenHomebrewCommand_GetPluginName = 21,
    /// Takes HenPluginName and returns a new plugin session by COPY.
    HenHomebrewCommand_OpenPlugin = 22,
    /// Returns a new clone of HEN's fsp-ldr root by COPY. The loader passes
    /// it to Switch 2 programs as their fsp-ldr override. Every clone shares
    /// the root's object: a client must not send SetCurrentProcess on it.
    HenHomebrewCommand_GetLoaderRoot = 23,
    /// Returns HenLayeredFsStatus for the built-in FS resident.
    HenHomebrewCommand_GetLayeredFsStatus = 24,
    /// Reports the application creation hook and the last resume. It has
    /// the number of HenControlCommand_GetApplicationLaunchStatus, which HEN
    /// answers on every kind of session.
    HenHomebrewCommand_GetApplicationLaunchStatus = 25,
    /// Returns a COPY of the current application's process handle when RO
    /// has supplied that handle to HEN. Otherwise returns NotFound.
    HenHomebrewCommand_GetCurrentGameProcessHandle = 26,
    /// Returns a COPY of FS's process handle, for kaihen/patch.h. Returns
    /// NotInitialized until the bootstrap has given HEN the handle.
    HenHomebrewCommand_GetFilesystemProcess = 27,
} HenHomebrewCommand;

typedef struct {
    Result hook_result;       ///< Result of the most recent hook registration.
    Result resume_result;     ///< Result of the most recent StartProcess call.
    u64 process_id;           ///< Last application process observed.
    u64 program_id;           ///< Its program ID, when the query succeeded.
    u32 observed_count;      ///< Creation events received.
    u32 resumed_count;       ///< Processes started by HEN.
    u32 overlay_stage;       ///< Last pre-start LayeredFS operation entered.
    Result overlay_result;   ///< Result after that operation returned.
    u32 overlay_files;       ///< Files found in the last title's mod folder.
    u32 overlay_published;   ///< Views successfully published before start.
    /// The fsp-srv command that opened the last title's RomFS: 205
    /// (OpenDataStorageWithProgramIndex), 200 (ByCurrentProcess), or 0.
    u32 overlay_route;
} HenApplicationLaunchStatus;

typedef enum {
    HenLayeredFsPhase_Waiting,
    HenLayeredFsPhase_Preparing,
    HenLayeredFsPhase_InstallingTail,
    HenLayeredFsPhase_GrowingHeap,
    HenLayeredFsPhase_StagingImage,
    HenLayeredFsPhase_CleaningImage,
    HenLayeredFsPhase_MappingCode,
    HenLayeredFsPhase_TestingCode,
    HenLayeredFsPhase_VerifyingCode,
    HenLayeredFsPhase_Activating,
    HenLayeredFsPhase_Ready,
    HenLayeredFsPhase_Failed,
    /// HEN could not restore FS's native code entries, or the memory
    /// channel to FS is no longer trusted. Game arming stops for this boot.
    HenLayeredFsPhase_Unsafe,
    /// Mods are off for this boot; disabled_reason says why. Games start
    /// stock, and the R-held launch of the homebrew menu still works.
    HenLayeredFsPhase_Disabled,
} HenLayeredFsPhase;

/// Why LayeredFS is disabled (HenLayeredFsPhase_Disabled).
typedef enum {
    /// [layeredfs] enabled = 0 in sdmc:/kaihen/config/kaihen.ini.
    HenLayeredFsDisabledReason_UserSwitch = 1,
    /// Publishing a view into FS failed, and HEN stopped publishing views.
    /// (A slow preparation does not disable LayeredFS: that launch starts
    /// without its view, as GetApplicationLaunchStatus reports.)
    HenLayeredFsDisabledReason_PublicationFailed = 3,
} HenLayeredFsDisabledReason;

typedef struct {
    HenLayeredFsPhase phase;
    Result result;
    union {
        u64 codefs_binding_table; ///< Valid when phase is Ready.
        u64 failure_step;         ///< Valid when result is nonzero.
        u64 disabled_reason;      ///< HenLayeredFsDisabledReason, when Disabled.
    };
} HenLayeredFsStatus;

#ifdef __cplusplus
static_assert(sizeof(HenLayeredFsStatus) == 16, "LayeredFS status layout");
#else
_Static_assert(sizeof(HenLayeredFsStatus) == 16, "LayeredFS status layout");
#endif

/// The reply of HenHomebrewCommand_GetStatus.
typedef struct {
    u64 process_id;               ///< HEN's process ID.
    u32 protocol_version;         ///< HEN_PROTOCOL_VERSION.
    Result initialization_result; ///< The result of HEN's startup.
} HenStatus;

#ifdef __cplusplus
static_assert(sizeof(HenStatus) == 16, "HenStatus layout");
#else
_Static_assert(sizeof(HenStatus) == 16, "HenStatus layout");
#endif
