#pragma once
/* Local file cards. The application is chosen explicitly, never inferred from
 * a file name, and only the NRO already in the catalog can be a handler. */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define IZ_MEDIA_CONFIG "sdmc:/iz2s/config"
#define IZ_MEDIA_FILE IZ_MEDIA_CONFIG "/media-pins.bin"
#define IZ_MEDIA_ROOT IZ_MEDIA_CONFIG "/media-root.txt"
enum { IZ_MEDIA_MAX = 32, IZ_MEDIA_PAGE = 128 };
typedef struct {
    uint64_t size, modified;
    unsigned char digest[32];
} IzMediaStamp;
typedef struct {
    char path[512], handler[512], id[48], name[128];
    IzMediaStamp file, app;
} IzMedia;

static inline uint64_t media_tag(const void *data,size_t n) {
    const unsigned char *p=data;
    uint64_t h=14695981039346656037ull;
    while(n--){h^=*p++;h*=1099511628211ull;}
    return h;
}
static inline bool media_allowed(const char *path) {
    static const char *const extensions[]={
        ".mkv",".mp4",".mov",".webm",".avi",".m4v",
        ".mp3",".ogg",".flac",".wav",".m4a",".opus",
        ".jpg",".jpeg",".png",".bmp",".webp",".gif",
        ".txt",".md",".pdf",".epub",".cbz",".srt"
    };
    const char *ext=strrchr(path,'.');
    if(ext)for(size_t i=0;i<sizeof extensions/sizeof *extensions;i++)
        if(!strcasecmp(ext,extensions[i]))return true;
    return false;
}
/* Validate all components, even when the target is missing. A removable card
 * can contain invalid UTF-8 or directory aliases on a desktop file system. */
