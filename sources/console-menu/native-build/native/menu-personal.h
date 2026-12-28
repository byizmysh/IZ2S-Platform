#pragma once
#include "menu-rollback.h"
#include "menu-cheese.h"
#include "menu-files.h"
#include <errno.h>
extern bool iz_archive_app(u32);
extern bool iz_restore_app(const char *);
extern void iz_app_diagnostic(u32,char[3][80]);
extern unsigned iz_file_handler(const char *,char[64]);
extern bool iz_file_action(unsigned,const char *,bool);
extern bool iz_file_supported(const char *);
extern unsigned iz_file_pending(void);
extern void iz_file_reset(void);
extern bool iz_is_media(u32);
extern bool iz_can_media(u32);
extern int iz_media_pick(u32,int,char[128]);
extern int iz_media_confirm(u32);
extern void iz_media_cancel(void);

// The last 32 KiB of the artwork reservation are outside the RGB565 plate.
// Eight 512x32 alpha masks at two bits per pixel. No card texture is reused.
#define PERSONAL_AT (1024u+0x1b8000u)
_Static_assert(LIB_ART_AT+LIB_ART_BYTES<=PERSONAL_AT,"personal labels overlap artwork");
_Static_assert(PERSONAL_AT+8*4096==1024u+0x1c0000u,"personal labels overflow");
static void personal_mask(u8 *buf,unsigned row,const char *text,bool connection){
 static u8 pixels[512*32];
 if(row>=8)return;
 memset(pixels,0,sizeof pixels);
 if(connection){
  extern void iz_ounce_activity_line(u8 *,unsigned,const char *,float);
  iz_ounce_activity_line(pixels,512,text,22);
 }else iz_ounce_label(pixels,512,32,text,22);
 u8 *dest=buf+PERSONAL_AT+row*4096;
 for(unsigned i=0;i<sizeof pixels;i+=4){
  unsigned value=0;
  for(unsigned j=0;j<4;j++)value|=((pixels[i+j]+42)/85)<<(j*2);
  dest[i/4]=value;
 }
}
static void personal_label(u8 *buf,unsigned row,const char *text){
 personal_mask(buf,row,text,false);
}
extern bool iz_games_tab(void);
extern unsigned iz_games_filter(bool);
static void personal_nav(u8 *dst){
 unsigned view=iz_profile_view();
 char hint[64];
 if(view==1)snprintf(hint,sizeof hint,"Recent launches");
 else if(view>=2)snprintf(hint,sizeof hint,"%s",iz_group_title(view-2));
 else if(iz_games_tab())snprintf(hint,sizeof hint,"Filter    %s",
    ((const char*[]){"All games","Switch 1","Switch 2","Switch 2 Edition","Ready","Check in BreRun"})[iz_games_filter(false)]);
 else snprintf(hint,sizeof hint,"Folders");
 W(dst,LIB_ADDR(62),!IZ_COLLECTIONS);
 W(dst,LIB_ADDR(63),!IZ_LIGHT_VIEW);
 personal_label(dst,6,hint);
 W(dst,LIB_ADDR(32),view);W(dst,LIB_ADDR(33),iz_light_mode());
}
enum { P_MAIN, P_GROUPS, P_EDITOR, P_RESTORE, P_MEDIA, P_GROUP_EDIT, P_CLEAR, P_MESSAGE, P_UNLINK,P_TOOLS,P_CHEESE,P_BROWSE,P_FILE,P_DIAG,P_ARCHIVE };
enum { A_PIN=1,A_GROUPS,A_EDIT,A_BACKUP,A_RESTORE,A_MEDIA,A_DELETE,
       A_FIRST_GROUP=10,A_APPLY_GROUPS=13,A_NAME,A_COVER,A_SAVE,A_RESET,
       A_CONFIRM_RESTORE,A_PREV,A_NEXT,A_LINK,A_RENAME,A_EARLIER,A_LATER,A_CLEAR,A_CONFIRM_CLEAR,A_BACK,A_UNLINK,A_REMOVE_LINK,A_MORE_GROUPS,A_HOME,A_HOME_REMOVE,A_TOOLS,A_CHEESE,A_OPEN_STORE,A_FOLDER,A_UP,A_MORE,A_ROOT,A_OPEN_FILE,A_PIN_FILE,A_SUGGESTED,A_INSPECT,A_ARCHIVE,A_CONFIRM_ARCHIVE,A_RECOVER_APP,A_ITEM=60 };
