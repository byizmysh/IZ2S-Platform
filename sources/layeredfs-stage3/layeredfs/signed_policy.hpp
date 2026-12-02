// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include "codefs_identity.hpp"

namespace LayeredFs {

/// True when the file at other_path has the ACID and the ACI0 of this
/// CodeFS object's main.npdm. Loader's checks of such a file come out as
/// they do for the native one, and the program gets the same access. Only
/// the fields before them can differ, such as the main thread's stack size.
bool sameSignedCodeFsPolicy(void* filesystem, void* other_filesystem,
                            const char* other_path,
                            const CodeFsFileMethods& methods);

} // namespace LayeredFs
