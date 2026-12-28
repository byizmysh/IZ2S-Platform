#pragma once
#include <stdio.h>
#include "menu-favorites.h"
#include "menu-shortcut.h"
#include "split-eligibility.h"
extern bool iz_ounce_apps_details(u32,char[64],char[512],u64*);
extern bool iz_ounce_apps_version(u32,char[16]);
extern u32 iz_ounce_apps_shortcut_status(u32);
extern bool iz_ounce_apps_shortcut_details(u32,char[32],char[16],char[16]);
extern bool iz_ounce_apps_order_pending(void);
extern void iz_ounce_apps_order_changed(void);
extern void iz_ounce_label(uint8_t*,unsigned,unsigned,const char*,float);
#include "menu-labels.h"
#include "library-state.h"
/* Dedicated atlas space after the version table, before the activity bitmap. */
#define IZ_LABELS_AT (1024u+0xf1000u)
_Static_assert(IZ_LABELS_AT+sizeof iz_menu_labels<=1024u+0x100000u,"Label atlas overflow");
#define IZ_SETTINGS_AT 0x7e4000u
#define IZ_SETTINGS_BYTES (512u*96u)
#define IZ_SETTINGS_FLAG 0x80000000u
#define IZ_FAVORITE_AT 102532u
#define IZ_SHORTCUT_AT 102536u
#include "brerun-list.h"
_Static_assert(IZ_SETTINGS_AT+IZ_SETTINGS_BYTES<=0x7f0000u,"Settings must not overlap input");
static void iz_settings_id(const Entry *e,char id[64]){
 if(e->host==3)snprintf(id,64,"%.47s",e->folder);
 else snprintf(id,64,"iza-%.47s",e->folder);
}
#include "menu-personal.h"
extern bool iz_filter_changed(unsigned,const char *);
extern unsigned iz_visible_count(void);
extern bool iz_restore_cursor(IzCursor *,unsigned *);
static void remember_position(u8 *ctrl,const char *id){
 char query[17]={0};unsigned n=GET(ctrl,888);
 if(n<=16)memcpy(query,ctrl+892,n);
 iz_cursor_save(id,GET(ctrl,880),query);
}
static unsigned published_page;
static unsigned move_edge;
static void iz_settings_publish(IzContext *c,const Entry *entries){
 u8 *snapshot=(void*)(uintptr_t)c->snapshot;
 lib_publish(snapshot);
 personal_nav(snapshot);
 W(snapshot,LIB_ADDR(37),published_page);W(snapshot,LIB_ADDR(38),iz_visible_count());
 memcpy(snapshot+IZ_LABELS_AT,iz_menu_labels,sizeof iz_menu_labels);
 for(u32 i=0;i<c->count;i++){
  char id[64];iz_settings_id(&entries[i],id);
  u8 *tile=snapshot+MENU_TILES_AT+i*IZ_TILE_BYTES;
  const char *title=IZ_CARD_EDITOR?iz_profile_title(id):"";
  if(*title&&c->platform_title)c->platform_title(tile,title);
  W(tile,25642u*4u,IZ_CARD_EDITOR?iz_card_style(id):0);
  memset(tile+25643u*4u,0,16);
  for(unsigned j=0;title[j]&&j<16;j++){
   unsigned ch=(unsigned char)title[j];
   tile[25643u*4u+j]=ch;
  }
  W(tile,IZ_FAVORITE_AT,iz_favorite_has(id)?0x46415631u:0);
  const u32 shortcut=entries[i].host==3?iz_ounce_apps_shortcut_status(entries[i].platform_token):0;
  W(tile,IZ_SHORTCUT_AT,shortcut);
  bool nro=entries[i].host==3;
  W(tile,25635u*4u,shortcut||(entries[i].host==3&&iz_is_media(entries[i].platform_token))||(nro?!iz_ounce_apps_split_candidate(entries[i].platform_token,id):!split_iza_eligible(&entries[i])));
  W(tile,25636u*4u,0);W(tile,25637u*4u,nro);
  W(tile,25638u*4u,lib_key(entries[i].folder));
  if(nro&&!shortcut){
   char author[64],path[512];u64 bytes;
   if(iz_ounce_apps_details(entries[i].platform_token,author,path,&bytes)){
    if(!strncmp(path,"sdmc:/iz2s/modules/",19))W(tile,25637u*4u,2u);
    // One-based slot. lib_publish clears it on every page change.
    if(iz_is_kaihen_menu(path))W(snapshot,LIB_ADDR(26),i+1);
   }
  }
  if(shortcut){
   char platform[32]={0},version[16]={0},provider[16]={0};
   if(iz_ounce_apps_shortcut_details(entries[i].platform_token,platform,version,provider))
    W(tile,25636u*4u,!strcmp(platform,"Switch 1")?1u:2u);
   W(tile,102508u,1);
  } /* Games category. */
 }
}
static void iz_settings_describe(IzContext *c,const Entry *entries,u32 slot){
 u8 *controls=(void*)(uintptr_t)c->controls,*snapshot=(void*)(uintptr_t)c->snapshot;
 char author[64]={0},path[512]={0},version[16]={0},line[64];u64 bytes=0;
 const Entry *entry=&entries[slot-1];
 const u32 status=entry->host==3?iz_ounce_apps_shortcut_status(entry->platform_token):0;
 u8 *pixels=controls+IZ_SETTINGS_AT;memset(pixels,0,IZ_SETTINGS_BYTES);
 if(status){
  char platform[32],provider[16];
  iz_ounce_apps_shortcut_details(entry->platform_token,platform,version,provider);
  snprintf(line,sizeof line,"%s%s%s",platform,version[0]?" | ":"",version);
  iz_ounce_label(pixels,512,32,line,20);
  snprintf(line,sizeof line,"BreRun%s%s",provider[0]?" ":"",provider);
  iz_ounce_label(pixels+512*32,512,32,line,20);
  const char *state=status==1?"Unverified":status==2?"User confirmed":
      status==3?"Open BreRun to refresh shortcuts":status==4?"Unavailable | Install BreRun":
      "Unavailable | Game missing or unreadable";
  iz_ounce_label(pixels+512*64,512,32,state,18);
  memcpy(snapshot+IZ_SETTINGS_AT,pixels,IZ_SETTINGS_BYTES);
  return;
 }
 if(entry->host==3){
  iz_ounce_apps_details(entry->platform_token,author,path,&bytes);
  iz_ounce_apps_version(entry->platform_token,version);
 }else{
  snprintf(path,sizeof path,"SD:/iz2s/modules/%.47s/launcher.iza",entry->folder);bytes=entry->h.total_bytes;
 }
 bool media=entry->host==3&&iz_is_media(entry->platform_token);
 snprintf(line,sizeof line,media?"Open with %.52s":"By %.60s",author[0]?author:"Unknown author");
 iz_ounce_label(pixels,512,32,line,20);
 snprintf(line,sizeof line,"%s | %s | %.1f MiB",media?"File":entry->host==3?"NRO":"IZA",version[0]?version:"Version not provided",(double)bytes/1048576.0);
 iz_ounce_label(pixels+512*32,512,32,line,20);
 const char *shown=!strncmp(path,"sdmc:/",6)?path+5:path;
 size_t length=strlen(shown);
 if(length>60){const char *tail=shown+length-57;while((*tail&0xc0)==0x80)tail++;snprintf(line,sizeof line,"...%s",tail);}
 else memcpy(line,shown,length+1);
 iz_ounce_label(pixels+512*64,512,32,line,18);
 memcpy(snapshot+IZ_SETTINGS_AT,pixels,IZ_SETTINGS_BYTES);
 return;
}
// A temporary view preserves the caller's ID, page, filter and keyboard query.
// The page is republished from native tokens; shader indexes never cross pages.
static struct {
 unsigned page,view,tab,query[5],next_page;
 char id[48];
 bool restore,opening,pending;
} personal_return;
static void personal_switch(IzContext *c,const Entry *entries,u8 *ctrl,unsigned page,unsigned op){
 unsigned view=iz_profile_view();
 if(op==1&&view!=1){
  unsigned slot=GET(ctrl,80);
  personal_return.page=page;personal_return.view=view;personal_return.tab=GET(ctrl,880);
  memcpy(personal_return.query,ctrl+888,20);
  if(slot<c->count)memcpy(personal_return.id,entries[slot].folder,48);
  else personal_return.id[0]=0;
  view=1;
 }else if(op==1&&view==1){
  view=personal_return.view;
  W(ctrl,880,personal_return.tab);memcpy(ctrl+888,personal_return.query,20);
  personal_return.restore=true;
 }else if(op==2&&view!=1)view=view==0?2:view==13?0:view+1;
 else view=0;
 if(!personal_return.restore){W(ctrl,888,0);memset(ctrl+892,0,16);}
 personal_return.next_page=personal_return.restore?personal_return.page:0;
 personal_return.opening=!personal_return.restore;
 personal_return.pending=true;
 iz_profile_set_view(view);iz_ounce_apps_order_changed();
 W(ctrl,LIB_ADDR(28),0);
}
static unsigned personal_page(unsigned current){
 if(!personal_return.pending)return current;
 personal_return.pending=false;return personal_return.next_page;
}
static unsigned personal_index(const Entry *entries,unsigned count,unsigned index){
 if(move_edge){unsigned at=move_edge==2&&count?count-1:0;move_edge=0;return at;}
 if(personal_return.opening){personal_return.opening=false;return 0;}
 if(personal_return.restore){
  personal_return.restore=false;
  for(unsigned i=0;i<count;i++)if(!memcmp(entries[i].folder,personal_return.id,48))return i;
  return 0;
 }
 return index;
}
static bool iz_settings_tick(IzContext *c,const Entry *entries,unsigned page){
 u8 *ctrl=(void*)(uintptr_t)c->controls,*snap=(void*)(uintptr_t)c->snapshot;
 u32 dialog=GET(ctrl,940),request=GET(ctrl,944),slot=dialog&255u;
 bool open=(dialog&IZ_SETTINGS_FLAG)&&slot&&slot<=c->count;
 bool changed=lib_change(ctrl,snap);
 changed|=br_list_tick(c,entries);
 PersonalDialog *d=&dialog_state;
 IzCursor cursor;unsigned target;
 if(!dialog&&!GET(ctrl,884)&&!GET(ctrl,1012)&&!GET(ctrl,0x7e0020)&&iz_restore_cursor(&cursor,&target)){
  memcpy(personal_return.id,cursor.id,48);
  W(ctrl,880,cursor.tab);W(ctrl,888,strlen(cursor.query));memcpy(ctrl+892,cursor.query,16);
  personal_return.restore=true;personal_return.next_page=target;personal_return.pending=true;
  iz_ounce_apps_order_changed();changed=true;
 }
 if(!dialog&&GET(ctrl,LIB_ADDR(46))){
  W(ctrl,LIB_ADDR(46),0);
  if(GET(ctrl,880)==2&&!iz_profile_view()){
   iz_games_filter(true);
   personal_return.pending=personal_return.opening=true;personal_return.next_page=0;
   iz_ounce_apps_order_changed();changed=true;
  }
 }
 if(!open&&GET(ctrl,LIB_ADDR(28))){
  personal_switch(c,entries,ctrl,page,GET(ctrl,LIB_ADDR(28)));
  changed=true;
 }
 if(!dialog&&!request&&!GET(ctrl,884)&&!GET(ctrl,800)&&!GET(ctrl,964)&&!GET(ctrl,92)){
  char query[17]={0};
  unsigned len=GET(ctrl,888);
  if(len<=16)memcpy(query,ctrl+892,len);
  if(iz_filter_changed(GET(ctrl,880),query)){
   if(!personal_return.restore){personal_return.next_page=0;personal_return.opening=true;}
   personal_return.pending=true;iz_ounce_apps_order_changed();changed=true;
  }
  unsigned dir=GET(ctrl,LIB_ADDR(39)),pages=GET(ctrl,LIB_ADDR(20));
  W(ctrl,LIB_ADDR(39),0);
  if(dir&&pages>1&&!personal_return.pending){
   move_edge=dir;personal_return.next_page=(page+(dir==2?pages-1:1))%pages;
   personal_return.pending=true;iz_ounce_apps_order_changed();changed=true;
  }
 }
 if(request&IZ_SETTINGS_FLAG){W(ctrl,944,0);W(snap,944,0);}
 if(!open){
  if(d->slot&&GET(ctrl,LIB_ADDR(35))&&GET(ctrl,884)){
   memcpy(ctrl+888,ctrl+LIB_ADDR(48),24);W(ctrl,884,0);
  }
  if(d->slot){iz_media_cancel();d->slot=0;W(ctrl,LIB_ADDR(31),0);W(ctrl,LIB_ADDR(35),0);}
  return changed;
 }
 const Entry *entry=entries+slot-1;
 if(d->slot&&d->revision!=c->catalog_revision){
  if(GET(ctrl,LIB_ADDR(35))&&GET(ctrl,884)){
   memcpy(ctrl+888,ctrl+LIB_ADDR(48),24);W(ctrl,884,0);
  }
  iz_media_cancel();d->slot=0;W(ctrl,940,0);W(ctrl,LIB_ADDR(35),0);return true;
 }
 bool first=d->slot!=slot;
 if(first)personal_open(d,entry,slot,c->catalog_revision);
 else if(!(request&IZ_SETTINGS_FLAG))return changed;
 if(!first&&(request&255u)==slot){
  unsigned before=d->page,row=(dialog>>8)&15u;
  bool ok=personal_action(d,ctrl,entry,(request>>8)&255u,row);
  if(!GET(ctrl,940)){iz_media_cancel();d->slot=0;W(ctrl,LIB_ADDR(31),0);iz_menu_changed(c);return true;}
  if(before!=d->page)row=0;
  W(ctrl,940,IZ_SETTINGS_FLAG|slot|(row<<8)|(ok?0:0x40000000u));
 }
 if(d->page==P_MAIN)iz_settings_describe(c,entries,slot);
 else personal_details(d,ctrl,entry->h.name);
 personal_rows(d,ctrl);
 if(d->page==P_EDITOR&&c->platform_title){
  u8 *tile=ctrl+MENU_TILES_AT+(slot-1)*IZ_TILE_BYTES;
  c->platform_title(tile,d->name[0]?d->name:entry->h.name);
 }else if(c->platform_title){
  u8 *tile=ctrl+MENU_TILES_AT+(slot-1)*IZ_TILE_BYTES;
  const char *name=iz_profile_title(d->id);
  c->platform_title(tile,*name?name:entry->h.name);
 }
 memcpy(snap+IZ_SETTINGS_AT,ctrl+IZ_SETTINGS_AT,IZ_SETTINGS_BYTES);
 iz_menu_changed(c);
 return true;
}
