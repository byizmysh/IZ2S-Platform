// SPDX-License-Identifier: GPL-2.0-only
// Host test of romfs_image: an image in parts read as one, and a view's
// ranges named by the image's file or parts, both for an image laid over a
// game's RomFS and for one that replaces it. The views are read back as the
// FS resident reads them.
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "romfs_compose.hpp"
#include "romfs_image.hpp"
#include "romfs_list.hpp"

namespace {

using LayeredFs::OverlayRangeSpec;
using LayeredFs::RomfsImageLayout;
using LayeredFs::RomfsImageNames;
using LayeredFs::RomfsImageRole;
using LayeredFs::RomfsHeaderSize;
using LayeredFs::romfsHeaderFits;

constexpr std::uint32_t NoEntry = 0xffffffffu;
constexpr char ImagePath[] = "/kaihen/contents/0100000000010000/romfs.bin";

void put32(std::vector<std::uint8_t>& image, std::size_t offset,
           std::uint32_t value) {
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

void put64(std::vector<std::uint8_t>& image, std::size_t offset,
           std::uint64_t value) {
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

std::uint32_t get32(const std::uint8_t* bytes) {
    std::uint32_t value;
    std::memcpy(&value, bytes, sizeof(value));
    return value;
}

std::size_t align(std::size_t value, std::size_t alignment) {
    return (value + alignment - 1) / alignment * alignment;
}

std::uint32_t pathHash(std::uint32_t parent, const std::string& name) {
    std::uint32_t hash = parent ^ 123456789u;
    for (unsigned char character : name) {
        hash = (hash >> 5) | (hash << 27);
        hash ^= character;
    }
    return hash;
}

/// Writes a RomFS image whose files are all in the root directory. files
/// maps a name without separator to the file's data.
std::vector<std::uint8_t> buildFlatRomfs(
    const std::map<std::string, std::string>& files,
    std::uint32_t file_buckets) {
    const std::size_t directory_hash = 0x50;
    const std::size_t directory_table = directory_hash + 4;
    const std::size_t directory_table_size = 0x18;
    const std::size_t file_hash = directory_table + directory_table_size;
    const std::size_t file_table = file_hash + 4 * file_buckets;
    std::map<std::string, std::uint32_t> entry_offset;
    std::map<std::string, std::size_t> data_offset;
    std::uint32_t file_table_size = 0;
    std::size_t data_size = 0;
    for (const auto& [name, data] : files) {
        entry_offset[name] = file_table_size;
        file_table_size +=
            static_cast<std::uint32_t>(align(0x20 + name.size(), 4));
        data_offset[name] = data_size;
        data_size = align(data_size + data.size(), 16);
    }
    const std::size_t data_region = align(file_table + file_table_size, 16);

    std::vector<std::uint8_t> image(data_region + data_size + 5, 0xcc);
    put64(image, 0x00, 0x50);
    put64(image, 0x08, directory_hash);
    put64(image, 0x10, 4);
    put64(image, 0x18, directory_table);
    put64(image, 0x20, directory_table_size);
    put64(image, 0x28, file_hash);
    put64(image, 0x30, 4 * file_buckets);
    put64(image, 0x38, file_table);
    put64(image, 0x40, file_table_size);
    put64(image, 0x48, data_region);
    for (std::uint32_t bucket = 0; bucket < file_buckets; bucket++)
        put32(image, file_hash + 4 * bucket, NoEntry);

    std::uint32_t first_file = NoEntry;
    for (const auto& [name, data] : files) {
        const std::size_t at = file_table + entry_offset[name];
        const std::uint32_t bucket = pathHash(0, name) % file_buckets;
        put32(image, at + 0x00, 0);
        put32(image, at + 0x04, first_file);
        put64(image, at + 0x08, data_offset[name]);
        put64(image, at + 0x10, data.size());
        put32(image, at + 0x18, get32(image.data() + file_hash + 4 * bucket));
        put32(image, at + 0x1c, static_cast<std::uint32_t>(name.size()));
        std::memcpy(image.data() + at + 0x20, name.data(), name.size());
        put32(image, file_hash + 4 * bucket, entry_offset[name]);
        std::memcpy(image.data() + data_region + data_offset[name],
                    data.data(), data.size());
        first_file = entry_offset[name];
    }
    // The root: its own parent, no sibling, no child directory.
    put32(image, directory_table + 0x00, 0);
    put32(image, directory_table + 0x04, NoEntry);
    put32(image, directory_table + 0x08, NoEntry);
    put32(image, directory_table + 0x0c, first_file);
    put32(image, directory_table + 0x10, NoEntry);
    put32(image, directory_table + 0x14, 0);
    put32(image, directory_hash, 0);
    return image;
}

std::string content(const std::string& seed, std::size_t size) {
    std::string data(size, 0);
    for (std::size_t index = 0; index < size; index++)
        data[index] =
            static_cast<char>(seed[index % seed.size()] + index / seed.size());
    return data;
}

int readVector(void* context, std::uint64_t offset, void* output,
               std::size_t size) {
    const auto& image = *static_cast<const std::vector<std::uint8_t>*>(context);
    if (offset > image.size() || size > image.size() - offset) return 1;
    std::memcpy(output, image.data() + offset, size);
    return 0;
}

/// An image cut into parts of the given sizes; the last part takes the
/// rest. No sizes gives an image in one file.
struct StoredImage {
    std::vector<std::uint8_t> bytes;
    RomfsImageLayout layout;
    std::vector<std::vector<std::uint8_t>> parts;
    RomfsImageNames names;
    int reads = 0;
    int fail_part = -1;

    StoredImage(std::vector<std::uint8_t> image,
                const std::vector<std::size_t>& part_sizes)
        : bytes(std::move(image)) {
        if (part_sizes.empty()) {
            assert(LayeredFs::setRomfsImageFile(&layout, bytes.size()));
            parts.push_back(bytes);
        } else {
            std::size_t at = 0;
            for (std::size_t index = 0; index <= part_sizes.size(); index++) {
                const std::size_t size = index < part_sizes.size()
                    ? part_sizes[index] : bytes.size() - at;
                assert(size && at + size <= bytes.size());
                assert(LayeredFs::addRomfsImagePart(&layout, size));
                parts.emplace_back(bytes.begin() + at,
                                   bytes.begin() + at + size);
                at += size;
            }
            assert(at == bytes.size());
        }
        assert(layout.size == bytes.size());
        assert(LayeredFs::formatRomfsImageNames(layout, ImagePath, &names));
    }

    static int readPart(void* context, std::size_t part,
                        std::uint64_t part_offset, void* output,
                        std::size_t size) {
        auto& self = *static_cast<StoredImage*>(context);
        self.reads++;
        if (static_cast<int>(part) == self.fail_part) return 7;
        assert(part < self.parts.size());
        assert(part_offset + size <= self.parts[part].size());
        std::memcpy(output, self.parts[part].data() + part_offset, size);
        return 0;
    }

    static int read(void* context, std::uint64_t offset, void* output,
                    std::size_t size) {
        auto& self = *static_cast<StoredImage*>(context);
        return LayeredFs::readRomfsImage(self.layout, readPart, &self, offset,
                                         output, size);
    }

    RomfsReader reader() { return {this, layout.size, read}; }

    /// The part that a range's name selects.
    const std::vector<std::uint8_t>& partOf(const OverlayRangeSpec& range) {
        assert(range.directory == names.path);
        if (!layout.part_count) {
            assert(!range.name);
            return parts[0];
        }
        assert(range.name && range.name[0] == '/');
        const std::size_t index = std::strtoul(range.name + 1, nullptr, 10);
        assert(index < parts.size());
        assert(range.name == names.parts[index]);
        return parts[index];
    }
};

void testLayout() {
    RomfsImageLayout layout;
    assert(!LayeredFs::setRomfsImageFile(&layout, 0));
    assert(LayeredFs::setRomfsImageFile(&layout, 12));
    assert(!layout.part_count && layout.size == 12);

    layout = {};
    assert(!LayeredFs::addRomfsImagePart(&layout, 0));
    for (std::size_t index = 0; index < LayeredFs::MaxRomfsImageParts; index++)
        assert(LayeredFs::addRomfsImagePart(&layout, index + 1));
    assert(!LayeredFs::addRomfsImagePart(&layout, 1));
    assert(layout.part_count == LayeredFs::MaxRomfsImageParts);
    assert(layout.size == LayeredFs::MaxRomfsImageParts *
                              (LayeredFs::MaxRomfsImageParts + 1) / 2);

    layout = {};
    assert(LayeredFs::addRomfsImagePart(&layout, 0x7000000000000000ull));
    assert(!LayeredFs::addRomfsImagePart(&layout, 0x1000000000000000ull));

    char name[LayeredFs::RomfsImagePartNameSize];
    assert(LayeredFs::formatRomfsImagePartName(0, name) &&
           !std::strcmp(name, "/00"));
    assert(LayeredFs::formatRomfsImagePartName(63, name) &&
           !std::strcmp(name, "/63"));
    assert(!LayeredFs::formatRomfsImagePartName(
        LayeredFs::MaxRomfsImageParts, name));
}

void testReadAcrossParts() {
    std::vector<std::uint8_t> bytes(40);
    for (std::size_t index = 0; index < bytes.size(); index++)
        bytes[index] = static_cast<std::uint8_t>(index * 7 + 1);

    StoredImage image(bytes, {5, 3, 16});
    assert(image.layout.part_count == 4);
    for (std::size_t offset = 0; offset <= bytes.size(); offset++) {
        for (std::size_t size = 0; offset + size <= bytes.size(); size++) {
            std::vector<std::uint8_t> read(size + 1, 0xee);
            assert(StoredImage::read(&image, offset, read.data(), size) == 0);
            assert(!std::memcmp(read.data(), bytes.data() + offset, size));
            assert(read[size] == 0xee);
        }
    }
    std::uint8_t byte = 0;
    assert(StoredImage::read(&image, bytes.size(), &byte, 1) == 1);
    assert(StoredImage::read(&image, bytes.size() + 1, &byte, 0) == 1);

    // A read spans parts 0 to 2: the failure of part 1 is the result.
    image.fail_part = 1;
    std::uint8_t span[12];
    assert(StoredImage::read(&image, 2, span, sizeof(span)) == 7);
    image.fail_part = -1;

    // One file: every read is one call, for part zero.
    StoredImage file(bytes, {});
    assert(!file.layout.part_count);
    std::uint8_t whole[40];
    assert(StoredImage::read(&file, 0, whole, sizeof(whole)) == 0);
    assert(file.reads == 1 && !std::memcmp(whole, bytes.data(), 40));
}

std::vector<OverlayRangeSpec> name(const std::vector<OverlayRangeSpec>& ranges,
                                   const StoredImage& image,
                                   std::uint64_t image_object,
                                   RomfsImageRole role) {
    const std::size_t count = LayeredFs::nameRomfsImageRanges(
        ranges.data(), ranges.size(), image.layout, image.names, image_object,
        role, nullptr, 0);
    assert(count != LayeredFs::InvalidRomfsImageRanges);
    std::vector<OverlayRangeSpec> named(count);
    assert(LayeredFs::nameRomfsImageRanges(
               ranges.data(), ranges.size(), image.layout, image.names,
               image_object, role, named.data(), named.size()) == count);
    // A short output is counted, not overrun.
    if (count > 1) {
        std::vector<OverlayRangeSpec> shorter(count);
        assert(LayeredFs::nameRomfsImageRanges(
                   ranges.data(), ranges.size(), image.layout, image.names,
                   image_object, role, shorter.data(), count - 1) == count);
        assert(!shorter[count - 1].size && !shorter[count - 1].directory);
    }
    return named;
}

std::size_t invalid(const std::vector<OverlayRangeSpec>& ranges,
                    const StoredImage& image, RomfsImageRole role) {
    return LayeredFs::nameRomfsImageRanges(
        ranges.data(), ranges.size(), image.layout, image.names, 9, role,
        nullptr, 0);
}

OverlayRangeSpec imageRange(std::uint64_t offset, std::size_t size,
                            std::uint64_t image_offset) {
    OverlayRangeSpec range = {};
    range.offset = offset;
    range.size = size;
    range.file_object = 9;
    range.file_offset = image_offset;
    return range;
}

void testHeaderFits() {
    const std::vector<std::uint8_t> image =
        buildFlatRomfs({{"a", "one"}, {"b", "two"}}, 3);
    std::uint8_t header[RomfsHeaderSize];
    std::memcpy(header, image.data(), sizeof(header));
    assert(romfsHeaderFits(header, image.size()));

    // The image without its end: a table, or the data, starts beyond it.
    std::uint64_t last_table_end = 0;
    for (std::size_t field = 0x08; field < 0x48; field += 0x10) {
        std::uint64_t offset = 0, size = 0;
        std::memcpy(&offset, header + field, 8);
        std::memcpy(&size, header + field + 8, 8);
        if (offset + size > last_table_end) last_table_end = offset + size;
    }
    assert(romfsHeaderFits(header, last_table_end));
    assert(!romfsHeaderFits(header, last_table_end - 1));
    std::uint64_t data_offset = 0;
    std::memcpy(&data_offset, header + 0x48, 8);
    assert(!romfsHeaderFits(header, data_offset - 1));

    // Not a RomFS: another header size, a table inside the header, a size
    // that wraps.
    std::uint8_t other[RomfsHeaderSize];
    std::memcpy(other, header, sizeof(other));
    other[0] = 0x51;
    assert(!romfsHeaderFits(other, image.size()));
    std::memcpy(other, header, sizeof(other));
    std::memset(other + 0x18, 0, 8);
    assert(!romfsHeaderFits(other, image.size()));
    std::memcpy(other, header, sizeof(other));
    std::memset(other + 0x40, 0xff, 8);
    assert(!romfsHeaderFits(other, image.size()));
    std::memset(other, 0, sizeof(other));
    assert(!romfsHeaderFits(other, image.size()));
}

void testOverlayRanges() {
    const std::uint8_t memory[4] = {1, 2, 3, 4};
    OverlayRangeSpec bytes = {};
    bytes.offset = 0;
    bytes.bytes = memory;
    bytes.size = 4;
    OverlayRangeSpec loose = {};
    loose.offset = 0x100;
    loose.size = 0x20;
    loose.file_object = 3;
    OverlayRangeSpec original = {};
    original.offset = 0x200;
    original.size = 0x10;
    original.original_offset = 0x40;
    const std::vector<OverlayRangeSpec> ranges = {
        bytes, imageRange(0x10, 20, 7), loose, original,
        imageRange(0x300, 6, 30),
    };

    // One file: each image range reads the file at its own offset.
    StoredImage file(std::vector<std::uint8_t>(40, 0xaa), {});
    std::vector<OverlayRangeSpec> named = name(ranges, file, 9,
                                               RomfsImageRole::Overlay);
    assert(named.size() == ranges.size());
    assert(named[0].bytes == memory && named[0].size == 4);
    assert(named[1].offset == 0x10 && named[1].size == 20 &&
           named[1].directory == file.names.path && !named[1].name &&
           named[1].file_offset == 7 && !named[1].file_object);
    assert(named[2].file_object == 3 && !named[2].directory);
    assert(named[3].original_offset == 0x40 && !named[3].directory &&
           !named[3].file_object && !named[3].bytes);
    assert(named[4].directory == file.names.path &&
           named[4].file_offset == 30 && named[4].size == 6);

    // Parts of 5, 3, 16 and 16 bytes: image bytes 7 to 26 lie in parts 1 to
    // 3, image bytes 30 to 35 in part 3 alone.
    StoredImage parts(std::vector<std::uint8_t>(40, 0xaa), {5, 3, 16});
    named = name(ranges, parts, 9, RomfsImageRole::Overlay);
    assert(named.size() == ranges.size() + 2);
    assert(named[1].offset == 0x10 && named[1].size == 1 &&
           named[1].name == parts.names.parts[1] && named[1].file_offset == 2);
    assert(named[2].offset == 0x11 && named[2].size == 16 &&
           named[2].name == parts.names.parts[2] && named[2].file_offset == 0);
    assert(named[3].offset == 0x21 && named[3].size == 3 &&
           named[3].name == parts.names.parts[3] && named[3].file_offset == 0);
    for (std::size_t index = 1; index <= 3; index++)
        assert(named[index].directory == parts.names.path &&
               !named[index].file_object && !named[index].bytes);
    assert(named[4].file_object == 3);
    assert(named[5].original_offset == 0x40 && !named[5].directory);
    assert(named[6].offset == 0x300 && named[6].size == 6 &&
           named[6].name == parts.names.parts[3] && named[6].file_offset == 6);

    // No range reads outside the image, and ranges stay sorted.
    assert(invalid({imageRange(0, 2, 39)}, parts, RomfsImageRole::Overlay) ==
           LayeredFs::InvalidRomfsImageRanges);
    assert(invalid({imageRange(0, 1, 40)}, parts, RomfsImageRole::Overlay) ==
           LayeredFs::InvalidRomfsImageRanges);
    assert(invalid({imageRange(8, 4, 0), imageRange(10, 4, 8)}, parts,
                   RomfsImageRole::Overlay) ==
           LayeredFs::InvalidRomfsImageRanges);
    assert(invalid({}, parts, RomfsImageRole::Overlay) == 0);
}

void testBaseRanges() {
    // No ranges: the whole image, one range for each part.
    StoredImage parts(std::vector<std::uint8_t>(40, 0xaa), {5, 3, 16});
    std::vector<OverlayRangeSpec> named = name({}, parts, 9,
                                               RomfsImageRole::Base);
    assert(named.size() == 4);
    std::uint64_t at = 0;
    for (std::size_t index = 0; index < named.size(); index++) {
        assert(named[index].offset == at && !named[index].file_offset &&
               named[index].size == parts.layout.part_sizes[index] &&
               named[index].name == parts.names.parts[index]);
        at += named[index].size;
    }
    assert(at == 40);

    StoredImage file(std::vector<std::uint8_t>(40, 0xaa), {});
    named = name({}, file, 9, RomfsImageRole::Base);
    assert(named.size() == 1 && named[0].offset == 0 && named[0].size == 40 &&
           named[0].directory == file.names.path && !named[0].name);

    // Gaps below the image's size read the image; a range that mapped the
    // original storage reads the image at that offset; ranges beyond the
    // image keep their place.
    const std::uint8_t memory[8] = {};
    OverlayRangeSpec header = {};
    header.bytes = memory;
    header.size = 8;
    OverlayRangeSpec table = {};
    table.offset = 48;
    table.size = 6;
    table.original_offset = 4;
    OverlayRangeSpec added = {};
    added.offset = 60;
    added.size = 5;
    added.file_object = 2;
    named = name({header, imageRange(20, 4, 20), table, added}, file, 9,
                 RomfsImageRole::Base);
    assert(named.size() == 6);
    assert(named[0].bytes == memory);
    assert(named[1].offset == 8 && named[1].size == 12 &&
           named[1].file_offset == 8 && named[1].directory == file.names.path);
    assert(named[2].offset == 20 && named[2].size == 4 &&
           named[2].file_offset == 20);
    assert(named[3].offset == 24 && named[3].size == 16 &&
           named[3].file_offset == 24);
    assert(named[4].offset == 48 && named[4].size == 6 &&
           named[4].file_offset == 4 && named[4].directory == file.names.path &&
           !named[4].original_offset);
    assert(named[5].offset == 60 && named[5].file_object == 2);

    // A table copy cannot come from beyond the image.
    table.original_offset = 36;
    assert(invalid({table}, file, RomfsImageRole::Base) ==
           LayeredFs::InvalidRomfsImageRanges);
}

/// A view as the resident reads it: its ranges first, then the game's own
/// storage. Counts the bytes that came from the game's storage.
struct View {
    std::vector<OverlayRangeSpec> ranges;
    std::uint64_t size;
    StoredImage* image;
    const std::vector<std::string>* loose; // file_object N is loose[N - 1]
    const std::vector<std::uint8_t>* game;
    std::uint64_t game_bytes = 0;

    static int read(void* context, std::uint64_t offset, void* output,
                    std::size_t size) {
        auto& view = *static_cast<View*>(context);
        if (offset > view.size || size > view.size - offset) return 1;
        auto* bytes = static_cast<std::uint8_t*>(output);
        for (std::size_t index = 0; index < size; index++) {
            const std::uint64_t at = offset + index;
            const auto after = std::upper_bound(
                view.ranges.begin(), view.ranges.end(), at,
                [](std::uint64_t value, const OverlayRangeSpec& range) {
                    return value < range.offset;
                });
            const OverlayRangeSpec* range =
                after == view.ranges.begin() ? nullptr : &*(after - 1);
            if (!range || at >= range->offset + range->size) {
                bytes[index] = at < view.game->size() ? (*view.game)[at] : 0;
                view.game_bytes++;
                continue;
            }
            const std::uint64_t delta = at - range->offset;
            if (range->bytes) {
                bytes[index] = range->bytes[delta];
            } else if (range->directory) {
                const auto& part = view.image->partOf(*range);
                assert(range->file_offset + delta < part.size());
                bytes[index] = part[range->file_offset + delta];
            } else if (range->file_object) {
                const std::string& source =
                    (*view.loose)[range->file_object - 1];
                assert(range->file_offset + delta < source.size());
                bytes[index] = static_cast<std::uint8_t>(
                    source[range->file_offset + delta]);
            } else {
                assert(range->original_offset + delta < view.game->size());
                bytes[index] = (*view.game)[range->original_offset + delta];
                view.game_bytes++;
            }
        }
        return 0;
    }

    RomfsReader reader() { return {this, size, read}; }
};

std::string fileOf(const RomfsReader& reader, const std::string& path) {
    std::uint64_t offset = 0, size = 0;
    const int result = romfsResolvePath(&reader, path.c_str(), &offset, &size);
    if (result) {
        std::fprintf(stderr, "resolve %s: %d\n", path.c_str(), result);
        assert(false);
    }
    std::string data(size, 0);
    assert(reader.read(reader.context, offset, data.data(), size) == 0);
    return data;
}

bool has(const RomfsReader& reader, const std::string& path) {
    std::uint64_t offset = 0, size = 0;
    return romfsResolvePath(&reader, path.c_str(), &offset, &size) == 0;
}

struct ImageFiles {
    std::vector<std::string> paths;
    std::vector<LayeredFs::ComposeInput> inputs;
};

bool collectImageFile(void* context, const char* path,
                      std::uint64_t data_offset, std::uint64_t size) {
    auto& files = *static_cast<ImageFiles*>(context);
    files.paths.push_back(path);
    files.inputs.push_back({nullptr, size, size ? 9u : 0u, data_offset});
    return true;
}

/// The packer accepts the view once its loose files are named too.
void checkPacks(std::vector<OverlayRangeSpec> ranges,
                std::uint64_t original_size, std::uint64_t virtual_size) {
    for (OverlayRangeSpec& range : ranges) {
        if (!range.file_object) continue;
        range.directory = "/kaihen/contents/0100000000010000/romfs";
        range.name = "/loose";
        range.file_object = 0;
    }
    const std::uint8_t signature[8] = {};
    const LayeredFs::OverlaySetSpec spec = {
        original_size, virtual_size, 0, signature, sizeof(signature),
        ranges.data(), ranges.size(), 0x1000,
    };
    assert(LayeredFs::overlaySetSize(spec) != 0);
}

/// An image in parts laid over a game's RomFS: its files are listed through
/// the parts and read from them, and the game's other files stay.
void testOverlayView(const std::vector<std::size_t>& part_sizes) {
    const std::map<std::string, std::string> game_files = {
        {"kept", content("kept", 300)},
        {"same", content("old", 64)},
        {"grown", content("small", 10)},
    };
    const std::map<std::string, std::string> image_files = {
        {"same", content("new", 64)},
        {"grown", content("larger", 500)},
        {"added", content("added", 77)},
        {"empty", ""},
    };
    const std::vector<std::uint8_t> game = buildFlatRomfs(game_files, 3);
    StoredImage image(buildFlatRomfs(image_files, 2), part_sizes);

    ImageFiles files;
    const RomfsReader image_reader = image.reader();
    const auto listed = LayeredFs::listRomfsFiles(image_reader,
                                                  collectImageFile, &files);
    assert(listed.status == LayeredFs::RomfsListStatus::Success &&
           listed.file_count == image_files.size());
    for (std::size_t index = 0; index < files.inputs.size(); index++)
        files.inputs[index].path = files.paths[index].c_str();

    const RomfsReader game_reader = {
        const_cast<std::vector<std::uint8_t>*>(&game), game.size(),
        readVector};
    LayeredFs::RomfsComposition composition;
    assert(composition.compose(game_reader, files.inputs.data(),
                               files.inputs.size()).status ==
           LayeredFs::ComposeStatus::Ready);

    const std::vector<OverlayRangeSpec> ranges(
        composition.ranges(), composition.ranges() + composition.rangeCount());
    const std::vector<std::string> no_loose;
    View view = {name(ranges, image, 9, RomfsImageRole::Overlay),
                 composition.virtualSize(), &image, &no_loose, &game};
    const RomfsReader reader = view.reader();
    assert(fileOf(reader, "/kept") == game_files.at("kept"));
    for (const auto& [file, data] : image_files)
        assert(fileOf(reader, "/" + file) == data);
    assert(view.game_bytes != 0);
    checkPacks(view.ranges, game.size(), view.size);
}

/// An image that replaces a game's RomFS, alone and with loose files over
/// it: every file is the image's or a loose file, none of the game's files
/// is there, and no byte of the game's storage is read.
void testReplacingView(const std::vector<std::size_t>& part_sizes,
                       bool with_loose) {
    const std::map<std::string, std::string> game_files = {
        {"game-only", content("game", 4000)},
        {"same", content("game-same", 90)},
    };
    const std::map<std::string, std::string> image_files = {
        {"same", content("image-same", 64)},
        {"kept", content("kept", 300)},
        {"grown", content("small", 10)},
    };
    const std::vector<std::uint8_t> game = buildFlatRomfs(game_files, 3);
    StoredImage image(buildFlatRomfs(image_files, 2), part_sizes);
    // The game's storage is longer than the image, as a game's usually is.
    assert(game.size() > image.bytes.size());

    std::map<std::string, std::string> loose_files;
    if (with_loose) {
        loose_files = {
            {"/same", content("loose-same", 64)},
            {"/grown", content("loose-grown", 900)},
            {"/new/folder/file", content("loose-new", 123)},
        };
    }
    std::vector<std::string> loose;
    std::vector<LayeredFs::ComposeInput> inputs;
    for (const auto& [path, data] : loose_files) {
        loose.push_back(data);
        inputs.push_back({path.c_str(), data.size(), loose.size()});
    }

    LayeredFs::RomfsComposition composition;
    if (!inputs.empty()) {
        const RomfsReader image_reader = image.reader();
        assert(composition.compose(image_reader, inputs.data(),
                                   inputs.size()).status ==
               LayeredFs::ComposeStatus::Ready);
    }
    const std::vector<OverlayRangeSpec> ranges(
        composition.ranges(), composition.ranges() + composition.rangeCount());
    const std::uint64_t virtual_size = std::max<std::uint64_t>(
        {composition.virtualSize(), image.layout.size, game.size()});
    View view = {name(ranges, image, 9, RomfsImageRole::Base), virtual_size,
                 &image, &loose, &game};
    const RomfsReader reader = view.reader();

    for (const auto& [file, data] : image_files) {
        const auto replaced = loose_files.find("/" + file);
        assert(fileOf(reader, "/" + file) ==
               (replaced == loose_files.end() ? data : replaced->second));
    }
    for (const auto& [path, data] : loose_files)
        assert(fileOf(reader, path) == data);
    assert(!has(reader, "/game-only"));
    assert(view.game_bytes == 0);

    // Every byte below the image's size, or the composition's, has a range.
    std::uint64_t covered = 0;
    for (const OverlayRangeSpec& range : view.ranges) {
        assert(range.offset >= covered);
        if (covered < image.layout.size) assert(range.offset == covered);
        covered = range.offset + range.size;
    }
    assert(covered >= image.layout.size);
    checkPacks(view.ranges, game.size(), view.size);
}

} // namespace

int main() {
    testLayout();
    testReadAcrossParts();
    testHeaderFits();
    testOverlayRanges();
    testBaseRanges();
    for (const std::vector<std::size_t>& part_sizes :
         {std::vector<std::size_t>{}, std::vector<std::size_t>{0x60},
          std::vector<std::size_t>{0x51, 0x3f, 1, 0x80}}) {
        testOverlayView(part_sizes);
        testReplacingView(part_sizes, false);
        testReplacingView(part_sizes, true);
    }
    std::puts("romfs image: ok");
    return 0;
}
