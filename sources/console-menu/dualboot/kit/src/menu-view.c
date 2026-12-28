#include "menu-view.h"
#include "menu-route.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "menu-assets.h"

#define RGB(r,g,b) ((uint32_t)(r)|((uint32_t)(g)<<8)|((uint32_t)(b)<<16)|0xff000000u)
static const uint32_t ink=RGB(243,247,255),muted=RGB(179,196,224),
    lime=RGB(201,255,71),cyan=RGB(113,225,249),amber=RGB(255,199,122),
    night=RGB(12,19,40);
typedef struct { uint32_t *pixels; size_t stride; } Canvas;

static uint32_t mix(uint32_t a,uint32_t b,unsigned opacity) {
    unsigned r=((a&255)*(255-opacity)+(b&255)*opacity+127)/255;
    unsigned g=(((a>>8)&255)*(255-opacity)+((b>>8)&255)*opacity+127)/255;
    unsigned bl=(((a>>16)&255)*(255-opacity)+((b>>16)&255)*opacity+127)/255;
    return RGB(r,g,bl);
}
static void pixel(Canvas *c,int x,int y,uint32_t color,unsigned opacity) {
    if ((unsigned)x>=IZ_MENU_WIDTH||(unsigned)y>=IZ_MENU_HEIGHT||!opacity) return;
    uint32_t *p=c->pixels+(size_t)y*c->stride+x;
    *p=opacity==255?color:mix(*p,color,opacity);
}
static void rounded(Canvas *c,int x,int y,int w,int h,int radius,uint32_t color,unsigned opacity) {
    for(int py=0;py<h;py++)for(int px=0;px<w;px++) {
        float dx=px<radius?radius-px-.5f:px>=w-radius?px-(w-radius)+.5f:0;
        float dy=py<radius?radius-py-.5f:py>=h-radius?py-(h-radius)+.5f:0;
        float coverage=(dx&&dy)?radius+.5f-sqrtf(dx*dx+dy*dy):1.f;
        if(coverage>0)pixel(c,x+px,y+py,color,coverage>=1?opacity:(unsigned)(opacity*coverage));
    }
}
static void line(Canvas *c,int x0,int y0,int x1,int y1,uint32_t color,unsigned opacity) {
    int dx=x1-x0,dy=y1-y0,n=abs(dx)>abs(dy)?abs(dx):abs(dy);
    if(!n){pixel(c,x0,y0,color,opacity);return;}
    for(int i=0;i<=n;i++)pixel(c,x0+dx*i/n,y0+dy*i/n,color,opacity);
}
static unsigned alpha4(const unsigned char *data,unsigned i) {
    return ((i&1)?data[i/2]&15:data[i/2]>>4)*17;
}
static int text_width(const IzUiFont *font,const char *s) {
    int width=0;
    for(;*s;s++){unsigned ch=(unsigned char)*s;if(ch<32||ch>126)ch='?';width+=font->glyph[ch-32].advance;}
    return width;
}
static void text(Canvas *c,int x,int baseline,const IzUiFont *font,uint32_t color,const char *s) {
    for(;*s;s++) {
        unsigned ch=(unsigned char)*s;if(ch<32||ch>126)ch='?';
        const IzUiGlyph *g=&font->glyph[ch-32];const unsigned char *bits=font->pixels+g->offset;
        for(unsigned y=0;y<g->height;y++)for(unsigned px=0;px<g->width;px++)
            pixel(c,x+g->x+(int)px,baseline+g->y+(int)y,color,alpha4(bits,y*g->width+px));
        x+=g->advance;
    }
}
static void mouse(Canvas *c,int cx,int cy,bool large,uint32_t color) {
    const unsigned char *bits=large?iz_mouse_large:iz_mouse_small;
    const int w=large?90:60,h=large?60:40;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++)
        pixel(c,cx-w/2+x,cy-h/2+y-(large?2:1),color,bits[y*w+x]);
}
static void background(Canvas *c) {
    /* Row-major RGB + run length. Never write into framebuffer padding. */
    unsigned x=0,y=0;
    for(size_t i=0;i+3<sizeof iz_sky&&y<IZ_MENU_HEIGHT;i+=4){
        uint32_t color=RGB(iz_sky[i],iz_sky[i+1],iz_sky[i+2]);
        unsigned n=iz_sky[i+3];
        uint32_t *dst=c->pixels+y*c->stride+x;
        while(n--&&x<IZ_MENU_WIDTH){*dst++=color;x++;}
        if(x==IZ_MENU_WIDTH){x=0;y++;}
    }
}
static void symbol(Canvas *c,int cx,int cy,char letter,uint32_t color) {
    const IzUiGlyph *g=&iz_font_label.glyph[letter-32];
    char s[2]={letter,0};
    text(c,cx-g->x-(int)g->width/2,cy-g->y-(int)g->height/2,&iz_font_label,color,s);
}
static void key(Canvas *c,int cx,int cy,char letter,uint32_t color,bool filled) {
    rounded(c,cx-15,cy-15,30,30,15,color,255);
    if(!filled)rounded(c,cx-13,cy-13,26,26,13,night,255);
    symbol(c,cx,cy,letter,filled?night:color);
}
static void tiles(Canvas *c,int cx,int cy,uint32_t color) {
    for(int j=0;j<2;j++)for(int i=0;i<2;i++){
        int x=cx-26+29*i,y=cy-26+29*j;
        rounded(c,x,y,23,23,6,color,255);
        if(i||j)rounded(c,x+3,y+3,17,17,3,RGB(23,49,72),255);
    }
}
static void card(Canvas *c,int x,unsigned index,const IzMenuView *v) {
    const int y=399,w=570,h=158,cy=y+h/2;
    bool chosen=v->selected==index,available=index?v->stock:v->launcher;
    uint32_t accent=available?(index?cyan:lime):amber;
    uint32_t base=RGB(20,32,55),edge=RGB(57,73,102);
    if(chosen){
        for(int i=12;i>0;i-=3)rounded(c,x-i,y-i,w+i*2,h+i*2,24+i,accent,5);
    }
    const int border=chosen?3:1;
    rounded(c,x,y,w,h,24,chosen?accent:edge,255);
    rounded(c,x+border,y+border,w-2*border,h-2*border,24-border,
            chosen?mix(base,accent,23):base,255);
    int ix=x+79;
    rounded(c,ix-51,cy-51,102,102,22,mix(base,accent,chosen?110:52),255);
    rounded(c,ix-50,cy-50,100,100,21,mix(base,accent,chosen?38:20),255);
    uint32_t icon=available?accent:muted;
    if(index)tiles(c,ix,cy,icon);else mouse(c,ix,cy,true,icon);
    text(c,x+157,cy-3,&iz_font_title,available?ink:muted,index?"KaiHEN":"IZ2S");
    text(c,x+158,cy+32,&iz_font_small,available?muted:amber,
         !available?"Unavailable":index?"Original homebrew menu":"Games, apps and tools");
    if(chosen&&available) {
        key(c,x+w-51,cy,'A',accent,true);
    }else if(!available){
        key(c,x+w-51,cy,'!',amber,false);
    }
}
static uint32_t startup_color(unsigned index) {
    return index==IZ_MODE_IZ2S?lime:index==IZ_MODE_KAIHEN?cyan:RGB(191,172,255);
}
static void startup_card(Canvas *c,unsigned index,const IzMenuView *v) {
    const int x=56+396*(int)index, y=392, w=376, h=164;
    const bool chosen=v->selected==index;
    const uint32_t accent=startup_color(index),base=RGB(20,32,55);
    const int border=chosen?3:1;
    if(chosen)for(int i=9;i>0;i-=3)rounded(c,x-i,y-i,w+2*i,h+2*i,22+i,accent,7);
    rounded(c,x,y,w,h,22,chosen?accent:RGB(57,73,102),255);
    rounded(c,x+border,y+border,w-2*border,h-2*border,22-border,
            chosen?mix(base,accent,24):base,255);
    int ix=x+57,cy=y+62;
    if(index==IZ_MODE_IZ2S)mouse(c,ix,cy,false,lime);
    else if(index==IZ_MODE_KAIHEN)tiles(c,ix,cy,cyan);
    else for(int i=0;i<2;i++){
        int dx=ix-28+31*i;
        rounded(c,dx,cy-24,25,48,7,i?cyan:lime,255);
        rounded(c,dx+3,cy-21,19,42,5,base,255);
    }
    const char *title=index==IZ_MODE_DUAL?"DualBoot":index==IZ_MODE_IZ2S?"IZ2S":"KaiHEN";
    const char *detail=index==IZ_MODE_DUAL?"Choose IZ2S or KaiHEN":
                       index==IZ_MODE_IZ2S?"Open IZ2S directly":"Open KaiHEN directly";
    text(c,x+106,cy+12,&iz_font_title,ink,title);
    if(chosen)key(c,x+w-36,cy,'A',accent,true);
    text(c,x+30,y+128,&iz_font_body,chosen?ink:muted,detail);
}
static void footer(Canvas *c,const IzMenuView *v){
    const int y=666;
    bool available=v->selected?v->stock:v->launcher;
    uint32_t accent=v->settings?startup_color(v->selected):v->selected?cyan:lime;
    line(c,56,618,1224,618,muted,58);
    int x=56;
    if(!v->fatal){
        rounded(c,x,y-15,56,30,10,accent,238);
        rounded(c,x+2,y-13,52,26,8,night,255);
        for(int sign=-1;sign<=1;sign+=2){
            int tx=x+28+sign*16;
            for(int i=-5;i<=5;i++)
                rounded(c,tx-sign*abs(i)-1,y+i-1,3,3,1,ink,255);
        }
        text(c,x+68,y+7,&iz_font_body,ink,"Choose");
        x+=188;
    }
    if(available){
        key(c,x+15,y,'A',accent,true);
        text(c,x+42,y+7,&iz_font_body,ink,v->settings?"Save":v->fatal?"Open KaiHEN":"Open");
        x+=v->fatal?226:142;
    }
    if(!v->fatal&&v->stock){
        key(c,x+15,y,'B',cyan,false);
        text(c,x+42,y+7,&iz_font_body,ink,v->settings?"Cancel":"Select KaiHEN");
        x+=222;
    }
    rounded(c,x,y-15,76,30,9,muted,187);
    rounded(c,x+2,y-13,72,26,7,night,255);
    text(c,x+38-text_width(&iz_font_small,"HOME")/2,y+6,&iz_font_small,ink,"HOME");
    text(c,x+88,y+7,&iz_font_body,ink,"Close");
    text(c,1224-text_width(&iz_font_small,"by IZMYSH"),y+6,&iz_font_small,muted,"by IZMYSH");
}
bool iz_menu_draw(uint32_t *pixels,size_t stride,const IzMenuView *v) {
    if(!pixels||!v||stride<IZ_MENU_WIDTH*sizeof(uint32_t)||stride%sizeof(uint32_t))return false;
    Canvas c={pixels,stride/sizeof(uint32_t)};background(&c);
    mouse(&c,84,53,false,lime);
    text(&c,123,63,&iz_font_brand,ink,"IZ2S");
    line(&c,208,42,208,64,muted,100);
    text(&c,229,60,&iz_font_body,muted,"DualBoot");
    const char *heading=v->settings?"Startup menu":v->fatal?"Menu unavailable":"Choose a launcher";
    text(&c,54,221,&iz_font_heading,ink,heading);
    const char *hint=v->settings?
        (v->current==IZ_MODE_DUAL?"Current: DualBoot":v->current==IZ_MODE_IZ2S?"Current: IZ2S":v->current==IZ_MODE_KAIHEN?"Current: KaiHEN":"Choose a startup menu."):v->fatal?(v->stock?"The original KaiHEN menu is still available.":"Close the game from HOME and check the menu files."):
        !v->launcher&&!v->stock?"Restore the menus in IZ2S Panel.":
        (!v->launcher&&v->selected==0)?"Press right to select KaiHEN.":
        (!v->stock&&v->selected==1)?"Press left to select IZ2S.":
        "Use the D-pad to select a menu, then press A.";
    text(&c,57,265,&iz_font_body,muted,hint);
    if(v->settings){
        for(unsigned i=0;i<IZ_MODE_INVALID;i++)startup_card(&c,i,v);
    }else{
        card(&c,56,0,v);card(&c,654,1,v);
    }
    if(v->settings){
        text(&c,57,595,&iz_font_body,v->error?amber:muted,v->error?
          "Could not save. Check the SD card and try again.":"Press A to save and return to KaiHEN. The change applies at the next launch.");
    }else if(v->error||v->invalid_mode||!v->launcher||!v->stock){
        char note[120];
        if(v->error)snprintf(note,sizeof(note),"Launch error 0x%08lX. %s",(unsigned long)v->error,
            v->fatal?(v->stock?"Release the buttons, then press A to open KaiHEN.":"Restore the menu files in IZ2S Panel."):"Try another menu or close the game from HOME.");
        else if(v->invalid_mode)snprintf(note,sizeof(note),"Invalid menu setting. Select a launcher here and save your choice in the menu settings.");
        else snprintf(note,sizeof(note),"Restore the missing menu files in IZ2S Panel.");
        rounded(&c,56,572,1168,34,10,amber,21);
        text(&c,72,595,&iz_font_small,amber,note);
    }
    footer(&c,v);
    return true;
}
