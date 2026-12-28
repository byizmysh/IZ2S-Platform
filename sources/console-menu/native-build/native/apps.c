#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include "apps.h"
#ifdef __SWITCH2__
#include <switch.h>
#endif
#include "../../basic-launcher/nro-format.h"
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <unistd.h>
#include "catalog-file.h"
#include "menu-favorites.h"
#include "menu-shortcut.h"
#include "menu-rollback.h"

typedef struct {IzPlatformApp app;char path[512];u8 header[128];u64 bytes;char version[16];char author[64];u32 shortcut;bool kaihen_menu;u8 media;} Program;
enum { MAX_PROGRAMS=IZ_MAX_PROGRAMS, MAX_DEPTH=8 };
static Program *programs;
static u32 allocated;
static u32 program_count;
static u32 catalog_error;
/* The menu owns Programs. FTP can only mark the catalog dirty. */
static atomic_bool catalog_dirty = true;
#include "catalog-index.h"
static char self_path[512];
static bool order_pending, shortcuts_enabled;
#include "catalog-view.h"
static void thumb_flush(void);
static void thumb_reset(bool purge);
// Only the cold page owns these copies. Never reuse slot numbers across scans.
static void *cold_icons[7];
static void clear_cold_icons(void){
    thumb_reset(false);
    for(size_t i=0;i<7;i++){free(cold_icons[i]);cold_icons[i]=NULL;}
}
static atomic_bool shortcuts_dirty;
bool iz_ounce_apps_order_pending(void){return order_pending;}
void iz_ounce_apps_order_changed(void){order_pending=true;}

void iz_ounce_apps_invalidate(void){
    atomic_store_explicit(&catalog_dirty,true,memory_order_release);
}

void iz_catalog_rebuild(void){
    catalog_index_reset();
    clear_cold_icons();
    struct stat st;
    if(!lstat("sdmc:/iz2s",&st)&&S_ISDIR(st.st_mode)&&
       !lstat(IZ_CATALOG_DIR,&st)&&S_ISDIR(st.st_mode)){
        unlink(IZ_CATALOG_FILE);
        unlink(IZ_CATALOG_FILE ".tmp");
        thumb_reset(true);
    }
    catalog_mark_changed("",true);
    iz_ounce_apps_invalidate();
}

void iz_ounce_apps_after_first_frame(void){
    catalog_index_flush();
    if(!shortcuts_enabled){
        iz_profile_ready();
        shortcuts_enabled=true;
        thumb_flush();
        struct stat st;
        if(lstat("sdmc:/nx2-brerun/shortcuts/v1/catalog.brc",&st) && errno==ENOENT &&
           lstat("sdmc:/nx2-brerun/shortcuts/v1/catalog.brc.previous",&st) && errno==ENOENT)return;
        // The SD scan has already populated the NRO list. Refresh only the export.
        atomic_store_explicit(&shortcuts_dirty,true,memory_order_release);
    }
}

bool iz_ounce_apps_refresh_pending(void){
    return atomic_load_explicit(&catalog_dirty,memory_order_acquire) ||
        (shortcuts_enabled && atomic_load_explicit(&shortcuts_dirty,memory_order_acquire));
}

static bool hd_cache_path(const char *path);
void iz_ounce_apps_sd_changed(const char *path,bool may_move_directory){
    if(!path)return;
    if(!strcasecmp(path,"sdmc:/switch/shortcuts.txt")||!strncasecmp(path,"sdmc:/brewstore/apps/",21)){iz_ounce_apps_invalidate();return;}
    if(hd_cache_path(path)){
        atomic_store_explicit(&shortcuts_dirty,true,memory_order_release);
        return;
    }
    const char prefix[]="sdmc:/nx2-brerun/shortcuts";
    if(!strncasecmp(path,prefix,sizeof prefix-1) &&
       (!path[sizeof prefix-1]||path[sizeof prefix-1]=='/')){
        atomic_store_explicit(&shortcuts_dirty,true,memory_order_release);
        return;
    }
    static const char *const roots[]={"sdmc:/switch","sdmc:/iz2s/modules","sdmc:/iz2s/shortcuts"};
    for(size_t i=0;i<sizeof roots/sizeof roots[0];++i){
        const size_t n=strlen(roots[i]);
        if(strncasecmp(path,roots[i],n)||(path[n]&&path[n]!='/'))continue;
        const char *leaf=strrchr(path,'/');
        const char *suffix=leaf?strrchr(leaf,'.'):NULL;
        if(may_move_directory||iz_nro_suffix(path)||(suffix&&!strcasecmp(suffix,".iza"))||
           (leaf&&!strcasecmp(leaf,"/.izstore-icon.rgba"))){
            catalog_mark_changed(path,may_move_directory);
            iz_ounce_apps_invalidate();
        }
        return;
    }
}

