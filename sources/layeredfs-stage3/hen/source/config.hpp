// SPDX-License-Identifier: GPL-2.0-only
// kaiHEN's settings, from sdmc:/kaihen/config/kaihen.ini, an INI file in the
// manner of Atmosphère's configuration files. The defaults are here: a
// missing file, section or key keeps them, and so does a value that does not
// parse. hen/README.md lists the settings.
#pragma once

#include <stddef.h>
#include <switch/types.h>
#include <switch/result.h>

/// The configuration file, from the SD card's root.
constexpr char KaihenConfigPath[] = "/kaihen/config/kaihen.ini";
/// The most of the file that HEN reads.
constexpr size_t KaihenConfigMaxSize = 0x4000;

/// The buttons of [hbloader] override_key. They have libnx's HidNpadButton
/// values, which config_file.cpp checks; this header does not include the
/// HID header, so the host tests can use it.
enum KaihenButton : u64 {
    KaihenButton_A = BIT(0),
    KaihenButton_B = BIT(1),
    KaihenButton_X = BIT(2),
    KaihenButton_Y = BIT(3),
    KaihenButton_StickL = BIT(4),
    KaihenButton_StickR = BIT(5),
    KaihenButton_L = BIT(6),
    KaihenButton_R = BIT(7),
    KaihenButton_ZL = BIT(8),
    KaihenButton_ZR = BIT(9),
    KaihenButton_Plus = BIT(10),
    KaihenButton_Minus = BIT(11),
    KaihenButton_Left = BIT(12),
    KaihenButton_Up = BIT(13),
    KaihenButton_Right = BIT(14),
    KaihenButton_Down = BIT(15),
};

/// The most [game.<program ID>] sections that HEN keeps.
constexpr size_t KaihenMaxGameSections = 64;

/// A game's own section, [game.<program ID in hex>], whose keys override the
/// global ones for that game.
struct KaihenGameSettings {
    u64 program_id;
    /// attach: whether the section sets it, and its value.
    bool has_attach;
    bool attach;
};

struct KaihenConfig {
    /// [layeredfs] enabled: whether HEN installs LayeredFS.
    bool layeredfs_enabled = true;
    /// [modules] attach: whether LayeredFS adds kaiHEN's attach module to
    /// Switch 2 games. Off by default: it changes every game's code, and only
    /// a plugin that reaches the running game needs it. A game's section can
    /// override it.
    bool modules_attach = false;
    KaihenGameSettings games[KaihenMaxGameSections] = {};
    size_t game_count = 0;
    /// [hbloader] override_key: the button that, held at a game's launch,
    /// opens hbmenu. One HidNpadButton.
    u64 hbloader_override_button = KaihenButton_R;
};

/// What parseKaihenConfig found that it did not use.
struct KaihenConfigProblems {
    /// Lines that are neither a section, a key = value pair nor a comment.
    u32 malformed_lines = 0;
    /// Known keys whose value does not parse; they keep their defaults.
    u32 invalid_values = 0;
    /// Game sections whose program ID does not parse, or beyond
    /// KaihenMaxGameSections; their keys are ignored.
    u32 ignored_game_sections = 0;
};

/**
 * @brief Applies the settings of an INI text over @p config. Sections and
 *        keys are case-sensitive, as in Atmosphère's files; lines that start
 *        with ';' or '#' are comments, and so is the rest of a line after a
 *        ';' that follows a space. Unknown sections and keys are ignored.
 */
void parseKaihenConfig(const char* text, size_t size, KaihenConfig* config,
                       KaihenConfigProblems* problems);

/**
 * @brief Reads KaihenConfigPath through @p filesystem_root and applies it
 *        over @p config. A missing file is not an error.
 */
Result loadKaihenConfig(Handle filesystem_root, KaihenConfig* config,
                        KaihenConfigProblems* problems);
