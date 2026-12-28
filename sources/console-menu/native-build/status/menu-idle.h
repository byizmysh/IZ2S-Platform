#ifndef IZ2_MENU_IDLE_H
#define IZ2_MENU_IDLE_H

#include <stdbool.h>
#include <stdint.h>

enum { IZ2_MENU_IDLE_SECONDS = 2, IZ2_MENU_IDLE_HZ = 30,
       IZ2_MENU_SCROLL_STICK_WAKE = 10485 };
#define IZ2_MENU_IDLE_POLL_NS UINT64_C(16666667)
#define IZ2_MENU_ALL_PAD_SOURCES ((UINT64_C(1) << 33) - 1)

typedef struct {
    uint64_t quiet_since, last_draw, next_draw;
    bool tracking, drew_idle;
} Iz2MenuIdle;

/* Built-in menu atlas words shared with iz2-layout.glsl. */
enum {
    IZ2_CARD_ANIM_AT = 1024u + 0xf0100u,
    IZ2_CARD_TAG_AT = IZ2_CARD_ANIM_AT + 42u * 4u,
    IZ2_CARD_AGE_AT = IZ2_CARD_ANIM_AT + 44u * 4u,
    IZ2_CARD_ANIM_MAGIC = 0x49325549u,
    IZ2_CARD_PULSE_SECONDS = 2,
};

typedef struct {
    uint64_t started;
    uint32_t tag;
    bool settled;
} Iz2CardPulse;

/* The cover shader eases the supplied age from zero to .62.
 * Bring that age back to zero once per selection, using the menu clock. */
static inline float iz2_menu_card_age(Iz2CardPulse *pulse, uint64_t now, uint32_t hz,
                                     uint32_t tag)
{
    if (pulse->tag != tag)
        *pulse = (Iz2CardPulse){ .started = now, .tag = tag };
    if (pulse->settled) return 0.0f;
    if (!hz || now < pulse->started || now - pulse->started >= (uint64_t)hz * IZ2_CARD_PULSE_SECONDS) {
        pulse->settled = true;
        return 0.0f;
    }

    const float rise = .62f, fade = 1.35f;
    const float age = (float)(now - pulse->started) / (float)hz;
    if (age < rise) return age;
    if (age < fade) return rise;
    return rise * (IZ2_CARD_PULSE_SECONDS - age) / (IZ2_CARD_PULSE_SECONDS - fade);
}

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

/* A moving background needs a steady cadence. Keep input polling at 60 Hz,
 * and advance draw deadlines rather than accumulating scheduler jitter. */
static inline bool iz2_draw_at_rate(Iz2MenuIdle *idle, uint64_t now, uint32_t hz,
                                 bool quiet, bool input, bool changed, uint32_t idle_hz)
{
    if (!quiet || input || !hz) {
        *idle = (Iz2MenuIdle){0};
        return true;
    }
    if (!idle->tracking || now < idle->quiet_since) {
        *idle = (Iz2MenuIdle){ .quiet_since = now, .tracking = true };
    }
    if (now - idle->quiet_since < (uint64_t)hz * IZ2_MENU_IDLE_SECONDS) return true;
    const uint64_t period = idle_hz && hz >= idle_hz ? hz / idle_hz : 1;
    if (!changed && idle->drew_idle && now < idle->next_draw)
        return false;
    if (changed || !idle->drew_idle || now - idle->next_draw >= period * 2)
        idle->next_draw = now + period;
    else
        idle->next_draw += ((now - idle->next_draw) / period + 1) * period;
    idle->drew_idle = true;
    idle->last_draw = now;
    return true;
}

static inline bool iz2_menu_draw(Iz2MenuIdle *idle, uint64_t now, uint32_t hz,
                                 bool quiet, bool input, bool changed)
{
    return iz2_draw_at_rate(idle, now, hz, quiet, input, changed, IZ2_MENU_IDLE_HZ);
}

/* Only decorative ribbons use elapsed time. Input, transitions and notification
 * timers keep their existing frame-based behavior. The two ribbon frequencies
 * (.65 and .76) share this period, so wrapping does not create a visible jump. */
static inline float iz2_menu_wave_seconds(uint64_t now, uint64_t origin, uint32_t hz)
{
    if (!hz || now < origin) return 0.0f;
    const uint64_t period = (uint64_t)((double)hz * 628.3185307179586);
    return (float)((double)((now - origin) % period) / hz);
}

#endif
