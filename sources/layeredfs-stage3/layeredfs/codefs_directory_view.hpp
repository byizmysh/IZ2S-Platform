// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_scan.hpp"

namespace LayeredFs {

/// Projects an immutable flat CodeFS view into FS's 0x310-byte directory
/// records. `cursor` belongs to one native directory wrapper.
uint32_t readCodeFsDirectoryView(const CodeFsViewEntry* entries,
                                 size_t entry_count, uint32_t* cursor,
                                 uint32_t mode, uint64_t* read_count,
                                 const CodeFsDirectoryBuffer* buffer);

uint32_t countCodeFsDirectoryView(size_t entry_count, uint32_t mode,
                                  uint64_t* count);

} // namespace LayeredFs
