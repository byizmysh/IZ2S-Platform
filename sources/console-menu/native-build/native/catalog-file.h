#ifndef IZ2_CATALOG_FILE_H
#define IZ2_CATALOG_FILE_H

/* Catalog metadata needs bytes and a size, never timestamps. Keep launch,
 * FTP and artwork on their existing paths. Only documented filesystem APIs
 * are used on console; the host implementation preserves stdio testability. */
typedef struct {
#ifdef __SWITCH2__
    FsFile handle;
#else
    FILE *handle;
#endif
    u64 bytes;
} IzCatalogFile;

#ifdef __SWITCH2__
static FsFileSystem *catalog_fs(const char *path){
    return !strncmp(path,"sdmc:/",6)?fsdevGetDeviceFileSystem("sdmc"):NULL;
}
#endif

static bool catalog_regular(const char *path){
#ifdef __SWITCH2__
    FsFileSystem *fs=catalog_fs(path);FsDirEntryType type;
    return fs&&!R_FAILED(fsFsGetEntryType(fs,path+5,&type))&&type==FsDirEntryType_File;
#else
    struct stat st;return !lstat(path,&st)&&S_ISREG(st.st_mode);
#endif
}

static bool catalog_close(IzCatalogFile *file){
#ifdef __SWITCH2__
    fsFileClose(&file->handle);return true;
#else
    return !fclose(file->handle);
#endif
}

static bool catalog_open(IzCatalogFile *file,const char *path){
    memset(file,0,sizeof *file);
#ifdef __SWITCH2__
    FsFileSystem *fs=catalog_fs(path);s64 bytes=0;
    if(!fs||R_FAILED(fsFsOpenFile(fs,path+5,FsOpenMode_Read,&file->handle)))return false;
    if(R_FAILED(fsFileGetSize(&file->handle,&bytes))||bytes<0){catalog_close(file);return false;}
    file->bytes=(u64)bytes;
#else
    struct stat st;file->handle=fopen(path,"rb");if(!file->handle)return false;
    if(fstat(fileno(file->handle),&st)||!S_ISREG(st.st_mode)||st.st_size<0){catalog_close(file);return false;}
    file->bytes=(u64)st.st_size;
#endif
    return true;
}

static size_t catalog_read(IzCatalogFile *file,u64 offset,void *out,size_t bytes){
    if(offset>file->bytes||bytes>file->bytes-offset||offset>INT64_MAX)return 0;
#ifdef __SWITCH2__
    u64 got=0;Result rc=fsFileRead(&file->handle,(s64)offset,out,bytes,FsReadOption_None,&got);
    if(R_VALUE(rc)!=0xd401)return R_FAILED(rc)||got>bytes?0:(size_t)got;
    /* Preserve fsdev's supported-memory fallback, including short reads.
     * Unlike fsdev, this reader is bounded to catalog metadata, never GPU data. */
    u8 scratch[4096];size_t done=0;
    while(done<bytes){
        size_t chunk=bytes-done;if(chunk>sizeof scratch)chunk=sizeof scratch;
        got=0;rc=fsFileRead(&file->handle,(s64)(offset+done),scratch,chunk,FsReadOption_None,&got);
        if(R_FAILED(rc)||got>chunk)return done;
        memcpy((u8*)out+done,scratch,(size_t)got);done+=(size_t)got;
        if(got<chunk)break;
    }
    return done;
#else
    if(offset>LONG_MAX||((offset||ftell(file->handle)!=0)&&fseek(file->handle,(long)offset,SEEK_SET)))return 0;
    const size_t got=fread(out,1,bytes,file->handle);
    return ferror(file->handle)?0:got;
#endif
}
#endif