typedef struct {
 unsigned bank,slot,revision,page,group,mask,style,backup,rows,actions[6];
 char info[3][80];
 char id[64],name[17],path[512],version[16],previous[16],file[128],notice[64];
 bool media,can_pin,game,file_valid,native;
} PersonalDialog;
static PersonalDialog dialog_state;
static void personal_row(PersonalDialog *d,u8 *ctrl,unsigned action,const char *label){
 if(d->rows>=6)return;
 personal_label(ctrl,d->rows,label);
 d->actions[d->rows]=action;
 W(ctrl,LIB_ADDR(40+d->rows),action);d->rows++;
}
static void personal_rows(PersonalDialog *d,u8 *ctrl){
 char buf[96];
 d->rows=0;
 switch(d->page){
 case P_MAIN:
  personal_row(d,ctrl,A_PIN,iz_favorite_has(d->id)?"Unpin":"Pin to top");
  if(iz_simple_mode()){personal_row(d,ctrl,A_BACK,"Back");break;}
  if(IZ_COLLECTIONS&&d->native)personal_row(d,ctrl,A_GROUPS,"Folders");
  if(IZ_CARD_EDITOR)personal_row(d,ctrl,A_EDIT,"Edit card");
  if(d->native&&!d->game&&!d->media)personal_row(d,ctrl,A_TOOLS,"Files and maintenance");
  if(d->can_pin)personal_row(d,ctrl,A_MEDIA,"Open file with this app");
  if(d->native&&!d->game&&!d->media){
   if(!strncmp(d->path,"sdmc:/switch/",13)||!strncmp(d->path,"sdmc:/iz2s/modules/",19)){
    if(!iz_is_kaihen_menu(d->path))personal_row(d,ctrl,A_ARCHIVE,"Archive application");
   }
  }else if(!iz_is_kaihen_menu(d->path)&&strncasecmp(d->path,"sdmc:/brewstore/apps/",21))personal_row(d,ctrl,d->media?A_UNLINK:A_DELETE,d->media?"Remove shortcut":d->game?"Hide game shortcut":"Remove application");
  break;
 case P_ARCHIVE:
  personal_row(d,ctrl,A_BACK,"Cancel");
  personal_row(d,ctrl,A_CONFIRM_ARCHIVE,"Archive NRO and keep all data");
  break;
 case P_DIAG:personal_row(d,ctrl,A_BACK,"Back");break;
 case P_CHEESE:
  if(iz_tool_token(CHEESE_APP))personal_row(d,ctrl,A_OPEN_STORE,"Open Cheese");
  personal_row(d,ctrl,A_BACK,"Back");
  break;
 case P_BROWSE:
  for(unsigned i=0;i<4&&*browser.name[i];i++){
   snprintf(buf,sizeof buf,"%s%.36s",browser.folder[i]?"[+]  ":"      ",browser.name[i]);
   personal_row(d,ctrl,A_ITEM+i,buf);
  }
  if(browser.more||browser.off)personal_row(d,ctrl,A_MORE,browser.more?"Next files":"First files");
  personal_row(d,ctrl,A_UP,browser.dir[6]?"Parent folder":"Back");
  break;
 case P_FILE:{
  size_t n=strlen(browser.file);
  if(n>12&&!strcasecmp(browser.file+n-12,".nro.iztrash"))personal_row(d,ctrl,A_RECOVER_APP,"Restore archived application");
  char name[64];
  unsigned suggested=iz_file_handler(browser.file,name);
  if(suggested){
   snprintf(buf,sizeof buf,"Open in %.30s",name);
   personal_row(d,ctrl,A_SUGGESTED,buf);
  }
  if(d->can_pin&&iz_file_supported(browser.file)){
   personal_row(d,ctrl,A_OPEN_FILE,"Open with selected application");
   personal_row(d,ctrl,A_PIN_FILE,"Pin to Home with this application");
  }
  personal_row(d,ctrl,A_BACK,"Back to folder");
  break;}
 case P_TOOLS:
  personal_row(d,ctrl,A_INSPECT,"Check application file");
  personal_row(d,ctrl,A_FOLDER,"Open application folder");
  personal_row(d,ctrl,A_ROOT,"Browse SD card");
  personal_row(d,ctrl,A_CHEESE,"Updates and repair");
  if(d->backup==1)personal_row(d,ctrl,A_BACKUP,"Save app backup");
  if(d->backup==2){
   snprintf(buf,sizeof buf,"Restore backup   %.15s",d->previous);
   personal_row(d,ctrl,A_RESTORE,buf);
  }
  personal_row(d,ctrl,A_BACK,"Back");
  break;
 case P_GROUPS:
  for(unsigned i=0;i<3;i++){
   unsigned g=d->bank*3+i;
   snprintf(buf,sizeof buf,"[%s]   %s",d->mask&(1u<<g)?"x":"  ",iz_group_title(g));
   personal_row(d,ctrl,A_FIRST_GROUP+i,buf);
  }
  snprintf(buf,sizeof buf,"Next folders      %u / 4",d->bank+1);
  personal_row(d,ctrl,A_MORE_GROUPS,buf);
  personal_row(d,ctrl,A_APPLY_GROUPS,"Save collections");
  break;
 case P_GROUP_EDIT:
  if(d->group!=12)personal_row(d,ctrl,A_RENAME,"Rename collection");
  if(iz_card_groups(d->id)&(1u<<d->group)){
   personal_row(d,ctrl,A_EARLIER,"Move this card earlier");
   personal_row(d,ctrl,A_LATER,"Move this card later");
  }
  if(d->group==12)personal_row(d,ctrl,A_HOME_REMOVE,"Return to automatic order");
  else personal_row(d,ctrl,A_CLEAR,"Clear collection");
  break;
 case P_CLEAR:
  personal_row(d,ctrl,A_BACK,"Cancel");
  personal_row(d,ctrl,A_CONFIRM_CLEAR,"Remove all members and reset name");
  break;
 case P_EDITOR:
  snprintf(buf,sizeof buf,"Short title    %s",*d->name?d->name:"Original");
  personal_row(d,ctrl,A_NAME,buf);
  snprintf(buf,sizeof buf,"Cover    %s",((const char*[]){"Original","Ocean","Forest","Sunset"})[d->style]);
  personal_row(d,ctrl,A_COVER,buf);
  personal_row(d,ctrl,A_RESET,"Preview original");
  personal_row(d,ctrl,A_SAVE,"Save card");
  if(d->native)personal_row(d,ctrl,A_HOME,(d->mask&4096)?"Arrange on Home":"Prioritize on Home");
  break;
 case P_UNLINK:
  personal_row(d,ctrl,A_BACK,"Cancel");
  personal_row(d,ctrl,A_REMOVE_LINK,"Remove shortcut");
  break;
 case P_RESTORE:
  personal_row(d,ctrl,A_BACK,"Cancel");
  snprintf(buf,sizeof buf,"Restore %.15s over %.15s",d->previous,d->version);
  personal_row(d,ctrl,A_CONFIRM_RESTORE,buf);
  break;
 case P_MEDIA:
  if(d->file_valid){
   personal_row(d,ctrl,A_LINK,"Pin shortcut");
   personal_row(d,ctrl,A_PREV,"Previous file");
   personal_row(d,ctrl,A_NEXT,"Next file");
  }
  personal_row(d,ctrl,A_BACK,"Back");
  break;
 default:personal_row(d,ctrl,A_BACK,"Done");break;
 }
 W(ctrl,LIB_ADDR(31),d->rows);W(ctrl,LIB_ADDR(29),d->style);
 W(ctrl,LIB_ADDR(30),d->page);W(ctrl,LIB_ADDR(56),(unsigned char)d->name[0]);
}
static void personal_details(PersonalDialog *d,u8 *ctrl,const char *original){
 const char *a="",*b="",*e="";
 switch(d->page){
 case P_GROUPS:a="A   Toggle     X   Manage collection";b="Choose Save collections to apply.";break;
 case P_EDITOR:a="Original title";b=original;e="Only this launcher changes.";break;
 case P_UNLINK:a="Remove this shortcut?";b="The file and app stay on the SD card.";break;
 case P_RESTORE:a="Only the app file will be restored.";b="Older versions may not read newer data.";break;
 case P_MEDIA:a=d->file_valid?d->file:"No readable files in the media folder";
  b=d->file_valid?"Left / Right   Choose file":"Add media or documents to SD:/media";
  e="Only for apps that accept a file path.";break;
 case P_GROUP_EDIT:case P_CLEAR:a=iz_group_title(d->group);b="Group changes apply immediately.";e="Files and pins are unaffected.";break;
 case P_BROWSE:a="SD card";b=strlen(browser.dir)>42?browser.dir+strlen(browser.dir)-42:browser.dir;e=*browser.name[0]?"A   Open     B   Parent folder":"No visible files";break;
 case P_FILE:a=browser.text[0];b=browser.text[1];e=browser.text[2];break;
 case P_TOOLS:a="Application files";b=d->path;e="Changes apply to this SD card.";break;
 case P_ARCHIVE:a="Hide this app from the library?";b="The NRO stays in its folder as .iztrash.";e="Restore it from Browse SD card.";break;
 case P_DIAG:case P_CHEESE:a=d->info[0];b=d->info[1];e=d->info[2];break;
 case P_MESSAGE:a=d->notice;break;
 default:return;
 }
 u8 *dst=ctrl+IZ_SETTINGS_AT;memset(dst,0,IZ_SETTINGS_BYTES);
 iz_ounce_label(dst,512,32,a,21);iz_ounce_label(dst+512*32,512,32,b,20);
 iz_ounce_label(dst+512*64,512,32,e,18);
}
static void personal_open(PersonalDialog *d,const Entry *entry,unsigned slot,unsigned revision){
 memset(d,0,sizeof *d);d->slot=slot;d->revision=revision;iz_settings_id(entry,d->id);
 d->mask=iz_card_groups(d->id);d->style=iz_card_style(d->id);
 snprintf(d->name,sizeof d->name,"%s",iz_profile_title(d->id));
 if(entry->host!=3)return;
 d->native=true;
 u32 token=entry->platform_token;
 d->game=iz_ounce_apps_shortcut_status(token)!=0;d->media=iz_is_media(token);
 d->can_pin=IZ_FILE_CARDS&&iz_can_media(token);
 char author[64];u64 size;
 if(!d->media&&!d->game&&iz_ounce_apps_details(token,author,d->path,&size)&&IZ_APP_BACKUP&&
    iz_ounce_apps_version(token,d->version)&&!iz_is_kaihen_menu(d->path))
  d->backup=iz_rollback_probe(d->path,d->previous);
}
static void personal_keyboard(u8 *ctrl,unsigned target,const char *value){
 char field[20]={0};snprintf(field,sizeof field,"%.16s",value);
 W(ctrl,LIB_ADDR(35),target);W(ctrl,LIB_ADDR(36),strlen(field));
 memcpy(ctrl+LIB_ADDR(58),field,16);
}
static void personal_note(PersonalDialog *d,const char *text){
 d->page=P_MESSAGE;snprintf(d->notice,sizeof d->notice,"%s",text);
}
static bool personal_action(PersonalDialog *d,u8 *ctrl,const Entry *entry,unsigned command,unsigned row){
 const unsigned token=entry->platform_token;
 if(command==2){
  if(d->page==P_MEDIA)iz_media_cancel();
  if(d->page==P_FILE)d->page=P_BROWSE;
  else if(d->page==P_BROWSE&&browser.dir[6])return files_up();
  else if(d->page==P_BROWSE)d->page=P_TOOLS;
  else if(d->page==P_CHEESE||d->page==P_DIAG)d->page=P_TOOLS;
  else if(d->page==P_CLEAR)d->page=P_GROUP_EDIT;
  else if(d->page==P_GROUP_EDIT)d->page=P_GROUPS;
  else d->page=P_MAIN;
  if(d->page==P_MAIN){
   d->mask=iz_card_groups(d->id);d->style=iz_card_style(d->id);
   snprintf(d->name,sizeof d->name,"%s",iz_profile_title(d->id));
  }
  return true;
 }
 if(command==5){
  unsigned len=GET(ctrl,LIB_ADDR(36));if(len>16)return false;
  char name[17]={0};memcpy(name,ctrl+LIB_ADDR(58),len);
  while(len&&name[len-1]==' ')name[--len]=0;
  if(d->page==P_EDITOR){memcpy(d->name,name,sizeof name);return true;}
  if(d->page!=P_GROUP_EDIT||!iz_group_edit(d->group,name,false))return false;
  personal_nav(ctrl);return true;
 }
 if(row>=d->rows)return false;
 unsigned action=d->actions[row];
 if(command==3){
  if(d->page!=P_GROUPS||row>=3)return false;
  d->group=3*d->bank+row;d->page=P_GROUP_EDIT;return true;
 }
 if(command==6||command==7){
  if(d->page==P_MEDIA&&d->file_valid)action=command==6?A_PREV:A_NEXT;
  else if(action!=A_COVER)return false;
 }else if(command!=1)return false;
 switch(action){
 case A_SUGGESTED:case A_OPEN_FILE:case A_PIN_FILE:{
  char name[64];
  unsigned handler=action==A_SUGGESTED?iz_file_handler(browser.file,name):token;
  if(!iz_file_action(handler,browser.file,action==A_PIN_FILE))return false;
  if(action==A_PIN_FILE)personal_note(d,"File shortcut saved");
  else{W(ctrl,LIB_ADDR(47),4);W(ctrl,940,0);}
  return true;
 }
 case A_ROOT:case A_FOLDER:{
  char path[512]="sdmc:/";
  if(action==A_FOLDER){
   strcpy(path,d->path);char *slash=strrchr(path,'/');if(!slash)return false;
   *slash=0;
  }
  if(!files_read(path,0))return false;
  d->page=P_BROWSE;return true;
 }
 case A_UP:if(!browser.dir[6]){d->page=P_TOOLS;return true;}return files_up();
 case A_MORE:return files_read(browser.dir,browser.more?browser.off+4:0);
 case A_ITEM:case A_ITEM+1:case A_ITEM+2:case A_ITEM+3:
  if(!files_select(action-A_ITEM))return false;
  if(*browser.file)d->page=P_FILE;
  return true;
 case A_TOOLS:d->page=P_TOOLS;return true;
 case A_CONFIRM_ARCHIVE:
  if(!iz_archive_app(token)){personal_note(d,"Check FTP, SD and existing archives.");return true;}
  W(ctrl,940,0);return true;
 case A_RECOVER_APP:
  if(!iz_restore_app(browser.file)){personal_note(d,"Check the file and destination first.");return true;}
  W(ctrl,940,0);return true;
 case A_INSPECT:iz_app_diagnostic(token,d->info);d->page=P_DIAG;return true;
 case A_CHEESE:cheese_summary(d->path,d->info);d->page=P_CHEESE;return true;
 case A_OPEN_STORE:W(ctrl,LIB_ADDR(47),3);W(ctrl,940,0);return true;
 case A_PIN:
  if(!iz_favorite_set(d->id,!iz_favorite_has(d->id)))return false;
  break;
 case A_MORE_GROUPS:d->bank=(d->bank+1)%4;return true;
 case A_HOME:
  if(d->mask&4096){d->group=12;d->page=P_GROUP_EDIT;return true;}
  if(!iz_update_card(d->id,iz_profile_title(d->id),iz_card_style(d->id),iz_card_groups(d->id)|4096))return false;
  break;
 case A_HOME_REMOVE:
  if(!iz_update_card(d->id,iz_profile_title(d->id),iz_card_style(d->id),iz_card_groups(d->id)&4095))return false;
  break;
 case A_GROUPS:d->page=P_GROUPS;return true;
 case A_FIRST_GROUP:case A_FIRST_GROUP+1:case A_FIRST_GROUP+2:d->mask^=1u<<(3*d->bank+action-A_FIRST_GROUP);return true;
 case A_APPLY_GROUPS:case A_SAVE:
  if(!iz_update_card(d->id,d->name,d->style,d->mask))return false;
  break;
 case A_EDIT:d->page=P_EDITOR;return true;
 case A_RENAME:personal_keyboard(ctrl,2,iz_group_title(d->group));return true;
 case A_NAME:personal_keyboard(ctrl,1,d->name);return true;
 case A_COVER:d->style=(d->style+(command==6?3:1))%4;return true;
 case A_RESET:d->style=0;d->name[0]=0;return true;
 case A_CLEAR:d->page=P_CLEAR;return true;
 case A_CONFIRM_CLEAR:
  if(!iz_group_edit(d->group,"",true))return false;
  break;
 case A_EARLIER:case A_LATER:
  if(!iz_group_move(d->id,d->group,action==A_EARLIER?-1:1))return false;
  break;
 case A_UNLINK:d->page=P_UNLINK;return true;
 case A_REMOVE_LINK:
  if(d->page!=P_UNLINK||!iz_is_media(token))return false;
  W(ctrl,944,d->slot);W(ctrl,940,0);return true;
 case A_RESTORE:d->page=P_RESTORE;return true;
 case A_BACKUP:case A_CONFIRM_RESTORE:
  if(!iz_rollback_apply(d->path,action==A_BACKUP?1:2,d->version,d->previous))return false;
  if(action==A_CONFIRM_RESTORE){iz_ounce_apps_invalidate();iz_ounce_apps_order_changed();}
  personal_note(d,action==A_BACKUP?"Backup saved":"Previous version restored");
  return true;
 case A_MEDIA:{
  int err=iz_media_pick(token,0,d->file);
  d->file_valid=!err;d->page=P_MEDIA;
  if(err&&err!=ENOENT)personal_note(d,"Check the app and the media folder");
  return true;
 }
 case A_PREV:case A_NEXT:
  d->file_valid=iz_media_pick(token,action==A_PREV?-1:1,d->file)==0;return d->file_valid;
 case A_LINK:{
  if(!d->file_valid)return false;
  int err=iz_media_confirm(token);
  if(err){
   personal_note(d,err==ENOSPC?"Shortcut limit or SD card full":"Check the file and app, then try again");
   return true;
  }
  iz_ounce_apps_order_changed();personal_note(d,"File shortcut saved");return true;
 }
 case A_BACK:
  if(d->page==P_MESSAGE){
   W(ctrl,940,0);return true;
  }
  return personal_action(d,ctrl,entry,2,0);
 default:return false;
 }
 iz_ounce_apps_order_changed();W(ctrl,940,0);return true;
}
