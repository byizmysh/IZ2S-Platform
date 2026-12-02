// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

#include "../../layeredfs/sd_tree_scan.hpp"

/// The mod files of one title, from one source: the loose files of its
/// romfs folder, or the files inside its romfs.bin. Each has a RomFS path
/// ("/Model/Link.bfres"), kept in one pool, a size, and where its bytes start
/// in the source: zero for a loose file, the data offset for an image file.
/// There is no file count limit. Each file costs a few hundred bytes of
/// HEN's heap while the view is prepared, and its range records in the
/// region HEN reserved in FS's heap. A view that does not fit is not
/// published, and the game starts without it.
class LayeredFsLooseCatalog {
  public:
    LayeredFsLooseCatalog() = default;
    ~LayeredFsLooseCatalog();
    LayeredFsLooseCatalog(const LayeredFsLooseCatalog&) = delete;
    LayeredFsLooseCatalog& operator=(const LayeredFsLooseCatalog&) = delete;

    /// False when the path is malformed or HEN is out of memory.
    bool add(const char* path, u64 size, u64 source_offset = 0);
    void clear();

    size_t count() const { return count_; }
    const char* path(size_t index) const { return paths_ + files_[index].path_offset; }
    u64 size(size_t index) const { return files_[index].size; }
    u64 sourceOffset(size_t index) const { return files_[index].source_offset; }

  private:
    struct Entry {
        size_t path_offset;
        u64 size;
        u64 source_offset;
    };

    Entry* files_ = nullptr;
    size_t count_ = 0;
    size_t capacity_ = 0;
    char* paths_ = nullptr;
    size_t paths_used_ = 0;
    size_t paths_capacity_ = 0;
};

/// Scans the title's loose RomFS directory through HEN's FS service object.
/// An absent mod directory returns Success with an empty catalog. This runs
/// outside FS hooks; the caller owns the SD filesystem and the catalog.
LayeredFs::SdTreeScanResult scanLayeredFsLooseFiles(
    FsFileSystem* sd, u64 program_id, LayeredFsLooseCatalog* catalog);

/// Formats the title's romfs folder, "/kaihen/contents/<id>/romfs", to which
/// each catalog path is relative. The result is rooted at the retained SD
/// filesystem and contains no sdmc: device prefix.
bool formatLayeredFsRomfsRoot(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]);

/// Formats the path of the title's RomFS image,
/// "/kaihen/contents/<id>/romfs.bin": a file, or a folder that holds the
/// image in parts (romfs_image.hpp). Its files lie under the loose files
/// and over the game's, as with Atmosphere's romfs.bin.
bool formatLayeredFsRomfsImagePath(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]);

/// Formats the path of the file that makes the title's RomFS image replace
/// the game's RomFS, "/kaihen/contents/<id>/romfs.replace". The file's
/// contents are not read.
bool formatLayeredFsRomfsReplacePath(
    u64 program_id, char (&output)[LayeredFs::SdTreePathCapacity]);
