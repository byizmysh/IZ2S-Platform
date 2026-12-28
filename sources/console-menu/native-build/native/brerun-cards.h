#pragma once

/* BreRun Shortcut Catalog v1. This consumer has no dependency on BreRun code. */
#define BRERUN_EXPORT "sdmc:/nx2-brerun/shortcuts/v1"
#define BRERUN_NRO "sdmc:/switch/nx2-brerun/nx2-brerun.nro"
#define BRERUN_ARGUMENT "--brerun-shortcut-v1="
enum { BRERUN_LIMIT = 64, BRERUN_ICON_BYTES = 96 * 96 * 4 };

typedef struct {
    char id[33], title[96], version[16], confirmed[16], title_id[17];
    unsigned char platform, available;
    char icon[17], revision[33];
    unsigned char reserved[26];
} BrerunCard;

typedef struct {
    char provider[16];
    uint32_t capabilities, count;
    BrerunCard cards[BRERUN_LIMIT];
} BrerunCatalog;

_Static_assert(sizeof(BrerunCard) == 256, "Shortcuts v1 record layout");

static bool brerun_regular(const char *path, off_t minimum, off_t maximum) {
    struct stat s;
    return !lstat(path, &s) && S_ISREG(s.st_mode) && s.st_size >= minimum && s.st_size <= maximum;
}

static bool brerun_directory(const char *path) {
    struct stat s;
    if (lstat(path, &s)) return false;
    return S_ISDIR(s.st_mode);
}

static bool brerun_export_directory(void) {
    return brerun_directory("sdmc:/nx2-brerun") && brerun_directory("sdmc:/nx2-brerun/shortcuts") &&
           brerun_directory(BRERUN_EXPORT);
}

static bool brerun_hex(const char *value, unsigned length) {
    for (unsigned i = 0; i < length; ++i)
        if (!value[i] || !strchr("0123456789abcdef", value[i])) return false;
    return !value[length];
}

static bool brerun_text(const char *field, size_t width, bool optional) {
    const size_t n = strnlen(field, width);
    if (n == width || (!optional && !n)) return false;
    /* Reject control characters and invalid UTF-8 before passing strings to the renderer. */
    for (size_t i = 0; i < n;) {
        const unsigned char lead = field[i++];
        if (lead < 32 || lead == 127) return false;
        if (lead < 0x80) continue;
        unsigned rest = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        if (lead < 0xc2 || lead > 0xf4 || rest > n - i) return false;
        const unsigned char next = field[i];
        if ((lead == 0xe0 && next < 0xa0) || (lead == 0xed && next >= 0xa0) ||
            (lead == 0xf0 && next < 0x90) || (lead == 0xf4 && next > 0x8f)) return false;
        while (rest--)
            if (((unsigned char)field[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}

static bool brerun_card_valid(const BrerunCard *card) {
    return brerun_hex(card->id, 32) && brerun_hex(card->revision, 32) &&
           brerun_hex(card->title_id, 16) && (!card->icon[0] || brerun_hex(card->icon, 16)) &&
           brerun_text(card->title, sizeof card->title, false) &&
           brerun_text(card->version, sizeof card->version, true) &&
           brerun_text(card->confirmed, sizeof card->confirmed, true) &&
           card->platform >= 1 && card->platform <= 3 && card->available <= 1 &&
           !memcmp(card->reserved, (unsigned char[26]){0}, sizeof card->reserved);
}

static bool brerun_catalog_read(BrerunCatalog *catalog) {
    catalog->count = 0;
    if (!brerun_export_directory()) return false;
    const char *path = BRERUN_EXPORT "/catalog.brc";
    struct stat s;
    if (lstat(path, &s)) {
        if (errno != ENOENT) return false;
        path = BRERUN_EXPORT "/catalog.brc.previous";
        if (lstat(path, &s)) {
            if (errno != ENOENT) return false;
            path = BRERUN_EXPORT "/catalog.brc";
            if (lstat(path, &s)) return false;
        }
    }
    if (!S_ISREG(s.st_mode) || s.st_size < 48 || s.st_size > (off_t)(48 + BRERUN_LIMIT * sizeof(BrerunCard))) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    unsigned char raw[48];
    bool ok = fread(raw, 1, sizeof raw, f) == sizeof raw &&
        !memcmp(raw, "BRSCAT1\n", 8) && read_le(raw + 8, 4) == 1 && (read_le(raw + 12, 4) & 1) &&
        read_le(raw + 16, 8) && brerun_text((const char *)raw + 24, 16, false) &&
        read_le(raw + 40, 4) <= BRERUN_LIMIT && !read_le(raw + 44, 4);
    if (ok) {
        const size_t count = read_le(raw + 40, 4);
        ok = (uint64_t)s.st_size == sizeof raw + count * sizeof(BrerunCard) &&
             fread(catalog->cards, sizeof catalog->cards[0], count, f) == count &&
             fgetc(f) == EOF && !ferror(f);
        for (size_t i = 0; ok && i < count; ++i) {
            ok = brerun_card_valid(&catalog->cards[i]);
            for (size_t j = 0; ok && j < i; ++j)
                ok = strcmp(catalog->cards[i].id, catalog->cards[j].id) != 0;
        }
        if (ok) {
            memcpy(catalog->provider, raw + 24, sizeof catalog->provider);
            catalog->capabilities = read_le(raw + 12, 4);
            catalog->count = count;
        }
    }
    if (fclose(f)) ok = false;
    if (!ok) catalog->count = 0;
    return ok;
}

static bool brerun_icon(const BrerunCard *card, void *rgba) {
    if (!card->icon[0] || !brerun_export_directory() || !brerun_directory(BRERUN_EXPORT "/icons"))
        return false;
    char path[144];
    snprintf(path, sizeof path, BRERUN_EXPORT "/icons/%s-%s.rgba", card->id, card->icon);
    if (!brerun_regular(path, BRERUN_ICON_BYTES, BRERUN_ICON_BYTES)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    bool ok = fread(rgba, 1, BRERUN_ICON_BYTES, f) == BRERUN_ICON_BYTES && fgetc(f) == EOF && !ferror(f);
    return !fclose(f) && ok;
}