static inline bool media_path(const char *path) {
    if(!path||strncmp(path,"sdmc:/",6)||!brerun_text(path,512,false))return false;
    const char *part=path+6;
    while(*part){
        size_t n=strcspn(part,"/");
        if(!n||n>255||part[0]=='.'||part[n-1]==' '||part[n-1]=='.'||strcspn(part,"\":\\*?<>|")<n)return false;
        if(!part[n])return true;
        part+=n+1;
    }
    return false;
}
static inline bool media_handler(const char *path) {
    return media_path(path)&&!strncmp(path,"sdmc:/switch/",13)&&iz_nro_suffix(path)
        &&strcasecmp(path,BRERUN_NRO)&&!iz_is_kaihen_menu(path)
        &&strcasecmp(path,"sdmc:/switch/iz2s-startup/iz2s-startup.nro");
}
static inline int media_stat(const char *path,bool dir,struct stat *out) {
    if(!media_path(path))return EINVAL;
    char buf[512];strcpy(buf,path);
    for(char *q=buf+6;(q=strchr(q,'/'));q++){
        *q=0;
        if(lstat(buf,out))return errno;
        if(!S_ISDIR(out->st_mode))return ENOTDIR;
        *q='/';
    }
    if(lstat(path,out))return errno;
    return (dir?S_ISDIR(out->st_mode):S_ISREG(out->st_mode))?0:EINVAL;
}
static inline int media_root(char path[512]) {
    struct stat s;
    int err=media_stat(IZ_MEDIA_ROOT,false,&s);
    if(err==ENOENT){strcpy(path,"sdmc:/media");return 0;}
    if(err)return err;
    if(s.st_size<1||s.st_size>=512)return EINVAL;
    FILE *f=fopen(IZ_MEDIA_ROOT,"rb");if(!f)return errno;
    size_t n=fread(path,1,512,f);
    bool ok=n==(size_t)s.st_size&&!ferror(f)&&!memchr(path,0,n);
    if(fclose(f)||!ok)return EIO;
    while(n&&(path[n-1]=='\r'||path[n-1]=='\n'||path[n-1]=='/'))n--;
    path[n]=0;
    if(path[0]=='/'&&n+5<512){memmove(path+5,path,n+1);memcpy(path,"sdmc:",5);}
    return media_path(path)?0:EINVAL;
}
static inline void media_title(char *out,size_t cap,const char *name) {
    if(!cap)return;
    size_t n=strlen(name);
    if(n<cap){memcpy(out,name,n+1);return;}
    if(cap<8){out[0]=0;return;}
    /* Keep track numbers and extensions visible for long, similar names. */
    size_t suffix=(cap-4)/3,prefix=cap-4-suffix;
    while(prefix&&((unsigned char)name[prefix]&192)==128)prefix--;
    while(suffix&&((unsigned char)name[n-suffix]&192)==128)suffix--;
    memcpy(out,name,prefix);
    memcpy(out+prefix,"...",3);
    memcpy(out+prefix+3,name+n-suffix,suffix+1);
}
static inline void media_describe(IzMedia *m) {
    snprintf(m->id,sizeof m->id,"media-%016llx",(unsigned long long)media_tag(m->path,strlen(m->path)));
    media_title(m->name,sizeof m->name,strrchr(m->path,'/')+1);
}
static inline int media_by_path(const void *a,const void *b) {
    return strcasecmp(((const IzMedia *)a)->path,((const IzMedia *)b)->path);
}
/* Only called by the user's explicit picker action. No recursive library scan. */
static inline int iz_media_list(const char *directory,IzMedia *out,unsigned cap) {
    if(!out||!cap||cap>IZ_MEDIA_PAGE)return -EINVAL;
    char root[512];struct stat st;
    if(!directory){int e=media_root(root);if(e)return -e;directory=root;}
    int err=media_stat(directory,true,&st);if(err)return -err;
    DIR *d=opendir(directory);if(!d)return -errno;
    unsigned count=0;
    while(count<cap){
        errno=0;
        struct dirent *de=readdir(d);
        if(!de){err=errno;break;}
        if(de->d_name[0]=='.'||!media_allowed(de->d_name))continue;
        IzMedia *row=&out[count];
        memset(row,0,sizeof *row);
        int n=snprintf(row->path,sizeof row->path,"%s/%s",directory,de->d_name);
        if(n<0||(size_t)n>=sizeof row->path||!media_path(row->path))continue;
        if(lstat(row->path,&st)||!S_ISREG(st.st_mode)||st.st_size<=0)continue;
        row->file.size=st.st_size;row->file.modified=st.st_mtime;
        media_describe(row);count++;
    }
    if(closedir(d)&&!err)err=EIO;
    if(err)return -err;
    qsort(out,count,sizeof *out,media_by_path);
    return (int)count;
}

/* Hash the complete NRO when pinning and opening. For large media sample the
 * beginning, middle and end instead of reading gigabytes just to open a file.
 * These stamps detect stale local references, not media authenticity. */
