// SPDX-License-Identifier: GPL-2.0-only
#pragma once

#include <switch.h>

/// Selects an installed title's RomFS for the FS resident or a game overlay.
/// Its NCM handle is borrowed only during select(). The initialized FS root
/// remains borrowed for later opens and pulses.
class LayeredFsTrigger {
  public:
    explicit LayeredFsTrigger(Handle filesystem_root);
    LayeredFsTrigger(const LayeredFsTrigger&) = delete;
    LayeredFsTrigger& operator=(const LayeredFsTrigger&) = delete;

    /// Finds the installed update's Program RomFS first, then the base game's
    /// Program RomFS on built-in, SD or game-card storage.
    Result select(Handle ncm_session, u64 application_id = 0);

    /// Opens the selected NCM Program content's RomFS as an FS storage.
    Result open(FsStorage* output) const;

    /// Calls GetSize on the selected RomFS. During installation the temporary
    /// FS resident handles this probe before forwarding the request.
    Result pulse();

    /// Identity of the selected native RomFS. The installer embeds this in
    /// the tail image before installing hooks.
    bool identity(u64* size, u8 signature[32]) const;

  private:
    Handle filesystem_root_;
    char content_path_[FS_MAX_PATH] = {};
    u8 attributes_ = 0;
    u64 size_ = 0;
    u8 signature_[32] = {};
    bool selected_ = false;
};
