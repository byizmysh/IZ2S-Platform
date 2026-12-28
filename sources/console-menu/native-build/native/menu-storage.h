#pragma once
// Keep data, covers and rollback copies in place. Only rename one validated
// executable, never overwrite another version or remove its directory.
#if defined(__SWITCH2__) && defined(__aarch64__)
#include "ftp/monitor.h"
#endif
static bool storage_scope(const char *path){
    if(!path||strlen(path)>=512||strpbrk(path,"\\\r\n")||
       (strncmp(path,"sdmc:/switch/",13)&&strncmp(path,"sdmc:/iz2s/modules/",19))||
       strchr(path+6,':')||strstr(path,"/.")||strstr(path,"//"))return false;
    char copy[512];strcpy(copy,path);
    for(char *p=copy+6;*p;p++)if(*p=='/'){
        *p=0;struct stat st;
        if(lstat(copy,&st)||!S_ISDIR(st.st_mode))return false;
        *p='/';
    }
    return true;
}
static bool storage_move(const char *src,const char *dst){
    struct stat st;
    if(!storage_scope(src)||!storage_scope(dst)||!lstat(dst,&st)||errno!=ENOENT||
       lstat(src,&st)||!S_ISREG(st.st_mode))return false;
#if defined(__SWITCH2__) && defined(__aarch64__)
    IzTransfer tr;
    FsFileSystem *fs=catalog_fs(src);
    if(!fs||!iz_transfer_read(&tr)||tr.active||R_FAILED(fsFsRenameFile(fs,src+5,dst+5)))return false;
#else
    if(rename(src,dst))return false;
#endif
    iz_ounce_apps_invalidate();iz_ounce_apps_order_changed();
#ifdef __SWITCH2__
    return !fsdevCommitDevice("sdmc");
#else
    return true;
#endif
}
bool iz_archive_app(u32 token){
    if(!token||token>program_count)return false;
    Program *p=&programs[token-1];
    if(p->shortcut||p->media||p->kaihen_menu||!storage_scope(p->path))return false;
    IzOunceLaunch launch;
    if(iz_ounce_apps_prepare(token,&launch)||strcmp(launch.path,p->path))return false;
    char saved[512];
    int n=snprintf(saved,sizeof saved,"%s.iztrash",launch.path);
    return n>0&&n<512&&storage_move(launch.path,saved);
}
bool iz_restore_app(const char *saved){
    if(!storage_scope(saved))return false;
    size_t n=strlen(saved);
    if(n<=12||strcasecmp(saved+n-12,".nro.iztrash"))return false;
    char path[512];strcpy(path,saved);path[n-8]=0;
    if(iz_is_kaihen_menu(path)||!strcasecmp(path,"sdmc:/switch/iz2s-startup/iz2s-startup.nro"))return false;
    struct stat st;
    if(lstat(saved,&st)||!S_ISREG(st.st_mode))return false;
    FILE *f=fopen(saved,"rb");if(!f)return false;
    IzOunceLaunch tmp;u64 bytes;
    bool ok=read_header(f,tmp.header,sizeof tmp.header,&tmp.header_bytes,&bytes);
    return !fclose(f)&&ok&&storage_move(saved,path);
}

// Calculate from metadata already in memory. Never walk the SD on a frame.
void iz_storage_summary(char space[80],char apps[80]){
    unsigned count=0,games=0;uint64_t size=0;
    for(unsigned i=0;i<program_count;i++){
        if(programs[i].shortcut)games++;
        else if(!programs[i].media){count++;size+=programs[i].bytes;}
    }
    bool gib=size>=1073741824ull;
    snprintf(apps,80,"%u NRO%s  ·  %.1f %s  ·  %u game%s",count,count==1?"":"s",
             size/(gib?1073741824.:1048576.),gib?"GiB":"MiB",games,games==1?"":"s");
    strcpy(space,"Unavailable");
#if defined(__SWITCH2__) && defined(__aarch64__)
    FsFileSystem *fs=catalog_fs("sdmc:/");s64 free_bytes=0,total_bytes=0;
    if(fs&&!R_FAILED(fsFsGetFreeSpace(fs,"/",&free_bytes))&&
        !R_FAILED(fsFsGetTotalSpace(fs,"/",&total_bytes))&&total_bytes>0&&free_bytes>=0&&free_bytes<=total_bytes)
        snprintf(space,80,"%.1f GiB free of %.1f GiB",free_bytes/1073741824.,total_bytes/1073741824.);
#endif
}
