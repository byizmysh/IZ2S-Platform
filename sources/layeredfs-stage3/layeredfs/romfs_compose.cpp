// SPDX-License-Identifier: GPL-2.0-only
#include "romfs_compose.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace LayeredFs {
namespace {

constexpr std::uint32_t NoEntry = 0xffffffffu;
constexpr std::size_t MaximumPathSize = 0x301;
constexpr std::size_t NotFound = std::numeric_limits<std::size_t>::max();

// The RomFS header: offsets and sizes of the tables and the data region.
constexpr std::size_t HeaderSize = 0x50;
constexpr std::size_t DirectoryTableOffsetField = 0x18;
constexpr std::size_t DirectoryTableSizeField = 0x20;
constexpr std::size_t FileTableOffsetField = 0x38;
constexpr std::size_t FileTableSizeField = 0x40;

/// File data starts on this alignment, as in RomFS images.
constexpr std::uint64_t DataAlignment = 16;
/// Tables and entries are aligned to four bytes.
constexpr std::uint64_t TableAlignment = 4;

/// A range record costs more than 64 bytes in HEN and in the FS view, so up
/// to this many unchanged hash buckets between two changed ones are copied
/// and one range covers both.
constexpr std::uint32_t MaximumBucketGap = 16;

struct DirectoryEntry {
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint32_t child_directory;
    std::uint32_t child_file;
    std::uint32_t next_hash;
    std::uint32_t name_size;
};
static_assert(sizeof(DirectoryEntry) == 0x18);
/// The child_directory and child_file pair inside a directory entry.
constexpr std::uint64_t DirectoryChildLinksOffset = 8;

struct FileEntry {
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint64_t data_offset;
    std::uint64_t data_size;
    std::uint32_t next_hash;
    std::uint32_t name_size;
};
static_assert(sizeof(FileEntry) == 0x20);

/// The data_offset and data_size pair of a file entry.
struct FileDataFields {
    std::uint64_t data_offset;
    std::uint64_t data_size;
};

bool alignUp(std::uint64_t value, std::uint64_t alignment,
             std::uint64_t* aligned) {
    if (value > std::numeric_limits<std::uint64_t>::max() - (alignment - 1))
        return false;
    *aligned = (value + alignment - 1) & ~(alignment - 1);
    return true;
}

std::uint64_t entrySize(std::size_t fixed_size, std::size_t name_size) {
    return (fixed_size + name_size + TableAlignment - 1) &
        ~(TableAlignment - 1);
}

/// The RomFS path hash: the same rotate and xor as the format's builders.
std::uint32_t pathHash(std::uint32_t parent, const char* name,
                       std::size_t name_size) {
    std::uint32_t hash = parent ^ 123456789u;
    for (std::size_t index = 0; index < name_size; index++) {
        hash = (hash >> 5) | (hash << 27);
        hash ^= static_cast<std::uint8_t>(name[index]);
    }
    return hash;
}

/// FNV-1a over a directory path, for the composition's directory index.
std::uint64_t pathKey(const char* path, std::size_t size) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (std::size_t index = 0; index < size; index++) {
        hash ^= static_cast<std::uint8_t>(path[index]);
        hash *= 0x100000001b3ull;
    }
    return hash;
}

/// Accepts "/name" and "/a/b/name": absolute, no empty components, no
/// trailing separator.
bool validPath(const char* path) {
    if (!path || path[0] != '/' || !path[1]) return false;
    std::size_t length = 0;
    char previous = 0;
    for (; path[length]; length++) {
        if (path[length] == '/' && previous == '/') return false;
        previous = path[length];
    }
    return previous != '/' && length < MaximumPathSize;
}

/// The offset of the last separator in path[0, size).
std::size_t lastSeparator(const char* path, std::size_t size) {
    std::size_t position = 0;
    for (std::size_t index = 0; index < size; index++) {
        if (path[index] == '/') position = index;
    }
    return position;
}

ComposeResult outcome(ComposeStatus status, std::size_t input_index = 0,
                      int reader_result = 0) {
    return {status, reader_result, input_index};
}

/// romfs_path's results: zero, a positive reader error, -1 for malformed
/// metadata, -2 for an absent path.
ComposeStatus statusForLookup(int result) {
    return result > 0 ? ComposeStatus::ReadFailed : ComposeStatus::InvalidRomfs;
}