void iz_ounce_apps_init(const char *self){
    iz_profile_begin();
    library_filter=(LibraryFilter){0};library_total=0;cursor_checked=false;
    catalog_index_reset();
    clear_cold_icons();
    free(programs);programs=NULL;allocated=program_count=0;self_path[0]=0;
    catalog_error=0;
    shortcuts_enabled=false;
    order_pending=false;
    atomic_store_explicit(&shortcuts_dirty,false,memory_order_release);
    iz_ounce_apps_invalidate();
    if(self&&strlen(self)<sizeof(self_path))strcpy(self_path,self);
}
static int program_order(const void *a,const void *b){
    const Program *left=a,*right=b;
    if(left->kaihen_menu!=right->kaihen_menu)return left->kaihen_menu?1:-1;
    unsigned order=iz_preferences()[4];
    if(order==1){
        int by_name=strcmp(left->app.name,right->app.name);
        return by_name?by_name:strcmp(left->app.id,right->app.id);
    }
    bool lf=iz_favorite_has(left->app.id),rf=iz_favorite_has(right->app.id);
    if(!order){
        unsigned l=iz_home_rank(left->app.id),r=iz_home_rank(right->app.id);
        if(l!=r)return l<r?-1:1;
    }
    if(order==0&&lf!=rf)return lf?-1:1;
    if(left->shortcut&&right->shortcut){
        int name=strcmp(left->app.name,right->app.name);
        return name?name:strcmp(left->app.id,right->app.id);
    }
    if(left->shortcut!=right->shortcut)return left->shortcut?1:-1;
    int by_path=strcmp(left->path,right->path);
    return by_path?by_path:strcmp(left->app.id,right->app.id);
}
static bool read_header(FILE *file,u8 *header,size_t capacity,size_t *read,u64 *bytes){
    struct stat st;
    if(fstat(fileno(file),&st)||!S_ISREG(st.st_mode)||st.st_size<128)return false;
    *read=fread(header,1,capacity,file);
    *bytes=(u64)st.st_size;
    return !ferror(file)&&iz_nro_header(header,*read,*bytes);
}
static u64 read_le(const u8 *bytes, unsigned length){
    u64 value=0;
    for(unsigned i=0;i<length;i++)value|=(u64)bytes[i]<<(i*8);
    return value;
}
#include "brerun-cards.h"
#include "brerun-detail.h"
#include "cover-hd.h"

static BrerunCatalog shortcuts;
static char shortcut_provider_version[16];
static bool shortcut_provider_present;

