// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

/// Borrowed retained FS storage channel. Its pointer word selects the FS
/// address read or written by the next data operation. The original pointer
/// is restored before HEN returns to normal game arming. The earlier
/// LayeredFS plugin staged the mapped resident's pages on the console with
/// the same transaction; HEN keeps it so the resident needs no plugin.
class LayeredFsHeapChannel {
  public:
    LayeredFsHeapChannel(Handle storage, s64 pointer_offset, s64 data_offset);
    ~LayeredFsHeapChannel();
    LayeredFsHeapChannel(const LayeredFsHeapChannel&) = delete;
    LayeredFsHeapChannel& operator=(const LayeredFsHeapChannel&) = delete;

    Result begin();
    Result read(u64 address, void* output, size_t size);
    Result write(u64 address, const void* bytes, size_t size);
    Result restore();

  private:
    FsStorage storage_ = {};
    s64 pointer_offset_;
    s64 data_offset_;
    u64 original_pointer_ = 0;
    bool active_ = false;
};
