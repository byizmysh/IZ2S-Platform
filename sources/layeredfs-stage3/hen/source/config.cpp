// SPDX-License-Identifier: GPL-2.0-only
// The parser of kaiHEN's configuration file. See config.hpp.
#include "config.hpp"

#include <string.h>

namespace {

/// A piece of the file: a pointer and a length, not NUL-terminated.
struct Text {
    const char* data;
    size_t size;

    bool equals(const char* other) const {
        return strlen(other) == size && memcmp(data, other, size) == 0;
    }
};

bool isSpace(char ch) {
    return ch == ' ' || ch == '\t' || ch == '\r';
}

Text trim(Text text) {
    while (text.size && isSpace(text.data[0])) {
        text.data++;
        text.size--;
    }
    while (text.size && isSpace(text.data[text.size - 1])) {
        text.size--;
    }
    return text;
}

/// The line without a comment: a ';' at its start or after a space.
Text withoutComment(Text line) {
    for (size_t index = 0; index < line.size; index++) {
        if (line.data[index] == ';' && (index == 0 || isSpace(line.data[index - 1]))) {
            line.size = index;
            break;
        }
    }
    return line;
}

bool parseBool(Text value, bool* out) {
    if (value.equals("1") || value.equals("true")) {
        *out = true;
        return true;
    }
    if (value.equals("0") || value.equals("false")) {
        *out = false;
        return true;
    }
    return false;
}

/// A button by the name that Atmosphère's override_config.ini uses.
bool parseButton(Text value, u64* out) {
    struct Button {
        const char* name;
        u64 mask;
    };
    static const Button Buttons[] = {
        {"A", KaihenButton_A},          {"B", KaihenButton_B},
        {"X", KaihenButton_X},          {"Y", KaihenButton_Y},
        {"LS", KaihenButton_StickL},    {"RS", KaihenButton_StickR},
        {"L", KaihenButton_L},          {"R", KaihenButton_R},
        {"ZL", KaihenButton_ZL},        {"ZR", KaihenButton_ZR},
        {"PLUS", KaihenButton_Plus},    {"MINUS", KaihenButton_Minus},
        {"DLEFT", KaihenButton_Left},   {"DUP", KaihenButton_Up},
        {"DRIGHT", KaihenButton_Right}, {"DDOWN", KaihenButton_Down},
    };
    for (const Button& button : Buttons) {
        if (value.equals(button.name)) {
            *out = button.mask;
            return true;
        }
    }
    return false;
}

constexpr char GameSectionPrefix[] = "game.";
constexpr size_t GameSectionPrefixLength = sizeof(GameSectionPrefix) - 1;

bool isGameSection(Text section) {
    return section.size >= GameSectionPrefixLength &&
           memcmp(section.data, GameSectionPrefix, GameSectionPrefixLength) == 0;
}

/// A program ID: sixteen hex digits.
bool parseProgramId(Text text, u64* out) {
    if (text.size != 16)
        return false;
    u64 value = 0;
    for (size_t index = 0; index < text.size; index++) {
        const char ch = text.data[index];
        u64 digit;
        if (ch >= '0' && ch <= '9')
            digit = static_cast<u64>(ch - '0');
        else if (ch >= 'a' && ch <= 'f')
            digit = static_cast<u64>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F')
            digit = static_cast<u64>(ch - 'A' + 10);
        else
            return false;
        value = (value << 4) | digit;
    }
    *out = value;
    return true;
}

/// The settings of a [game.<program ID>] section, added on its first
/// appearance. Null when the ID does not parse or no entry is free.
KaihenGameSettings* openGameSection(Text section, KaihenConfig* config) {
    u64 program_id = 0;
    if (!parseProgramId({section.data + GameSectionPrefixLength,
                         section.size - GameSectionPrefixLength}, &program_id))
        return nullptr;
    for (size_t index = 0; index < config->game_count; index++) {
        if (config->games[index].program_id == program_id)
            return &config->games[index];
    }
    if (config->game_count == KaihenMaxGameSections)
        return nullptr;
    KaihenGameSettings* game = &config->games[config->game_count++];
    *game = KaihenGameSettings{program_id, false, false};
    return game;
}

/// Applies one key of a game's section.
bool applyGameSetting(Text key, Text value, KaihenGameSettings* game) {
    if (key.equals("attach")) {
        const bool parsed = parseBool(value, &game->attach);
        game->has_attach = game->has_attach || parsed;
        return parsed;
    }
    return true;
}

/// Applies one key of a known global section. Returns false for a value
/// that does not parse; an unknown key is not a problem.
bool applySetting(Text section, Text key, Text value, KaihenConfig* config) {
    if (section.equals("layeredfs") && key.equals("enabled"))
        return parseBool(value, &config->layeredfs_enabled);
    if (section.equals("modules") && key.equals("attach"))
        return parseBool(value, &config->modules_attach);
    if (section.equals("hbloader") && key.equals("override_key"))
        return parseButton(value, &config->hbloader_override_button);
    return true;
}

} // namespace

void parseKaihenConfig(const char* text, size_t size, KaihenConfig* config,
                       KaihenConfigProblems* problems) {
    Text section = {"", 0};
    // The current section's game settings, when it is a usable game section.
    KaihenGameSettings* game = nullptr;
    bool game_section = false;
    size_t position = 0;
    while (position < size) {
        size_t end = position;
        while (end < size && text[end] != '\n') {
            end++;
        }
        const Text line = trim(withoutComment({text + position, end - position}));
        position = end + 1;

        if (!line.size || line.data[0] == '#') {
            continue;
        }
        if (line.data[0] == '[') {
            if (line.data[line.size - 1] == ']') {
                section = trim({line.data + 1, line.size - 2});
                game_section = isGameSection(section);
                game = game_section ? openGameSection(section, config) : nullptr;
                if (game_section && !game)
                    problems->ignored_game_sections++;
            } else {
                problems->malformed_lines++;
            }
            continue;
        }
        const char* equals = static_cast<const char*>(memchr(line.data, '=', line.size));
        if (!equals) {
            problems->malformed_lines++;
            continue;
        }
        const Text key = trim({line.data, static_cast<size_t>(equals - line.data)});
        const Text value = trim({equals + 1, static_cast<size_t>(line.data + line.size - equals - 1)});
        const bool applied = game_section
            ? (!game || applyGameSetting(key, value, game))
            : applySetting(section, key, value, config);
        if (!applied) {
            problems->invalid_values++;
        }
    }
}