static inline int media_stamp(const char *path,bool nro,IzMediaStamp *stamp) {
    struct stat st,opened;
    int err=media_stat(path,false,&st);if(err)return err;
    if(st.st_size<(nro?128:1))return EINVAL;
    if(nro&&(uint64_t)st.st_size>512ull*1024*1024)return EFBIG;
    FILE *f=fopen(path,"rb");if(!f)return errno;
    if(fstat(fileno(f),&opened)||!S_ISREG(opened.st_mode)||opened.st_size!=st.st_size)err=EIO;
    /* SD descriptors can omit times and inode numbers. Compare like with
     * like, and check the directory entry again after finishing the read. */
    if(!err&&opened.st_ino&&st.st_ino&&opened.st_ino!=st.st_ino)err=EIO;
    const size_t block=32768;
    unsigned char *buf=malloc(block);
    if(!buf)err=ENOMEM;
    IzMediaStamp result={.size=st.st_size,.modified=st.st_mtime};
#if defined(__SWITCH__) || defined(SHA256_HASH_SIZE)
    Sha256Context ctx;sha256ContextCreate(&ctx);
#else
    /* Desktop catalog harness has no libounce. Only compare stamps produced
     * in that same harness; desktop test data is never distributed. */
    uint64_t h=14695981039346656037ull;
#endif
    const bool sample=!nro&&result.size>block*3;
    const uint64_t total=sample?block*3:result.size;
    for(uint64_t k=0;!err&&k<total;k+=block){
        if(sample&&k&&fseeko(f,(off_t)((result.size-block)*(k/block)/2),SEEK_SET)){err=EIO;break;}
        size_t bytes=total-k<block?(size_t)(total-k):block;
        if(fread(buf,1,bytes,f)!=bytes){err=EIO;break;}
        if(nro&&!k&&!iz_nro_header(buf,bytes,result.size)){err=EINVAL;break;}
#if defined(__SWITCH__) || defined(SHA256_HASH_SIZE)
        sha256ContextUpdate(&ctx,buf,bytes);
#else
        h=(h^media_tag(buf,bytes))*1099511628211ull;
#endif
    }
    free(buf);
    struct stat after;
    if(!err&&(fstat(fileno(f),&after)||after.st_size!=opened.st_size||after.st_mtime!=opened.st_mtime||
        lstat(path,&after)||!S_ISREG(after.st_mode)||after.st_size!=st.st_size||
        after.st_mtime!=st.st_mtime||after.st_ino!=st.st_ino))err=EIO;
    if(fclose(f)&&!err)err=EIO;
    if(err)return err;
#if defined(__SWITCH__) || defined(SHA256_HASH_SIZE)
    sha256ContextGetHash(&ctx,result.digest);
#else
    memcpy(result.digest,&h,sizeof h);
#endif
    *stamp=result;return 0;
}
static inline bool media_pair(const IzMedia *m) {
    return m&&media_path(m->path)&&media_allowed(m->path)&&media_handler(m->handler)
        &&strlen(m->path)+strlen(m->handler)+6<=516;
}
static inline int iz_media_bind(IzMedia *m,const char *handler) {
    if(!m||!media_handler(handler)||!media_path(m->path)||!media_allowed(m->path))return EINVAL;
    if(strlen(m->path)+strlen(handler)+6>516)return ENAMETOOLONG;
    IzMediaStamp file,app;
    int err=media_stamp(m->path,false,&file);if(err)return err;
    if(m->file.size&&(m->file.size!=file.size||m->file.modified!=file.modified))return EIO;
    err=media_stamp(handler,true,&app);if(err)return err;
    m->file=file;m->app=app;
    memmove(m->handler,handler,strlen(handler)+1);media_describe(m);return 0;
}
static inline int iz_media_arguments(const IzMedia *m,char *out,size_t cap) {
    if(!out||!cap)return EINVAL;
    out[0]=0;
    if(!media_pair(m))return EINVAL;
    if(strlen(m->path)+strlen(m->handler)+6>cap)return ENAMETOOLONG;
    IzMediaStamp stamp;
    int err=media_stamp(m->path,false,&stamp);if(err)return err;
    if(memcmp(&stamp,&m->file,sizeof stamp))return EIO;
    err=media_stamp(m->handler,true,&stamp);if(err)return err;
    if(memcmp(&stamp,&m->app,sizeof stamp))return EIO;
    int n=snprintf(out,cap,"\"%s\" \"%s\"",m->handler,m->path);
    if(n<0||(size_t)n>=cap){out[0]=0;return ENAMETOOLONG;}
    return 0;
}

typedef struct { uint32_t magic,count;uint64_t check; } IzMediaHead;
#define IZ_MEDIA_MAGIC 0x314d5a49u
/* A failed rename can leave only the previous complete index. Never replace
 * a corrupt index with a blank one on the next attempt to pin a file. */