std::uint64_t rangeEnd(const OverlayRangeSpec& range) {
    return range.offset + range.size;
}

/// The part [offset, offset + size) of range, reading from the matching
/// part of its source.
OverlayRangeSpec sliceRange(const OverlayRangeSpec& range,
                            std::uint64_t offset, std::uint64_t size) {
    OverlayRangeSpec result = range;
    const std::uint64_t shift = offset - range.offset;
    result.offset = offset;
    result.size = static_cast<std::size_t>(size);
    if (result.bytes) {
        result.bytes += shift;
    } else if (result.file_object) {
        result.file_offset += shift;
    } else {
        result.original_offset += shift;
    }
    return result;
}

/// Lays sorted, non-overlapping patches over sorted, non-overlapping
/// backgrounds: a patch replaces whatever background bytes it covers.
/// Writes the result to output when it is not null, and returns its count.
std::size_t mergeRanges(const OverlayRangeSpec* backgrounds,
                        std::size_t background_count,
                        const OverlayRangeSpec* patches,
                        std::size_t patch_count, OverlayRangeSpec* output) {
    std::size_t count = 0;
    const auto emit = [&](const OverlayRangeSpec& range) {
        if (output) output[count] = range;
        count++;
    };
    std::size_t next_patch = 0;
    std::uint64_t covered_end = 0;
    for (std::size_t index = 0; index < background_count; index++) {
        const OverlayRangeSpec& background = backgrounds[index];
        const std::uint64_t end = rangeEnd(background);
        std::uint64_t position = std::max(background.offset, covered_end);
        while (position < end) {
            if (next_patch < patch_count &&
                patches[next_patch].offset <= position) {
                const OverlayRangeSpec& patch = patches[next_patch++];
                emit(patch);
                covered_end = rangeEnd(patch);
                position = std::max(position, covered_end);
                continue;
            }
            std::uint64_t limit = end;
            if (next_patch < patch_count &&
                patches[next_patch].offset < end)
                limit = patches[next_patch].offset;
            emit(sliceRange(background, position, limit - position));
            position = limit;
        }
    }
    while (next_patch < patch_count) emit(patches[next_patch++]);
    return count;
}

/// Frees a work buffer when the composition returns.
struct ScopedBuffer {
    void* pointer = nullptr;
    ~ScopedBuffer() { std::free(pointer); }
};

} // namespace

/// A directory that the composition changes: a new one, or an existing one
/// that gains children.
struct RomfsComposition::Directory {
    /// The directory's path is path[0, path_size); the root has size 0.
    const char* path;
    std::size_t path_size;
    bool added;
    std::uint32_t offset;
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint32_t child_directory;
    std::uint32_t child_file;
    std::uint32_t next_hash;
    bool links_changed;
};

/// A new file entry.
struct RomfsComposition::File {
    const ComposeInput* input;
    const char* name;
    std::size_t name_size;
    std::uint32_t offset;
    std::uint32_t parent;
    std::uint32_t sibling;
    std::uint32_t next_hash;
    std::uint64_t data_address;
};

/// One of the base's hash tables, read whole and changed in memory. Its
/// changed buckets become patches over the base table.
struct RomfsComposition::HashTable {
    std::uint64_t offset = 0;
    std::uint32_t buckets = 0;
    std::uint32_t* heads = nullptr;
    std::uint8_t* changed = nullptr;

    ~HashTable() {
        std::free(heads);
        std::free(changed);
    }

    /// Returns zero, a reader error, or -1 when out of memory.
    int load(const RomfsReader& base, std::uint64_t table_offset,
             std::uint64_t size) {
        offset = table_offset;
        buckets = static_cast<std::uint32_t>(size / sizeof(std::uint32_t));
        heads = static_cast<std::uint32_t*>(std::malloc(size));
        changed = static_cast<std::uint8_t*>(std::calloc(buckets, 1));
        if (!heads || !changed) return -1;
        return base.read(base.context, offset, heads,
                         static_cast<std::size_t>(size));
    }

    /// The head of bucket, which the caller is about to change.
    std::uint32_t& head(std::uint32_t bucket) {
        changed[bucket] = 1;
        return heads[bucket];
    }

