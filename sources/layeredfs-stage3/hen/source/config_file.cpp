// SPDX-License-Identifier: GPL-2.0-only
// Reads kaiHEN's configuration file from the SD card. See config.hpp.
#include "config.hpp"

#include <switch/services/hid.h>
#include "../../common/sd_writer.hpp"

namespace {

constexpr bool sameButton(KaihenButton kaihen, HidNpadButton libnx) {
    return static_cast<u64>(kaihen) == static_cast<u64>(libnx);
}

static_assert(sameButton(KaihenButton_A, HidNpadButton_A) &&
              sameButton(KaihenButton_B, HidNpadButton_B) &&
              sameButton(KaihenButton_X, HidNpadButton_X) &&
              sameButton(KaihenButton_Y, HidNpadButton_Y) &&
              sameButton(KaihenButton_StickL, HidNpadButton_StickL) &&
              sameButton(KaihenButton_StickR, HidNpadButton_StickR) &&
              sameButton(KaihenButton_L, HidNpadButton_L) &&
              sameButton(KaihenButton_R, HidNpadButton_R) &&
              sameButton(KaihenButton_ZL, HidNpadButton_ZL) &&
              sameButton(KaihenButton_ZR, HidNpadButton_ZR) &&
              sameButton(KaihenButton_Plus, HidNpadButton_Plus) &&
              sameButton(KaihenButton_Minus, HidNpadButton_Minus) &&
              sameButton(KaihenButton_Left, HidNpadButton_Left) &&
              sameButton(KaihenButton_Up, HidNpadButton_Up) &&
              sameButton(KaihenButton_Right, HidNpadButton_Right) &&
              sameButton(KaihenButton_Down, HidNpadButton_Down),
              "kaiHEN's button values are libnx's HidNpadButton values");

} // namespace

namespace {
constexpr Result FsPathNotFound = MAKERESULT(2, 1);
} // namespace

Result loadKaihenConfig(Handle filesystem_root, KaihenConfig* config,
                        KaihenConfigProblems* problems) {
    SdReader reader;
    u64 size = 0;
    Result result = reader.begin(filesystem_root, KaihenConfigPath, &size);
    if (result == FsPathNotFound)
        return 0;
    if (R_FAILED(result))
        return result;

    static char text[KaihenConfigMaxSize];
    u64 length = 0;
    result = reader.read(text, sizeof(text), &length);
    if (R_FAILED(result))
        return result;
    parseKaihenConfig(text, static_cast<size_t>(length), config, problems);
    return 0;
}
