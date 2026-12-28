#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>
#include <unistd.h>
typedef uint32_t u32;
typedef uint8_t u8;
typedef struct {char folder[64];} Entry;
typedef struct {u32 catalog_revision, count; u8 *controls;} IzContext;
#define IZ_CONFIG_DIR "./"
#define GET(a,p) (*(uint32_t*)((a)+(p)))
#define W(a,p,v) (GET(a,p)=(v))
static u32 original[8]={2,1,3,1,2,1,0,1};
static const u32 *iz_preferences(void){return original;}
static bool iz_store_preferences(u32 *p){(void)p;abort();}
static bool iz_show_shortcuts(void){abort();}
// Startup changes must not mutate the library mode or invalidate its index.
static bool iz_simple_mode(void){return true;}
static bool iz_light_mode(void){return false;}
static bool iz_simple_set(bool value){(void)value;abort();}
static bool iz_light_set(bool value){(void)value;abort();}
static void iz_catalog_rebuild(void){abort();}
static void iz_ounce_apps_order_changed(void){abort();}
void iz_ounce_apps_invalidate(void){abort();}
#include "../../../native-build/native/library-state.h"
static _Alignas(4) u8 controls[0x1d0000], snapshot[0x1d0000];
static void toggle(unsigned op, unsigned val){
 W(controls,LIB_ADDR(8),op);
 assert(lib_change(controls,snapshot));
 assert(GET(controls,LIB_ADDR(8))==0);
 assert(GET(controls,LIB_ADDR(55))==1 && GET(snapshot,LIB_ADDR(55))==1);
 assert(GET(controls,LIB_ADDR(9))==0);
 assert(GET(controls,LIB_ADDR(27))==val && GET(snapshot,LIB_ADDR(27))==val);
 assert(!memcmp(original,controls+LIB_AT,sizeof original));
 assert(!lib_change(controls,snapshot));
}
int main(void){
 (void)lib_background;(void)lib_key;
 lib_publish(snapshot);
 assert(GET(snapshot,LIB_ADDR(27))==0);
 memcpy(controls,snapshot,sizeof controls);
 for(unsigned lap=0;lap<3;lap++){
  toggle(3,1); assert(iz_read_menu_mode()==IZ_MODE_IZ2S);
  toggle(3,2); assert(iz_read_menu_mode()==IZ_MODE_KAIHEN);
  toggle(3,0); assert(iz_read_menu_mode()==IZ_MODE_DUAL);
  toggle(4,2); assert(iz_read_menu_mode()==IZ_MODE_KAIHEN);
  toggle(4,1); assert(iz_read_menu_mode()==IZ_MODE_IZ2S);
  toggle(4,0); assert(iz_read_menu_mode()==IZ_MODE_DUAL);
 }
 assert(iz_save_menu_mode(IZ_MODE_KAIHEN));
 lib_publish(snapshot); memcpy(controls,snapshot,sizeof controls);
 assert(GET(snapshot,LIB_ADDR(27))==2);
 toggle(3,0); assert(iz_read_menu_mode()==IZ_MODE_DUAL);
 assert(iz_step_startup(IZ_MODE_INVALID,true)==IZ_MODE_DUAL);
 assert(iz_step_startup(IZ_MODE_INVALID,false)==IZ_MODE_DUAL);
 assert(!remove(IZ_MODE_FILE));
 puts("PASS: launcher preference callback and library settings");
}
