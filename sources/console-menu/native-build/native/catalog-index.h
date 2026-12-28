#ifndef IZ_CATALOG_INDEX_H
#define IZ_CATALOG_INDEX_H

/* A disposable display-only index. Directory entries, names of files, IDs,
 * launch arguments and validated NRO headers always come from the live scan.
 * No index I/O during paging or on the thread reporting FTP changes. */
#define IZ_CATALOG_DIR "sdmc:/iz2s/cache"
#define IZ_CATALOG_FILE IZ_CATALOG_DIR "/catalog-v1.bin"

typedef struct {
    u64 path, size, stamp;
    u32 header, reserved;
    char title[64], author[64], version[16];
} CatalogLabel;
typedef struct { u32 magic, stride, count, checksum; } CatalogIndexHeader;
typedef struct { CatalogLabel *rows; u32 count, capacity; } CatalogLabels;
static CatalogLabels catalog_previous, catalog_next;
static bool catalog_index_changed, catalog_index_failed;
static atomic_uint catalog_invalidations;
static unsigned catalog_stale;

static u32 catalog_checksum(const void *data,size_t length){
    const u8 *p=data;
    u32 hash=2166136261u;
    for(size_t i=0;i<length;i++)hash=(hash^p[i])*16777619u;
    return hash;
}

static u64 catalog_path_key(const char *path){
    u64 hash=14695981039346656037ull;
    for(const unsigned char *s=(const void *)path;*s;s++)hash=(hash^*s)*1099511628211ull;
    return hash;
}

/* FAT timestamps are coarse. Even an in-place replacement of identical size
 * in the same second must refresh after a notification. Collisions only add
 * work. Fold ASCII case because FTP can spell the same SD path differently. */
static unsigned catalog_bucket(const char *path){
    unsigned hash=0;
    for(const unsigned char *p=(const void *)path;*p;p++)
        hash=hash*33u+(*p|32u);
    return 1u<<((hash^(hash>>8))&31u);
}
static void catalog_mark_changed(const char *path,bool directory){
    atomic_fetch_or_explicit(&catalog_invalidations,directory?~0u:catalog_bucket(path),memory_order_release);
}

static u64 catalog_stamp(const Program *p){
#if defined(__SWITCH2__) && !defined(__linux__)
    FsFileSystem *fs=catalog_fs(p->path);
    FsTimeStampRaw time={0};
    if(!fs||R_FAILED(fsFsGetFileTimeStampRaw(fs,p->path+5,&time))||!time.is_valid)return 0;
    return time.modified;
#else
    struct stat st;
    if(lstat(p->path,&st)||!S_ISREG(st.st_mode)||(u64)st.st_size!=p->bytes||st.st_mtime<=0)return 0;
#ifdef __linux__
    return (u64)st.st_mtime*1000000000ull+(u64)st.st_mtim.tv_nsec;
#else
    return (u64)st.st_mtime;
#endif
#endif
}

static int catalog_label_order(const void *left,const void *right){
    const CatalogLabel *a=left,*b=right;
    return (a->path>b->path)-(a->path<b->path);
}

static void catalog_labels_free(CatalogLabels *list){
    free(list->rows);
    *list=(CatalogLabels){0};
}
static void catalog_index_reset(void){
    catalog_labels_free(&catalog_previous);
    catalog_labels_free(&catalog_next);
    catalog_index_changed=catalog_index_failed=false;
}

static void catalog_index_begin(void){
    catalog_index_reset();
    if(!IZ_LABEL_INDEX||iz_light_mode()){catalog_index_failed=true;return;}
    catalog_stale=atomic_exchange_explicit(&catalog_invalidations,0,memory_order_acq_rel);
    struct stat st;
    if(lstat(IZ_CATALOG_FILE,&st)||!S_ISREG(st.st_mode))return;
    FILE *f=fopen(IZ_CATALOG_FILE,"rb");
    if(!f)return;
    CatalogIndexHeader h;
    CatalogLabel *rows=NULL;
    bool ok=fread(&h,1,sizeof h,f)==sizeof h&&h.magic==0x31435a49u&&
        h.stride==sizeof *rows&&h.count&&h.count<=MAX_PROGRAMS&&
        (u64)st.st_size==sizeof h+h.count*sizeof *rows;
    if(ok){
        rows=malloc(h.count*sizeof *rows);
        ok=rows&&fread(rows,sizeof *rows,h.count,f)==h.count&&
            catalog_checksum(rows,h.count*sizeof *rows)==h.checksum;
    }
    if(fclose(f))ok=false;
    for(u32 i=0;ok&&i<h.count;i++){
        const CatalogLabel *r=&rows[i];
        ok=(!i||rows[i-1].path<r->path)&&r->stamp&&!r->reserved&&
           r->title[0]&&memchr(r->title,0,sizeof r->title)&&
           memchr(r->author,0,sizeof r->author)&&memchr(r->version,0,sizeof r->version);
    }
    if(ok)catalog_previous=(CatalogLabels){rows,h.count,h.count};
    else free(rows);
}