static bool read_nacp(Program *program,IzCatalogFile *file){
    u64 image=read_le(program->header+24,4);
    if(image>program->bytes||program->bytes-image<56||image>LONG_MAX)return false;
    u8 aset[56];
    if(catalog_read(file,image,aset,sizeof aset)==sizeof aset&&!memcmp(aset,"ASET",4)){
        u64 offset=read_le(aset+24,8),size=read_le(aset+32,8);
        if(offset>=sizeof aset&&offset<=program->bytes-image&&size>=0x300&&
           size<=program->bytes-image-offset&&image+offset<=LONG_MAX){
            /* One bounded sequential read for all titles and the version.
               No executable data or icon is read here. Launch still reopens
               the file and validates its header independently. */
            u8 metadata[0x3070];
            const size_t wanted=size<sizeof metadata?(size_t)size:sizeof metadata;
            const size_t got=catalog_read(file,image+offset,metadata,wanted);
            if(got>=0x3070&&memchr(metadata+0x3060,0,16))
                memcpy(program->version,metadata+0x3060,16);
            for(unsigned i=0;i<16&&(u64)(i+1)*0x300<=size;i++){
                if(got<(size_t)i*0x300+256)break;
                const char *title=(const char*)metadata+i*0x300;
                const char *end=memchr(title,0,256);
                if(end&&end!=title&&strcspn(title,"\r\n\t")==strlen(title)){
                    size_t n=(size_t)(end-title);
                    if(n>=sizeof program->app.name)n=sizeof program->app.name-1;
                    while(n&&((unsigned char)title[n]&0xc0)==0x80)--n;
                    memcpy(program->app.name,title,n);
                    program->app.name[n]=0;
                    if(got>=(size_t)(i+1)*0x300){
                        const char *author=title+0x200;
                        const char *end_author=memchr(author,0,256);
                        if(end_author&&strcspn(author,"\r\n\t")==strlen(author)){
                            size_t length=(size_t)(end_author-author);
                            if(length>63)length=63;
                            while(length&&((unsigned char)author[length]&0xc0)==0x80)--length;
                            memcpy(program->author,author,length);program->author[length]=0;
                        }
                    }
                    break;
                }
            }
            return got==wanted;
        }
    }
    return false;
}
static u32 append_program(const Program *p);
static u32 add_program(const char *path,const char *name){
    if(!strcasecmp(path,self_path))return 0;
    // KaiHEN has its own settings tile. IZ2S exposes the same choice via L3.
    if(!strcasecmp(path,"sdmc:/switch/iz2s-startup/iz2s-startup.nro"))return 0;
    Program p={0};size_t read=0;
    if(!iz_nro_arguments(path,(char[516]){0},516))return 0;
    strcpy(p.path,path);
    p.kaihen_menu=iz_is_kaihen_menu(path);
    // Retain pins and coalesce an old copy left by a manual ZIP update.
    const char *id_path=p.kaihen_menu?IZ_KAIHEN_LEGACY:path;
    const u64 hash=catalog_path_key(id_path);
    snprintf(p.app.id,sizeof(p.app.id),"nro-%016llx",(unsigned long long)hash);
    size_t n=strlen(name),base=n;
    const char *dot=strrchr(name,'.');if(dot)base=(size_t)(dot-name);
    const char *modules="sdmc:/iz2s/modules/";
    if(!strncmp(path,modules,strlen(modules))&&!strcasecmp(name,"launcher.nro")){
        name=path+strlen(modules);
        base=(size_t)(strchr(name,'/')-name);
    }
    if(base>=sizeof(p.app.name))base=sizeof(p.app.name)-1;
    memcpy(p.app.name,name,base);
    IzCatalogFile file;
    if(!catalog_open(&file,path))return 0;
    p.bytes=file.bytes;
    if(p.bytes>=sizeof p.header)read=catalog_read(&file,0,p.header,sizeof p.header);
    const bool valid=iz_nro_header(p.header,read,p.bytes);
    if(!valid){catalog_close(&file);return 0;}
    CatalogLabel key=catalog_label_key(&p);
    bool complete=catalog_label_reuse(&p,&key)||read_nacp(&p,&file);
    if(!catalog_close(&file))return 0;
    for(u32 i=0;i<program_count;i++)if(!strcmp(programs[i].app.id,p.app.id))return 0;
    if(!strcasecmp(path,BRERUN_NRO)){
        shortcut_provider_present=true;
        memcpy(shortcut_provider_version,p.version,sizeof p.version);
    }
    if(complete)catalog_label_record(&p,&key);
    return append_program(&p);
}

static u32 append_program(const Program *p){
    if(program_count==MAX_PROGRAMS)return 0xe860;
    if(program_count==allocated){
        u32 next=allocated?allocated*2:32;
        Program *larger=realloc(programs,next*sizeof(*programs));
        if(!larger)return 0xe861;
        programs=larger;allocated=next;
    }
    programs[program_count++]=*p;return 0;
}
/* readdir already returns the entry type on SD. Only filesystems that do
   not provide it need a separate lookup. Never follow symbolic links. */
