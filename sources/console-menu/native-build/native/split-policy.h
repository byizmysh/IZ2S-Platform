#ifndef IZ_SPLIT_POLICY_H
#define IZ_SPLIT_POLICY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* NRO0/OUN0 has no LayeredFS capability bit. These are positive indicators,
 * not a permission grant. The offscreen guest never receives host FS services. */
enum { IZ_SPLIT_LAYERED_FS = 0xe975, IZ_SPLIT_BAD_IMAGE = 0xe976 };

static inline bool split_marker(const void *data, size_t bytes)
{
    const unsigned char *p = data;
    static const char *const markers[] = {
        "layeredfs", "layered_fs", "layered-fs", "kaihen/contents/", "nx2-brerun"
    };
    for (size_t i = 0; i + 9 <= bytes; ++i) {
        const unsigned int c = p[i] | 32;
        if (c != 'l' && c != 'k' && c != 'n') continue;
        for (size_t j = 0; j < sizeof markers / sizeof markers[0]; ++j) {
            const char *m = markers[j];
            if (c != (unsigned char)m[0]) continue;
            size_t k = 1;
            while (m[k] && k < bytes - i) {
                unsigned char v = p[i+k];
                if (v >= 'A' && v <= 'Z') v += 'a' - 'A';
                if (v != (unsigned char)m[k]) break;
                ++k;
            }
            if (!m[k]) return true;
        }
    }
    return false;
}

static inline bool split_eligible(const char *id, const char *expected,
                                  const char *path, const char *title, bool shortcut)
{
    return !shortcut && id && *id && !strcmp(id, expected) &&
           !split_marker(path, strlen(path)) && !split_marker(title, strlen(title));
}
#endif
