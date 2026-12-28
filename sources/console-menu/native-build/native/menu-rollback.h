#pragma once

/* One explicit pre-update snapshot per user NRO. No files in the application's
 * folder are owned by this feature except the selected executable. */
#if !defined(__SWITCH__) && !defined(IZ_ROLLBACK_TEST)
#include <stdbool.h>
static inline void iz_rollback_recover(void) {}
static inline unsigned iz_rollback_probe(const char *path,char previous[16]){
    (void)path;if(previous)previous[0]=0;return 0;
}
static inline bool iz_rollback_apply(const char *path,unsigned action,const char *current,const char *previous){
    (void)path;(void)action;(void)current;(void)previous;return false;
}
#else
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <stddef.h>
#ifdef __SWITCH__
#include <switch/crypto/sha256.h>
extern uint32_t fsdevCommitDevice(const char *);
#endif
extern bool iz_nro_header(const uint8_t *, size_t, uint64_t);

#define IZ_RB_ROOT "sdmc:/iz2s/rollback"
#define IZ_RB_TXN IZ_RB_ROOT "/pending"
#define IZ_RB_TXN_TMP IZ_RB_TXN ".part"
#define IZ_RB_STAGE IZ_RB_ROOT "/candidate.part"
#define IZ_RB_HOLD IZ_RB_ROOT "/original"
#define IZ_RB_MAX (512ull*1024*1024)

typedef struct {
    uint64_t bytes;
    unsigned char app[32], digest[32];
    char version[16];
} IzRbImage;
typedef struct {
    char path[512];
    IzRbImage current, saved;
    unsigned char check[32];
} IzRbRecord;

