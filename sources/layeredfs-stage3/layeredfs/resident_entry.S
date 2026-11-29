/* SPDX-License-Identifier: ISC
 * Copyright 2026 OunceHEN contributors
 *
 * The hook gateways use BR x16. Both resident entries are valid indirect
 * jump targets. The GetSize entry has already executed FS's PACIBSP at
 * GetSize's first instruction; the Read entry has not authenticated its
 * caller yet.
 */
.arch armv8.5-a
#include "resident_memory_layout.h"

.section .text.layeredfs_read_entry, "ax", %progbits
.balign 4
.global layeredfsReadEntry
.type layeredfsReadEntry, %function
layeredfsReadEntry:
    bti jc
    pacibsp
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    bl layeredfsReadDispatch
    ldp x29, x30, [sp], #16
    retab
.size layeredfsReadEntry, . - layeredfsReadEntry

.section .text.layeredfs_size_entry, "ax", %progbits
.balign 4
.global layeredfsSizeEntry
.type layeredfsSizeEntry, %function
layeredfsSizeEntry:
    bti jc
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    bl layeredfsSizeDispatch
    ldp x29, x30, [sp], #16
    retab
.size layeredfsSizeEntry, . - layeredfsSizeEntry

#if defined(LAYEREDFS_MAPPED_RESIDENT)
/* The native open wrappers have already established their PAC frames.
 * At each open hook, w0 is the Result and x19 points to the output
 * slot. Preserve the Result for the displaced `mov w8,w0` continuation.
 */
