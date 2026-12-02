#ifndef CATALOG_SWITCH_TEST_H
#define CATALOG_SWITCH_TEST_H
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
typedef uint8_t u8;typedef uint32_t u32;typedef uint64_t u64;typedef int64_t s64;
typedef uint32_t Result;
typedef struct {int fd;} FsFile;
typedef struct {int mounted;} FsFileSystem;
typedef enum {FsDirEntryType_Dir,FsDirEntryType_File} FsDirEntryType;
enum {FsOpenMode_Read=1,FsReadOption_None=0};
#define R_FAILED(rc) ((rc)!=0)
#define R_VALUE(rc) ((rc)&0x3fffffu)
static unsigned sdk_calls,sdk_fail_at,sdk_live,sdk_opens,sdk_sizes,sdk_reads,sdk_types,sdk_closes;
static unsigned sdk_memory_once,sdk_memory_always,sdk_short,sdk_oversized,sdk_missing;
static u64 sdk_bytes;
static bool sdk_fail(void){return ++sdk_calls==sdk_fail_at;}
static FsFileSystem *fsdevGetDeviceFileSystem(const char *name){static FsFileSystem fs={1};assert(!strcmp(name,"sdmc"));return sdk_missing?NULL:&fs;}
static void sdk_path(char out[1024],const char *path){assert(path[0]=='/'&&strlen(path)<512);snprintf(out,1024,"sdmc:%s",path);}
static Result fsFsGetEntryType(FsFileSystem *fs,const char *path,FsDirEntryType *type){
 assert(fs);sdk_types++;if(sdk_fail())return 7;char name[1024];sdk_path(name,path);struct stat st;
 if(lstat(name,&st)||(!S_ISREG(st.st_mode)&&!S_ISDIR(st.st_mode)))return 7;
 *type=S_ISDIR(st.st_mode)?FsDirEntryType_Dir:FsDirEntryType_File;return 0;
}
static Result fsFsOpenFile(FsFileSystem *fs,const char *path,u32 mode,FsFile *file){
 assert(fs&&mode==FsOpenMode_Read);sdk_opens++;if(sdk_fail())return 7;
 char name[1024];sdk_path(name,path);file->fd=open(name,O_RDONLY|O_NOFOLLOW);if(file->fd<0)return 7;
 struct stat st;if(fstat(file->fd,&st)||!S_ISREG(st.st_mode)){close(file->fd);return 7;}sdk_live++;return 0;
}
static Result fsFileGetSize(FsFile *file,s64 *bytes){
 sdk_sizes++;if(sdk_fail())return 7;struct stat st;if(fstat(file->fd,&st))return 7;*bytes=st.st_size;return 0;
}
static Result fsFileRead(FsFile *file,s64 offset,void *out,u64 bytes,u32 option,u64 *got){
 assert(offset>=0&&bytes<=0x3070&&option==FsReadOption_None);sdk_reads++;sdk_bytes+=bytes;*got=0;
 if(sdk_fail())return 7;
 if(sdk_memory_always||sdk_memory_once){sdk_memory_once=0;return 0xd401;}
 size_t wanted=sdk_short&&bytes>17?17:bytes;ssize_t n=pread(file->fd,out,wanted,offset);if(n<0)return 7;
 *got=sdk_oversized?bytes+1:(u64)n;return 0;
}
static void fsFileClose(FsFile *file){assert(sdk_live&&file->fd>=0);assert(!close(file->fd));file->fd=-1;sdk_live--;sdk_closes++;}
static Result fsdevCommitDevice(const char *name){(void)name;return 0;}
#endif