static mode_t entry_mode(const char *path,const struct dirent *entry){
#if defined(_DIRENT_HAVE_D_TYPE) && defined(DT_REG) && defined(DT_DIR)
    if(entry->d_type==DT_REG)return S_IFREG;
    if(entry->d_type==DT_DIR)return S_IFDIR;
    if(entry->d_type!=DT_UNKNOWN)return 0;
#else
    (void)entry;
#endif
    struct stat st;
    return lstat(path,&st)?(mode_t)-1:st.st_mode;
}
static u32 scan_directory(const char *path,unsigned depth){
    DIR *directory=opendir(path);
    if(!directory)return errno==ENOENT?0:0xe862;
    struct dirent *entry;u32 rc=0;
    for(;;){
        errno=0;entry=readdir(directory);
        if(!entry){if(errno)rc=0xe862;break;}
        if(entry->d_name[0]=='.')continue;
        const bool nro=iz_nro_suffix(entry->d_name);
#if defined(_DIRENT_HAVE_D_TYPE) && defined(DT_REG)
        if(entry->d_type==DT_REG&&!nro)continue;
#endif
        char child[512];int length=snprintf(child,sizeof child,"%s/%s",path,entry->d_name);
        if(length<0||(size_t)length>=sizeof child)continue;
        const mode_t mode=entry_mode(child,entry);
        if(mode==(mode_t)-1){rc=0xe862;continue;}
        if(S_ISDIR(mode)){
            if(depth<MAX_DEPTH){u32 child_rc=scan_directory(child,depth+1);if(child_rc)rc=child_rc;}
        }else if(nro&&S_ISREG(mode)){u32 child_rc=add_program(child,entry->d_name);if(child_rc)rc=child_rc;}
        if(rc==0xe860||rc==0xe861)break;
    }
    if(closedir(directory)&&!rc)rc=0xe862;
    return rc;
}
static u32 scan_modules(void){
    static const char root[]="sdmc:/iz2s/modules";
    DIR *dir=opendir(root);
    if(!dir)return errno==ENOENT?0:0xe862;
    u32 result=0;
    struct dirent *row;
    while((row=readdir(dir))!=NULL){
        if(row->d_name[0]=='.')continue;
#if defined(_DIRENT_HAVE_D_TYPE) && defined(DT_REG)
        if(row->d_type==DT_REG)continue;
#endif
        char folder[512],path[512];
        int n=snprintf(folder,sizeof folder,"%s/%s",root,row->d_name);
        if(n<0||(size_t)n>=sizeof folder||!S_ISDIR(entry_mode(folder,row)))continue;
        const char *program="launcher.nro";
        n=snprintf(path,sizeof path,"%s/%s",folder,program);
        if(n<0||(size_t)n>=sizeof path)continue;
        if(!catalog_regular(path)){
            if(strcmp(row->d_name,"nx2-brerun"))continue;
            program="nx2-brerun.nro";
            n=snprintf(path,sizeof path,"%s/%s",folder,program);
            if(n<0||(size_t)n>=sizeof path||!catalog_regular(path))continue;
        }
        result=add_program(path,program);
        if(result)break;
    }
    if(closedir(dir)&&!result)result=0xe862;
    return result;
}
static bool shortcut_direct(const BrerunCard *card, const char *provider_version){
    return card->available && (shortcuts.capabilities&2) && !strcmp(provider_version,shortcuts.provider);
}

static void hide_key(char key[64],const BrerunCard *card){
    snprintf(key,64,"hidden-%s",card->id);
}

static void add_shortcuts(void){
    if(!brerun_catalog_read(&shortcuts))return;
    for(u32 i=0;i<shortcuts.count;++i){
        const BrerunCard *card=&shortcuts.cards[i];
        char key[64];
        hide_key(key,card);
        if(iz_favorite_has(key))continue;
        Program row={.shortcut=i+1};
        memcpy(row.version,card->version,sizeof row.version);
        snprintf(row.app.id,sizeof row.app.id,"br-%s",card->id);
        size_t length=strnlen(card->title,sizeof row.app.name-1);
        while(length&&((unsigned char)card->title[length]&0xc0)==0x80)--length;
        memcpy(row.app.name,card->title,length);
        if(append_program(&row))break;
    }
}

#include "menu-media-apps.h"
#include "external-apps.h"

static void refresh_catalog(void){
    if(IZ_APP_BACKUP)iz_rollback_recover();
    hd_index_reset();
    clear_cold_icons();
    program_count=0;
    shortcuts.count=0;
    shortcut_provider_present=false;
    shortcut_provider_version[0]=0;
    catalog_index_begin();
    catalog_error=scan_modules();
    // Only this shortcut is part of the catalog. Never index the original menu backup.
    if(!catalog_error&&catalog_regular(IZ_KAIHEN_SHORTCUT))
        catalog_error=add_program(IZ_KAIHEN_SHORTCUT,"Open KaiHEN Menu.nro");
    if(!catalog_error)catalog_error=scan_directory("sdmc:/switch",0);
    if(!catalog_error)external_apps();
    catalog_index_end(!catalog_error);
    if(shortcuts_enabled)catalog_index_flush();
    if(IZ_FILE_CARDS&&!catalog_error)add_media();
    if(shortcuts_enabled)add_shortcuts();
    if(program_count>1)qsort(programs,program_count,sizeof(*programs),program_order);
    for(u32 i=0;i<program_count;++i)programs[i].app.token=i+1;
}

// On initial entry the startup worker has exclusive ownership of the
// catalog until it joins. Consume the dirty bit before doing any I/O so
// notifications arriving during the scan remain pending for the UI.
void iz_ounce_apps_prefetch(void){
    if(!shortcuts_enabled&&atomic_exchange_explicit(&catalog_dirty,false,memory_order_acq_rel)){
        refresh_catalog();
        order_pending=false;
    }
}

