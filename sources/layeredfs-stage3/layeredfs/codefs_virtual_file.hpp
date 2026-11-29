// SPDX-License-Identifier: GPL-2.0-only
// Virtual CodeFS files in the FS resident: a native file object bound to
// operations that answer its Read and GetSize in place of FS. The IPS
// patcher (codefs_ips_runtime.cpp) and ExeFS packages
// (codefs_package_runtime.cpp) create them; codefs_virtual_file.cpp holds
// the file hooks that dispatch to them.
#pragma once

#include "codefs_bindings.hpp"
#include "fs_arena.hpp"

namespace LayeredFs {

/// FS's file methods behind the resident's hooks: calling them never
/// re-enters a virtual file.
CodeFsFileMethods nativeCodeFsFileMethods();

/// FS's block allocator, for a virtual file's state.
FsBlockMethods fsBlockMethods();

/// Adds one reference to a native file. A binding holds it so
/// that the file outlives its client's Release until the last reader of the
/// virtual file has left; the binding's destroy operation drops it.
void retainNativeFile(void* file);

/// Binds file to view and ops, takes the binding's reference and publishes
/// it. False, with nothing bound or retained, when the table is full.
bool bindVirtualFile(void* file, void* view, const CodeFsVirtualFileOps& ops);

/// Reads exactly size bytes at offset through FS's native Read.
bool readNativeFile(void* file, uint64_t offset, void* output, size_t size);

} // namespace LayeredFs
