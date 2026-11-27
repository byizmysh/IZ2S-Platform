#ifndef IZ2_MENU_IDLE_H
#define IZ2_MENU_IDLE_H

#include <stdbool.h>
#include <stdint.h>

enum { IZ2_MENU_IDLE_SECONDS = 2, IZ2_MENU_IDLE_HZ = 4,
       IZ2_MENU_SCROLL_STICK_WAKE = 10485 };
#define IZ2_MENU_IDLE_POLL_NS UINT64_C(16666667)
#define IZ2_MENU_ALL_PAD_SOURCES ((UINT64_C(1) << 33) - 1)

typedef struct {
    uint64_t quiet_since, last_draw;
    bool tracking, drew_idle;
} Iz2MenuIdle;

static inline bool iz2_menu_input_active(uint64_t buttons, uint32_t touches, const int32_t axes[4])
{
    if (buttons || touches) return true;
    /* Static menu screens use the left stick. The least demanding action is
     * scrolling: .15 raw dead zone plus .2 of the remaining .85 range.
     * Compare the radius so every actionable diagonal wakes the menu too. */
    const int64_t x = axes[0], y = axes[1];
    return x*x + y*y >= (int64_t)IZ2_MENU_SCROLL_STICK_WAKE * IZ2_MENU_SCROLL_STICK_WAKE;
}

static inline uint64_t iz2_menu_player_sources(unsigned player, uint32_t styles,
                                               const uint32_t supported[4])
{
    uint32_t understood = 0, sources = 0;
    for (unsigned i = 0; i < 4; ++i) {
        understood |= supported[i];
        if (styles & supported[i]) sources |= 1u << i;
    }
    /* Keep the old sweep for controllers whose reports may share a ring. */
    if (styles & ~understood) sources = 15;
    return (uint64_t)sources << (1 + player * 4);
}

/* Keep the heartbeat below the shader's half-second input recovery timeout. */
static inline bool iz2_menu_draw(Iz2MenuIdle *idle, uint64_t now, uint32_t hz,
                                 bool quiet, bool input, bool changed)
{
    if (!quiet || input || !hz) {
        *idle = (Iz2MenuIdle){0};
        return true;
    }
    if (!idle->tracking || now < idle->quiet_since) {
        *idle = (Iz2MenuIdle){ .quiet_since = now, .tracking = true };
    }
    if (now - idle->quiet_since < (uint64_t)hz * IZ2_MENU_IDLE_SECONDS) return true;
    if (!changed && idle->drew_idle && now - idle->last_draw < hz / IZ2_MENU_IDLE_HZ)
        return false;
    idle->drew_idle = true;
    idle->last_draw = now;
    return true;
}

#endif
