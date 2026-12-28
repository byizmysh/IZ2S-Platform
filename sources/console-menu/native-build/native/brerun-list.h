#pragma once
#include "brerun-detail.h"
extern bool iz_ounce_card_text(u8 *,unsigned,unsigned,const char *,float,bool);
/* Only Ribbon uses the background plate. List reuses it as a 4-bit text
 * atlas. Never load a file from a user-controlled path in the record. */
extern unsigned iz_ounce_detail_title(u8 *,const char *);
// The first row contains the title advance and the role of each visible
// line. Optional fields can disappear without changing another line's colour.
enum { BR_ROW=864*40, BR_ROWS=12, BR_TITLE=BR_ROW*BR_ROWS/2 };
enum { BR_MUTED, BR_DEVICE, BR_FORMAT, BR_ROUTE, BR_MODS, BR_HINT, BR_WARNING };
_Static_assert(BR_TITLE+1536*80/2<=LIB_ART_BYTES,"List exceeds the background plate");
static unsigned br_line(u8 *out,unsigned n,const char *label,const char *value,u32 role){
 static u8 row[864*48];
 if(!*label || n>=BR_ROWS)return n;
 const bool paired=value&&*value;
 const unsigned left=role==BR_DEVICE?180:0;
 memset(row,0,sizeof row);
 if(!iz_ounce_card_text(row,left,paired?430:864,label,24.f,false))return n;
 if(paired)iz_ounce_card_text(row,438,864,value,24.f,true);
 W(out,n*4,role);
 // Crop the four clear scanlines above and below the common baseline.
 const u8 *src=row+4*864;
 u8 *dst=out+n*BR_ROW/2;
 for(unsigned i=0;i<BR_ROW;i+=2)*dst++=((src[i]+8)/17)|(((src[i+1]+8)/17)<<4);
 return n+1;
}
static bool br_render_detail(u8 *ctrl,u32 slot,const BrerunDetail *d){
 u8 *out=ctrl+LIB_ART_AT;
 char id[17],via[64],date[80];
 static const char *names[]={"Switch 1","Switch 2","Switch 2 Edition"};
 if(d->platform<1||d->platform>3)return false;
 snprintf(via,sizeof via,"%s   /   BreRun",names[d->platform-1]);
 memcpy(id,d->title_id,16);id[16]=0;
 for(char *p=id;*p;++p)if(*p>='a'&&*p<='f')*p-='a'-'A';
 unsigned width=iz_ounce_detail_title(out+BR_TITLE,d->title);
 if(!width)return false;
 W(out,0,width);
 unsigned n=1;
 n=br_line(out,n,via,NULL,BR_DEVICE);
 n=br_line(out,n,d->format,d->size,BR_FORMAT);
 n=br_line(out,n,id,d->version,BR_MUTED);
 n=br_line(out,n,d->route,NULL,BR_ROUTE);
 n=br_line(out,n,d->accounts,NULL,BR_MUTED);
 n=br_line(out,n,d->mods,NULL,BR_MODS);
 n=br_line(out,n,d->profile,NULL,BR_MUTED);
 if(*d->modified){
  snprintf(date,sizeof date,"Slot files updated  %s",d->modified);
  n=br_line(out,n,date,NULL,BR_MUTED);
 }
 if(*d->snapshot){
  snprintf(date,sizeof date,"Verified snapshot  %s",d->snapshot);
  n=br_line(out,n,date,NULL,BR_MUTED);
 }
 unsigned hint=*d->hint?n:0;
 n=br_line(out,n,d->hint,NULL,d->warning?BR_WARNING:BR_HINT);
 n=br_line(out,n,d->source,NULL,BR_MUTED);
 W(ctrl,LIB_ADDR(22),n);
 W(ctrl,LIB_ADDR(23),hint);
 W(ctrl,LIB_ADDR(24),d->warning);
 W(ctrl,LIB_ADDR(21),slot+1);
 return true;
}
static bool br_list_tick(IzContext *c,const Entry *entries){
 static u32 revision,selected,token;
 u8 *ctrl=(u8*)(uintptr_t)c->controls;
 u32 slot=GET(ctrl,80);
 bool showing=GET(ctrl,LIB_ADDR(21))!=0;
 if(iz_light_mode()||iz_profile_view()==1||GET(ctrl,LIB_ADDR(0))!=2||slot>=c->count||slot>=15||entries[slot].host!=3||
    !GET(ctrl+MENU_TILES_AT+slot*IZ_TILE_BYTES,IZ_SHORTCUT_AT)){
  selected=0;W(ctrl,LIB_ADDR(21),0);return showing;
 }
 u32 next=entries[slot].platform_token;
 if(selected==slot+1 && token==next && revision==c->catalog_revision && GET(ctrl,LIB_ADDR(25))==slot+1)
  return false;
 selected=slot+1;token=next;revision=c->catalog_revision;
 W(ctrl,LIB_ADDR(25),selected);
 W(ctrl,LIB_ADDR(21),0);
 W(ctrl,LIB_ADDR(17),0);W(ctrl,LIB_ADDR(19),0);
 BrerunDetail d;
 if(!iz_ounce_apps_read_detail(token,&d))return showing;
 const char *alias=iz_profile_title(entries[slot].folder);
 if(*alias)snprintf(d.title,sizeof d.title,"%.16s",alias);
 return br_render_detail(ctrl,slot,&d)||showing;
}