u32 iz_ounce_apps_page(IzPlatformApp *apps,u32 capacity,u32 offset,u32 *count,u32 *total){
    if(!apps||!count||!total||!capacity||capacity>IZ_MAX_APPS)return 0xe85b;
    const bool cards=shortcuts_enabled && atomic_exchange_explicit(&shortcuts_dirty,false,memory_order_acq_rel);
    if(atomic_exchange_explicit(&catalog_dirty,false,memory_order_acq_rel)){
        refresh_catalog();
        order_pending=false;
    }else if(cards){
        hd_index_reset();
        u32 keep=0;
        for(u32 i=0;i<program_count;i++){
            if(programs[i].shortcut)continue;
            if(keep!=i)programs[keep]=programs[i];
            keep++;
        }
        program_count=keep;
        shortcuts.count=0;
        add_shortcuts();
        order_pending=true;
    }
    if(order_pending){
        clear_cold_icons();
        if(program_count>1)qsort(programs,program_count,sizeof(*programs),program_order);
        for(u32 i=0;i<program_count;i++)programs[i].app.token=i+1;
        order_pending=false;
    }
    *count=0;
    if(iz_profile_view()){
        // Rank across the entire catalog before slicing a page. Keep the
        // original tokens, including when an uninstalled item leaves a gap.
        uint16_t ranked[IZ_FAVORITE_LIMIT]={0};
        _Static_assert(MAX_PROGRAMS<=UINT16_MAX,"Catalog token does not fit a rank slot");
        for(u32 i=0;i<program_count;i++){
            unsigned rank=iz_profile_rank(programs[i].app.id);
            if(rank&&rank<=IZ_FAVORITE_LIMIT)ranked[rank-1]=(uint16_t)(i+1);
        }
        *total=0;
        for(unsigned i=0;i<IZ_FAVORITE_LIMIT;i++){
            if(!ranked[i]||!catalog_matches(&programs[ranked[i]-1]))continue;
            if(*total>=offset&&*count<capacity)apps[(*count)++]=programs[ranked[i]-1].app;
            ++*total;
        }
        library_total=*total;
        return catalog_error;
    }
    *total=0;
    for(u32 i=0;i<program_count;i++){
        if(!catalog_matches(programs+i))continue;
        if(*total>=offset&&*count<capacity)apps[(*count)++]=programs[i].app;
        ++*total;
    }
    library_total=*total;
    return catalog_error;
}
u32 iz_ounce_apps_scan(IzPlatformApp *apps,u32 capacity,u32 *count){
    iz_ounce_apps_invalidate();
    u32 total;return iz_ounce_apps_page(apps,capacity,0,count,&total);
}
bool iz_ounce_apps_version(u32 token,char version[16]){
    if(!version||!token||token>program_count)return false;
    memcpy(version,programs[token-1].version,16);
    return version[0]!=0;
}
/* The same tile marker is consumed by the details, footer and renderer. */
u32 iz_ounce_apps_shortcut_status(u32 token){
    if(!token||token>program_count||!programs[token-1].shortcut)return 0;
    const BrerunCard *card=&shortcuts.cards[programs[token-1].shortcut-1];
    if(!shortcut_provider_present)return 4;
    if(!shortcut_direct(card,shortcut_provider_version))return card->available?3:5;
    return !strcmp(card->confirmed,shortcut_provider_version)?2:1;
}

static bool matches_game(const Program *p){
    if(!game_filter)return true;
    if(game_filter<=3)return shortcuts.cards[p->shortcut-1].platform==game_filter;
    u32 state=iz_ounce_apps_shortcut_status(p->app.token);
    return state&&(game_filter==4?state<=2:state>2);
}
bool iz_ounce_apps_shortcut_details(u32 token,char platform[32],char version[16],char provider[16]){
    if(!iz_ounce_apps_shortcut_status(token))return false;
    const BrerunCard *card=&shortcuts.cards[programs[token-1].shortcut-1];
    static const char *const names[]={"Switch 1","Switch 2","Switch 2 Edition"};
    strcpy(platform,names[card->platform-1]);
    strcpy(version,card->version);
    strcpy(provider,shortcut_provider_version);
    return true;
}