static CatalogLabel catalog_label_key(const Program *p){
    if(catalog_index_failed)return (CatalogLabel){0};
    return (CatalogLabel){.path=catalog_path_key(p->path),.size=p->bytes,
        .stamp=catalog_stamp(p),.header=catalog_checksum(p->header,sizeof p->header)};
}

static bool catalog_label_reuse(Program *p,const CatalogLabel *key){
    if(!key->stamp||!catalog_previous.count||(catalog_stale&catalog_bucket(p->path)))return false;
    const CatalogLabel *r=bsearch(key,catalog_previous.rows,catalog_previous.count,
                                  sizeof *r,catalog_label_order);
    if(!r||r->stamp!=key->stamp||r->size!=key->size||r->header!=key->header)return false;
    memcpy(p->app.name,r->title,sizeof r->title);
    memcpy(p->author,r->author,sizeof r->author);
    memcpy(p->version,r->version,sizeof r->version);
    return true;
}

static void catalog_label_record(const Program *p,CatalogLabel *key){
    if(!key->stamp||!p->app.name[0]||catalog_index_failed||catalog_next.count>=MAX_PROGRAMS)return;
    if(catalog_next.count==catalog_next.capacity){
        u32 n=catalog_next.capacity?catalog_next.capacity*2:16;
        if(n>MAX_PROGRAMS)n=MAX_PROGRAMS;
        CatalogLabel *rows=realloc(catalog_next.rows,n*sizeof *rows);
        if(!rows){catalog_index_failed=true;return;}
        catalog_next.rows=rows;
        catalog_next.capacity=n;
    }
    memcpy(key->title,p->app.name,sizeof key->title);
    memcpy(key->author,p->author,sizeof key->author);
    memcpy(key->version,p->version,sizeof key->version);
    catalog_next.rows[catalog_next.count++]=*key;
}

static void catalog_index_end(bool complete){
    if(complete&&!catalog_index_failed){
        if(catalog_next.count>1)
            qsort(catalog_next.rows,catalog_next.count,sizeof(CatalogLabel),catalog_label_order);
        catalog_index_changed=catalog_next.count!=catalog_previous.count||
            (catalog_next.count&&memcmp(catalog_next.rows,catalog_previous.rows,
                                        catalog_next.count*sizeof(CatalogLabel)));
    }
    catalog_labels_free(&catalog_previous);
    if(!catalog_index_changed)catalog_labels_free(&catalog_next);
}

static bool catalog_cache_dir(const char *path){
    struct stat st;
    if(!lstat(path,&st))return S_ISDIR(st.st_mode);
    return errno==ENOENT&&!mkdir(path,0755);
}

static void catalog_index_write(void){
    if(!catalog_cache_dir("sdmc:/iz2s")||!catalog_cache_dir(IZ_CATALOG_DIR))return;
    if(!catalog_next.count){unlink(IZ_CATALOG_FILE);return;}
    const CatalogIndexHeader h={0x31435a49u,sizeof(CatalogLabel),catalog_next.count,
        catalog_checksum(catalog_next.rows,catalog_next.count*sizeof(CatalogLabel))};
    const char *tmp=IZ_CATALOG_FILE ".tmp";
    if(unlink(tmp)&&errno!=ENOENT)return;
    FILE *f=fopen(tmp,"wb");
    if(!f)return;
    bool ok=fwrite(&h,1,sizeof h,f)==sizeof h&&
        fwrite(catalog_next.rows,h.stride,h.count,f)==h.count&&!fflush(f);
    if(fclose(f))ok=false;
    if(ok&&rename(tmp,IZ_CATALOG_FILE)==0)return;
    /* FAT may reject replacing an existing entry. A power loss between
     * unlink and rename merely drops this derived, fully rebuildable file. */
    if(ok&&errno==EEXIST&&!unlink(IZ_CATALOG_FILE)&&!rename(tmp,IZ_CATALOG_FILE))return;
    unlink(tmp);
}

static void catalog_index_flush(void){
    if(!catalog_index_changed)return;
    if(!atomic_load_explicit(&catalog_dirty,memory_order_acquire))catalog_index_write();
    catalog_index_reset();
}
#endif
