#pragma once
#include "ftp/monitor.h"
extern unsigned iz_tool_token(const char *);
#include "mtp.h"
extern void iz_ftp_close(void);
extern bool iz_ftp_listening(void);
extern const char *iz_ftp_transport(void);
static IzUsbStatus usb;
static bool resume_ftp;
static bool usb_active(void){return usb.phase!=MTP_OFF&&usb.phase!=MTP_FAILED;}
// Consume a single resume only after the USB worker has released the SD.
static bool take_ftp_resume(bool available,bool busy){
 if(!resume_ftp||usb_active()||!available||busy)return false;
 resume_ftp=false;
 return !iz_ftp_listening();
}
static bool usb_tick(u8 *ctrl,unsigned request,bool allowed,bool busy){
 iz_usb_poll(&usb);
 // Navigation leaves the current session alone. Only Y explicitly toggles MTP.
 if(request==2&&GET(ctrl,0x7e0020)&&!GET(ctrl,LIB_ADDR(10))){
  if(usb_active())iz_usb_request(false);
  else if(allowed&&!busy){
   resume_ftp=resume_ftp||iz_ftp_listening();
   iz_ftp_close();
   iz_usb_request(true);
  }
  iz_usb_poll(&usb);
 }
 bool changed=GET(ctrl,LIB_ADDR(57))!=usb.phase;
 W(ctrl,LIB_ADDR(57),usb.phase);
 return changed;
}
extern void iz_storage_summary(char[80],char[80]);

static unsigned transfer_progress(uint64_t bytes,uint64_t total){
 if(!total)return 1;
 if(bytes>=total)return 1002;
 return 2+(unsigned)((double)bytes/(double)total*1000.);
}
static void transfer_lines(char lines[3][112],bool receiving,const char *name,
                           uint64_t bytes,uint64_t total,uint64_t speed){
 snprintf(lines[0],112,"%s",receiving?"Receiving":"Sending");
 snprintf(lines[1],112,"%.90s",name);
 if(total)snprintf(lines[2],112,"%.1f / %.1f MiB   ·   %.1f MiB/s",bytes/1048576.,total/1048576.,speed/1048576.);
 else snprintf(lines[2],112,"%.1f MiB   ·   %.1f MiB/s",bytes/1048576.,speed/1048576.);
}
static bool connection_panel(IzContext *c,u8 *ctrl){
 static unsigned last_panel;
 unsigned panel=GET(ctrl,0x7e0020)?1+GET(ctrl,LIB_ADDR(10)):0;
 bool entered=last_panel!=panel;
 last_panel=panel;
 static char previous[6][112];
 static unsigned phase;
 static bool visible;
 static uint64_t next;
 if(!GET(ctrl,0x7e0020)||GET(ctrl,LIB_ADDR(10))){
  visible=false;
  if(panel==5&&entered){
   char space[80],apps[80];
   iz_storage_summary(space,apps);
   personal_label(ctrl,3,space);personal_label(ctrl,4,apps);
   memcpy((u8*)(uintptr_t)c->snapshot+PERSONAL_AT+3*4096,ctrl+PERSONAL_AT+3*4096,8192);
   iz_menu_changed(c);return true;
  }
  return false;
 }
 uint64_t now=WG(ctrl,0x700d70);
 if(visible&&phase==usb.phase&&now<next&&!GET(ctrl,LIB_ADDR(47)))return false;
 next=now+c->tick_hz/4;
 char lines[6][112]={{0}};
 unsigned progress=0;
 if(usb_active()){
  if(usb.phase==MTP_RX||usb.phase==MTP_TX){
   transfer_lines(lines+3,usb.phase==MTP_RX,usb.name,usb.bytes,usb.total,usb.rate);
   progress=transfer_progress(usb.bytes,usb.total);
  }else if(usb.phase==MTP_STOPPING){
   strcpy(lines[3],"Closing USB...");
   strcpy(lines[4],"Keep the cable connected.");
  }else{
   strcpy(lines[3],usb.phase==MTP_STARTING?"Starting USB...":usb.phase==MTP_WAIT?"Connect a USB data cable":"Connected to your computer");
   if(usb.phase==MTP_WAIT||usb.phase==MTP_STARTING){
    strcpy(lines[4],"Waiting for a USB connection.");
    strcpy(lines[5],resume_ftp?"Press B to return to FTP.":"Press B to cancel.");
   }else{
    strcpy(lines[4],"Open IZ2S on your computer.");
    strcpy(lines[5],"Choose Games, Apps or SD Card.");
   }
  }
 }else{
  IzTransfer x;
  if(!iz_transfer_read(&x))return false;
  if(x.active){
   transfer_lines(lines,x.upload,x.name,x.bytes,x.total,x.speed);
   progress=transfer_progress(x.bytes,x.total);
  }else{
   if(x.clients)snprintf(lines[0],112,"%s  ·  %u client%s connected",iz_ftp_transport(),x.clients,x.clients==1?"":"s");
   else snprintf(lines[0],112,"%s  ·  Waiting for a client",iz_ftp_transport());
   snprintf(lines[1],112,"In %.1f MiB   ·   Out %.1f MiB",x.received/1048576.,x.sent/1048576.);
   snprintf(lines[2],112,"%.63s",x.last[0]?x.last:"No active transfers");
  }
  if(usb.phase==MTP_FAILED){
   snprintf(lines[3],112,"USB error %08X",usb.error);
   snprintf(lines[4],112,"%s failed. Press Y to retry.",usb.stage?usb.stage:"USB");
  }else{
   strcpy(lines[3],"Transfer files over USB");
   strcpy(lines[4],"Games, Apps and SD Card on your PC.");
  }
  strcpy(lines[5],x.active?"Wait for FTP to finish.":iz_ftp_listening()?"MTP pauses FTP until you stop USB.":"");
 }
 const unsigned count=6;
 bool changed=phase!=usb.phase||GET(ctrl,LIB_ADDR(34))!=progress;
 phase=usb.phase;
 W(ctrl,LIB_ADDR(34),progress);
 W((u8*)(uintptr_t)c->snapshot,LIB_ADDR(34),progress);
 for(unsigned i=0;i<count;i++)if(!visible||strcmp(lines[i],previous[i])){
  personal_mask(ctrl,i,lines[i],true);strcpy(previous[i],lines[i]);changed=true;
 }
 visible=true;
 if(changed){memcpy((u8*)(uintptr_t)c->snapshot+PERSONAL_AT,ctrl+PERSONAL_AT,count*4096);iz_menu_changed(c);}
 return changed;
}