    /// The last changed bucket of the run that starts at the changed bucket
    /// first: runs end after more than MaximumBucketGap unchanged buckets.
    std::uint32_t runEnd(std::uint32_t first) const {
        std::uint32_t last = first;
        for (std::uint32_t next = first + 1;
             next < buckets && next - last - 1 <= MaximumBucketGap; next++) {
            if (changed[next]) last = next;
        }
        return last;
    }
};

/// A change to an existing file whose size changed: its data moves to
/// data_address, and its data fields in the file table are patched.
struct ResizedFile {
    const ComposeInput* input;
    std::uint64_t table_offset;
    std::uint64_t data_address;
    std::uint64_t data_region_offset;
};

/// The state of one compose() call.
struct RomfsComposition::Work {
    const RomfsReader* base = nullptr;
    const ComposeInput* inputs = nullptr;
    std::size_t input_count = 0;
    RomfsLayout layout = {};
    HashTable directory_hashes;
    HashTable file_hashes;

    /// Input indices sorted by path.
    std::size_t* sorted_inputs = nullptr;
    Directory* directories = nullptr;
    std::size_t directory_count = 0;
    std::size_t directory_capacity = 0;
    /// Open addressing over directories by path: an index plus one, or zero.
    std::uint32_t* directory_slots = nullptr;
    std::size_t directory_slot_count = 0;
    File* files = nullptr;
    std::size_t file_count = 0;
    ResizedFile* resized = nullptr;
    std::size_t resized_count = 0;
    /// The file data ranges, and later the table copies: the ranges that
    /// patches are laid over. Room for every input and four table ranges.
    OverlayRangeSpec* backgrounds = nullptr;
    std::size_t background_count = 0;
    /// The inputs that the base does not have, in input order.
    std::size_t* new_inputs = nullptr;
    std::size_t new_input_count = 0;

    std::uint64_t new_directory_bytes = 0;
    std::uint64_t new_file_bytes = 0;
    /// Where the next appended file data goes.
    std::uint64_t data_end = 0;
    bool data_appended = false;

    ~Work() {
        std::free(sorted_inputs);
        std::free(directories);
        std::free(directory_slots);
        std::free(files);
        std::free(resized);
        std::free(backgrounds);
        std::free(new_inputs);
    }

    /// Reserves space for size bytes of file data at the end of the storage.
    bool appendData(std::uint64_t size, std::uint64_t* address) {
        if (!alignUp(data_end, DataAlignment, address) ||
            size > std::numeric_limits<std::uint64_t>::max() - *address ||
            *address + size > INT64_MAX)
            return false;
        data_end = *address + size;
        data_appended = true;
        return true;
    }

    void addDataRange(std::uint64_t address, const ComposeInput& input) {
        if (!input.size) return;
        backgrounds[background_count++] = {
            address, nullptr, static_cast<std::size_t>(input.size), 0,
            input.file_object, input.file_offset,
        };
    }

    /// The input whose path is path, or NotFound.
    std::size_t findInput(const char* path) const {
        const std::size_t* begin = sorted_inputs;
        const std::size_t* end = begin + input_count;
        const std::size_t* found = std::lower_bound(
            begin, end, path,
            [&](std::size_t index, const char* value) {
                return std::strcmp(inputs[index].path, value) < 0;
            });
        if (found == end || std::strcmp(inputs[*found].path, path))
            return NotFound;
        return *found;
    }

    std::size_t findDirectory(const char* path, std::size_t path_size) const {
        if (!directory_slot_count) return NotFound;
        const std::size_t mask = directory_slot_count - 1;
        for (std::size_t slot = pathKey(path, path_size) & mask;;
             slot = (slot + 1) & mask) {
            const std::uint32_t value = directory_slots[slot];
            if (!value) return NotFound;
            const Directory& directory = directories[value - 1];
            if (directory.path_size == path_size &&
                !std::memcmp(directory.path, path, path_size))
                return value - 1;
        }
    }

    void indexDirectory(std::size_t index) {
        const Directory& directory = directories[index];
        const std::size_t mask = directory_slot_count - 1;
        std::size_t slot = pathKey(directory.path, directory.path_size) & mask;
        while (directory_slots[slot]) slot = (slot + 1) & mask;
        directory_slots[slot] = static_cast<std::uint32_t>(index + 1);
    }