u32 iz_ounce_apps_prepare(u32 token,IzOunceLaunch *launch){
    if(!launch||!token||token>program_count)return 0xe85b;
    memset(launch,0,sizeof(*launch));Program *p=&programs[token-1];u64 bytes=0;
    const char *path=p->shortcut?BRERUN_NRO:p->path;
    if(p->shortcut&&!brerun_regular(path,128,INT64_MAX))return 0xe85c;
    FILE *file=fopen(path,"rb");
    if(!file)return 0xe85c;
    const bool valid=read_header(file,launch->header,sizeof launch->header,&launch->header_bytes,&bytes);
    if(fclose(file)||!valid)return 0xe85c;
    if(!p->shortcut&&(bytes!=p->bytes||memcmp(launch->header,p->header,sizeof(p->header))))return 0xe85c;
    if(p->media||file_request==token){
        const IzMedia *m=file_request==token?&one_file:&media_pins[p->media-1];
        if(strcmp(path,m->handler)||iz_media_arguments(m,launch->arguments,sizeof launch->arguments))return 0xe85c;
        strcpy(launch->path,path);return 0;
    }
    if(!iz_nro_arguments(path,launch->arguments,sizeof(launch->arguments)))return 0xe85b;
    if(p->shortcut){
        Program provider={.bytes=bytes};
        memcpy(provider.header,launch->header,sizeof provider.header);
        IzCatalogFile metadata;
        if(catalog_open(&metadata,path)){
            if(metadata.bytes==bytes)read_nacp(&provider,&metadata);
            if(!catalog_close(&metadata))provider.version[0]=0;
        }
        const BrerunCard *card=&shortcuts.cards[p->shortcut-1];
        if(iz_ounce_apps_shortcut_status(token)<=2&&shortcut_direct(card,provider.version)){
            size_t used=strlen(launch->arguments);
            int added=snprintf(launch->arguments+used,sizeof launch->arguments-used," " BRERUN_ARGUMENT "%s",card->id);
            if(added<0||(size_t)added>=sizeof launch->arguments-used)return 0xe85b;
        }
    }
    strcpy(launch->path,path);return 0;
}

// Re-use launch-time checks without handing off to the application.
void iz_app_diagnostic(u32 token,char info[3][80]){
    memset(info,0,3*80);
    if(!token||token>program_count){strcpy(info[0],"Refresh the library");return;}
    Program *p=&programs[token-1];
    IzOunceLaunch launch;
    struct stat st;
    if(lstat(p->path,&st)||!S_ISREG(st.st_mode)){
        strcpy(info[0],"Application file missing");
        strcpy(info[1],"Refresh the library or reinstall.");
        return;
    }
    bool valid=!iz_ounce_apps_prepare(token,&launch);
    strcpy(info[0],valid?"NRO header and size match catalog":"NRO file changed or invalid");
    snprintf(info[1],80,"%.2f MiB   /   %s",st.st_size/1048576.,
        !strncasecmp(p->path,"sdmc:/brewstore/apps/",21)?"BrewStore":"SD card");
    if(!valid)strcpy(info[2],"Rebuild the catalog before retrying.");
    else snprintf(info[2],80,"%.15s    %s",p->version[0]?p->version:"No version",
                  iz_is_kaihen_menu(p->path)?"Original menu":"File readable");
}

static bool module_sidecar(const char *nro,const char *suffix,char output[512]){
    static const char root[]="sdmc:/iz2s/modules/", name[]="/launcher.nro";
    size_t size=strlen(nro);
    if(strncmp(nro,root,sizeof root-1)||size<sizeof root+sizeof name-2||
       strcmp(nro+size-(sizeof name-1),name))return false;
    size_t prefix=size-(sizeof name-1);
    size_t length=strlen(suffix)+1;
    if(prefix+length>512)return false;
    memcpy(output,nro,prefix);
    memcpy(output+prefix,suffix,length);
    return true;
}

/* The shared artwork decoder validates the NRO ASET section and bounds JPEG
   decoding. It is also used by IZ2S Cheese to render installed apps. */
extern bool installed_artwork(FILE *file, uint64_t length, bool iza, uint32_t *pixels);

static bool read_module_icon(const char *nro, uint32_t *pixels, size_t size) {
    char path[512];
    struct stat st;
    if (!module_sidecar(nro, "/.izstore-icon.rgba", path) ||
        lstat(path, &st) || !S_ISREG(st.st_mode) || st.st_size != (off_t)size) return false;
    FILE *file = fopen(path, "rb");
    if (!file) return false;
    bool ok = fread(pixels, 1, size, file) == size && fgetc(file) == EOF && !ferror(file);
    return fclose(file) == 0 && ok;
}

