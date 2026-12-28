/* The same trusted DejaVu face used by Platform catalog-assets.py.
 * Only the embedded face is loaded. App names are bounded UTF-8 text. */
#include "font.h"
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../deps/plutovg/plutovg-stb-truetype.h"
static unsigned char *font_bytes;
static stbtt_fontinfo face;
uint32_t iz_ounce_font_open(const char*path){
 if(font_bytes)return 0xe890;
 FILE*f=fopen(path,"rb");if(!f)return 0xe891;
 if(fseek(f,0,SEEK_END)){fclose(f);return 0xe891;}long size=ftell(f);
 if(size<1024||size>2*1024*1024||fseek(f,0,SEEK_SET)){fclose(f);return 0xe891;}
 unsigned char*data=malloc((size_t)size);if(!data){fclose(f);return 0xe891;}
 size_t got=fread(data,1,size,f);int closed=fclose(f);
 if(got!=(size_t)size||closed||!stbtt_InitFont(&face,data,0)){free(data);return 0xe891;}
 font_bytes=data;return 0;
}
void iz_ounce_font_close(void){free(font_bytes);font_bytes=NULL;memset(&face,0,sizeof face);}
static unsigned next_bounded(const unsigned char*s,unsigned *at,unsigned limit){
 unsigned i=*at,a=s[i++];if(a<128){*at=i;return a;}
 unsigned n=a>=0xc2&&a<=0xdf?1:a>=0xe0&&a<=0xef?2:a>=0xf0&&a<=0xf4?3:0;
 unsigned v=a&((1u<<(6-n))-1u);
 if(!n){*at=i;return 0xfffd;}
 for(unsigned k=0;k<n;k++){if(i>=limit||!s[i]||(s[i]&0xc0)!=0x80){*at=*at+1;return 0xfffd;}v=(v<<6)|(s[i++]&63);}
 *at=i;if((n==1&&v<128)||(n==2&&v<2048)||(n==3&&v<65536)||v>0x10ffff||(v>=0xd800&&v<=0xdfff))return 0xfffd;return v;
}
static unsigned next(const unsigned char*s,unsigned *at){return next_bounded(s,at,64);}
static void render(uint8_t*tile,unsigned stride,unsigned rows,const char*name,float size,uint32_t dims[2]){
 unsigned text[64],count=0,at=0;
 while(at<64&&name[at]&&count<63)text[count++]=next((const unsigned char*)name,&at);
 float scale=stbtt_ScaleForMappingEmToPixels(&face,size),pen=0,limit=stride-4.0f;
 int min_y=0,max_y=0,width=0;unsigned used=0;
 for(unsigned i=0;i<count;i++){
  int advance,lsb,x0,y0,x1,y1;stbtt_GetCodepointHMetrics(&face,text[i],&advance,&lsb);
  stbtt_GetCodepointBitmapBox(&face,text[i],scale,scale,&x0,&y0,&x1,&y1);
  if(pen+x1>limit){text[i]=0x2026;count=i+1;stbtt_GetCodepointHMetrics(&face,text[i],&advance,&lsb);stbtt_GetCodepointBitmapBox(&face,text[i],scale,scale,&x0,&y0,&x1,&y1);if(pen+x1>limit)break;}
  if(y0<min_y)min_y=y0;if(y1>max_y)max_y=y1;
  int right=(int)ceilf(pen)+x1;if(right>width)width=right;
  pen+=advance*scale;used++;
 }
 memset(tile,0,(size_t)stride*rows);pen=0;unsigned char glyph[4096];
 for(unsigned i=0;i<used;i++){
  int advance,lsb,x0,y0,x1,y1;stbtt_GetCodepointHMetrics(&face,text[i],&advance,&lsb);stbtt_GetCodepointBitmapBox(&face,text[i],scale,scale,&x0,&y0,&x1,&y1);
  int w=x1-x0,h=y1-y0;if(w>0&&h>0&&w<=64&&h<=64){
   stbtt_MakeCodepointBitmap(&face,glyph,w,h,w,scale,scale,text[i]);
   for(int y=0;y<h;y++)for(int x=0;x<w;x++){int dx=(int)floorf(pen)+x0+x,dy=y0-min_y+y;if(dx>=0&&(unsigned)dx<stride&&dy>=0&&(unsigned)dy<rows){unsigned char*p=tile+dy*stride+dx;if(glyph[y*w+x]>*p)*p=glyph[y*w+x];}}
  }pen+=advance*scale;
 }
 dims[0]=(uint32_t)(width>0?width:1);dims[1]=(uint32_t)(max_y-min_y>0?max_y-min_y:1);
 if(dims[0]>stride)dims[0]=stride;if(dims[1]>rows)dims[1]=rows;
}
static float title_measure(const unsigned *text,unsigned count,float scale,float limit,unsigned *fitted){
 float width=0;
 unsigned i=0;
 for(;i<count;i++){
  int advance,lsb;
  stbtt_GetCodepointHMetrics(&face,text[i],&advance,&lsb);
  float next=width;
  if(i)next+=stbtt_GetCodepointKernAdvance(&face,text[i-1],text[i])*scale;
  next+=advance*scale;
  if(next>limit)break;
  width=next;
 }
 if(fitted)*fitted=i;
 return width;
}
static void title_line(uint8_t *tile,const unsigned *text,unsigned count,float scale,float baseline){
 float pen=(216.0f-title_measure(text,count,scale,INFINITY,NULL))*.5f;
 unsigned char glyph[4096];
 for(unsigned i=0;i<count;i++){
  int advance,lsb,x0,y0,x1,y1;float shift=pen-floorf(pen);
  stbtt_GetCodepointHMetrics(&face,text[i],&advance,&lsb);
  stbtt_GetCodepointBitmapBoxSubpixel(&face,text[i],scale,scale,shift,0,&x0,&y0,&x1,&y1);
  int w=x1-x0,h=y1-y0;
  if(w>0&&h>0&&w<=64&&h<=64){
   stbtt_MakeCodepointBitmapSubpixel(&face,glyph,w,h,w,scale,scale,shift,0,text[i]);
   for(int y=0;y<h;y++)for(int x=0;x<w;x++){
    int dx=(int)floorf(pen)+x0+x,dy=(int)baseline+y0+y;
    if(dx>=0&&dx<216&&dy>=0&&dy<60){uint8_t*p=tile+dy*512+dx;if(glyph[y*w+x]>*p)*p=glyph[y*w+x];}
   }
  }
  pen+=advance*scale;if(i+1<count)pen+=stbtt_GetCodepointKernAdvance(&face,text[i],text[i+1])*scale;
 }
}
/* Keep the logical advance at one em size regardless of the viewport.
 * Only unusually wide masks need horizontal resampling. The shader restores
 * the advance before clipping, so no suffix is discarded at raster time.
 * Preview tiles keep their description and footer in the original locations. */
