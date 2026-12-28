#pragma once
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include "menu-route.h"

#include "menu-preference.h"

/* This record never contains an executable path or an address. The same
   application process hosts the menu and child NROs. A new process or
   a different steady clock source invalidates an abandoned return. */
typedef struct {
    uint64_t version, process, applet;
    unsigned char clock_source[16];
} IzMenuReturn;
_Static_assert(sizeof(IzMenuReturn)==40, "Unexpected return record layout");

static inline bool iz_return_identity(IzMenuReturn *id) {
    TimeSteadyClockTimePoint point={0};
    u64 pid=0;
    _Static_assert(sizeof point.source_id==sizeof id->clock_source, "Invalid source ID");
    if (R_FAILED(svcGetProcessId(&pid,CUR_PROCESS_HANDLE)) || !pid ||
        R_FAILED(timeGetStandardSteadyClockTimePoint(&point))) return false;
    *id=(IzMenuReturn){.version=1,.process=pid,.applet=appletGetAppletResourceUserId()};
    memcpy(id->clock_source,&point.source_id,sizeof id->clock_source);
    return true;
}

/* Called only after envSetNextLoad accepted an application from IZ2S.
   A write failure must never prevent an already selected app from opening. */
static inline void iz_arm_app_return(void) {
    if (iz_read_menu_mode()!=IZ_MODE_DUAL) return;
    IzMenuReturn id;
    if (!iz_return_identity(&id)) return;
    FILE *f=fopen(IZ_RETURN_FILE,"wb");
    if (!f) return;
    bool ok=fwrite(&id,1,sizeof id,f)==sizeof id;
    if (fclose(f)!=0 || !ok) remove(IZ_RETURN_FILE);
}

static inline enum IzMenuRoute iz_consume_app_return(enum IzMenuRoute route,
        enum IzMenuMode mode, bool launcher_ready) {
    FILE *f=fopen(IZ_RETURN_FILE,"rb");
    if (!f) return route;
    IzMenuReturn saved, current;
    bool valid=fread(&saved,1,sizeof saved,f)==sizeof saved && fgetc(f)==EOF && !ferror(f);
    if (fclose(f)!=0) valid=false;
    /* Consume first, even on a failed child, missing files or mode change.
       Never start a loop when the SD card has become read-only. */
    if (remove(IZ_RETURN_FILE)!=0 || !valid || mode!=IZ_MODE_DUAL ||
        route!=IZ_ROUTE_CHOOSE || !launcher_ready || !iz_return_identity(&current))
        return route;
    return memcmp(&current,&saved,sizeof saved)==0 ? IZ_ROUTE_LAUNCHER : route;
}