bool iz_ounce_apps_icon(u32 token, void *rgba, size_t size) {
    if(iz_light_mode())return false;
    if (!rgba || !token || token > program_count || size != 96u * 96u * 4u) return false;
    const Program *program = &programs[token - 1];
    if(program->shortcut)
        return brerun_icon(&shortcuts.cards[program->shortcut-1],rgba);
    uint32_t *pixels = malloc(size);
    if (!pixels) return false;
    bool ok = read_module_icon(program->path, pixels, size);
    if (!ok) {
        FILE *file = fopen(program->path, "rb");
        if (file) {
            struct stat st;
            ok = !fstat(fileno(file), &st) && S_ISREG(st.st_mode) && st.st_size > 0 &&
                 installed_artwork(file, (uint64_t)st.st_size, false, pixels);
            if (fclose(file)) ok = false;
        }
    }
    if (ok) memcpy(rgba, pixels, size);
    free(pixels);
    return ok;
}

// Only menu tiles carry the packed representation. External users always
// receive the documented 96px RGBA from iz_ounce_apps_icon.
static bool menu_cover_read(u32 token,MenuCover *cover){
    const Program *program=&programs[token-1];
    if(program->shortcut){
        const BrerunCard *card=&shortcuts.cards[program->shortcut-1];
        if(!brerun_icon(card,cover->data))return false;
        hd_game(card,cover);
        return true;
    }
    FILE *f=fopen(program->path,"rb");
    if(f){
        struct stat st;
        bool ok=!fstat(fileno(f),&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&
            hd_nro(f,(uint64_t)st.st_size,cover,
                   !program->media&&!iz_profile_view()&&token<=7?token:0);
        if(!fclose(f)&&ok)return true;
    }
    cover->type=0;
    return iz_ounce_apps_icon(token,cover->data,BRERUN_ICON_BYTES);
}
static bool menu_cover_apply(u32 token,void *tile,bool cold){
    if(iz_light_mode())return false;
    if(!token||token>program_count||!tile)return false;
    void **cached=token<=7?&cold_icons[token-1]:NULL;
    MenuCover *cover=cached?*cached:NULL;
    if(cached)*cached=NULL;
    if(!cover){
        cover=calloc(1,sizeof *cover);
        if(!cover)return false;
        if(!menu_cover_read(token,cover)){free(cover);return false;}
    }
    memcpy((uint8_t*)tile+65536,cover->data,sizeof cover->data);
    memcpy((uint8_t*)tile+4*HD_META,&cover->type,4);
    memcpy((uint8_t*)tile+4*(HD_META+1),&cover->tint,4);
    if(cold&&cached)*cached=cover;
    else free(cover);
    return true;
}
bool iz_ounce_menu_icon(u32 token,void *tile){return menu_cover_apply(token,tile,false);}
bool iz_cold_icon(u32 token,void *tile){return token<=7&&menu_cover_apply(token,tile,true);}

#include "menu-storage.h"
u32 iz_ounce_apps_remove(u32 token){
    if(!token||token>program_count)return 0xe85b;
    Program *p=&programs[token-1];
    if(p->media){
        int err=iz_media_unpin(p->app.id);
        if(!err)iz_ounce_apps_invalidate();
        return err;
    }
    if(p->shortcut){
        char key[64];
        hide_key(key,&shortcuts.cards[p->shortcut-1]);
        if(!iz_favorite_set(key,true))return 0xe85c;
        iz_ounce_apps_invalidate();
        return 0;
    }
    return iz_archive_app(token)?0:0xe85c;
}


/* Worker prepares one explicit request; the menu owns the actual transition. */
#include "remote-launch.h"
static atomic_uint remote_state;
static atomic_bool remote_allowed;
static atomic_uint remote_epoch;
static unsigned remote_request_epoch;
static IzOunceLaunch remote_launch;
void iz_remote_enable(bool allowed){
    bool was_allowed=atomic_exchange(&remote_allowed,allowed);
    if(!allowed&&was_allowed){
        atomic_fetch_add(&remote_epoch,1);
        unsigned ready=2;atomic_compare_exchange_strong(&remote_state,&ready,0);
    }
}
uint32_t iz_remote_offer(const unsigned char *data,size_t bytes){
    char path[512],args[516];unsigned empty=0;
    if(!iz_remote_parse(data,bytes,path,args))return EINVAL;
    if(!atomic_load(&remote_allowed)||!atomic_compare_exchange_strong(&remote_state,&empty,1))return EBUSY;
    remote_request_epoch=atomic_load(&remote_epoch);
    IzOunceLaunch value={0};u64 size=0;uint32_t rc=0;
    FILE *file=fopen(path,"rb");
    if(!file)rc=ENOENT;
    else{
        bool ok=read_header(file,value.header,sizeof value.header,&value.header_bytes,&size);
        if(fclose(file)||!ok)rc=EINVAL;
    }
    if(!rc&&!iz_nro_arguments(path,value.arguments,sizeof value.arguments))rc=EINVAL;
    if(!rc&&args[0]){
        size_t used=strlen(value.arguments),extra=strlen(args);
        if(used+1+extra>=sizeof value.arguments)rc=EINVAL;
        else{value.arguments[used]=' ';memcpy(value.arguments+used+1,args,extra+1);}
    }
    if(!rc&&(!atomic_load(&remote_allowed)||remote_request_epoch!=atomic_load(&remote_epoch)))rc=EBUSY;
    if(!rc){strcpy(value.path,path);remote_launch=value;}
    else atomic_store(&remote_state,0);
    return rc;
}
void iz_remote_reply(bool sent){
    atomic_store(&remote_state,sent&&atomic_load(&remote_allowed)&&
                 remote_request_epoch==atomic_load(&remote_epoch)?2:0);
}
bool iz_remote_take(IzOunceLaunch *value){
    unsigned ready=2;
    if(!atomic_compare_exchange_strong(&remote_state,&ready,3))return false;
    bool current=remote_request_epoch==atomic_load(&remote_epoch);
    if(current)*value=remote_launch;atomic_store(&remote_state,0);return current;
}

bool iz_ounce_apps_details(u32 token,char author[64],char path[512],u64 *bytes){
    if(!token||token>program_count||!author||!path||!bytes)return false;
    const Program *p=&programs[token-1];
    memcpy(author,p->author,64);
    if(p->media||file_request==token){
        const IzMedia *m=file_request==token?&one_file:&media_pins[p->media-1];
        memcpy(path,m->path,512);*bytes=m->file.size;return true;
    }
    memcpy(path,p->path,512);*bytes=p->bytes;return true;
}

#include "split-policy.h"
bool iz_ounce_apps_split_candidate(u32 token,const char *id){
    if (!token || token>program_count || !id) return false;
    const Program *p=&programs[token-1];
    return !p->media&&split_eligible(id,p->app.id,p->path,p->app.name,p->shortcut != 0);
}

bool iz_ounce_apps_read_detail(u32 token,BrerunDetail *out){
    const u32 status=iz_ounce_apps_shortcut_status(token);
    if(!out || (status!=1 && status!=2) || !brerun_export_directory() ||
       !brerun_directory(BRERUN_EXPORT "/details"))return false;
    const BrerunCard *card=&shortcuts.cards[programs[token-1].shortcut-1];
    char path[144];
    snprintf(path,sizeof path,BRERUN_EXPORT "/details/%s.brd",card->id);
    struct stat st;
    if(lstat(path,&st)){
        if(errno!=ENOENT)return false;
        strcat(path,".previous");
        if(lstat(path,&st))return false;
    }
    if(!S_ISREG(st.st_mode)||st.st_size!=sizeof *out)return false;
    FILE *f=fopen(path,"rb");
    if(!f)return false;
    bool ok=fread(out,1,sizeof *out,f)==sizeof *out && fgetc(f)==EOF && !ferror(f);
    if(fclose(f)||!ok)return false;
    const u8 *p=(const u8*)out;
    u64 sum=UINT64_C(14695981039346656037);
    for(size_t i=0;i<sizeof *out-8;++i)sum=(sum^p[i])*UINT64_C(1099511628211);
    if(read_le(out->checksum,8)!=sum||memcmp(out->magic,"BRSCARD1",8)||
       memcmp(out->id,card->id,sizeof out->id)||memcmp(out->revision,card->revision,sizeof out->revision)||
       memcmp(out->title_id,card->title_id,sizeof out->title_id)||out->platform!=card->platform||
       !brerun_text(out->provider,sizeof out->provider,false)||strcmp(out->provider,shortcuts.provider)||
       out->warning>1||out->direct>1||out->reserved[0]||out->reserved[1])return false;
#define FIELD_OK(name,optional) brerun_text(out->name,sizeof out->name,optional)
    ok=FIELD_OK(title,false)&&FIELD_OK(format,false)&&FIELD_OK(size,false)&&FIELD_OK(version,true)&&
       FIELD_OK(route,false)&&FIELD_OK(accounts,true)&&FIELD_OK(mods,true)&&FIELD_OK(profile,true)&&
       FIELD_OK(modified,true)&&FIELD_OK(snapshot,true)&&FIELD_OK(source,true)&&FIELD_OK(hint,true);
#undef FIELD_OK
    return ok;
}

unsigned iz_tool_token(const char *exact){
    for(unsigned i=0;i<program_count;i++)
        if(!programs[i].media&&!programs[i].shortcut&&!strcasecmp(programs[i].path,exact))return i+1;
    return 0;
}