    /// Appends a directory record and indexes it by path. The array and its
    /// index grow as needed, so callers hold indices, not pointers.
    bool addDirectory(const Directory& directory, std::size_t* index) {
        if (directory_count == directory_capacity) {
            const std::size_t capacity =
                directory_capacity ? directory_capacity * 2 : 64;
            auto* grown = static_cast<Directory*>(
                std::realloc(directories, capacity * sizeof(Directory)));
            if (!grown) return false;
            directories = grown;
            directory_capacity = capacity;
        }
        if ((directory_count + 1) * 2 > directory_slot_count) {
            const std::size_t slot_count =
                directory_slot_count ? directory_slot_count * 2 : 128;
            auto* slots = static_cast<std::uint32_t*>(
                std::calloc(slot_count, sizeof(std::uint32_t)));
            if (!slots) return false;
            std::free(directory_slots);
            directory_slots = slots;
            directory_slot_count = slot_count;
            for (std::size_t existing = 0; existing < directory_count;
                 existing++)
                indexDirectory(existing);
        }
        directories[directory_count] = directory;
        indexDirectory(directory_count);
        *index = directory_count++;
        return true;
    }

    /// The directory path[0, path_size), creating it and its missing
    /// ancestors as new entries.
    ComposeResult ensureDirectory(const char* path, std::size_t path_size,
                                  std::size_t input_index,
                                  std::size_t* output) {
        const std::size_t known = findDirectory(path, path_size);
        if (known != NotFound) {
            *output = known;
            return outcome(ComposeStatus::Ready);
        }

        char lookup[MaximumPathSize];
        if (path_size) {
            std::memcpy(lookup, path, path_size);
            lookup[path_size] = 0;
        } else {
            lookup[0] = '/';
            lookup[1] = 0;
        }
        RomfsDirectoryLocation existing = {};
        const int found = romfsLocateDirectory(base, lookup, &existing);
        if (found == 0) {
            const Directory directory = {
                path, path_size, false, existing.entry_offset, 0, 0,
                existing.child_directory, existing.child_file, 0, false,
            };
            if (!addDirectory(directory, output))
                return outcome(ComposeStatus::NoMemory, input_index);
            return outcome(ComposeStatus::Ready);
        }
        if (found != -2 || !path_size)
            return outcome(statusForLookup(found), input_index, found);

        // A file of the base already has this name.
        RomfsFileLocation file = {};
        const int file_found = romfsLocateFile(base, lookup, &file);
        if (file_found == 0) return outcome(ComposeStatus::InvalidInput, input_index);
        if (file_found != -2)
            return outcome(statusForLookup(file_found), input_index, file_found);

        const std::size_t separator = lastSeparator(path, path_size);
        std::size_t parent = 0;
        ComposeResult result = ensureDirectory(path, separator, input_index,
                                               &parent);
        if (result.status != ComposeStatus::Ready) return result;

        const char* name = path + separator + 1;
        const std::size_t name_size = path_size - separator - 1;
        const std::uint64_t offset = layout.directory_size + new_directory_bytes;
        new_directory_bytes += entrySize(sizeof(DirectoryEntry), name_size);
        if (layout.directory_size + new_directory_bytes > NoEntry)
            return outcome(ComposeStatus::TooLarge, input_index);

        const std::uint32_t parent_offset = directories[parent].offset;
        std::uint32_t& head = directory_hashes.head(
            pathHash(parent_offset, name, name_size) % directory_hashes.buckets);
        const Directory directory = {
            path, path_size, true, static_cast<std::uint32_t>(offset),
            parent_offset, directories[parent].child_directory, NoEntry,
            NoEntry, head, false,
        };
        if (!addDirectory(directory, output))
            return outcome(ComposeStatus::NoMemory, input_index);
        head = directory.offset;
        directories[parent].child_directory = directory.offset;
        directories[parent].links_changed = true;
        return outcome(ComposeStatus::Ready);
    }

