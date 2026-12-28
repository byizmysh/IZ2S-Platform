#pragma once
#include <strings.h>
#define IZ_KAIHEN_SHORTCUT "sdmc:/iz2s/shortcuts/open-kaihen.nro"
#define IZ_KAIHEN_LEGACY "sdmc:/switch/kaihen-menu/hbmenu.nro"
// Identify our own SD shortcut, never another NRO with a similar display name.
static inline int iz_is_kaihen_menu(const char *path){
    return !strcasecmp(path,IZ_KAIHEN_SHORTCUT)||!strcasecmp(path,IZ_KAIHEN_LEGACY);
}
