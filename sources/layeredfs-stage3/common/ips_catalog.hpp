// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

namespace Kaihen {

// Scans the named patch directory's patchsets and applies files named for the
// module's 32-byte build ID. A missing directory is an ordinary no-patch case.
// The caller owns sd and the image buffer.
Result applyIpsCatalog(FsFileSystem* sd, const char* directory,
                       const u8 build_id[32], u8* image,
                       size_t image_size, size_t protected_size,
                       size_t image_offset);

} // namespace Kaihen