static bool iz_rb_dir(const char *path) {
    struct stat st;
    return !lstat(path,&st)&&S_ISDIR(st.st_mode);
}
static bool iz_rb_absent(const char *path) {
    struct stat st;
    return lstat(path,&st)<0 && errno==ENOENT;
}
static bool iz_rb_regular(const char *path,uint64_t *len) {
    struct stat st;
    if(lstat(path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0)return false;
    *len=(uint64_t)st.st_size;
    return true;
}
static bool iz_rb_ready(bool create) {
    const char *const dirs[]={"sdmc:/iz2s",IZ_RB_ROOT};
    for(unsigned i=0;i<2;i++) {
        if(create&&mkdir(dirs[i],0777)&&errno!=EEXIST)return false;
        if(!iz_rb_dir(dirs[i]))return false;
    }
    return true;
}
static bool iz_rb_commit(void) {
#ifdef __SWITCH__
    return fsdevCommitDevice("sdmc")==0;
#else
    return true;
#endif
}
static bool iz_rb_move(const char *from,const char *to) {
    return iz_rb_absent(to)&&!rename(from,to);
}
/* Before the journal is published, partial copies can never be the installed
 * NRO. Keep interrupted files aside rather than guessing at their contents. */
static bool iz_rb_reserve(const char *name) {
    if(iz_rb_absent(name))return true;
    struct stat st;
    if(lstat(name,&st)||!S_ISREG(st.st_mode))return false;
    for(unsigned i=1;i<=128;i++) {
        char path[128];
        snprintf(path,sizeof path,"%s.interrupted-%u",name,i);
        if(iz_rb_absent(path))return iz_rb_move(name,path)&&iz_rb_commit();
    }
    return false;
}
static FILE *iz_rb_create(const char *path) {
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
    if(fd<0)return NULL;
    FILE *f=fdopen(fd,"wb");
    if(!f){close(fd);unlink(path);}
    return f;
}
static bool iz_rb_finish(FILE *out,bool ok) {
    if(ok)ok=!fflush(out)&&!fsync(fileno(out));
    return !fclose(out)&&ok&&iz_rb_commit();
}

/* Only a flat /switch/name.nro or /switch/name/name.nro is eligible.
 * Exclude sibling executables and external runtime files. */
static bool iz_rb_path(const char *path) {
    const char root[]="sdmc:/switch/";
    if(!path||strncmp(path,root,sizeof root-1)||strnlen(path,512)>=512||
       !iz_rb_dir("sdmc:/switch"))return false;
    const char *name=path+sizeof root-1,*slash=strchr(name,'/');
    const char *leaf=slash?slash+1:name;
    size_t n=strlen(leaf);
    if(n<=4||n>255||leaf[0]=='.'||leaf[0]==' '||leaf[n-5]==' '||leaf[n-5]=='.'||
       strcasecmp(leaf+n-4,".nro")||strpbrk(leaf,"/\\:\"*?<>|")||
       !strcasecmp(leaf,"hbmenu.nro")||!strcasecmp(leaf,"nx2-brerun.nro")||
       !strcasecmp(leaf,"iz2s-startup.nro")||!strcasecmp(leaf,"iz2s.nro"))return false;
    for(const unsigned char *i=(const unsigned char *)leaf;*i;i++)if(*i<32)return false;
    if(!slash)return true;
    if((size_t)(slash-name)!=n-4||strncasecmp(name,leaf,n-4))return false;
    char dir[512];memcpy(dir,path,slash-path);dir[slash-path]=0;
    if(!iz_rb_dir(dir))return false;
    DIR *d=opendir(dir);if(!d)return false;
    bool ok=true;
    for(;;){
        errno=0;struct dirent *e=readdir(d);
        if(!e){ok=!errno;break;}
        const char *f=e->d_name,*ext=strrchr(f,'.');
        if(!strcasecmp(f,leaf)||!ext)continue;
        if(!strcasecmp(ext,".nro")||!strcasecmp(ext,".nso")||!strcasecmp(ext,".romfs")||
           !strcasecmp(ext,".so")||strstr(f,".so.")){ok=false;break;}
    }
    return !closedir(d)&&ok;
}
static void iz_rb_name(const char *path,char backup[128]) {
    unsigned char hash[32];
    sha256CalculateHash(hash,path,strlen(path));
    strcpy(backup,IZ_RB_ROOT "/");
    for(unsigned i=0;i<32;i++)snprintf(backup+sizeof IZ_RB_ROOT+2*i,3,"%02x",(unsigned)hash[i]);
    strcat(backup,".bak");
}
static uint64_t iz_rb_word(const uint8_t *p,unsigned n) {
    uint64_t v=0;while(n)v=(v<<8)|p[--n];return v;
}
static bool iz_rb_bytes(FILE *f,long off,void *d,size_t n) {
    return !fseek(f,off,SEEK_SET)&&fread(d,1,n,f)==n;
}
static bool iz_rb_metadata(FILE *f,uint64_t bytes,IzRbImage *result) {
    uint8_t hdr[128],aset[56],identity[768];
    if(bytes>IZ_RB_MAX||!iz_rb_bytes(f,0,hdr,sizeof hdr)||
       !iz_nro_header(hdr,sizeof hdr,bytes))return false;
    uint64_t start=iz_rb_word(hdr+24,4);
    if(start>bytes||bytes-start<sizeof aset||!iz_rb_bytes(f,(long)start,aset,sizeof aset)||
       memcmp(aset,"ASET",4))return false;
    uint64_t off=iz_rb_word(aset+24,8),size=iz_rb_word(aset+32,8);
    if(off<sizeof aset||off>bytes-start||size<0x3070||size>bytes-start-off)return false;
    long nacp=(long)(start+off);
    if(!iz_rb_bytes(f,nacp+0x3060,result->version,16)||
       !result->version[0]||!memchr(result->version,0,16))return false;
    for(const unsigned char *i=(const unsigned char *)result->version;*i;i++)
        if(*i<32||*i>=127)return false;
    for(int i=0;i<16;i++){
        if(!iz_rb_bytes(f,nacp+i*768,identity,sizeof identity))return false;
        if(!identity[0])continue;
        if(!memchr(identity,0,512)||!identity[512]||!memchr(identity+512,0,256))return false;
        sha256CalculateHash(result->app,identity,sizeof identity);
        result->bytes=bytes;
        return true;
    }
    return false;
}
/* A probe reads only the NRO header and application metadata. Full-file
 * checks and copying are deferred until the user confirms. */
static bool iz_rb_stream(FILE *in,FILE *out,uint64_t length,unsigned char digest[32]) {
    if(fseek(in,0,SEEK_SET))return false;
    unsigned char *buf=malloc(128*1024);if(!buf)return false;
    Sha256Context ctx;sha256ContextCreate(&ctx);
    bool ok=true;
    while(length) {
        size_t n=length>128*1024?128*1024:(size_t)length;
        if(fread(buf,1,n,in)!=n||(out&&fwrite(buf,1,n,out)!=n)){ok=false;break;}
        sha256ContextUpdate(&ctx,buf,n);length-=n;
    }
    if(ok)sha256ContextGetHash(&ctx,digest);
    free(buf);return ok;
}
static bool iz_rb_inspect(const char *path,IzRbImage *image,bool full) {
    uint64_t size;
    if(!iz_rb_regular(path,&size))return false;
    FILE *f=fopen(path,"rb");if(!f)return false;
    memset(image,0,sizeof *image);
    bool ok=iz_rb_metadata(f,size,image)&&(!full||iz_rb_stream(f,NULL,size,image->digest));
    return !fclose(f)&&ok;
}
static bool iz_rb_same(const char *path,const IzRbImage *want) {
    IzRbImage image;
    return iz_rb_inspect(path,&image,true)&&!memcmp(&image,want,sizeof image);
}
static void iz_rb_seal(IzRbRecord *r) {
    sha256CalculateHash(r->check,r,offsetof(IzRbRecord,check));
}
static bool iz_rb_record(const char *name,IzRbRecord *r,bool journal) {
    uint64_t len;
    if(!iz_rb_regular(name,&len)||len<sizeof *r||len>IZ_RB_MAX+sizeof *r)return false;
    FILE *f=fopen(name,"rb");if(!f)return false;
    bool ok=iz_rb_bytes(f,(long)(len-sizeof *r),r,sizeof *r);
    if(fclose(f)||!ok||!memchr(r->path,0,sizeof r->path)||
       !memchr(r->saved.version,0,16)||!r->saved.version[0]||
       !r->saved.bytes||r->saved.bytes>IZ_RB_MAX||
       len!=sizeof *r+(journal?0:r->saved.bytes))return false;
    unsigned char check[32];memcpy(check,r->check,32);
    iz_rb_seal(r);
    return !memcmp(check,r->check,32);
}
static inline unsigned iz_rollback_probe(const char *path,char previous[16]) {
    if(!previous)return 0;
    previous[0]=0;
    if(!iz_rb_path(path))return 0;
    IzRbImage active;
    if(!iz_rb_inspect(path,&active,false))return 0;
    if(!iz_rb_ready(false))return iz_rb_dir("sdmc:/iz2s")&&iz_rb_absent(IZ_RB_ROOT)?1:0;
    if(!iz_rb_absent(IZ_RB_TXN)||!iz_rb_absent(IZ_RB_HOLD))return 0;
    char backup[128];iz_rb_name(path,backup);
    if(iz_rb_absent(backup))return 1;
    IzRbRecord r;
    if(!iz_rb_record(backup,&r,false)||strcmp(path,r.path)||
       memcmp(active.app,r.saved.app,32))return 0;
    memcpy(previous,r.saved.version,16);
    return strcmp(active.version,previous)?2:3;
}
static bool iz_rb_copy(const char *source,const char *destination,IzRbRecord *r,bool snapshot) {
    FILE *in=fopen(source,"rb");if(!in)return false;
    FILE *out=iz_rb_create(destination);
    if(!out){fclose(in);return false;}
    unsigned char digest[32];
    bool ok=iz_rb_stream(in,out,r->saved.bytes,digest);
    if(fclose(in))ok=false;
    if(ok&&snapshot) {
        memcpy(r->saved.digest,digest,32);iz_rb_seal(r);
        ok=fwrite(r,1,sizeof *r,out)==sizeof *r;
    }else if(ok)ok=!memcmp(r->saved.digest,digest,32);
    ok=iz_rb_finish(out,ok);
    if(!ok)unlink(destination);
    return ok;
}
static bool iz_rb_backup_ok(const char *backup,const IzRbRecord *expected) {
    IzRbRecord readback;
    if(!iz_rb_record(backup,&readback,false)||memcmp(&readback,expected,sizeof readback))return false;
    FILE *in=fopen(backup,"rb");if(!in)return false;
    unsigned char digest[32];
    bool ok=iz_rb_stream(in,NULL,readback.saved.bytes,digest)&&!memcmp(digest,expected->saved.digest,32);
    return !fclose(in)&&ok;
}
static inline void iz_rollback_recover(void) {
    if(!iz_rb_ready(false))return;
    IzRbRecord r;
    if(!iz_rb_record(IZ_RB_TXN,&r,true)||!iz_rb_path(r.path))return;
    /* A reboot between the two renames must leave the installed NRO usable.
     * Never overwrite a third-party replacement or discard an unknown file. */
    if(iz_rb_absent(r.path)){
        if(!iz_rb_same(IZ_RB_HOLD,&r.current)||!iz_rb_move(IZ_RB_HOLD,r.path)||!iz_rb_commit())return;
    }
    if(iz_rb_same(r.path,&r.saved)){
        if(!iz_rb_absent(IZ_RB_HOLD)&&
           (!iz_rb_same(IZ_RB_HOLD,&r.current)||unlink(IZ_RB_HOLD)))return;
        char backup[128];iz_rb_name(r.path,backup);
        IzRbRecord b=r;memset(&b.current,0,sizeof b.current);iz_rb_seal(&b);
        if(!iz_rb_absent(backup)&&(!iz_rb_backup_ok(backup,&b)||unlink(backup)))return;
    }else if(!iz_rb_same(r.path,&r.current)||!iz_rb_absent(IZ_RB_HOLD))return;
    if(!iz_rb_absent(IZ_RB_STAGE)&&(!iz_rb_same(IZ_RB_STAGE,&r.saved)||unlink(IZ_RB_STAGE)))return;
    if(iz_rb_commit()) {unlink(IZ_RB_TXN);iz_rb_commit();}
}
static inline bool iz_rollback_apply(const char *path,unsigned action,const char *current,const char *previous) {
    char prior[16],backup[128];IzRbRecord r={0};
    if(!current||!current[0]||(action!=1&&action!=2)||
       iz_rollback_probe(path,prior)!=action||
       (action==2&&(!previous||strcmp(prior,previous)))||
       !iz_rb_ready(true)||!iz_rb_absent(IZ_RB_TXN)||!iz_rb_absent(IZ_RB_HOLD)||
       !iz_rb_reserve(IZ_RB_STAGE)||!iz_rb_reserve(IZ_RB_TXN_TMP))return false;
    iz_rb_name(path,backup);
    if(action==1) {
        strcpy(r.path,path);
        if(!iz_rb_inspect(path,&r.saved,false)||strcmp(current,r.saved.version)||
           !iz_rb_copy(path,IZ_RB_STAGE,&r,true))return false;
        if(!iz_rb_backup_ok(IZ_RB_STAGE,&r)||!iz_rb_same(path,&r.saved)||!iz_rb_move(IZ_RB_STAGE,backup)){
            unlink(IZ_RB_STAGE);return false;
        }
        return iz_rb_commit();
    }
    if(!iz_rb_record(backup,&r,false)||strcmp(path,r.path)||strcmp(r.saved.version,previous)||
       !iz_rb_inspect(path,&r.current,true)||strcmp(r.current.version,current)||
       memcmp(r.current.app,r.saved.app,32)||!iz_rb_copy(backup,IZ_RB_STAGE,&r,false))return false;
    if(!iz_rb_same(IZ_RB_STAGE,&r.saved)||!iz_rb_same(path,&r.current)){unlink(IZ_RB_STAGE);return false;}
    iz_rb_seal(&r);
    FILE *f=iz_rb_create(IZ_RB_TXN_TMP);
    if(!f){unlink(IZ_RB_STAGE);return false;}
    IzRbRecord pending;
    if(!iz_rb_finish(f,fwrite(&r,1,sizeof r,f)==sizeof r)||
       !iz_rb_record(IZ_RB_TXN_TMP,&pending,true)||memcmp(&r,&pending,sizeof r)||
       !iz_rb_move(IZ_RB_TXN_TMP,IZ_RB_TXN)){
        unlink(IZ_RB_TXN_TMP);unlink(IZ_RB_STAGE);return false;
    }
    bool ok=iz_rb_commit()&&iz_rb_move(path,IZ_RB_HOLD)&&iz_rb_commit()&&
            iz_rb_move(IZ_RB_STAGE,path)&&iz_rb_commit();
    iz_rollback_recover();
    return ok&&iz_rb_absent(IZ_RB_TXN);
}
#endif
