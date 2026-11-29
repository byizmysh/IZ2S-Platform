// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch/types.h>

// Opens the SD filesystem on an already initialized root borrowed for this
// call. RO owns the returned filesystem object and never calls HEN to read it.
Result roAdoptPatchFilesystem(Handle root);
void roClosePatchFilesystem();

// Apply matching IPS/IPS32 files to a validated, writable mapped NRO.
Result roApplyNroPatches(const u8 build_id[32], u8* image, size_t size);
