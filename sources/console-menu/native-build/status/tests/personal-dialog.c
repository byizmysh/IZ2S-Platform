/* Link native/menu-favorites.c with -Inative. Run in an empty temporary directory.
 * The shader writes one-based selection slots and an independent request word.
 * Only platform I/O and rasterization are substituted; the menu and profile
 * handlers below are the ones used by the native launcher. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "menu-favorites.h"
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint64_t u64;
enum { IZ_APP_NATIVE=1,IZ_APP_PRIVATE_128=2,IZ_APP_AUDIO_OUT=4,IZ_APP_ASSETS=8,
       IZ_APP_ENGINE_IMAGE=16,IZ_APP_COOPERATIVE=32,IZ_APP_SB4_COMPAT=1024 };
typedef struct {char name[64],id[48];u32 total_bytes,repeat,private_bytes,flags,version;} IzAppHeader;
typedef struct {IzAppHeader h;char folder[48];u32 host,platform_token;} Entry;
typedef struct {u64 controls,snapshot;u32 count,catalog_revision;void (*platform_title)(void *,const char *);u64 tick_hz;} IzContext;
#define IZ_TILE_BYTES 131072u
#define MENU_TILES_AT (1024+2097152)
#define W(p,o,v) (*(u32*)((u8*)(p)+(o))=(u32)(v))
#define GET(p,o) (*(u32*)((u8*)(p)+(o)))
enum { SHARED=8388608, HD_TYPE_WORD=25639, HD_TINT_WORD=25640,
       STYLE_WORD=25642, ALIAS_WORD=25643 };
bool iz_restore_cursor(IzCursor *x,unsigned *y){(void)x;(void)y;return false;}
unsigned iz_file_handler(const char *p,char name[64]){(void)p;(void)name;return 0;}
bool iz_file_action(unsigned t,const char *p,bool b){(void)t;(void)p;(void)b;return false;}
bool iz_file_supported(const char *p){(void)p;return false;}
unsigned iz_tool_token(const char *s){return *s!=0;}
unsigned iz_visible_count(void){return 2;}
bool iz_archive_app(u32 token){return token!=0;}
bool iz_restore_app(const char *p){return p!=NULL;}
void iz_app_diagnostic(u32 token,char info[3][80]){(void)token;strcpy(info[0],"NRO");}
bool iz_games_tab(void){return false;}
unsigned iz_games_filter(bool next){static unsigned n;if(next)n=(n+1)%6;return n;}
bool iz_filter_changed(unsigned t,const char *s){(void)t;(void)s;return false;}
static bool reorder,media;
static unsigned renders,edits,rebuilds,invalidations;
static void iz_menu_changed(IzContext *c){++edits;W(c->controls,108,edits);W(c->snapshot,108,edits);}
static void title(void *tile,const char *name){snprintf(tile,64,"%.63s",name);}
bool iz_ounce_apps_details(u32 token,char author[64],char path[512],u64 *bytes){
    assert(token==42||token==43);
    strcpy(author,"Author");*bytes=1048576;
    strcpy(path,token==42?"sdmc:/switch/test/test.nro":"sdmc:/switch/KaiHEN-Menu/hbmenu.nro");
    return true;
}
bool iz_ounce_apps_version(u32 token,char version[16]){assert(token==42||token==43);strcpy(version,"1.0");return true;}
bool iz_ounce_apps_order_pending(void){return reorder;}
void iz_ounce_apps_order_changed(void){reorder=true;}
void iz_ounce_label(u8 *p,unsigned w,unsigned h,const char *s,float size){
    assert(s&&w==512&&h==32&&size>0);memset(p,0,w*h);p[0]=*s?255:0;renders++;
}
void iz_ounce_activity_line(u8 *p,unsigned w,const char *s,float size){
    iz_ounce_label(p,w,32,s,size);
}
u32 iz_ounce_apps_shortcut_status(u32 token){(void)token;return 0;}
#include "brerun-detail.h"
unsigned iz_ounce_detail_title(u8 *p,const char *s){(void)p;(void)s;return 0;}
bool iz_ounce_card_text(u8 *p,unsigned l,unsigned r,const char *s,float z,bool e){
    (void)p;(void)l;(void)r;(void)s;(void)z;(void)e;return false;
}
bool iz_ounce_apps_read_detail(u32 token,BrerunDetail *d){(void)token;(void)d;return false;}
bool iz_ounce_apps_shortcut_details(u32 token,char a[32],char b[16],char d[16]){
    (void)token;(void)a;(void)b;(void)d;return false;
}
bool iz_ounce_apps_split_candidate(u32 token,const char *id){return token==42&&!strcmp(id,"nro-test");}
void iz_ounce_apps_invalidate(void){++invalidations;}
void iz_catalog_rebuild(void){++rebuilds;}
bool iz_is_media(u32 token){return media&&token==42;}
bool iz_can_media(u32 token){return !media&&token==42;}
int iz_media_pick(u32 t,int d,char out[128]){(void)t;(void)d;(void)out;return 1;}
int iz_media_confirm(u32 t){(void)t;return 1;}
void iz_media_cancel(void){}
#include "menu-app-settings.h"
#define WG(p,o) (*(u64*)((u8*)(p)+(o)))
#include "menu-connections.h"
static IzTransfer ftp;
static unsigned closes,usb_phase;
bool iz_ftp_listening(void){return !closes;}
void iz_ftp_close(void){closes++;}
void iz_usb_poll(IzUsbStatus *out){*out=(IzUsbStatus){.phase=usb_phase};}
void iz_usb_request(bool enable){usb_phase=enable?MTP_WAIT:MTP_OFF;}
const char *iz_ftp_transport(void){return "Wi-Fi";}
bool iz_transfer_read(IzTransfer *out){*out=ftp;return true;}
void iz_storage_summary(char space[80],char apps[80]){strcpy(space,"SD");strcpy(apps,"NRO");}

static Entry entries[]={
    {.h={.name="Test app"},.folder="nro-test",.host=3,.platform_token=42},
    {.h={.name="Menu"},.folder="nro-menu",.host=3,.platform_token=43},
};
static u8 *ctrl,*snap;
static IzContext c;
static unsigned page;
static bool tick(void){return iz_settings_tick(&c,entries,page);}
static void publish(void){
    c.catalog_revision+=2;
    memcpy(snap,ctrl,1024);
    for(unsigned i=0;i<c.count;i++){
        u8 *tile=snap+MENU_TILES_AT+i*IZ_TILE_BYTES;
        title(tile,entries[i].h.name);
        W(tile,HD_TYPE_WORD*4,0x32444849u);W(tile,HD_TINT_WORD*4,0x9e876543u);
    }
    iz_settings_publish(&c,entries);
    assert(GET(snap,LIB_ADDR(26))==2);
    assert(!memcmp(snap+IZ_LABELS_AT,iz_menu_labels,sizeof iz_menu_labels));
    assert(!memcmp(snap+LIB_LABEL_AT,library_labels,sizeof library_labels));
    memcpy(ctrl,snap,SHARED);
    reorder=false;
}
static void check_tile(unsigned style,const char *alias,const char *visible){
    u8 *tile=ctrl+MENU_TILES_AT;
    assert(GET(tile,HD_TYPE_WORD*4)==0x32444849u);
    assert(GET(tile,HD_TINT_WORD*4)==0x9e876543u);
    assert(GET(tile,STYLE_WORD*4)==style);
    char lower[16]={0};memcpy(lower,alias,strlen(alias));
    assert(!memcmp(tile+ALIAS_WORD*4,lower,sizeof lower));
    assert(!strcmp((char*)tile,visible));
}
static void open_y(void){
    W(ctrl,940,IZ_SETTINGS_FLAG|1u);W(ctrl,LIB_ADDR(31),0);
    assert(tick());assert(GET(ctrl,LIB_ADDR(30))==P_MAIN);
    unsigned before=renders;
    assert(!tick()&&renders==before);
}
static void close_y(void){
    W(ctrl,940,0);tick();
    assert(!GET(ctrl,LIB_ADDR(31))&&!GET(ctrl,LIB_ADDR(35)));
}
static void send_row(unsigned op,unsigned row){
    assert(row<GET(ctrl,LIB_ADDR(31)));
    W(ctrl,940,IZ_SETTINGS_FLAG|1u|(row<<8));
    W(ctrl,944,IZ_SETTINGS_FLAG|1u|(op<<8));
    assert(tick());assert(!GET(ctrl,944));
    assert(!(GET(ctrl,940)&0x40000000u));
}
static void choose(unsigned action){
    unsigned n=GET(ctrl,LIB_ADDR(31));
    assert(n&&n<=6);
    for(unsigned i=0;i<n;i++)if(GET(ctrl,LIB_ADDR(40+i))==action){send_row(1,i);return;}
    assert(!"requested menu action is missing");
}
static void keyboard(const char *text,unsigned target){
    assert(GET(ctrl,LIB_ADDR(35))==target&&strlen(text)<=16);
    memset(ctrl+LIB_ADDR(58),0,16);memcpy(ctrl+LIB_ADDR(58),text,strlen(text));
    W(ctrl,LIB_ADDR(35),0);W(ctrl,LIB_ADDR(36),strlen(text));send_row(5,0);
}
static void editor(void){
    open_y();choose(A_EDIT);assert(GET(ctrl,LIB_ADDR(30))==P_EDITOR);
    choose(A_NAME);keyboard("Temp  ",1);assert(!strcmp((char*)ctrl+MENU_TILES_AT,"Temp"));
    choose(A_COVER);assert(GET(ctrl,LIB_ADDR(29))==1);
    assert(!*iz_profile_title("nro-test")&&!iz_card_style("nro-test"));
    send_row(2,0);assert(GET(ctrl,LIB_ADDR(30))==P_MAIN);
    check_tile(0,"","Test app");close_y();
    open_y();choose(A_EDIT);choose(A_NAME);keyboard("Name123456789012",1);
    send_row(6,1);assert(GET(ctrl,LIB_ADDR(29))==3);
    send_row(7,1);assert(!GET(ctrl,LIB_ADDR(29)));
    choose(A_COVER);choose(A_SAVE);
    assert(!GET(ctrl,940)&&reorder);
    iz_profile_begin();iz_profile_ready();publish();
    check_tile(1,"Name123456789012","Name123456789012");
    open_y();choose(A_EDIT);choose(A_RESET);
    assert(!strcmp((char*)ctrl+MENU_TILES_AT,"Test app"));
    send_row(2,0);close_y();check_tile(1,"Name123456789012","Name123456789012");
}
static void groups(void){
    open_y();choose(A_GROUPS);choose(A_FIRST_GROUP);send_row(2,0);
    assert(!iz_card_groups("nro-test"));
    choose(A_GROUPS);choose(A_FIRST_GROUP);choose(A_FIRST_GROUP+2);choose(A_APPLY_GROUPS);
    assert(reorder&&iz_card_groups("nro-test")==5);publish();
    open_y();choose(A_GROUPS);send_row(3,0);choose(A_RENAME);keyboard("Travel kit",2);
    assert(!strcmp(iz_group_title(0),"Travel kit"));
    choose(A_CLEAR);choose(A_BACK);assert(iz_card_groups("nro-test")==5);
    choose(A_CLEAR);choose(A_CONFIRM_CLEAR);assert(iz_card_groups("nro-test")==4);
    assert(!strcmp(iz_group_title(0),"Weekend"));
    publish();check_tile(1,"Name123456789012","Name123456789012");
}
static void cancelled_keyboard(void){
    open_y();choose(A_EDIT);choose(A_NAME);
    assert(GET(ctrl,LIB_ADDR(35))==1);
    /* The keyboard borrowed the previous search query when the page changed. */
    u32 saved[6]={3,0x636261u,0,0,0,8};
    memcpy(ctrl+LIB_ADDR(48),saved,sizeof saved);
    W(ctrl,884,1);W(ctrl,888,5);W(ctrl,892,0x77777777u);
    c.catalog_revision+=2;assert(tick());
    assert(!GET(ctrl,940)&&!GET(ctrl,884)&&!GET(ctrl,LIB_ADDR(35)));
    assert(!memcmp(ctrl+888,saved,sizeof saved));
    assert(!strcmp(iz_profile_title("nro-test"),"Name123456789012"));
    W(ctrl,888,0);memset(ctrl+892,0,20);publish();
}
static void special_cards(void){
    Entry original=entries[0];
    entries[0]=(Entry){.folder="local",.h={.name="Local",.id="local",.version=2,.private_bytes=64}};
    publish();open_y();
    for(unsigned i=0;i<GET(ctrl,LIB_ADDR(31));i++)
        assert(GET(ctrl,LIB_ADDR(40+i))!=A_GROUPS);
    close_y();
    entries[0]=original;media=true;publish();
    open_y();choose(A_UNLINK);assert(GET(ctrl,LIB_ADDR(30))==P_UNLINK);
    choose(A_BACK);assert(!GET(ctrl,944));
    choose(A_UNLINK);
    assert(GET(ctrl,LIB_ADDR(41))==A_REMOVE_LINK);
    W(ctrl,940,IZ_SETTINGS_FLAG|1u|(1u<<8));W(ctrl,944,IZ_SETTINGS_FLAG|1u|(1u<<8));
    assert(tick()&&!GET(ctrl,940));
    /* Only an explicit confirmation may forward an ordinary removal request. */
    assert(GET(ctrl,944)==1);W(ctrl,944,0);
    media=false;publish();
}
static void views(void){
    page=3;
    W(ctrl,880,1);W(ctrl,888,3);memcpy(ctrl+892,"abc",4);W(ctrl,80,1);
    W(ctrl,LIB_ADDR(28),1);assert(tick()&&reorder);
    assert(iz_profile_view()==1&&!GET(ctrl,888));
    page=personal_page(page);assert(!page);publish();
    assert(personal_index(entries,2,1)==0&&GET(ctrl,LIB_ADDR(32))==1);
    W(ctrl,LIB_ADDR(28),1);assert(tick()&&reorder);
    page=personal_page(page);assert(page==3);publish();
    assert(personal_index(entries,2,0)==1);
    assert(!iz_profile_view()&&GET(ctrl,880)==1&&GET(ctrl,888)==3&&!memcmp(ctrl+892,"abc",4));
    for(unsigned i=2;i<=4;i++){
        W(ctrl,LIB_ADDR(28),2);assert(tick());page=personal_page(page);publish();
        assert(iz_profile_view()==i&&GET(ctrl,LIB_ADDR(32))==i);
        assert(personal_index(entries,2,1)==0);
    }
    W(ctrl,LIB_ADDR(28),3);assert(tick());page=personal_page(page);publish();
    assert(!iz_profile_view());
}
static void preferences(void){
    assert(!lib_background(&c,entries));
    W(ctrl,LIB_ADDR(8),7);assert(tick()&&iz_simple_mode());publish();
    open_y();assert(GET(ctrl,LIB_ADDR(31))==2);close_y();
    W(ctrl,LIB_ADDR(8),7);assert(tick()&&!iz_simple_mode());publish();
    for(unsigned i=1;i<=3;i++){
        W(ctrl,LIB_ADDR(8),3);assert(tick());
        assert(GET(ctrl,LIB_ADDR(27))==i%3&&(unsigned)iz_read_menu_mode()==i%3);
    }
    W(ctrl,LIB_ADDR(8),5);assert(tick()&&iz_light_mode()&&reorder);publish();
    assert(GET(ctrl,LIB_ADDR(33))==1);
    W(ctrl,LIB_ADDR(8),6);assert(tick()&&rebuilds==1&&invalidations==2);
    W(ctrl,LIB_ADDR(8),5);assert(tick()&&!iz_light_mode());publish();
}
static void pin_and_stale_request(void){
    open_y();choose(A_PIN);assert(!GET(ctrl,940)&&reorder);publish();
    assert(GET(ctrl+MENU_TILES_AT,IZ_FAVORITE_AT)==0x46415631u);
    assert(!tick()&&iz_favorite_has("nro-test"));
    open_y();W(ctrl,944,IZ_SETTINGS_FLAG|2u|(1u<<8));assert(tick());
    assert(!GET(ctrl,944)&&iz_favorite_has("nro-test")&&!iz_favorite_has("nro-menu"));
    c.catalog_revision+=2;send_row(1,0);
    assert(!GET(ctrl,940)&&iz_favorite_has("nro-test"));
    W(ctrl,944,1);tick();assert(GET(ctrl,944)==1);W(ctrl,944,0);
}
int main(void){
    assert(!mkdir("sdmc:",0700));
    ctrl=calloc(1,SHARED);snap=calloc(1,SHARED);assert(ctrl&&snap);
    c=(IzContext){(u64)(uintptr_t)ctrl,(u64)(uintptr_t)snap,2,2,title,1000};
    iz_profile_begin();iz_profile_ready();
    memset(snap+0x7f0000,0x55,64);
    publish();check_tile(0,"","Test app");
    pin_and_stale_request();editor();groups();cancelled_keyboard();special_cards();views();preferences();
    for(unsigned i=0;i<64;i++)assert(ctrl[0x7f0000+i]==0x55);
    remember_position(ctrl,"nro-test");
    W(ctrl,0x7e0020,1);W(ctrl,LIB_ADDR(10),0);
    assert(!usb_tick(ctrl,0,true,false));
    assert(connection_panel(&c,ctrl)&&!connection_panel(&c,ctrl));
    ftp.active=1;ftp.upload=true;WG(ctrl,0x700d70)=300;
    assert(!usb_tick(ctrl,2,true,true)&&!closes&&connection_panel(&c,ctrl));
    assert(GET(ctrl,LIB_ADDR(34))==1);
    assert(transfer_progress(0,10)==2&&transfer_progress(5,10)==502);
    assert(transfer_progress(12,10)==1002&&transfer_progress(9,0)==1);
    ftp.active=0;WG(ctrl,0x700d70)=600;
    assert(usb_tick(ctrl,2,true,false)&&closes==1&&usb_active()&&resume_ftp);
    usb_phase=MTP_FAILED;
    assert(usb_tick(ctrl,0,true,false)&&!usb_active()&&resume_ftp);
    assert(GET(ctrl,0x7e0020)&&!GET(ctrl,LIB_ADDR(10))&&connection_panel(&c,ctrl));
    assert(!take_ftp_resume(false,false)&&!take_ftp_resume(true,true));
    assert(take_ftp_resume(true,false)&&!take_ftp_resume(true,false));
    assert(usb_tick(ctrl,2,true,false)&&closes==2&&usb_active()&&!resume_ftp);
    resume_ftp=true;
    assert(!take_ftp_resume(true,false));
    W(ctrl,0x7e0020,0);
    assert(!usb_tick(ctrl,0,true,false)&&usb_active()&&!GET(ctrl,0x7e0020));
    W(ctrl,0x7e0020,1);assert(usb_tick(ctrl,2,true,false)&&!usb_active());
    assert(take_ftp_resume(true,false)&&!take_ftp_resume(true,false));
    W(ctrl,0x7e0020,1);
    assert(usb_tick(ctrl,2,true,false)&&usb_active());
    assert(connection_panel(&c,ctrl));
    assert(!GET(ctrl,LIB_ADDR(34)));
    usb_phase=MTP_TX;assert(usb_tick(ctrl,0,true,false)&&connection_panel(&c,ctrl));
    assert(usb_tick(ctrl,2,true,false)&&!usb_active()&&connection_panel(&c,ctrl));
    W(ctrl,LIB_ADDR(10),4);assert(connection_panel(&c,ctrl));
    W(ctrl,LIB_ADDR(10),2);assert(!connection_panel(&c,ctrl));
    assert(!mkdir(CHEESE_ROOT,0700));
    FILE *f=fopen(CHEESE_ROOT "/installed-nro.tsv","w");assert(f);
    fprintf(f,"player\tnro\t%064d\n",1);assert(!fclose(f));
    f=fopen(CHEESE_ROOT "/remote.tsv","w");assert(f);
    fputs("app\tplayer\tnro-zip\t1.2.3\tdata\n",f);assert(!fclose(f));
    char summary[3][80];cheese_summary("sdmc:/switch/player/player.nro",summary);
    assert(strstr(summary[1],"1.2.3"));
    assert(files_read(CHEESE_ROOT,0)&&files_select(0)&&browser.bytes>0);
    assert(!files_read("sdmc:/iz2s/../",0));
    free(ctrl);free(snap);
    puts("Y dialog, alias preview/save/cancel, groups, views, startup and light mode passed");
    return 0;
}