.macro layeredfs_open_entry name, continuation
.section .text.\name, "ax", %progbits
.balign 4
.global \name
.type \name, %function
\name:
    bti jc
    stp x29, x30, [sp, #-32]!
    str x0, [sp, #16]
    mov x29, sp
    mov x1, x19
    bl layeredfsBindOpenResult
    ldr x0, [sp, #16]
    ldp x29, x30, [sp], #32
    ldr x16, \continuation
    br x16
.size \name, . - \name
.endm

layeredfs_open_entry layeredfsOpenCurrentEntry, layeredfsOpenCurrentContinuation
layeredfs_open_entry layeredfsOpenProgramEntry, layeredfsOpenProgramContinuation
layeredfs_open_entry layeredfsOpenIndexedEntry, layeredfsOpenIndexedContinuation

/* The retire hook is entered only when the native reference count reaches
 * zero.
 * x0 still holds the original wrapper pointer needed by the displaced load.
 */
.section .text.layeredfs_retire_entry, "ax", %progbits
.balign 4
.global layeredfsRetireEntry
.type layeredfsRetireEntry, %function
layeredfsRetireEntry:
    bti jc
    stp x29, x30, [sp, #-32]!
    str x0, [sp, #16]
    mov x29, sp
    bl layeredfsRetireStorage
    ldr x0, [sp, #16]
    ldp x29, x30, [sp], #32
    ldr x16, layeredfsRetireContinuation
    br x16
.size layeredfsRetireEntry, . - layeredfsRetireEntry

.section .data.layeredfs_continuations, "aw", %progbits
.balign 8
.global layeredfsOpenCurrentContinuation
layeredfsOpenCurrentContinuation: .quad 0
.global layeredfsOpenProgramContinuation
layeredfsOpenProgramContinuation: .quad 0
.global layeredfsOpenIndexedContinuation
layeredfsOpenIndexedContinuation: .quad 0
.global layeredfsRetireContinuation
layeredfsRetireContinuation: .quad 0
#endif

/* Freestanding FS-resident equivalent of libounce-nx's svcSetHeapSize
 * wrapper. The resident cannot link the external libounce runtime.
 * This entry is used only by the isolated heap experiment.
 */
.section .text.layeredfs_heap_probe, "ax", %progbits
.balign 4
.global layeredfsProbeSetHeapSize
.type layeredfsProbeSetHeapSize, %function
layeredfsProbeSetHeapSize:
    bti c
    str x0, [sp, #-16]!
    svc #1
    ldr x2, [sp], #16
    cbnz w0, 1f
    str x1, [x2]
1:  ret
.size layeredfsProbeSetHeapSize, . - layeredfsProbeSetHeapSize

/* Publish the staged instruction bytes on this FS worker's core, then call
 * the RX alias. x0 is the mapping base, x1 the entry, and x2 the control
 * page. The entry may lie on a later page of the mapping. */
.section .text.layeredfs_exec_probe, "ax", %progbits
.balign 4
.global layeredfsProbeExecute
.type layeredfsProbeExecute, %function
layeredfsProbeExecute:
    bti c
    stp x29, x30, [sp, #-16]!
    mov x29, sp
    mov x11, x1
    and x9, x0, #0xfffffffffffff000
    mov x0, x2
    mov x10, #LAYEREDFS_RESIDENT_CODE_SIZE
    add x10, x9, x10
1:  ic ivau, x9
    add x9, x9, #64
    cmp x9, x10
    b.lo 1b
    dsb ish
    isb
    blr x11
    ldp x29, x30, [sp], #16
    ret
.size layeredfsProbeExecute, . - layeredfsProbeExecute

/* The FS worker owns the staged heap pages. Clean the complete code range
 * to PoU before RO maps it RX; a plugin cannot flush FS's data cache. */
.section .text.layeredfs_flush_probe, "ax", %progbits
.balign 4
.global layeredfsProbeFlushCodePage
.type layeredfsProbeFlushCodePage, %function
layeredfsProbeFlushCodePage:
    bti c
    and x9, x0, #0xfffffffffffff000
    add x10, x9, #LAYEREDFS_RESIDENT_CODE_SIZE
1:  dc cvau, x9
    add x9, x9, #64
    cmp x9, x10
    b.lo 1b
    dsb ish
    ret
.size layeredfsProbeFlushCodePage, . - layeredfsProbeFlushCodePage

/* Called through the existing FS GetSize probe path after the full image has
 * been mapped. Loading the context pointer also exercises the image's
 * PC-relative data access at its mapped address. */
.section .text.layeredfs_mapped_self_test, "ax", %progbits
.balign 4
.global layeredfsMappedSelfTest
.type layeredfsMappedSelfTest, %function
layeredfsMappedSelfTest:
    bti c
#if defined(LAYEREDFS_BUILTIN)
    stp x29, x30, [sp, #-16]!
    mov x29, sp
#endif
    ldr x9, layeredfsContext
    cbz x9, 1f
    ldr x10, [x9]
    cbz x10, 1f
    mov x2, xzr
    mov x1, #0x1000
    svc #2
#if defined(LAYEREDFS_BUILTIN)
    cbnz w0, 2f
    /* HEN keeps the command-18 SD session open through this one-time
     * self-test. Its domain clone qualified both vtable pointers and the
     * reference count; HEN also checked this build's AddRef text bytes.
     * Pin the FS-owned object before HEN may exit: the first vtable's
     * slot 0 is AddRef, and the interface is object+8.
     */
    ldr x10, layeredfsSdFilesystem
    cbz x10, 1f
    sub x0, x10, #8
    ldr x11, [x0]
    ldr x11, [x11]
    blr x11
    mov w0, wzr
2:  ldp x29, x30, [sp], #16
#endif
    ret
1:  mov w0, #0x401
#if defined(LAYEREDFS_BUILTIN)
    ldp x29, x30, [sp], #16
#endif
    ret
.size layeredfsMappedSelfTest, . - layeredfsMappedSelfTest

.section .text.layeredfs_permission_probe, "ax", %progbits
.balign 4
.global layeredfsProbeSetPermission
.type layeredfsProbeSetPermission, %function
layeredfsProbeSetPermission:
    bti c
    mov x2, x1
    mov x1, #0x1000
    svc #2
    ret
.size layeredfsProbeSetPermission, . - layeredfsProbeSetPermission

.section .text.layeredfs_memory_probe, "ax", %progbits
.balign 4
.global layeredfsProbeQueryMemory
.type layeredfsProbeQueryMemory, %function
layeredfsProbeQueryMemory:
    bti c
    str x1, [sp, #-16]!
    svc #6
    ldr x2, [sp], #16
    str w1, [x2]
    ret
.size layeredfsProbeQueryMemory, . - layeredfsProbeQueryMemory

.section .data.layeredfs_context, "aw", %progbits
.balign 8
.global layeredfsContext
.hidden layeredfsContext
.type layeredfsContext, %object
layeredfsContext:
    .xword 0
.size layeredfsContext, . - layeredfsContext
