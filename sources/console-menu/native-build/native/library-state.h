#pragma once
#include "library-labels.h"
#include "../../dualboot/kit/src/menu-preference.h"
#include <stdlib.h>
#include <string.h>
#define LIB_AT (1024u+0xf0400u)
#define LIB_LABEL_AT (1024u+0x121000u)
#define LIB_ART_AT (1024u+0x170000u)
#define LIB_ART_BYTES (512u*288u*2u)
#define LIB_ADDR(i) (LIB_AT+4u*(i))
_Static_assert(LIB_LABEL_AT+sizeof library_labels<=LIB_ART_AT,"labels overlap artwork");
_Static_assert(LIB_ART_AT+LIB_ART_BYTES<=1024u+0x1c0000u,"artwork overlaps notifications");
extern bool iz_ounce_apps_split_candidate(u32,const char *);
extern void iz_ounce_apps_invalidate(void);
static u32 lib_key(const char *id){
 u32 hash=2166136261u;
 for(unsigned i=0;i<48&&id[i];i++)hash=(hash^(unsigned char)id[i])*16777619u;
 return hash?hash:1;
}
// Word 34 holds live connection progress only (0 idle, 1 unknown, 2..1002 permille).
// Word 27 is outside the persisted 8-word appearance preferences.
static void lib_publish(u8 *snapshot){
 memcpy(snapshot+LIB_LABEL_AT,library_labels,sizeof library_labels);
 memset(snapshot+LIB_AT,0,256);
 memcpy(snapshot+LIB_AT,iz_preferences(),8*sizeof(u32));
 W(snapshot,LIB_ADDR(27),iz_read_menu_mode());
 W(snapshot,LIB_ADDR(55),iz_simple_mode());
}
static bool lib_change(u8 *controls,u8 *snapshot){
 u32 op=GET(controls,LIB_ADDR(8));
 if(!op)return false;
 const u32 before=iz_preferences()[4];
 bool ok=false;
 if(op==1){
  u32 v[8];memcpy(v,controls+LIB_AT,sizeof v);
  ok=iz_store_preferences(v);
  if(ok&&before!=v[4])iz_ounce_apps_order_changed();
 }else if(op==3||op==4){
  enum IzMenuMode next=iz_step_startup(GET(controls,LIB_ADDR(27)),op==4);
  ok=iz_save_menu_mode(next);
  u32 value=iz_read_menu_mode();
  W(snapshot,LIB_ADDR(27),value); W(controls,LIB_ADDR(27),value);
 }else if(op==5||op==6){
  ok=op==6||iz_light_set(!iz_light_mode());
  if(ok){
   if(op==6)iz_catalog_rebuild();
   iz_ounce_apps_invalidate();iz_ounce_apps_order_changed();
   W(controls,0x7e0020,0);
  }
 }else if(op==7){
  ok=iz_simple_set(!iz_simple_mode());
  W(controls,LIB_ADDR(55),iz_simple_mode());W(snapshot,LIB_ADDR(55),iz_simple_mode());
 }else if(op==2){
  ok=iz_show_shortcuts();
  if(ok){iz_ounce_apps_invalidate();iz_ounce_apps_order_changed();}
 }
 memcpy(snapshot+LIB_AT,iz_preferences(),32);
 memcpy(controls+LIB_AT,snapshot+LIB_AT,32);
 W(controls,LIB_ADDR(8),0);W(controls,LIB_ADDR(9),!ok?2:op==2?1:0);
 return true;
}
/* Decorate only the focused item after presentation. No catalog path, title,
 * or third-party metadata can escape the dedicated directory. */
static bool lib_background(IzContext *c,const Entry *entries){
 static u32 revision,selected;
 u8 *ctrl=(u8*)(uintptr_t)c->controls;
 u32 slot=GET(ctrl,80);
 if(iz_light_mode()||slot>=c->count||GET(ctrl,LIB_ADDR(0))||GET(ctrl,LIB_ADDR(2))){
  selected=0;W(ctrl,LIB_ADDR(17),0);return false;
 }
 if(selected==slot+1&&revision==c->catalog_revision&&GET(ctrl,LIB_ADDR(19))==slot+1){
  u32 age=GET(ctrl,LIB_ADDR(18));
  if(GET(ctrl,LIB_ADDR(17))&&age<15){W(ctrl,LIB_ADDR(18),age+1);return true;}
  return false;
 }
 selected=slot+1;revision=c->catalog_revision;W(ctrl,LIB_ADDR(19),selected);
 W(ctrl,LIB_ADDR(17),0);W(ctrl,LIB_ADDR(18),0);
 const char *id=entries[slot].folder;
 size_t n=0;
 for(;n<sizeof entries[slot].folder&&id[n];n++){
  unsigned char ch=(unsigned char)id[n];
  if(!(ch=='-'||ch=='_'||(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||(ch>='0'&&ch<='9')))return false;
 }
 if(!n||n==sizeof entries[slot].folder)return false;
 char path[112];snprintf(path,sizeof path,"sdmc:/iz2s/backgrounds/%.47s.rgb565",id);
 FILE *f=fopen(path,"rb");if(!f)return false;
 bool ok=fread(ctrl+LIB_ART_AT,1,LIB_ART_BYTES,f)==LIB_ART_BYTES&&fgetc(f)==EOF&&!ferror(f);
 fclose(f);
 if(ok)W(ctrl,LIB_ADDR(17),selected);
 return ok;
}
