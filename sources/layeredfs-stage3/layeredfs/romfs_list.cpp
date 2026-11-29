// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_list.hpp"

#include <cstring>

namespace LayeredFs {
namespace {

constexpr std::uint32_t NoEntry = 0xffffffffu;
/// An FS path buffer, including its terminating zero.
constexpr std::size_t PathCapacity = 0x301;

struct DirectoryEntry {
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint32_t child_directory;
    std::uint32_t child_file;
    std::uint32_t next_hash;
    std::uint32_t name_size;
};
static_assert(sizeof(DirectoryEntry) == 0x18);

struct FileEntry {
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint64_t data_offset;
    std::uint64_t data_size;
    std::uint32_t next_hash;
    std::uint32_t name_size;
};
static_assert(sizeof(FileEntry) == 0x20);

/// A directory being walked: its entry, the child directory to visit next,
/// and the length of its path in the shared path buffer.
struct Frame {
    std::uint32_t next_child;
    std::size_t path_length;
};

class Lister {
  public:
    Lister(const RomfsReader& reader, RomfsFileVisitor visitor, void* context)
        : reader_(reader), visitor_(visitor), context_(context) {}

    RomfsListResult run() {
        const int layout_result = romfsReadLayout(&reader_, &layout_);
        if (layout_result)
            return finish(layout_result > 0 ? RomfsListStatus::ReadFailed
                                            : RomfsListStatus::InvalidRomfs,
                          layout_result > 0 ? layout_result : 0);
        // Every entry is at least this large, so a walk that visits more
        // entries than this has followed a loop.
        entry_budget_ = layout_.directory_size / sizeof(DirectoryEntry) +
                        layout_.file_size / sizeof(FileEntry);

        DirectoryEntry root = {};
        if (!readDirectory(0, &root, 0)) return finish(status_, reader_result_);
        path_[0] = 0;
        if (!listFiles(root.child_file, 0)) return finish(status_, reader_result_);
        frames_[0] = {root.child_directory, 0};
        std::size_t depth = 1;

        while (depth) {
            Frame& frame = frames_[depth - 1];
            if (frame.next_child == NoEntry) {
                depth--;
                continue;
            }
            const std::uint32_t child = frame.next_child;
            DirectoryEntry entry = {};
            if (!readDirectory(child, &entry, frame.path_length))
                return finish(status_, reader_result_);
            frame.next_child = entry.sibling;
            const std::size_t child_length =
                frame.path_length + 1 + entry.name_size;
            if (!listFiles(entry.child_file, child_length))
                return finish(status_, reader_result_);
            if (depth == RomfsListMaximumDepth)
                return finish(RomfsListStatus::PathTooLong, 0);
            frames_[depth++] = {entry.child_directory, child_length};
        }
        return finish(RomfsListStatus::Success, 0);
    }

  private:
    RomfsListResult finish(RomfsListStatus status, int reader_result) const {
        return {status, reader_result, file_count_};
    }

    bool fail(RomfsListStatus status, int reader_result = 0) {
        status_ = status;
        reader_result_ = reader_result;
        return false;
    }

    bool read(std::uint64_t offset, void* output, std::size_t size) {
        const int result = reader_.read(reader_.context, offset, output, size);
        return result ? fail(RomfsListStatus::ReadFailed, result) : true;
    }

    bool spendEntry() {
        if (!entry_budget_) return fail(RomfsListStatus::InvalidRomfs);
        entry_budget_--;
        return true;
    }

    /// Writes "/" and the name at table_offset + entry_size after the path
    /// of length parent_length.
    bool appendName(std::uint64_t table_offset, std::uint64_t table_size,
                    std::uint64_t entry_offset, std::size_t entry_size,
                    std::uint32_t name_size, std::size_t parent_length) {
        if (!name_size ||
            name_size > table_size - entry_offset - entry_size)
            return fail(RomfsListStatus::InvalidRomfs);
        if (parent_length + 1 + name_size >= PathCapacity)
            return fail(RomfsListStatus::PathTooLong);
        char* name = path_ + parent_length + 1;
        if (!read(table_offset + entry_offset + entry_size, name, name_size))
            return false;
        for (std::uint32_t index = 0; index < name_size; index++) {
            if (name[index] == '/' || name[index] == 0)
                return fail(RomfsListStatus::InvalidRomfs);
        }
        path_[parent_length] = '/';
        path_[parent_length + 1 + name_size] = 0;
        return true;
    }

    /// Reads the directory entry at offset. A child's name is appended to
    /// the path after parent_length; the root has no name.
    bool readDirectory(std::uint32_t offset, DirectoryEntry* entry,
                       std::size_t parent_length) {
        if (!spendEntry()) return false;
        if (offset > layout_.directory_size ||
            sizeof(*entry) > layout_.directory_size - offset)
            return fail(RomfsListStatus::InvalidRomfs);
        if (!read(layout_.directory_offset + offset, entry, sizeof(*entry)))
            return false;
        if (offset == 0) return true;
        return appendName(layout_.directory_offset, layout_.directory_size,
                          offset, sizeof(*entry), entry->name_size,
                          parent_length);
    }

    /// Visits the files of the directory whose path has length
    /// directory_length, starting with the file entry at first.
    bool listFiles(std::uint32_t first, std::size_t directory_length) {
        for (std::uint32_t offset = first; offset != NoEntry;) {
            if (!spendEntry()) return false;
            FileEntry entry = {};
            if (offset > layout_.file_size ||
                sizeof(entry) > layout_.file_size - offset)
                return fail(RomfsListStatus::InvalidRomfs);
            if (!read(layout_.file_offset + offset, &entry, sizeof(entry)) ||
                !appendName(layout_.file_offset, layout_.file_size, offset,
                            sizeof(entry), entry.name_size, directory_length))
                return false;
            const std::uint64_t data_offset =
                layout_.data_offset + entry.data_offset;
            if (entry.data_offset > reader_.size - layout_.data_offset ||
                entry.data_size > reader_.size - data_offset)
                return fail(RomfsListStatus::InvalidRomfs);
            if (!visitor_(context_, path_, data_offset, entry.data_size))
                return fail(RomfsListStatus::VisitorStopped);
            file_count_++;
            path_[directory_length] = 0;
            offset = entry.sibling;
        }
        return true;
    }

    const RomfsReader& reader_;
    RomfsFileVisitor visitor_;
    void* context_;
    RomfsLayout layout_ = {};
    std::uint64_t entry_budget_ = 0;
    std::size_t file_count_ = 0;
    RomfsListStatus status_ = RomfsListStatus::Success;
    int reader_result_ = 0;
    char path_[PathCapacity];
    Frame frames_[RomfsListMaximumDepth];
};

} // namespace

RomfsListResult listRomfsFiles(const RomfsReader& reader,
                               RomfsFileVisitor visitor, void* context) {
    if (!reader.read || !visitor)
        return {RomfsListStatus::InvalidRomfs, 0, 0};
    Lister lister(reader, visitor, context);
    return lister.run();
}

} // namespace LayeredFs
