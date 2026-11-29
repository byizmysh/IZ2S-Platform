// SPDX-License-Identifier: GPL-2.0-only
// A LayeredFS resident image describes itself. Its first bytes are a table,
// written by resident_header.S, that gives the offset of every entry point
// HEN connects FS hooks or views to, of every slot HEN fills before
// installing it, and of the relocations HEN applies for the address the
// image runs at. All offsets are from the image's start, so the table is
// valid wherever the image is placed.
#pragma once

#include <cstddef>
#include <cstdint>

namespace LayeredFs {

constexpr std::uint32_t ResidentImageMagic = 0x5253464c; // "LFSR"
constexpr std::uint32_t ResidentImageVersion = 1;

/// The resident's functions that FS hooks and views call. The tail image
/// has only the first three; resident_header.S lists them in this order.
enum class ResidentEntry : std::uint32_t {
    Read,
    Size,
    MemoryRead,
    MappedSelfTest,
    PathRead,
    OpenCurrent,
    OpenProgram,
    OpenIndexed,
    Retire,
    CodeFsGetType,
    CodeFsOpenFile,
    CodeFsOpenDirectory,
    CodeFsMount,
    CodeFsRelease,
    CodeFsDirectoryRead,
    CodeFsDirectoryCount,
    CodeFsDirectoryRelease,
    CodeFsFileRead,
    CodeFsFileSize,
    CodeFsFileRelease,
    Count,
};

/// The 8-byte words HEN fills before installing the image: the resident's
/// data, the continuations of the FS functions it hooks, and the FS
/// functions it calls, from HEN's profile of the qualified FS image. The
/// tail image has only Context; resident_header.S lists them in this order.
enum class ResidentSlot : std::uint32_t {
    Context,
    SdFilesystem,
    CodeFsBindings,
    OpenCurrentContinuation,
    OpenProgramContinuation,
    OpenIndexedContinuation,
    RetireContinuation,
    CodeFsGetTypeOriginal,
    CodeFsOpenFileOriginal,
    CodeFsOpenDirectoryOriginal,
    CodeFsMountOriginal,
    CodeFsReleaseOriginal,
    CodeFsDirectoryReadOriginal,
    CodeFsDirectoryCountOriginal,
    CodeFsDirectoryReleaseOriginal,
    CodeFsFileReadOriginal,
    CodeFsFileSizeOriginal,
    CodeFsFileReleaseOriginal,
    FsFileRead,
    FsFileSize,
    FsFileRelease,
    FsFileAddReference,
    FsDirectoryRelease,
    FsBlockAllocate,
    FsBlockRelease,
    FsBlockManager,
    Count,
};

/// The table's fixed part. entry_count entry offsets follow it, then
/// slot_count slot offsets, each a 32-bit offset from the image's start; an
/// offset of zero means the image has no such entry or slot.
struct ResidentImageHeader {
    std::uint32_t magic;
    std::uint32_t version;
    std::uint32_t image_size;
    /// The image's Elf64_Rela records: [relocations_start, relocations_end).
    std::uint32_t relocations_start;
    std::uint32_t relocations_end;
    std::uint16_t entry_count;
    std::uint16_t slot_count;
};
static_assert(sizeof(ResidentImageHeader) == 24);

/// A validated view of an image's table. load() checks the table against the
/// image; afterwards every offset it returns lies inside the image.
class ResidentImage {
  public:
    bool load(const std::uint8_t* image, std::size_t size);

    std::size_t size() const { return size_; }
    bool hasEntry(ResidentEntry entry) const;
    /// The entry's offset from the image's start; zero when it has none.
    std::uint32_t entry(ResidentEntry entry) const;
    bool hasSlot(ResidentSlot slot) const;

    /// Applies the image's relocations to copy, a copy of the image that
    /// will run at load_address. Only R_AARCH64_RELATIVE is accepted.
    bool relocate(std::uint8_t* copy, std::uint64_t load_address) const;
    /// Writes value into the slot in copy. False when the image has no such
    /// slot or the slot is not empty, so a value is never written twice.
    bool setSlot(std::uint8_t* copy, ResidentSlot slot,
                 std::uint64_t value) const;

  private:
    std::uint32_t tableWord(std::size_t index) const;

    const std::uint8_t* image_ = nullptr;
    std::size_t size_ = 0;
    ResidentImageHeader header_ = {};
};

} // namespace LayeredFs
