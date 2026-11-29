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
#define HEN_PROTOCOL_VERSION 13

#define HEN_PLUGIN_NAME_SIZE 64
#define HEN_MAX_PLUGINS 16

/// Private request on the plugin's control session to create a client session.
#define HEN_PLUGIN_CONTROL_CREATE_SESSION 0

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
} KaihenRoCommand;

/// A byte range within a JIT mapping. Payload bytes follow range order.
typedef struct {
    u64 offset;
    u64 size;
} KaihenJitRange;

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
#else
_Static_assert(sizeof(KaihenJitAliasInfo) == 24, "JIT alias info layout");
#endif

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
    /// sdmc:/kaihen/layeredfs/disabled exists, or reading it failed.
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
