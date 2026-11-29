/* SPDX-License-Identifier: GPL-2.0-only
 *
 * The table at the start of a resident image (resident_image.hpp). Every
 * field is the linker-computed offset of a symbol from this table, so the
 * table holds no address and stays valid wherever the image is placed. The
 * order of entries and slots is ResidentEntry and ResidentSlot. The tail
 * image (without LAYEREDFS_BUILTIN) lists only its first entries and slot.
 */

#define OFFSET(symbol) .word symbol - layeredfsResidentHeader

.section .text.layeredfs_header, "a", %progbits
.balign 8
.global layeredfsResidentHeader
layeredfsResidentHeader:
    .ascii "LFSR"
    .word 1
    OFFSET(__resident_end)
    OFFSET(__relocations_start)
    OFFSET(__relocations_end)
#if defined(LAYEREDFS_BUILTIN)
    .hword 20 /* entries */
    .hword 26 /* slots */
#else
    .hword 3
    .hword 1
#endif

    OFFSET(layeredfsReadEntry)
    OFFSET(layeredfsSizeEntry)
    OFFSET(layeredfsReadMemorySource)
#if defined(LAYEREDFS_BUILTIN)
    OFFSET(layeredfsMappedSelfTest)
    OFFSET(layeredfsReadPathSource)
    OFFSET(layeredfsOpenCurrentEntry)
    OFFSET(layeredfsOpenProgramEntry)
    OFFSET(layeredfsOpenIndexedEntry)
    OFFSET(layeredfsRetireEntry)
    OFFSET(layeredfsCodeFsGetTypeEntry)
    OFFSET(layeredfsCodeFsOpenFileEntry)
    OFFSET(layeredfsCodeFsOpenDirectoryEntry)
    OFFSET(layeredfsCodeFsMountEntry)
    OFFSET(layeredfsCodeFsReleaseEntry)
    OFFSET(layeredfsCodeFsDirectoryReadEntry)
    OFFSET(layeredfsCodeFsDirectoryCountEntry)
    OFFSET(layeredfsCodeFsDirectoryReleaseEntry)
    OFFSET(layeredfsCodeFsFileReadEntry)
    OFFSET(layeredfsCodeFsFileSizeEntry)
    OFFSET(layeredfsCodeFsFileReleaseEntry)
#endif

    OFFSET(layeredfsContext)
#if defined(LAYEREDFS_BUILTIN)
    OFFSET(layeredfsSdFilesystem)
    OFFSET(layeredfsCodeFsBindings)
    OFFSET(layeredfsOpenCurrentContinuation)
    OFFSET(layeredfsOpenProgramContinuation)
    OFFSET(layeredfsOpenIndexedContinuation)
    OFFSET(layeredfsRetireContinuation)
    OFFSET(layeredfsCodeFsGetTypeOriginal)
    OFFSET(layeredfsCodeFsOpenFileOriginal)
    OFFSET(layeredfsCodeFsOpenDirectoryOriginal)
    OFFSET(layeredfsCodeFsMountOriginal)
    OFFSET(layeredfsCodeFsReleaseOriginal)
    OFFSET(layeredfsCodeFsDirectoryReadOriginal)
    OFFSET(layeredfsCodeFsDirectoryCountOriginal)
    OFFSET(layeredfsCodeFsDirectoryReleaseOriginal)
    OFFSET(layeredfsCodeFsFileReadOriginal)
    OFFSET(layeredfsCodeFsFileSizeOriginal)
    OFFSET(layeredfsCodeFsFileReleaseOriginal)
    OFFSET(layeredfsFsFileRead)
    OFFSET(layeredfsFsFileSize)
    OFFSET(layeredfsFsFileRelease)
    OFFSET(layeredfsFsFileAddReference)
    OFFSET(layeredfsFsDirectoryRelease)
    OFFSET(layeredfsFsBlockAllocate)
    OFFSET(layeredfsFsBlockRelease)
    OFFSET(layeredfsFsBlockManager)
#endif
