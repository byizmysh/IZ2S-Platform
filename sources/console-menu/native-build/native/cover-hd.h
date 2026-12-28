#pragma once
/* Private display format. One 4x4 block uses two RGB 6:7:7 endpoints and
 * sixteen 2-bit weights. The last 4096 bytes hold the extra endpoint bits.
 * 4096 * 9 == 96 * 96 * 4. No change to tile stride or the external ABI. */
enum { HD_EDGE=256, HD_BYTES=256*256*4, HD_TYPE=0x32444849u, HD_META=25639 };
_Static_assert(BRERUN_ICON_BYTES==4096*9,"thumbnail capacity");
_Static_assert((HD_META+2)*4<=106496,"keep title high plane intact");
typedef struct { uint32_t data[9216], type, tint; } MenuCover;
#include "catalog-thumbnails.h"
static inline uint32_t hd_rgb(const uint8_t *p){
    return (p[0]>>2)|((p[1]>>1)<<6)|((p[2]>>1)<<13);
}
static inline int hd_metric(const uint8_t *a,const uint8_t *b,const uint8_t *c){
    return 2*(a[0]-b[0])*(c[0]-b[0])+3*(a[1]-b[1])*(c[1]-b[1])+(a[2]-b[2])*(c[2]-b[2]);
}
static bool hd_pack(MenuCover *out,const uint8_t *rgba){
    uint8_t *extra=(uint8_t*)(out->data+8192);
    for(unsigned k=0;k<4096;k++){
        const uint8_t *p=rgba+((k>>6)*HD_EDGE+(k&63))*16;
        const uint8_t *a=p,*b=p;
        int far=0;
        for(int i=0;i<16;i++){
            const uint8_t *s=p+(i>>2)*1024+(i&3)*4;
            if(s[3]!=255)return false;
            int d=hd_metric(s,p,s);
            if(d>far){far=d;a=s;}
        }
        far=0;
        for(int i=0;i<16;i++){
            const uint8_t *s=p+(i>>2)*1024+(i&3)*4;
            int d=hd_metric(s,a,s);
            if(d>far){far=d;b=s;}
        }
        uint32_t lo=hd_rgb(a),hi=hd_rgb(b),bits=0;
        if(far && lo!=hi)for(int i=0;i<16;i++){
            const uint8_t *s=p+(i>>2)*1024+(i&3)*4;
            int t=6*hd_metric(s,a,b);
            unsigned weight=(t>far)+(t>3*far)+(t>5*far);
            bits|=weight<<(2*i);
        }
        out->data[2*k]=(lo&65535u)|(hi<<16);
        out->data[2*k+1]=bits;
        extra[k]=(lo>>16)|((hi>>16)<<4);
    }
    memcpy(&out->tint,rgba+4*(54*256+68),4);
    out->type=HD_TYPE;
    return true;
}

// Sample the centered square used by BreRun when creating the shortcut.
// Keep the existing 36 KiB tile budget even for a 512px image.
static bool hd_square(MenuCover *out,const uint8_t *src,unsigned stride,unsigned side){
    if(side==HD_EDGE&&stride==side)return hd_pack(out,src);
    uint8_t *scaled=malloc(HD_BYTES);
    if(!scaled)return false;
    for(unsigned y=0;y<HD_EDGE;y++)for(unsigned x=0;x<HD_EDGE;x++){
        unsigned x0=x*side,x1=x0+side,y0=y*side,y1=y0+side;
        unsigned sum[3]={0};
        for(unsigned j=y0/256;j<(y1+255)/256;j++){
            unsigned dy=(y1<(j+1)*256?y1:(j+1)*256)-(y0>j*256?y0:j*256);
            for(unsigned i=x0/256;i<(x1+255)/256;i++){
                unsigned dx=(x1<(i+1)*256?x1:(i+1)*256)-(x0>i*256?x0:i*256);
                for(unsigned c=0;c<3;c++)sum[c]+=src[4*(j*stride+i)+c]*dx*dy;
            }
        }
        for(unsigned c=0;c<3;c++)scaled[4*(256*y+x)+c]=(sum[c]+side*side/2)/(side*side);
        scaled[4*(256*y+x)+3]=255;
    }
    bool ok=hd_pack(out,scaled);
    free(scaled);
    return ok;
}

/* Same bounded JPEG decoder linked by installed_artwork. Read the ASET once. */
extern unsigned char *stbi_load_from_memory(const unsigned char *,int,int *,int *,int *,int);
extern void stbi_image_free(void *);
static bool hd_nro(FILE *f,uint64_t length,MenuCover *out,unsigned slot){
    uint8_t h[32],asset[24];
    if(fread(h,1,sizeof h,f)!=sizeof h||memcmp(h+16,"NRO0",4))return false;
    uint64_t base=read_le(h+24,4);
    if(base<32||base>INT32_MAX||base>length||length-base<sizeof asset||
       fseek(f,(long)base,SEEK_SET)||fread(asset,1,sizeof asset,f)!=sizeof asset||
       memcmp(asset,"ASET",4)||read_le(asset+4,4))return false;
    uint64_t off=read_le(asset+8,8),n=read_le(asset+16,8);
    if(off<56||off>length-base||base+off>INT32_MAX||!n||n>262144||n>length-base-off||
       fseek(f,(long)(base+off),SEEK_SET))return false;
    uint8_t *src=malloc((size_t)n);
    if(!src)return false;
    int w=0,hgt=0;
    if(fread(src,1,n,f)!=n){free(src);return false;}
    CatalogThumb key={.image=14695981039346656037ull,.length=(u32)n};
    const bool cache=IZ_LABEL_INDEX&&slot&&slot<=7&&!iz_light_mode();
    if(cache){
        for(size_t i=0;i<n;i++)key.image=(key.image^src[i])*1099511628211ull;
        if(shortcuts_enabled&&thumb_read(slot,key,out)){free(src);return true;}
    }
    uint8_t *pixels=stbi_load_from_memory(src,(int)n,&w,&hgt,NULL,4);
    free(src);
    bool ok=pixels&&w==hgt&&w>=128&&w<=1024&&hd_square(out,pixels,w,w);
    stbi_image_free(pixels);
    if(ok&&cache)thumb_store(slot,key,out);
    return ok;
}