enum { HERO_STRIDE=1408, HERO_ROWS=80, HERO_LO=32768, HERO_HI=106496 };
_Static_assert(HERO_HI+HERO_STRIDE*HERO_ROWS/2-32768<=131072,"hero exceeds tile");
_Static_assert(HERO_HI+512*64/4<=122880,"preview overlaps footer");
static unsigned hero_title(uint8_t *tile,const unsigned *codes,unsigned count,bool reserved,bool plate){
 static unsigned char glyph[128*128];
 const unsigned stride=plate?1536:reserved?512:HERO_STRIDE,rows=reserved?64:HERO_ROWS;
 const unsigned bits=reserved?2:4,mask=(1u<<bits)-1;
 const float em=reserved?50.f:64.f;
 const float scale=stbtt_ScaleForMappingEmToPixels(&face,em);
 const float width=title_measure(codes,count,scale,INFINITY,NULL);
 const unsigned logical=(unsigned)ceilf(width)+12u;
 const float ratio=logical>stride?(float)stride/logical:1.f;
 const float sx=scale*ratio;
 if(plate)memset(tile,0,1536*HERO_ROWS/2);
 else memset(tile+HERO_HI,0,reserved?512*64/4:HERO_STRIDE*HERO_ROWS/2-32768);
 const int baseline=rows/2+(int)roundf(em*.35f);
 float pen=6.f*ratio;
 for(unsigned i=0;i<count;i++){
  int advance,lsb,x0,y0,x1,y1;
  if(i)pen+=stbtt_GetCodepointKernAdvance(&face,codes[i-1],codes[i])*sx;
  float shift=pen-floorf(pen);
  stbtt_GetCodepointHMetrics(&face,codes[i],&advance,&lsb);
  stbtt_GetCodepointBitmapBoxSubpixel(&face,codes[i],sx,scale,shift,0,&x0,&y0,&x1,&y1);
  int w=x1-x0,h=y1-y0;
  if(w>0&&h>0&&w<=128&&h<=128){
   stbtt_MakeCodepointBitmapSubpixel(&face,glyph,w,h,w,sx,scale,shift,0,codes[i]);
   for(int y=0;y<h;y++){
    int dy=baseline+y0+y;
    if((unsigned)dy>=rows)continue;
    for(int x=0;x<w;x++){
     int dx=(int)pen+x0+x;
     if((unsigned)dx>=stride)continue;
     unsigned pixel=(unsigned)dy*stride+(unsigned)dx;
     unsigned byte=pixel*bits/8,bit=(pixel*bits)&7;
     unsigned off=plate?byte:reserved?HERO_HI+byte:
                  byte<32768?HERO_LO+byte:HERO_HI+(byte-32768);
     unsigned char *p=tile+off;
     unsigned alpha=(glyph[y*w+x]*mask+127u)/255u;
     if(alpha>((*p>>bit)&mask))*p=(unsigned char)((*p&~(mask<<bit))|(alpha<<bit));
    }
   }
  }
  pen+=advance*sx;
 }
 uint32_t dims[]={logical,rows,0x35495a48u};
 if(!plate)memcpy(tile+25605*4,dims,sizeof dims);
 return logical;
}