    /// Adds a file that the base does not have.
    ComposeResult addFile(const ComposeInput& input, std::size_t input_index) {
        const std::size_t path_size = std::strlen(input.path);
        const std::size_t separator = lastSeparator(input.path, path_size);
        std::size_t parent = 0;
        ComposeResult result = ensureDirectory(input.path, separator,
                                               input_index, &parent);
        if (result.status != ComposeStatus::Ready) return result;

        const char* name = input.path + separator + 1;
        const std::size_t name_size = path_size - separator - 1;
        const std::uint64_t offset = layout.file_size + new_file_bytes;
        new_file_bytes += entrySize(sizeof(FileEntry), name_size);
        if (layout.file_size + new_file_bytes > NoEntry)
            return outcome(ComposeStatus::TooLarge, input_index);

        std::uint64_t data_address = 0;
        if (input.size && !appendData(input.size, &data_address))
            return outcome(ComposeStatus::TooLarge, input_index);
        addDataRange(data_address, input);

        Directory& directory = directories[parent];
        std::uint32_t& head = file_hashes.head(
            pathHash(directory.offset, name, name_size) % file_hashes.buckets);
        File& file = files[file_count++];
        file = {&input, name, name_size, static_cast<std::uint32_t>(offset),
                directory.offset, directory.child_file, head, data_address};
        head = file.offset;
        directory.child_file = file.offset;
        directory.links_changed = true;
        return outcome(ComposeStatus::Ready);
    }

    /// Replaces a file that the base has.
    ComposeResult replaceFile(const ComposeInput& input,
                              const RomfsFileLocation& location,
                              std::size_t input_index) {
        if (location.data_size == input.size) {
            addDataRange(location.data_offset, input);
            return outcome(ComposeStatus::Ready);
        }
        std::uint64_t data_address = 0;
        if (input.size && !appendData(input.size, &data_address))
            return outcome(ComposeStatus::TooLarge, input_index);
        if (location.metadata_offset < layout.file_offset)
            return outcome(ComposeStatus::InvalidRomfs, input_index);
        addDataRange(data_address, input);
        resized[resized_count++] = {
            &input, location.metadata_offset - layout.file_offset,
            data_address, location.data_region_offset,
        };
        return outcome(ComposeStatus::Ready);
    }

    /// Sorts the backgrounds by offset. Two inputs may replace the same
    /// shared data (a RomFS can store identical files once); the later
    /// input's range wins, as it would have been placed last. Any other
    /// overlap means the base is malformed.
    bool sortBackgrounds() {
        std::stable_sort(backgrounds, backgrounds + background_count,
                         [](const OverlayRangeSpec& left,
                            const OverlayRangeSpec& right) {
                             return left.offset < right.offset;
                         });
        std::size_t kept = 0;
        for (std::size_t index = 0; index < background_count; index++) {
            const OverlayRangeSpec& range = backgrounds[index];
            if (kept && rangeEnd(backgrounds[kept - 1]) > range.offset) {
                const OverlayRangeSpec& previous = backgrounds[kept - 1];
                if (previous.offset != range.offset ||
                    previous.size != range.size)
                    return false;
                backgrounds[kept - 1] = range;
                continue;
            }
            backgrounds[kept++] = range;
        }
        background_count = kept;
        return true;
    }
};

RomfsComposition::~RomfsComposition() {
    release();
}

void RomfsComposition::release() {
    std::free(memory_);
    std::free(ranges_);
    memory_ = nullptr;
    memory_size_ = 0;
    ranges_ = nullptr;
    range_count_ = 0;
    virtual_size_ = 0;
}

