#pragma once
#include <errno.h>
#include <stdio.h>
#include "menu-route.h"

#ifndef IZ_CONFIG_DIR
#define IZ_CONFIG_DIR "sdmc:/iz2s/config/"
#endif
#define IZ_MODE_FILE IZ_CONFIG_DIR "menu-mode.txt"
#define IZ_RETURN_FILE IZ_CONFIG_DIR "return-once.bin"

static inline enum IzMenuMode iz_read_preference(const char *path, bool *missing) {
    FILE *f=fopen(path,"rb");
    *missing=!f && errno==ENOENT;
    if(!f) return IZ_MODE_INVALID;
    char text[16];
    size_t size=fread(text,1,sizeof text,f);
    bool ok=!ferror(f);
    if(fclose(f)!=0) ok=false;
    return ok ? iz_menu_mode(text,size,false) : IZ_MODE_INVALID;
}
static inline enum IzMenuMode iz_read_menu_mode(void) {
    bool missing;
    enum IzMenuMode mode=iz_read_preference(IZ_MODE_FILE,&missing);
    if(!missing) return mode;
    mode=iz_read_preference(IZ_MODE_FILE ".bak",&missing);
    return missing ? IZ_MODE_DUAL : mode;
}
static inline bool iz_clear_file(const char *path) {
    return remove(path)==0 || errno==ENOENT;
}
// FAT cannot always rename over an existing entry. Keep the last committed
// choice readable even if power is lost between the two rename operations.
static inline bool iz_save_menu_mode(enum IzMenuMode mode) {
    const char *text=mode==IZ_MODE_IZ2S?"iz2s\n":mode==IZ_MODE_DUAL?"dual\n":
                     mode==IZ_MODE_KAIHEN?"kaihen\n":NULL;
    if(!text) return false;
    const char *tmp=IZ_MODE_FILE ".new", *bak=IZ_MODE_FILE ".bak";
    FILE *f=fopen(tmp,"wb");
    if(!f) return false;
    bool ok=fputs(text,f)>=0 && fflush(f)==0, missing=false;
    if(fclose(f)!=0 || !ok || iz_read_preference(tmp,&missing)!=mode ||
       !iz_clear_file(IZ_RETURN_FILE)) { remove(tmp); return false; }
    iz_read_preference(IZ_MODE_FILE,&missing);
    if(!missing && (!iz_clear_file(bak) || rename(IZ_MODE_FILE,bak)!=0)){
        remove(tmp); return false;
    }
    if(rename(tmp,IZ_MODE_FILE)!=0) {
        if(!missing) rename(bak,IZ_MODE_FILE);
        remove(tmp); return false;
    }
    if(iz_read_preference(IZ_MODE_FILE,&missing)!=mode) {
        if(iz_clear_file(IZ_MODE_FILE)) rename(bak,IZ_MODE_FILE);
        return false;
    }
    remove(bak);
    return true;
}