/* The public shortcut remains the authority. Match the optional local cache
 * using both title ID and every pixel of the published 96px export. */
static const char *const cover_dirs[]={
 "sdmc:/switch/nx2-brerun/.library-cache","sdmc:/iz2s/modules/nx2-brerun/.library-cache"
};
typedef struct { uint64_t id,key; } CoverRef;
// BreRun v6..v9 use the same 784-byte record, including the title ID at
// byte 648 and artwork key at 672. Never guess the layout of a new version.
enum { HD_RECORDS=4096, HD_RECORD_SIZE=784, HD_DIRS=sizeof cover_dirs/sizeof *cover_dirs };
typedef struct { bool tried; unsigned count; CoverRef *items; } CoverIndex;
static CoverIndex hd_index[HD_DIRS];
static bool hd_cache_path(const char *path){
    for(unsigned i=0;i<HD_DIRS;i++){
        size_t n=strlen(cover_dirs[i]);
        if(!strncasecmp(path,cover_dirs[i],n)&&(!path[n]||path[n]=='/'))return true;
    }
    return false;
}
static void hd_index_reset(void){
    for(unsigned dir=0;dir<HD_DIRS;dir++)free(hd_index[dir].items);
    memset(hd_index,0,sizeof hd_index);
}
static void hd_index_open(unsigned dir){
    CoverIndex *index=&hd_index[dir];
    index->tried=true;
    if(!brerun_directory(cover_dirs[dir]))return;
    uint64_t newest=0;
    for(int file=0;file<2;file++){
        char path[128];
        snprintf(path,sizeof path,"%s/index.%d",cover_dirs[dir],file);
        if(!brerun_regular(path,24,24+HD_RECORDS*HD_RECORD_SIZE))continue;
        FILE *f=fopen(path,"rb");
        if(!f)continue;
        uint8_t head[24];
        if(fread(head,1,24,f)!=24||memcmp(head,"BRERIDX",7)||head[7]<'6'||head[7]>'9'){fclose(f);continue;}
        uint64_t gen=read_le(head+8,8),n=read_le(head+16,8);
        if(gen<=newest||n>HD_RECORDS){fclose(f);continue;}
        CoverRef *items=n?malloc(n*sizeof *items):NULL;
        bool ok=!n||items!=NULL;
        uint8_t row[HD_RECORD_SIZE];
        for(unsigned j=0;ok&&j<n;j++){
            ok=fread(row,1,sizeof row,f)==sizeof row;
            if(ok)items[j]=(CoverRef){read_le(row+648,8),read_le(row+672,8)};
        }
        ok=ok&&fgetc(f)==EOF&&!ferror(f);
        if(!fclose(f)&&ok){
            newest=gen;
            free(index->items);index->items=items;index->count=(unsigned)n;
        }else free(items);
    }
}
static bool hd_game_file(const char *dir,uint64_t key,MenuCover *out){
    char path[144];
    snprintf(path,sizeof path,"%s/%016llx.rgba",dir,(unsigned long long)key);
    if(!brerun_regular(path,24+4*97*97,24+4*512*512))return false;
    FILE *f=fopen(path,"rb");
    if(!f)return false;
    uint8_t head[24];
    if(fread(head,1,24,f)!=24||memcmp(head,"BRERART1",8)||read_le(head+8,8)!=key){fclose(f);return false;}
    unsigned w=read_le(head+16,4),h=read_le(head+20,4),side=w<h?w:h;
    if(side<=96||w>512||h>512){fclose(f);return false;}
    size_t bytes=4*w*h;
    uint8_t *rgba=malloc(bytes);
    bool ok=rgba&&fread(rgba,1,bytes,f)==bytes&&fgetc(f)==EOF&&!ferror(f);
    if(fclose(f)||!ok){free(rgba);return false;}
    const uint8_t *center=rgba+4*(((h-side)/2)*w+(w-side)/2);
    // Exact pixel correspondence, including duplicate title IDs. A stale
    // or transparent cover must leave every byte of the fallback intact.
    for(unsigned y=0;ok&&y<96;y++)for(unsigned x=0;x<96;x++){
        if(memcmp(out->data+96*y+x,center+4*((y*side/96)*w+x*side/96),4)){ok=false;break;}
    }
    for(unsigned y=0;ok&&y<side;y++)for(unsigned x=0;x<side;x++){
        if(center[4*(y*w+x)+3]!=255){ok=false;break;}
    }
    if(ok)ok=hd_square(out,center,w,side);
    free(rgba);
    return ok;
}
static bool hd_game(const BrerunCard *card,MenuCover *out){
    uint64_t tid=strtoull(card->title_id,NULL,16);
    for(unsigned dir=0;dir<HD_DIRS;dir++){
        CoverIndex *index=&hd_index[dir];
        if(!index->tried)hd_index_open(dir);
        unsigned attempts=0;
        for(unsigned i=0;i<index->count&&attempts<4;i++){
            CoverRef ref=index->items[i];
            if(ref.id!=tid||!ref.key)continue;
            attempts++;
            if(hd_game_file(cover_dirs[dir],ref.key,out))return true;
        }
    }
    return false;
}