ComposeResult RomfsComposition::compose(const RomfsReader& base,
                                        const ComposeInput* inputs,
                                        std::size_t input_count) {
    release();
    if (!base.read || !base.size || (!inputs && input_count))
        return outcome(ComposeStatus::InvalidInput);

    // Every path must be well formed and appear once.
    for (std::size_t index = 0; index < input_count; index++) {
        const ComposeInput& input = inputs[index];
        if (!validPath(input.path) || input.size > INT64_MAX ||
            (input.size && !input.file_object))
            return outcome(ComposeStatus::InvalidInput, index);
    }
    Work work;
    work.base = &base;
    work.inputs = inputs;
    work.input_count = input_count;
    work.sorted_inputs = static_cast<std::size_t*>(
        std::calloc(input_count ? input_count : 1, sizeof(std::size_t)));
    if (!work.sorted_inputs) return outcome(ComposeStatus::NoMemory);
    for (std::size_t index = 0; index < input_count; index++)
        work.sorted_inputs[index] = index;
    std::sort(work.sorted_inputs, work.sorted_inputs + input_count,
              [&](std::size_t left, std::size_t right) {
                  return std::strcmp(inputs[left].path, inputs[right].path) < 0;
              });
    for (std::size_t position = 1; position < input_count; position++) {
        const std::size_t previous = work.sorted_inputs[position - 1];
        const std::size_t current = work.sorted_inputs[position];
        if (!std::strcmp(inputs[previous].path, inputs[current].path))
            return outcome(ComposeStatus::InvalidInput,
                           std::max(previous, current));
    }

    const int layout_result = romfsReadLayout(&base, &work.layout);
    if (layout_result) return outcome(statusForLookup(layout_result), 0, layout_result);
    const RomfsLayout& layout = work.layout;
    if (layout.directory_hash_size < sizeof(std::uint32_t) ||
        layout.directory_hash_size % sizeof(std::uint32_t) ||
        layout.file_hash_size < sizeof(std::uint32_t) ||
        layout.file_hash_size % sizeof(std::uint32_t) ||
        layout.directory_hash_size / sizeof(std::uint32_t) > NoEntry ||
        layout.file_hash_size / sizeof(std::uint32_t) > NoEntry ||
        layout.directory_size > NoEntry || layout.file_size > NoEntry ||
        layout.directory_size % TableAlignment ||
        layout.file_size % TableAlignment ||
        layout.data_offset > base.size)
        return outcome(ComposeStatus::InvalidRomfs);
    const int hash_results[] = {
        work.directory_hashes.load(base, layout.directory_hash_offset,
                                   layout.directory_hash_size),
        work.file_hashes.load(base, layout.file_hash_offset,
                              layout.file_hash_size),
    };
    for (const int result : hash_results) {
        if (result < 0) return outcome(ComposeStatus::NoMemory);
        if (result > 0) return outcome(ComposeStatus::ReadFailed, 0, result);
    }

    const std::size_t slots = input_count ? input_count : 1;
    work.files = static_cast<File*>(std::calloc(slots, sizeof(File)));
    work.resized = static_cast<ResizedFile*>(
        std::calloc(slots, sizeof(ResizedFile)));
    work.backgrounds = static_cast<OverlayRangeSpec*>(
        std::calloc(slots + 4, sizeof(OverlayRangeSpec)));
    work.new_inputs = static_cast<std::size_t*>(
        std::calloc(slots, sizeof(std::size_t)));
    if (!work.files || !work.resized || !work.backgrounds || !work.new_inputs)
        return outcome(ComposeStatus::NoMemory);
    if (!alignUp(base.size, DataAlignment, &work.data_end))
        return outcome(ComposeStatus::TooLarge);

    // Existing files first: they never change the tables' entries.
    for (std::size_t index = 0; index < input_count; index++) {
        const ComposeInput& input = inputs[index];
        RomfsDirectoryLocation directory = {};
        const int directory_found =
            romfsLocateDirectory(&base, input.path, &directory);
        if (directory_found == 0)
            return outcome(ComposeStatus::InvalidInput, index);
        if (directory_found != -2)
            return outcome(statusForLookup(directory_found), index,
                           directory_found);
        RomfsFileLocation location = {};
        const int found = romfsLocateFile(&base, input.path, &location);
        if (found == -2) {
            work.new_inputs[work.new_input_count++] = index;
            continue;
        }
        if (found) return outcome(statusForLookup(found), index, found);
        const ComposeResult result = work.replaceFile(input, location, index);
        if (result.status != ComposeStatus::Ready) return result;
    }
    for (std::size_t position = 0; position < work.new_input_count; position++) {
        const std::size_t index = work.new_inputs[position];
        const ComposeResult result = work.addFile(inputs[index], index);
        if (result.status != ComposeStatus::Ready) return result;
    }
    // A new directory must not take the path of a loose file.
    for (std::size_t index = 0; index < work.directory_count; index++) {
        const Directory& directory = work.directories[index];
        if (!directory.added) continue;
        char path[MaximumPathSize];
        std::memcpy(path, directory.path, directory.path_size);
        path[directory.path_size] = 0;
        const std::size_t input = work.findInput(path);
        if (input != NotFound)
            return outcome(ComposeStatus::InvalidInput, input);
    }

    // The storage: appended file data, then the table copies.
    const bool new_directories = work.new_directory_bytes != 0;
    const bool new_files = work.new_file_bytes != 0;
    std::uint64_t end = work.data_appended ? work.data_end : base.size;
    std::uint64_t directory_table = layout.directory_offset;
    std::uint64_t file_table = layout.file_offset;
    if (new_directories) {
        if (!alignUp(end, TableAlignment, &directory_table)) return outcome(ComposeStatus::TooLarge);
        end = directory_table + layout.directory_size + work.new_directory_bytes;
    }
    if (new_files) {
        if (!alignUp(end, TableAlignment, &file_table)) return outcome(ComposeStatus::TooLarge);
        end = file_table + layout.file_size + work.new_file_bytes;
    }
    if (end > INT64_MAX) return outcome(ComposeStatus::TooLarge);

    // Memory: the header, the new entries and the patches.
    std::size_t changed_directories = 0;
    for (std::size_t index = 0; index < work.directory_count; index++) {
        if (!work.directories[index].added &&
            work.directories[index].links_changed)
            changed_directories++;
    }
    std::size_t hash_runs = 0;
    std::size_t hash_bytes = 0;
    for (const HashTable* table : {&work.directory_hashes, &work.file_hashes}) {
        for (std::uint32_t bucket = 0; bucket < table->buckets; bucket++) {
            if (!table->changed[bucket]) continue;
            const std::uint32_t last = table->runEnd(bucket);
            hash_runs++;
            hash_bytes += (last - bucket + 1) * sizeof(std::uint32_t);
            bucket = last;
        }
    }
    const std::size_t memory_size = HeaderSize +
        static_cast<std::size_t>(work.new_directory_bytes) +
        static_cast<std::size_t>(work.new_file_bytes) + hash_bytes +
        changed_directories * 2 * sizeof(std::uint32_t) +
        work.resized_count * sizeof(FileDataFields);
    memory_ = static_cast<std::uint8_t*>(std::calloc(memory_size, 1));
    memory_size_ = memory_size;
    const std::size_t patch_capacity =
        1 + hash_runs + changed_directories + work.resized_count;
    ScopedBuffer patch_buffer;
    patch_buffer.pointer = std::calloc(patch_capacity, sizeof(OverlayRangeSpec));
    auto* patches = static_cast<OverlayRangeSpec*>(patch_buffer.pointer);
    if (!memory_ || !patches) {
        release();
        return outcome(ComposeStatus::NoMemory);
    }
    std::size_t patch_count = 0;
    std::uint8_t* cursor = memory_;
    const auto placePatch = [&](std::uint64_t offset, const void* bytes,
                                std::size_t size) {
        std::memcpy(cursor, bytes, size);
        patches[patch_count++] = {offset, cursor, size};
        cursor += size;
    };

    // The table copies: the original table from the base, then new entries.
    if (new_directories) {
        if (layout.directory_size)
            work.backgrounds[work.background_count++] = {
                directory_table, nullptr,
                static_cast<std::size_t>(layout.directory_size),
                layout.directory_offset};
        std::uint8_t* entries = cursor;
        for (std::size_t index = 0; index < work.directory_count; index++) {
            const Directory& directory = work.directories[index];
            if (!directory.added) continue;
            const std::size_t separator =
                lastSeparator(directory.path, directory.path_size);
            const std::size_t name_size = directory.path_size - separator - 1;
            const DirectoryEntry entry = {
                directory.parent, directory.sibling, directory.child_directory,
                directory.child_file, directory.next_hash,
                static_cast<std::uint32_t>(name_size),
            };
            std::uint8_t* output = entries + (directory.offset - layout.directory_size);
            std::memcpy(output, &entry, sizeof(entry));
            std::memcpy(output + sizeof(entry),
                        directory.path + separator + 1, name_size);
        }
        work.backgrounds[work.background_count++] = {
            directory_table + layout.directory_size, entries,
            static_cast<std::size_t>(work.new_directory_bytes)};
        cursor += work.new_directory_bytes;
    }
    if (new_files) {
        if (layout.file_size)
            work.backgrounds[work.background_count++] = {
                file_table, nullptr,
                static_cast<std::size_t>(layout.file_size),
                layout.file_offset};
        std::uint8_t* entries = cursor;
        for (std::size_t index = 0; index < work.file_count; index++) {
            const File& file = work.files[index];
            const FileEntry entry = {
                file.parent, file.sibling,
                file.input->size ? file.data_address - layout.data_offset : 0,
                file.input->size, file.next_hash,
                static_cast<std::uint32_t>(file.name_size),
            };
            std::uint8_t* output = entries + (file.offset - layout.file_size);
            std::memcpy(output, &entry, sizeof(entry));
            std::memcpy(output + sizeof(entry), file.name, file.name_size);
        }
        work.backgrounds[work.background_count++] = {
            file_table + layout.file_size, entries,
            static_cast<std::size_t>(work.new_file_bytes)};
        cursor += work.new_file_bytes;
    }

    // The header, pointing at the table copies.
    std::uint8_t header[HeaderSize];
    const int header_result = base.read(base.context, 0, header, sizeof(header));
    if (header_result) {
        release();
        return outcome(ComposeStatus::ReadFailed, 0, header_result);
    }
    if (new_directories) {
        const std::uint64_t size = layout.directory_size + work.new_directory_bytes;
        std::memcpy(header + DirectoryTableOffsetField, &directory_table, 8);
        std::memcpy(header + DirectoryTableSizeField, &size, 8);
    }
    if (new_files) {
        const std::uint64_t size = layout.file_size + work.new_file_bytes;
        std::memcpy(header + FileTableOffsetField, &file_table, 8);
        std::memcpy(header + FileTableSizeField, &size, 8);
    }
    placePatch(0, header, sizeof(header));

    // Patches over the base and the table copies: changed hash buckets, in
    // runs; the child links of existing directories; resized files' fields.
    for (const HashTable* table : {&work.directory_hashes, &work.file_hashes}) {
        for (std::uint32_t bucket = 0; bucket < table->buckets; bucket++) {
            if (!table->changed[bucket]) continue;
            const std::uint32_t last = table->runEnd(bucket);
            placePatch(table->offset + std::uint64_t(bucket) * sizeof(std::uint32_t),
                       table->heads + bucket,
                       (last - bucket + 1) * sizeof(std::uint32_t));
            bucket = last;
        }
    }
    for (std::size_t index = 0; index < work.directory_count; index++) {
        const Directory& directory = work.directories[index];
        if (directory.added || !directory.links_changed) continue;
        const std::uint32_t links[2] = {directory.child_directory,
                                        directory.child_file};
        placePatch(directory_table + directory.offset + DirectoryChildLinksOffset,
                   links, sizeof(links));
    }
    for (std::size_t index = 0; index < work.resized_count; index++) {
        const ResizedFile& file = work.resized[index];
        const FileDataFields fields = {
            file.input->size ? file.data_address - file.data_region_offset : 0,
            file.input->size,
        };
        placePatch(file_table + file.table_offset, &fields, sizeof(fields));
    }

    // Lay the patches over the file data and table copies.
    std::sort(patches, patches + patch_count,
              [](const OverlayRangeSpec& left, const OverlayRangeSpec& right) {
                  return left.offset < right.offset;
              });
    for (std::size_t index = 1; index < patch_count; index++) {
        if (rangeEnd(patches[index - 1]) > patches[index].offset) {
            release();
            return outcome(ComposeStatus::InvalidRomfs);
        }
    }
    if (!work.sortBackgrounds()) {
        release();
        return outcome(ComposeStatus::InvalidRomfs);
    }
    const std::size_t range_count = mergeRanges(
        work.backgrounds, work.background_count, patches, patch_count, nullptr);
    ranges_ = static_cast<OverlayRangeSpec*>(
        std::calloc(range_count, sizeof(OverlayRangeSpec)));
    if (!ranges_) {
        release();
        return outcome(ComposeStatus::NoMemory);
    }
    range_count_ = mergeRanges(work.backgrounds, work.background_count,
                               patches, patch_count, ranges_);
    virtual_size_ = end;
    return outcome(ComposeStatus::Ready);
}

} // namespace LayeredFs
