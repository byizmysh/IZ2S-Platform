/* Real SDK loader and image, ordinary non-executable buffers. The synthetic
 * destinations are metadata only. Never jump to an image in this test. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "loader.h"
#include "split-engine-prepare.h"

/* This test uses only the SDK callback path. */
u32 iz_self_process_id(u64 *v) { abort(); }
u32 iz_self_info(u64 *v, u32 k) { abort(); }
u32 iz_self_query(IzAddressRegion *r, u64 at) { abort(); }

#define PATH IZ_SD_ROOT "/split-runtime.izdata"
static _Alignas(4096) u8 code[32u<<20], data[8u<<20], scratch[65536];
static unsigned remaining, owners, allocations, commits;
static u32 reserve(u64 size,u64 *rw,u64 *rx,void **owner) {
    assert(!owners && size<=sizeof code);
    *rw=(uintptr_t)code;
    *rx=remaining ? (1ull<<36) : (uintptr_t)code;
    if (remaining) remaining--;
    *owner=code;
    owners++;
    return 0;
}
static u32 publish(void *owner) {
    assert(owner==code && owners && allocations);
    commits++;
    return 0;
}
static u32 release(void *owner) {
    assert(owners && owner==code);
    owners--;
    return 0;
}
static u64 alloc_data(u64 out,u64 align,u64 bytes,u64 d,u64 e,u64 f,u64 g,u64 h) {
    assert(!allocations && bytes <= sizeof data && align==4096);
    *(u64*)(uintptr_t)out=(uintptr_t)data;
    allocations++;
    return 0;
}
static u64 free_data(u64 ptr,u64 b,u64 c,u64 d,u64 e,u64 f,u64 g,u64 h) {
    assert(allocations && ptr==(uintptr_t)data);
    allocations--;
    return 0;
}
static void one(IzFs *fs, unsigned misses, bool cancel, bool corrupt) {
    IzSplitPreparation prep={0};
    IzImage image={0};
    remaining=misses;
    commits=0;
    u32 result=0;
    bool done=false;
    for(unsigned ticks=0; ticks<2048; ++ticks) {
        result=split_prepare_image(&prep,fs,&image,PATH,prep.open?12:48,&done);
        if(result||done||cancel) break;
        if(!prep.open) assert(!allocations && !owners && !image.file);
    }
    if(corrupt) assert(result && result!=IZ_SPLIT_OUT_OF_REACH && prep.attempts==1 && !commits);
    else if(cancel) assert(!result && !done && !commits);
    else if(misses>=IZ_SPLIT_PLACEMENTS)
        assert(result==IZ_SPLIT_OUT_OF_REACH && prep.attempts==IZ_SPLIT_PLACEMENTS && !commits);
    else assert(!result && done && prep.attempts==misses+1 && commits==1 && image.ready);
    if(prep.open) {
        u32 closed=0;
        assert(!iz_image_close_begin(&image,0));
        while(!closed) assert(!iz_image_step(&image,12,&closed));
    }
    assert(!owners && !allocations && !fs->c->poisoned && !image.file);
}
int main(int argc,char **argv) {
    assert(argc==2);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));
    long n=ftell(f);assert(n>0 && n < sizeof code);
    rewind(f);
    IzRamFile *row=calloc(1,sizeof *row+n);assert(row);
    *row=(IzRamFile){.path=PATH,.address=(uintptr_t)(row+1),.bytes=n};
    assert(fread(row+1,1,n,f)==(size_t)n);
    fclose(f);
    IzContext ctx={.ram_only=1,.ram_files=(uintptr_t)row,.ram_base=(uintptr_t)row,
        .ram_file_count=1,.ram_bytes=n+sizeof *row,.platform_reserve=reserve,
        .platform_publish=publish,.platform_unmap=release};
    ctx.functions[F_ALLOCATE]=(uintptr_t)alloc_data;
    ctx.functions[F_FREE]=(uintptr_t)free_data;
    IzFs fs={.c=&ctx,.buffer=scratch};
    one(&fs,0,false,false);
    one(&fs,3,false,false);
    one(&fs,1,true,false);
    one(&fs,0,true,false);
    one(&fs,IZ_SPLIT_PLACEMENTS,false,false);
    one(&fs,0,false,false);
    ((u8*)(row+1))[n-1]^=1;
    one(&fs,0,false,true);
    free(row);
    puts("PASS: SDK placement, repeated E606, exhaustion, cancellation, re-entry and damaged image");
}