// BreRun detail records may hold longer names than the launcher catalog.
unsigned iz_ounce_detail_title(uint8_t *out,const char *label){
 if(!font_bytes||!out||!label)return 0;
 unsigned text[128],count=0,at=0;
 while(at<128&&label[at])text[count++]=next_bounded((const unsigned char*)label,&at,128);
 return count?hero_title(out,text,count,false,true):0;
}

void iz_ounce_title(void*output,const char*name){
 if(!font_bytes||!output||!name)return;
 uint8_t*tile=output;unsigned text[64],count=0,at=0;
 while(at<64&&name[at]&&count<63)text[count++]=next((const unsigned char*)name,&at);
 // The preview tile owns the lower 64 rows for its description.
 uint32_t type,style;
 memcpy(&type,tile+25630*4,4);
 memcpy(&style,tile+25624*4,4);
 bool reserved=(type==0x314f524eu || style==0x50534356u);
 memset(tile,0,reserved?32768:65536);
 const float scale=stbtt_ScaleForMappingEmToPixels(&face,24.0f);
 unsigned first=0,space=0;
 title_measure(text,count,scale,212.0f,&first);
 for(unsigned i=0;i<first;i++)if(text[i]==' ')space=i;
 if(first<count&&space)first=space;
 if(!first&&count)first=1;
 unsigned second=first;while(second<count&&text[second]==' ')second++;
 unsigned tail[64],tail_count=0;
 if(second<count){
  title_measure(text+second,count-second,scale,212.0f,&tail_count);
  memcpy(tail,text+second,tail_count*sizeof *tail);
  if(second+tail_count<count){
   while(tail_count){tail[tail_count]=0x2026;if(title_measure(tail,tail_count+1,scale,INFINITY,NULL)<=212.0f)break;tail_count--;}
   tail[tail_count++]=0x2026;
  }
 }
 title_line(tile,text,first,scale,24.0f);
 if(tail_count)title_line(tile,tail,tail_count,scale,54.0f);
 uint32_t dims[2]={216,tail_count?60:30},marker=0x32465454;
 memcpy(tile+102400,dims,sizeof dims);memcpy(tile+102528,&marker,sizeof marker);
 hero_title(tile,text,count,reserved,false);
}
void iz_ounce_label(uint8_t*bitmap,unsigned width,unsigned height,const char*text,float size){
 if(!font_bytes||!bitmap||!text||width<8||!height)return;
 uint32_t dims[2];
 render(bitmap,width,height,text,size,dims);
}
/* The List uses fixed baselines and bounds both shaping and rasterization.
 * Keep the same size for every value, including long file paths. */
static bool fixed_line(uint8_t *pixels,unsigned left,unsigned right,const char *label,float size,bool end,
                       unsigned stride,int rows,int baseline){
 if(!font_bytes||!pixels||left>=right||right>stride||!label||!*label)return false;
 unsigned code[513],at=0,count=0;
 while(at<512&&label[at])code[count++]=next_bounded((const unsigned char*)label,&at,512);
 const float room=(float)(right-left)-4.f;
 float scale=stbtt_ScaleForMappingEmToPixels(&face,size);
 float width=title_measure(code,count,scale,INFINITY,NULL);
 if(width>room){
   unsigned dot=0x2026,fit=0;
   title_measure(code,count,scale,room-title_measure(&dot,1,scale,INFINITY,NULL)-1,&fit);
   code[fit]=dot;count=fit+1;
   width=title_measure(code,count,scale,INFINITY,NULL);
 }
 float x=end?(float)right-2.f-width:left+2.f;
 unsigned char glyph[64*64];
 for(unsigned i=0;i<count;i++){
  int adv,lsb,x0,y0,x1,y1;
  stbtt_GetCodepointHMetrics(&face,code[i],&adv,&lsb);
  stbtt_GetCodepointBitmapBox(&face,code[i],scale,scale,&x0,&y0,&x1,&y1);
  int w=x1-x0,h=y1-y0;
  if(w>0&&h>0&&w<=64&&h<=64){
   stbtt_MakeCodepointBitmap(&face,glyph,w,h,w,scale,scale,code[i]);
   for(int r=0;r<h;r++)for(int k=0;k<w;k++){
    int a=(int)floorf(x+.5f)+x0+k,b=baseline+y0+r;
    if(a>=(int)left&&a<(int)right&&b>=0&&b<rows){
     uint8_t *p=pixels+stride*b+a;if(glyph[r*w+k]>*p)*p=glyph[r*w+k];
    }
   }
  }
  x+=adv*scale;
  if(i+1<count)x+=stbtt_GetCodepointKernAdvance(&face,code[i],code[i+1])*scale;
 }
 return true;
}

bool iz_ounce_card_text(uint8_t *pixels,unsigned left,unsigned right,const char *label,float size,bool end){
 return fixed_line(pixels,left,right,label,size,end,864,48,size>30?36:32);
}

void iz_ounce_activity_line(uint8_t *pixels,unsigned width,const char *label,float size){
 fixed_line(pixels,0,width,label,size,false,width,28,22);
}
