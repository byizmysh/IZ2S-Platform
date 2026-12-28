#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>

enum IzMenuRoute { IZ_ROUTE_LAUNCHER, IZ_ROUTE_UPSTREAM, IZ_ROUTE_ERROR, IZ_ROUTE_CHOOSE };
// Both settings views use these positions. Only text is stored on the SD card.
enum IzMenuMode { IZ_MODE_DUAL=0, IZ_MODE_IZ2S=1, IZ_MODE_KAIHEN=2, IZ_MODE_INVALID=3 };
static inline enum IzMenuMode iz_step_startup(unsigned current, bool backwards) {
    if(current>=IZ_MODE_INVALID) return IZ_MODE_DUAL;
    return (enum IzMenuMode)((current+(backwards?2u:1u))%3u);
}

/* A missing setting preserves the default. An invalid setting asks the user;
 * never silently reinterpret an unknown future mode as an automatic launch. */
static inline enum IzMenuMode iz_menu_mode(const char *text, size_t length, bool missing) {
    if (missing) return IZ_MODE_DUAL;
    if (length==7 && memcmp(text,"kaihen\n",7)==0) return IZ_MODE_KAIHEN;
    if (length==5 && memcmp(text,"iz2s\n",5)==0) return IZ_MODE_IZ2S;
    if (length==5 && memcmp(text,"dual\n",5)==0) return IZ_MODE_DUAL;
    return IZ_MODE_INVALID;
}

/* A failed child must not be retried indefinitely by the default menu. */
static inline enum IzMenuRoute iz_menu_route(bool next_load, bool launcher,
        bool resources, bool upstream, uint32_t previous_result) {
    if (!next_load || previous_result != 0) return IZ_ROUTE_ERROR;
    if (launcher && resources) return IZ_ROUTE_LAUNCHER;
    return upstream ? IZ_ROUTE_UPSTREAM : IZ_ROUTE_ERROR;
}

static inline enum IzMenuRoute iz_menu_start(enum IzMenuMode mode, bool next_load,
        bool launcher, bool resources, bool upstream, uint32_t previous_result) {
    enum IzMenuRoute route=iz_menu_route(next_load,launcher,resources,upstream,previous_result);
    if (route==IZ_ROUTE_ERROR) return route;
    if (mode==IZ_MODE_KAIHEN) return upstream ? IZ_ROUTE_UPSTREAM : route;
    /* DualBoot always remains explicit, even with one unavailable menu. */
    if (mode!=IZ_MODE_IZ2S) return IZ_ROUTE_CHOOSE;
    return route;
}
