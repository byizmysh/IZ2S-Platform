#ifndef IZ_CATALOG_THUMBNAILS_H
#define IZ_CATALOG_THUMBNAILS_H

/* The first seven NROs in the default view share seven disposable slots.
 * Validate the entire embedded JPEG, even for same-size FTP replacements.
 * Store only the packed pixels, never a tile, selection, path or token. */
typedef struct { u64 image; u32 length, checksum; } CatalogThumb;
static struct {
    CatalogThumb key;
    MenuCover *cover;
    unsigned slot;
} deferred_thumb;

static void thumb_path(char path[80],unsigned slot){
    snprintf(path,80,IZ_CATALOG_DIR "/thumb-v1-%u.bin",slot);
}
static void thumb_reset(bool purge){
    free(deferred_thumb.cover);
    deferred_thumb.cover=NULL;
    if(!purge)return;
    for(unsigned slot=1;slot<=7;slot++){
        char path[80];thumb_path(path,slot);unlink(path);
    }
    unlink(IZ_CATALOG_DIR "/thumb-v1.tmp");
}

static bool thumb_read(unsigned slot,CatalogThumb key,MenuCover *out){
    char path[80];thumb_path(path,slot);
    struct stat st;
    if(lstat(path,&st)||!S_ISREG(st.st_mode)||(u64)st.st_size!=sizeof key+sizeof *out)return false;
    FILE *f=fopen(path,"rb");
    if(!f)return false;
    CatalogThumb saved;
    bool ok=fread(&saved,1,sizeof saved,f)==sizeof saved&&saved.image==key.image&&
        saved.length==key.length&&fread(out,1,sizeof *out,f)==sizeof *out&&
        out->type==HD_TYPE&&saved.checksum==catalog_checksum(out,sizeof *out);
    return !fclose(f)&&ok;
}

static void thumb_write(unsigned slot,CatalogThumb key,const MenuCover *out){
    if(!shortcuts_enabled||iz_light_mode()||atomic_load(&catalog_dirty)||
       !catalog_cache_dir("sdmc:/iz2s")||!catalog_cache_dir(IZ_CATALOG_DIR))return;
    char path[80];thumb_path(path,slot);
    const char *tmp=IZ_CATALOG_DIR "/thumb-v1.tmp";
    if(unlink(tmp)&&errno!=ENOENT)return;
    FILE *f=fopen(tmp,"wb");
    if(!f)return;
    key.checksum=catalog_checksum(out,sizeof *out);
    bool ok=fwrite(&key,1,sizeof key,f)==sizeof key&&fwrite(out,1,sizeof *out,f)==sizeof *out;
    if(fclose(f))ok=false;
    if(ok&&!rename(tmp,path))return;
    if(ok&&errno==EEXIST&&!unlink(path)&&!rename(tmp,path))return;
    unlink(tmp);
}

/* The selected icon may have been decoded before the menu was displayed.
 * Even the first cache lookup waits until the real menu is visible. */
static void thumb_flush(void){
    if(!deferred_thumb.cover)return;
    if(!iz_light_mode()&&!atomic_load(&catalog_dirty)){
        MenuCover *scratch=malloc(sizeof *scratch);
        if(scratch&&!thumb_read(deferred_thumb.slot,deferred_thumb.key,scratch))
            thumb_write(deferred_thumb.slot,deferred_thumb.key,deferred_thumb.cover);
        free(scratch);
    }
    thumb_reset(false);
}
static void thumb_store(unsigned slot,CatalogThumb key,const MenuCover *out){
    if(shortcuts_enabled){thumb_write(slot,key,out);return;}
    if(deferred_thumb.cover)return;
    deferred_thumb.cover=malloc(sizeof *out);
    if(!deferred_thumb.cover)return;
    *deferred_thumb.cover=*out;
    deferred_thumb.key=key;
    deferred_thumb.slot=slot;
}
#endif
