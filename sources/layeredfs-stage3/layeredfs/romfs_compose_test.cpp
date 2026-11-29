// SPDX-License-Identifier: GPL-2.0-only
// Host test of RomfsComposition: builds RomFS images, lays loose files over
// them, and reads the result back through the overlay ranges as the FS
// resident does.
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "romfs_compose.hpp"
#include "romfs_list.hpp"

namespace {

constexpr std::uint32_t NoEntry = 0xffffffffu;

std::uint32_t pathHash(std::uint32_t parent, const std::string& name) {
    std::uint32_t hash = parent ^ 123456789u;
    for (unsigned char character : name) {
        hash = (hash >> 5) | (hash << 27);
        hash ^= character;
    }
    return hash;
}

void put32(std::vector<std::uint8_t>& image, std::size_t offset, std::uint32_t value) {
    std::memcpy(image.data() + offset, &value, sizeof(value));
}

void put64(std::vector<std::uint8_t>& image, std::size_t offset, std::uint64_t value) {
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

std::string parentOf(const std::string& path) {
    const std::size_t separator = path.rfind('/');
    return separator == 0 ? "/" : path.substr(0, separator);
}

std::string nameOf(const std::string& path) {
    return path.substr(path.rfind('/') + 1);
}

/// Writes a RomFS image with the given files and bucket counts. Every
/// ancestor directory of a file is created.
std::vector<std::uint8_t> buildRomfs(const std::map<std::string, std::string>& files,
                                     std::uint32_t directory_buckets,
                                     std::uint32_t file_buckets) {
    std::vector<std::string> directories = {"/"};
    for (const auto& [path, data] : files) {
        for (std::size_t at = path.find('/', 1); at != std::string::npos;
             at = path.find('/', at + 1)) {
            const std::string directory = path.substr(0, at);
            if (std::find(directories.begin(), directories.end(), directory) ==
                directories.end())
                directories.push_back(directory);
        }
    }

    std::map<std::string, std::uint32_t> directory_offset;
    std::uint32_t directory_table_size = 0;
    for (const auto& directory : directories) {
        directory_offset[directory] = directory_table_size;
        const std::string name = directory == "/" ? "" : nameOf(directory);
        directory_table_size += static_cast<std::uint32_t>(align(0x18 + name.size(), 4));
    }
    std::map<std::string, std::uint32_t> file_offset;
    std::uint32_t file_table_size = 0;
    for (const auto& [path, data] : files) {
        file_offset[path] = file_table_size;
        file_table_size += static_cast<std::uint32_t>(align(0x20 + nameOf(path).size(), 4));
    }

    const std::size_t directory_hash = 0x50;
    const std::size_t directory_table = directory_hash + 4 * directory_buckets;
    const std::size_t file_hash = directory_table + directory_table_size;
    const std::size_t file_table = file_hash + 4 * file_buckets;
    const std::size_t data_region = align(file_table + file_table_size, 16);
    std::size_t data_size = 0;
    std::map<std::string, std::size_t> data_offset;
    for (const auto& [path, data] : files) {
        data_offset[path] = data_size;
        data_size = align(data_size + data.size(), 16);
    }

    std::vector<std::uint8_t> image(data_region + data_size + 7, 0xcc);
    put64(image, 0x00, 0x50);
    put64(image, 0x08, directory_hash);
    put64(image, 0x10, 4 * directory_buckets);
    put64(image, 0x18, directory_table);
    put64(image, 0x20, directory_table_size);
    put64(image, 0x28, file_hash);
    put64(image, 0x30, 4 * file_buckets);
    put64(image, 0x38, file_table);
    put64(image, 0x40, file_table_size);
    put64(image, 0x48, data_region);
    for (std::uint32_t bucket = 0; bucket < directory_buckets; bucket++)
        put32(image, directory_hash + 4 * bucket, NoEntry);
    for (std::uint32_t bucket = 0; bucket < file_buckets; bucket++)
        put32(image, file_hash + 4 * bucket, NoEntry);

    // Children are linked in reverse order of creation, which the format allows.
    std::map<std::string, std::uint32_t> child_directory, child_file;
    for (const auto& directory : directories) {
        child_directory[directory] = NoEntry;
        child_file[directory] = NoEntry;
    }
    std::map<std::string, std::uint32_t> directory_sibling, file_sibling;
    for (const auto& directory : directories) {
        if (directory == "/") continue;
        const std::string parent = parentOf(directory);
        directory_sibling[directory] = child_directory[parent];
        child_directory[parent] = directory_offset[directory];
    }
    for (const auto& [path, data] : files) {
        const std::string parent = parentOf(path);
        file_sibling[path] = child_file[parent];
        child_file[parent] = file_offset[path];
    }

    for (const auto& directory : directories) {
        const std::size_t at = directory_table + directory_offset[directory];
        const std::string name = directory == "/" ? "" : nameOf(directory);
        const std::uint32_t parent = directory == "/" ? 0 : directory_offset[parentOf(directory)];
        const std::uint32_t bucket = pathHash(parent, name) % directory_buckets;
        put32(image, at + 0x00, parent);
        put32(image, at + 0x04, directory == "/" ? NoEntry : directory_sibling[directory]);
        put32(image, at + 0x08, child_directory[directory]);
        put32(image, at + 0x0c, child_file[directory]);
        put32(image, at + 0x10, get32(image.data() + directory_hash + 4 * bucket));
        put32(image, at + 0x14, static_cast<std::uint32_t>(name.size()));
        std::memcpy(image.data() + at + 0x18, name.data(), name.size());
        put32(image, directory_hash + 4 * bucket, directory_offset[directory]);
    }
    for (const auto& [path, data] : files) {
        const std::size_t at = file_table + file_offset[path];
        const std::string name = nameOf(path);
        const std::uint32_t parent = directory_offset[parentOf(path)];
        const std::uint32_t bucket = pathHash(parent, name) % file_buckets;
        put32(image, at + 0x00, parent);
        put32(image, at + 0x04, file_sibling[path]);
        put64(image, at + 0x08, data_offset[path]);
        put64(image, at + 0x10, data.size());
        put32(image, at + 0x18, get32(image.data() + file_hash + 4 * bucket));
        put32(image, at + 0x1c, static_cast<std::uint32_t>(name.size()));
        std::memcpy(image.data() + at + 0x20, name.data(), name.size());
        put32(image, file_hash + 4 * bucket, file_offset[path]);
        std::memcpy(image.data() + data_region + data_offset[path], data.data(), data.size());
    }
    return image;
}

int readImage(void* context, std::uint64_t offset, void* output, std::size_t size) {
    const auto& image = *static_cast<const std::vector<std::uint8_t>*>(context);
    if (offset > image.size() || size > image.size() - offset) return 1;
    std::memcpy(output, image.data() + offset, size);
    return 0;
}

/// Reads the composition as the resident does: ranges first, then the base
/// below its size, then zeros.
struct ComposedStorage {
    const std::vector<std::uint8_t>* base;
    const LayeredFs::RomfsComposition* composition;
    const std::vector<std::string>* sources; // file_object N is sources[N - 1]
};

int readComposed(void* context, std::uint64_t offset, void* output, std::size_t size) {
    const auto& storage = *static_cast<const ComposedStorage*>(context);
    const auto* ranges = storage.composition->ranges();
    if (offset > storage.composition->virtualSize() ||
        size > storage.composition->virtualSize() - offset)
        return 1;
    auto* bytes = static_cast<std::uint8_t*>(output);
    const auto* ranges_end = ranges + storage.composition->rangeCount();
    for (std::size_t index = 0; index < size; index++) {
        const std::uint64_t at = offset + index;
        // The ranges are sorted and disjoint: only the last one starting at
        // or before at can cover it.
        const auto* after = std::upper_bound(
            ranges, ranges_end, at,
            [](std::uint64_t value, const LayeredFs::OverlayRangeSpec& range) {
                return value < range.offset;
            });
        const LayeredFs::OverlayRangeSpec* spec =
            after == ranges ? nullptr : after - 1;
        if (!spec || at >= spec->offset + spec->size) {
            bytes[index] = at < storage.base->size() ? (*storage.base)[at] : 0;
            continue;
        }
        const std::uint64_t delta = at - spec->offset;
        if (spec->bytes) {
            bytes[index] = spec->bytes[delta];
        } else if (spec->file_object) {
            const std::string& source = (*storage.sources)[spec->file_object - 1];
            assert(spec->file_offset + delta < source.size());
            bytes[index] = static_cast<std::uint8_t>(source[spec->file_offset + delta]);
        } else {
            assert(spec->original_offset + delta < storage.base->size());
            bytes[index] = (*storage.base)[spec->original_offset + delta];
        }
    }
    return 0;
}

/// Lists every file path by walking child and sibling links from the root.
void walk(const RomfsReader& reader, std::uint32_t directory, const std::string& path,
          std::set<std::string>& files, std::set<std::string>& directories) {
    RomfsLayout layout = {};
    assert(romfsReadLayout(&reader, &layout) == 0);
    std::uint8_t entry[0x18];
    assert(reader.read(reader.context, layout.directory_offset + directory, entry,
                       sizeof(entry)) == 0);
    std::uint32_t child = get32(entry + 0x08);
    while (child != NoEntry) {
        std::uint8_t child_entry[0x18] = {};
        assert(reader.read(reader.context, layout.directory_offset + child, child_entry, 0x18) == 0);
        const std::uint32_t name_size = get32(child_entry + 0x14);
        std::string name(name_size, 0);
        assert(reader.read(reader.context, layout.directory_offset + child + 0x18, name.data(),
                           name_size) == 0);
        assert(get32(child_entry + 0x00) == directory);
        const std::string child_path = path + "/" + name;
        assert(directories.insert(child_path).second);
        walk(reader, child, child_path, files, directories);
        child = get32(child_entry + 0x04);
    }
    std::uint32_t file = get32(entry + 0x0c);
    while (file != NoEntry) {
        std::uint8_t file_entry[0x20] = {};
        assert(reader.read(reader.context, layout.file_offset + file, file_entry, 0x20) == 0);
        const std::uint32_t name_size = get32(file_entry + 0x1c);
        std::string name(name_size, 0);
        assert(reader.read(reader.context, layout.file_offset + file + 0x20, name.data(),
                           name_size) == 0);
        assert(get32(file_entry + 0x00) == directory);
        assert(files.insert(path + "/" + name).second);
        file = get32(file_entry + 0x04);
    }
}

std::string readFile(const RomfsReader& reader, const std::string& path) {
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

std::string content(const std::string& seed, std::size_t size) {
    std::string data(size, 0);
    for (std::size_t index = 0; index < size; index++)
        data[index] = static_cast<char>(seed[index % seed.size()] + index / seed.size());
    return data;
}

/// Composes loose over base and checks every file and the whole tree.
void check(const std::map<std::string, std::string>& base_files,
           const std::map<std::string, std::string>& loose,
           std::uint32_t directory_buckets, std::uint32_t file_buckets,
           bool report = false) {
    const std::vector<std::uint8_t> image = buildRomfs(base_files, directory_buckets, file_buckets);
    const RomfsReader base = {const_cast<std::vector<std::uint8_t>*>(&image), image.size(),
                              readImage};

    std::vector<std::string> sources;
    std::vector<LayeredFs::ComposeInput> inputs;
    for (const auto& [path, data] : loose) sources.push_back(data);
    std::size_t index = 0;
    for (const auto& [path, data] : loose) {
        inputs.push_back({path.c_str(), data.size(), data.empty() ? 0 : index + 1});
        index++;
    }

    LayeredFs::RomfsComposition composition;
    const auto started = std::chrono::steady_clock::now();
    const auto result = composition.compose(base, inputs.data(), inputs.size());
    const auto elapsed = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - started).count();
    if (report) {
        std::printf("composed %zu inputs over %zu files: %.1f ms, %zu ranges, "
                    "%zu bytes of memory\n", inputs.size(), base_files.size(),
                    elapsed, composition.rangeCount(), composition.memorySize());
    }
    if (result.status != LayeredFs::ComposeStatus::Ready) {
        std::fprintf(stderr, "compose: status %d input %zu reader %d\n",
                     static_cast<int>(result.status), result.input_index,
                     result.reader_result);
        assert(false);
    }
    for (std::size_t range = 1; range < composition.rangeCount(); range++) {
        const auto& previous = composition.ranges()[range - 1];
        assert(previous.offset + previous.size <= composition.ranges()[range].offset);
    }

    ComposedStorage storage = {&image, &composition, &sources};
    const RomfsReader composed = {&storage, composition.virtualSize(), readComposed};

    std::map<std::string, std::string> expected = base_files;
    for (const auto& [path, data] : loose) expected[path] = data;
    for (const auto& [path, data] : expected) assert(readFile(composed, path) == data);

    std::set<std::string> walked_files, walked_directories;
    walk(composed, 0, "", walked_files, walked_directories);
    std::set<std::string> expected_files;
    for (const auto& [path, data] : expected) expected_files.insert(path);
    assert(walked_files == expected_files);
}

struct ListedFile {
    std::uint64_t data_offset;
    std::uint64_t size;
};

bool collectListed(void* context, const char* path, std::uint64_t data_offset,
                   std::uint64_t size) {
    auto& files = *static_cast<std::map<std::string, ListedFile>*>(context);
    return files.emplace(path, ListedFile{data_offset, size}).second;
}

/// Lists an image built from files and checks every path, size and byte.
void checkListing(const std::map<std::string, std::string>& files) {
    const std::vector<std::uint8_t> image = buildRomfs(files, 5, 7);
    const RomfsReader reader = {const_cast<std::vector<std::uint8_t>*>(&image),
                                image.size(), readImage};
    std::map<std::string, ListedFile> listed;
    const auto result = LayeredFs::listRomfsFiles(reader, collectListed, &listed);
    assert(result.status == LayeredFs::RomfsListStatus::Success);
    assert(result.file_count == files.size() && listed.size() == files.size());
    for (const auto& [path, data] : files) {
        const ListedFile& file = listed.at(path);
        assert(file.size == data.size());
        assert(std::memcmp(image.data() + file.data_offset, data.data(),
                           data.size()) == 0);
    }
}

/// Composes a RomFS image (romfs.bin) and loose files over a game RomFS as
/// HEN does: every loose file, then each image file that no loose file
/// shadows, read from the image at its data offset. Checks the result.
void checkImageMerge(const std::map<std::string, std::string>& game_files,
                     const std::map<std::string, std::string>& image_files,
                     const std::map<std::string, std::string>& loose) {
    const std::vector<std::uint8_t> game = buildRomfs(game_files, 5, 7);
    const RomfsReader base = {const_cast<std::vector<std::uint8_t>*>(&game),
                              game.size(), readImage};
    const std::vector<std::uint8_t> image = buildRomfs(image_files, 3, 11);
    const RomfsReader image_reader = {
        const_cast<std::vector<std::uint8_t>*>(&image), image.size(), readImage};
    std::map<std::string, ListedFile> listed;
    assert(LayeredFs::listRomfsFiles(image_reader, collectListed, &listed).status ==
           LayeredFs::RomfsListStatus::Success);

    // sources[N - 1] holds the bytes of file_object N; the image is last.
    std::vector<std::string> sources;
    std::vector<LayeredFs::ComposeInput> inputs;
    for (const auto& [path, data] : loose) {
        sources.push_back(data);
        inputs.push_back({path.c_str(), data.size(),
                          data.empty() ? 0 : sources.size()});
    }
    sources.emplace_back(image.begin(), image.end());
    const std::uint64_t image_source = sources.size();
    for (const auto& [path, file] : listed) {
        if (loose.count(path)) continue;
        inputs.push_back({path.c_str(), file.size,
                          file.size ? image_source : 0, file.data_offset});
    }

    LayeredFs::RomfsComposition composition;
    const auto result = composition.compose(base, inputs.data(), inputs.size());
    assert(result.status == LayeredFs::ComposeStatus::Ready);
    ComposedStorage storage = {&game, &composition, &sources};
    const RomfsReader composed = {&storage, composition.virtualSize(), readComposed};

    std::map<std::string, std::string> expected = game_files;
    for (const auto& [path, data] : image_files) expected[path] = data;
    for (const auto& [path, data] : loose) expected[path] = data;
    for (const auto& [path, data] : expected) assert(readFile(composed, path) == data);
    std::set<std::string> walked_files, walked_directories;
    walk(composed, 0, "", walked_files, walked_directories);
    assert(walked_files.size() == expected.size());
}

/// An image whose first root file names itself as its sibling must be
/// refused, not listed forever.
void checkLoopingImage() {
    std::vector<std::uint8_t> image =
        buildRomfs({{"/a.bin", "a"}, {"/b.bin", "b"}}, 1, 1);
    const RomfsReader reader = {&image, image.size(), readImage};
    RomfsLayout layout = {};
    assert(romfsReadLayout(&reader, &layout) == 0);
    const std::uint32_t first_file = get32(image.data() + layout.directory_offset + 0x0c);
    put32(image, layout.file_offset + first_file + 0x04, first_file);
    std::size_t visits = 0;
    const auto acceptAll = [](void* context, const char*, std::uint64_t,
                              std::uint64_t) {
        ++*static_cast<std::size_t*>(context);
        return true;
    };
    const auto result = LayeredFs::listRomfsFiles(reader, acceptAll, &visits);
    assert(result.status == LayeredFs::RomfsListStatus::InvalidRomfs);
    assert(visits < 16);
}

LayeredFs::ComposeStatus composeStatus(const std::map<std::string, std::string>& base_files,
                                       const std::vector<std::pair<std::string, std::string>>& loose) {
    const std::vector<std::uint8_t> image = buildRomfs(base_files, 7, 7);
    const RomfsReader base = {const_cast<std::vector<std::uint8_t>*>(&image), image.size(),
                              readImage};
    std::vector<LayeredFs::ComposeInput> inputs;
    for (std::size_t index = 0; index < loose.size(); index++)
        inputs.push_back({loose[index].first.c_str(), loose[index].second.size(), index + 1});
    LayeredFs::RomfsComposition composition;
    return composition.compose(base, inputs.data(), inputs.size()).status;
}

} // namespace

int main() {
    const std::map<std::string, std::string> base = {
        {"/Banc/Scene.bgyml", content("scene", 756)},
        {"/Banc/Field/A.bin", content("field-a", 100)},
        {"/Banc/Field/B.bin", content("field-b", 33)},
        {"/Model/Link.bfres", content("link", 4000)},
        {"/root.txt", content("root", 5)},
        {"/empty.bin", ""},
    };

    // Same-size and resized replacements only: the tables stay in place.
    check(base, {{"/Banc/Scene.bgyml", content("modded", 756)},
                 {"/Model/Link.bfres", content("bigger", 9000)},
                 {"/root.txt", content("x", 2)},
                 {"/empty.bin", content("now", 64)},
                 {"/Banc/Field/B.bin", ""}},
          5, 5);

    // New files in existing directories and in new nested directories.
    check(base, {{"/Banc/New.bin", content("new", 77)},
                 {"/Banc/Field/C.bin", content("c", 300)},
                 {"/AI/kaihen-proof/proof.txt", content("proof", 33)},
                 {"/AI/kaihen-proof/deeper/nested.txt", content("nested", 40)},
                 {"/top.bin", content("top", 1)},
                 {"/zero.bin", ""},
                 {"/Banc/Scene.bgyml", content("both", 1000)}},
          3, 3);

    // Many new files, single buckets: every chain is long, and many new
    // directories hang under existing and new parents.
    std::map<std::string, std::string> many;
    for (int index = 0; index < 400; index++) {
        char path[64];
        std::snprintf(path, sizeof(path), "/Mod/%d/sub%d/file%d.bin", index % 9, index % 4, index);
        many[path] = content(path, 1 + index % 50);
    }
    for (int index = 0; index < 50; index++) {
        char path[64];
        std::snprintf(path, sizeof(path), "/Banc/Field/extra%d.bin", index);
        many[path] = content(path, 3 + index);
    }
    many["/Banc/Field/A.bin"] = content("replaced", 100);
    check(base, many, 1, 1);
    check(base, many, 97, 211);

    // An empty base directory set apart from the root.
    check({{"/only.bin", content("o", 9)}}, {{"/a/b/c/d.bin", content("d", 9)}}, 1, 1);

    // A large mod over a game-sized base: 10,000 new files in 100 new
    // directories, 100 new files in existing directories, and 150
    // replacements, half of them resized. Hash buckets are about as many as
    // entries, as in real images, so most buckets change.
    std::map<std::string, std::string> large_base;
    for (int index = 0; index < 3000; index++) {
        char path[96];
        std::snprintf(path, sizeof(path), "/Game/area_%02d/asset_%04d.bfres",
                      index % 60, index);
        large_base[path] = content(path, 8 + index % 24);
    }
    std::map<std::string, std::string> large_mod;
    for (int index = 0; index < 10000; index++) {
        char path[96];
        std::snprintf(path, sizeof(path),
                      "/stress/dir_%03d/texture_variant_%03d_%03d.bntx.zs",
                      index / 100, index / 100, index % 100);
        large_mod[path] = content(path, 16);
    }
    for (int index = 0; index < 100; index++) {
        char path[96];
        std::snprintf(path, sizeof(path), "/Game/area_%02d/added_%03d.bin",
                      index % 60, index);
        large_mod[path] = content(path, 5 + index % 7);
    }
    for (int index = 0; index < 150; index++) {
        char path[96];
        const int asset = (index * 7) % 3000;
        std::snprintf(path, sizeof(path), "/Game/area_%02d/asset_%04d.bfres",
                      asset % 60, asset);
        const std::size_t original = large_base.at(path).size();
        large_mod[path] = content("modded", index % 2 ? original : original + 40);
    }
    check(large_base, large_mod, 61, 3001, true);

    // RomFS images (romfs.bin): listing, merging under loose files, and a
    // malformed image.
    checkListing(base);
    checkListing(many);
    checkImageMerge(base,
                    {{"/Banc/Scene.bgyml", content("image-scene", 756)},
                     {"/Model/Link.bfres", content("image-link", 5000)},
                     {"/Image/only.bin", content("image-only", 90)},
                     {"/Image/deep/er.bin", content("deeper", 12)},
                     {"/root.txt", content("image-root", 5)}},
                    {{"/Model/Link.bfres", content("loose-link", 300)},
                     {"/Image/deep/er.bin", content("loose-deeper", 20)},
                     {"/loose-only.bin", content("loose", 7)}});
    checkImageMerge(base, many, {});
    checkLoopingImage();

    using LayeredFs::ComposeStatus;
    assert(composeStatus(base, {{"/Banc", "x"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"/root.txt/inner.bin", "x"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"/a.bin", "x"}, {"/a.bin", "y"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"/new/x.bin", "x"}, {"/new", "y"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"relative.bin", "x"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"/trailing/", "x"}}) == ComposeStatus::InvalidInput);
    assert(composeStatus(base, {{"/a//b.bin", "x"}}) == ComposeStatus::InvalidInput);

    std::puts("romfs compose test: PASS");
    return 0;
}
