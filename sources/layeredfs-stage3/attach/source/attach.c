// SPDX-License-Identifier: GPL-2.0-only
// kaiHEN's attach module. LayeredFS adds it to a Switch 2 game's code as one
// more subsdk when [modules] attach of kaiHEN's configuration is on. rtld
// runs its initializer before the game's main. It gives RO the game's
// process handle on an ldr:ro session that stays open while the game runs
// (KaihenRoCommand_AttachProcess), so that plugins find the game through
// RO's GetApplicationProcess. The session is not the game's NRO context: the
// game can still use nn::ro.
//
// A process can hold one connection to the sm: port at a time, and the
// game's SDK holds it, so the module asks SM through the SDK, whose
// functions rtld binds. It uses libounce's IPC helpers, which need only the
// thread's message buffer, and nothing of libounce's process runtime.
#include <switch/types.h>
#include <switch/result.h>
#include <switch/sf/service.h>
#include <kaihen/protocol.h>

/// rtld keeps its record of this module here; MOD0 points at it.
__attribute__((visibility("hidden"), aligned(16))) u8 kaihenModuleObject[0x400];

// The game SDK's SM client. They are weak: a game whose SDK lacks them
// starts without the module's work instead of failing to start.
extern Result nnSmInitialize(void) __asm__("_ZN2nn2sm10InitializeEv")
    __attribute__((weak));
extern void nnSmFinalize(void) __asm__("_ZN2nn2sm8FinalizeEv")
    __attribute__((weak));
extern Result nnSmGetServiceHandle(Handle* out, const char* name, size_t length)
    __asm__("_ZN2nn2sm16GetServiceHandleEPNS_3svc6HandleEPKcm") __attribute__((weak));

/// Opens ldr:ro through the game's SM session. The SDK's SM initialization
/// is reference-counted; the module returns it to its count.
static Result openRo(Handle* out_session) {
    if (!nnSmInitialize || !nnSmFinalize || !nnSmGetServiceHandle)
        return MAKERESULT(Module_Libnx, LibnxError_NotFound);
    Result rc = nnSmInitialize();
    if (R_FAILED(rc))
        return rc;
    static const char Name[] = "ldr:ro";
    rc = nnSmGetServiceHandle(out_session, Name, sizeof(Name) - 1);
    nnSmFinalize();
    return rc;
}

/// Gives RO this process's handle on an attached session. The session stays
/// open for the rest of the process's life: RO holds the handle while it is.
static void attach(void) {
    Handle session = INVALID_HANDLE;
    if (R_FAILED(openRo(&session)))
        return;
    Service ro;
    serviceCreate(&ro, session);
    const u64 pid_placeholder = 0;
    const Result rc = serviceDispatchIn(&ro, KaihenRoCommand_AttachProcess, pid_placeholder,
        .in_send_pid = true,
        .in_num_handles = 1,
        .in_handles = {CUR_PROCESS_HANDLE});
    if (R_FAILED(rc))
        serviceClose(&ro);
}

/// rtld runs this (DT_INIT) after it relocated the game's modules, before the
/// game's main.
__attribute__((visibility("hidden"))) void kaihenAttachInit(void) {
    attach();
}