static inline int iz_media_pins(IzMedia *rows) {
    struct stat st;
    const char *src=IZ_MEDIA_FILE;
    if(lstat(src,&st)){
        if(errno!=ENOENT)return -errno;
        src=IZ_MEDIA_FILE ".bak";
        if(lstat(src,&st))return errno==ENOENT?0:-errno;
    }
    int e=media_stat(src,false,&st);
    if(e)return -e;
    FILE *f=fopen(src,"rb");if(!f)return -errno;
    IzMediaHead head={0};
    bool ok=fread(&head,sizeof head,1,f)==1&&head.magic==IZ_MEDIA_MAGIC&&head.count<=IZ_MEDIA_MAX
        &&fread(rows,sizeof *rows,head.count,f)==head.count&&fgetc(f)==EOF&&!ferror(f)
        &&head.check==media_tag(rows,head.count*sizeof *rows);
    if(fclose(f)||!ok)return -EIO;
    for(unsigned i=0;i<head.count;i++){
        if(!media_pair(rows+i))return -EINVAL;
        media_describe(rows+i);
        for(unsigned j=0;j<i;j++)if(!strcmp(rows[i].id,rows[j].id))return -EINVAL;
    }
    return (int)head.count;
}
static inline int media_store(const IzMedia *rows,unsigned count) {
    if(count>IZ_MEDIA_MAX)return EINVAL;
    struct stat st;
    const char *dirs[]={"sdmc:/iz2s",IZ_MEDIA_CONFIG};
    for(unsigned i=0;i<2;i++){
        if(mkdir(dirs[i],0755)&&errno!=EEXIST)return errno;
        int e=media_stat(dirs[i],true,&st);if(e)return e;
    }
    const char *tmp=IZ_MEDIA_FILE ".tmp",*bak=IZ_MEDIA_FILE ".bak",*dst=IZ_MEDIA_FILE;
    if(unlink(tmp)&&errno!=ENOENT)return errno;
    int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0644);if(fd<0)return errno;
    FILE *f=fdopen(fd,"wb");
    if(!f){int e=errno;close(fd);unlink(tmp);return e;}
    IzMediaHead head={IZ_MEDIA_MAGIC,count,media_tag(rows,count*sizeof *rows)};
    bool ok=fwrite(&head,sizeof head,1,f)==1&&fwrite(rows,sizeof *rows,count,f)==count
        &&!fflush(f)&&!fsync(fd);
    if(fclose(f)||!ok){unlink(tmp);return EIO;}
#ifdef __SWITCH__
    if(fsdevCommitDevice("sdmc")){unlink(tmp);return EIO;}
#endif
    bool old=!lstat(dst,&st);
    if(!old&&errno!=ENOENT){unlink(tmp);return EIO;}
    if(old&&((unlink(bak)&&errno!=ENOENT)||rename(dst,bak))){unlink(tmp);return EIO;}
    if(rename(tmp,dst)){if(old)rename(bak,dst);unlink(tmp);return EIO;}
#ifdef __SWITCH__
    if(fsdevCommitDevice("sdmc"))return EIO;
#endif
    unlink(bak);return 0;
}
static inline int media_change(const char *id,const IzMedia *item) {
    IzMedia *rows=calloc(IZ_MEDIA_MAX,sizeof *rows);if(!rows)return ENOMEM;
    int n=iz_media_pins(rows),err=n<0?-n:0;
    if(!err){
        int i=0;while(i<n&&strcmp(id,rows[i].id))i++;
        if(item){
            if(i==IZ_MEDIA_MAX)err=ENOSPC;
            else if(i<n&&strcmp(rows[i].path,item->path))err=EEXIST;
            else{rows[i]=*item;if(i==n)n++;}
        }else if(i==n)err=ENOENT;
        else{n--;rows[i]=rows[n];}
        if(!err)err=media_store(rows,(unsigned)n);
    }
    free(rows);return err;
}
static inline int iz_media_pin(const IzMedia *item) {
    return media_pair(item)?media_change(item->id,item):EINVAL;
}
static inline int iz_media_unpin(const char *id) {
    return id?media_change(id,NULL):EINVAL;
}
