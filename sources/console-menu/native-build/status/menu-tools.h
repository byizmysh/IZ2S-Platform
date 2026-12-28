#pragma once
extern void iz_monitor_yield(void);
extern void iz_handoff_event(const char *,u32,const char *);
static bool iz_external_writing(void){
 IzTransfer t;
 // A short monitor update is not itself a file transfer.
 for(unsigned i=0;i<4;i++){
   if(iz_transfer_read(&t))return t.active!=0;
   iz_monitor_yield();
 }
 return true;
}
extern void iz_tools_io(bool);

extern bool iz_tools_open(u64,bool);
extern int iz_tools_frame(u64,bool,int,int,u8 *,size_t);
extern void iz_tools_close(void);
extern bool iz_tools_poll(void);
extern bool iz_tools_busy(void);
extern void iz_tools_shutdown(void);

// IZ_SHARED_BYTES stays the public ABI size. Only the launcher VkBuffer
// has this private tail. It is never copied into an app or catalog snapshot.
extern unsigned iz_tools_layer(void);
extern void iz_tools_suppress(u64,bool);
static bool tools_visible;
static bool iz_tools_visible(void){return tools_visible;}
static bool iz_tools_enter(u8 *ctrl){
 if(tools_visible)return true;
 tools_visible=iz_tools_open(WG(ctrl,8),GET(ctrl,136)!=0);
 return tools_visible;
}
static int iz_tools_update(IzContext*c,u8*ctrl){
 u8 *plane=ctrl+IZ_SHARED_BYTES;
 const u64 keys=WG(ctrl,8);
 const bool tap=GET(ctrl,136)!=0;
 // The same settings dialog owns input on every tab.
 if(GET(ctrl,0x7e0020)||GET(ctrl,92)||(keys&16u)){
   iz_tools_suppress(keys,tap);
   return -2;
 }
 int dest=iz_tools_frame(keys,tap,GET(ctrl,160),GET(ctrl,164),plane+16,1920u*1080u*4u);
 if(dest<0){
   if(dest==-1)W(plane,0,iz_tools_layer());
   return dest;
 }
 if(dest==8){
   W(ctrl,124,tap);W(ctrl,0x7e0020,1);
   return -1;
 }
 tools_visible=false;
 W(plane,0,0);
 iz_tools_close();
 W(ctrl,124,0);W(ctrl,876,1);
 if(dest==6)W(ctrl,884,1); // Search the underlying library.
 if(dest==7)W(ctrl,LIB_ADDR(28),1); // Recent
 if(dest>=0&&dest<4){
  W(ctrl,880,dest);W(ctrl,884,0);W(ctrl,888,0);
  memset(ctrl+892,0,16);
  if(GET(ctrl,LIB_ADDR(32)))W(ctrl,LIB_ADDR(28),3);
 }
 iz_menu_changed(c);
 return dest;
}
