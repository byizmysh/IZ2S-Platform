#define _POSIX_C_SOURCE 200809L
#include "menu-favorites.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#ifndef IZ_FAVORITES_FILE
#define IZ_FAVORITES_FILE "sdmc:/iz2s/config/favorites.bin"
#endif
static char ids[IZ_FAVORITE_LIMIT][64];
static unsigned count;
static bool loaded, valid, primary_present;
static const unsigned char magic[8] = {'I','Z','2','S','F','A','V',1};
static uint32_t crc32_bytes(const void *p, size_t n) {
    const unsigned char *s = p; uint32_t v = ~0u;
    for (size_t i = 0; i < n; ++i) {
        v ^= s[i];
        for (unsigned j = 0; j < 8; ++j) v = (v >> 1) ^ (0xedb88320u & (0u - (v & 1u)));
    }
    return ~v;
}
static void put32(unsigned char *p, uint32_t v) { for (unsigned i=0;i<4;i++) p[i]=(unsigned char)(v>>(i*8)); }
static uint32_t get32(const unsigned char *p) { return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static bool key_valid(const char *s) {
    size_t n=strnlen(s,64); if (!n || n>=64) return false;
    for (size_t i=0;i<n;i++) if (!((s[i]>='a'&&s[i]<='z')||(s[i]>='A'&&s[i]<='Z')||
        (s[i]>='0'&&s[i]<='9')||s[i]=='-'||s[i]=='_'||s[i]=='.')) return false;
    return true;
}
static void load(void) {
    if (loaded) return;
    loaded=true;valid=false;primary_present=false;count=0;
    FILE *f=fopen(IZ_FAVORITES_FILE,"rb");
    if(f) primary_present=true;
    else {
        if(errno!=ENOENT) return;
        /* Recover a commit interrupted between the two non-overwriting renames. */
        f=fopen(IZ_FAVORITES_FILE ".bak","rb");
        if(!f){valid=errno==ENOENT;return;}
    }
    unsigned char header[16];
    bool ok=fread(header,1,sizeof header,f)==sizeof header && !memcmp(header,magic,8);
    unsigned n=ok?get32(header+8):0;
    ok=ok&&n<=IZ_FAVORITE_LIMIT;
    if(ok) ok=fread(ids,64,n,f)==n&&fgetc(f)==EOF&&!ferror(f)&&crc32_bytes(ids,n*64)==get32(header+12);
    if(fclose(f)) ok=false;
    for(unsigned i=0;ok&&i<n;i++) {
        ok=key_valid(ids[i]);
        if(ok) for(unsigned j=0;j<i;j++) if(!strcmp(ids[i],ids[j])) {ok=false;break;}
    }
    valid=ok;count=ok?n:0;
}
bool iz_favorites_ready(void) {load();return valid;}
bool iz_favorite_has(const char *id) {
    load();if(!valid||!id) return false;
    for(unsigned i=0;i<count;i++) if(!strcmp(ids[i],id)) return true;
    return false;
}
static bool commit_items(char (*next)[64],unsigned n) {
    /* The console filesystem does not guarantee rename-over-existing support. */
    bool ok=(mkdir("sdmc:/iz2s",0777)==0||errno==EEXIST)&&
            (mkdir("sdmc:/iz2s/config",0777)==0||errno==EEXIST);
    FILE *f=ok?fopen(IZ_FAVORITES_FILE ".tmp","wb"):NULL;
    unsigned char header[16];memcpy(header,magic,8);put32(header+8,n);put32(header+12,crc32_bytes(next,n*64));
    ok=f&&fwrite(header,1,16,f)==16&&fwrite(next,64,n,f)==n;
    if(f){if(ok)ok=fflush(f)==0&&fsync(fileno(f))==0;if(fclose(f))ok=false;}
    bool moved=false;
    if(ok&&primary_present){
        ok=remove(IZ_FAVORITES_FILE ".bak")==0||errno==ENOENT;
        if(ok){moved=rename(IZ_FAVORITES_FILE,IZ_FAVORITES_FILE ".bak")==0;ok=moved;}
    }
    if(ok)ok=rename(IZ_FAVORITES_FILE ".tmp",IZ_FAVORITES_FILE)==0;
    if(ok){
        memcpy(ids,next,n*64);count=n;primary_present=true;
        remove(IZ_FAVORITES_FILE ".bak");
    }else{
        if(moved)primary_present=rename(IZ_FAVORITES_FILE ".bak",IZ_FAVORITES_FILE)==0;
        remove(IZ_FAVORITES_FILE ".tmp");
    }
    free(next);return ok;
}
bool iz_favorite_set(const char *id,bool enabled) {
    load();if(!valid||!id||!key_valid(id)) return false;
    unsigned at=0;while(at<count&&strcmp(ids[at],id))at++;
    if((at<count)==enabled) return true;
    if(enabled&&count==IZ_FAVORITE_LIMIT) return false;
    unsigned n=count+(enabled?1u:(unsigned)-1);
    char (*next)[64]=calloc(n?n:1,64); if(!next) return false;
    if(enabled){memcpy(next,ids,count*64);strcpy(next[count],id);}
    else {memcpy(next,ids,at*64);memcpy(next+at,ids+at+1,(count-at-1)*64);}
    return commit_items(next,n);
}
bool iz_show_shortcuts(void){
    load();
    if(!valid)return false;
    char (*next)[64]=calloc(count?count:1,64);
    if(!next)return false;
    unsigned n=0;
    for(unsigned i=0;i<count;i++)
        if(strncmp(ids[i],"hidden-",7))memcpy(next[n++],ids[i],64);
    if(n==count){free(next);return true;}
    return commit_items(next,n);
}
void iz_favorites_reset(void) {loaded=valid=primary_present=false;count=0;memset(ids,0,sizeof ids);}

#define PREFS "sdmc:/iz2s/config/library.bin"
static uint32_t values[8];
static bool prefs_loaded;
static bool prefs_valid(const uint32_t *v){
    // Slot 2 retains the Classic backdrop (0..2) while Mountains is active (3..5).
    static const unsigned limit[8]={3,3,6,2,3,2,2,3};
    for(unsigned i=0;i<8;i++)if(v[i]>=limit[i])return false;
    return true;
}
static bool prefs_read(const char *file){
    FILE *f=fopen(file,"rb");
    if(!f)return false;
    uint32_t record[10];
    bool ok=fread(record,1,sizeof record,f)==sizeof record&&fgetc(f)==EOF&&!ferror(f)
        &&record[0]==0x3142494cu&&record[9]==crc32_bytes(record,36)&&prefs_valid(record+1);
    fclose(f);
    if(ok)memcpy(values,record+1,sizeof values);
    return ok;
}
const uint32_t *iz_preferences(void){
    if(!prefs_loaded){
        if(!prefs_read(PREFS))prefs_read(PREFS ".bak");
        prefs_loaded=true;
    }
    return values;
}
bool iz_store_preferences(const uint32_t v[8]){
    if(!prefs_valid(v))return false;
    if(!memcmp(v,iz_preferences(),sizeof values))return true;
    if((mkdir("sdmc:/iz2s",0777)&&errno!=EEXIST)||(mkdir("sdmc:/iz2s/config",0777)&&errno!=EEXIST))return false;
    uint32_t record[10]={0x3142494cu};
    memcpy(record+1,v,sizeof values);record[9]=crc32_bytes(record,36);
    FILE *f=fopen(PREFS ".tmp","wb");if(!f)return false;
    bool ok=fwrite(record,1,sizeof record,f)==sizeof record&&fflush(f)==0&&fsync(fileno(f))==0;
    if(fclose(f))ok=false;
    bool moved=false;
    if(ok&&prefs_read(PREFS)){
        ok=!remove(PREFS ".bak")||errno==ENOENT;
        if(ok)ok=moved=!rename(PREFS,PREFS ".bak");
    }else if(ok&&remove(PREFS)&&errno!=ENOENT)ok=false;
    if(ok)ok=!rename(PREFS ".tmp",PREFS);
    if(!ok){
        if(moved)rename(PREFS ".bak",PREFS);
        remove(PREFS ".tmp");return false;
    }
    memcpy(values,v,sizeof values);return true;
}

#include "library-profile.inc"
