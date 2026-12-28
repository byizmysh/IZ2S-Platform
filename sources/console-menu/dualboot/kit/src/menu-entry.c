/* Ordinary homebrew entry point. No HEN hooks, plugins or loader patches. */
#include <switch.h>
#include <stdint.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "menu-return.h"
#include "menu-view.h"

#define IZ_APP "sdmc:/iz2s/iz2s.nro"
#define STOCK_MENU "sdmc:/iz2s/backup/hbmenu.nro"
#define IZ_IMAGE "sdmc:/iz2s/assets/app.iza"
#define IZ_ROMFS "sdmc:/iz2s/assets/app.romfs"
#ifndef IZ_STOCK_SHORTCUT
#define IZ_STOCK_SHORTCUT 0
#endif

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

static bool regular_file(const char *path, uint64_t minimum) {
    struct stat s;
    return stat(path, &s)==0 && S_ISREG(s.st_mode) && s.st_size>=0 &&
           (uint64_t)s.st_size>=minimum;
}

/* The installer checks full hashes. At launch only inspect the NRO header;
 * the upstream loader performs its normal mapping and compatibility checks. */
static bool nro_available(const char *path) {
    if (!regular_file(path, 128)) return false;
    FILE *f=fopen(path,"rb");
    if (!f) return false;
    unsigned char h[128];
    const bool read=fread(h,1,sizeof(h),f)==sizeof(h) && !ferror(f);
    const bool closed=fclose(f)==0;
    if (!read || !closed || memcmp(h+16,"NRO0",4)) return false;
    const uint32_t size=le32(h+24);
    if (size<128 || size>256u*1024*1024) return false;
    uint64_t end=0;
    for (unsigned i=0;i<3;i++) {
        const uint32_t offset=le32(h+32+8*i), bytes=le32(h+36+8*i);
        if (offset<end || (uint64_t)offset+bytes>size) return false;
        end=(uint64_t)offset+bytes;
    }
    return end==size && regular_file(path,size);
}

typedef struct { Framebuffer framebuffer; bool graphical, text; } MenuDisplay;

static void display_open(MenuDisplay *display) {
    memset(display,0,sizeof(*display));
    Result rc=framebufferCreate(&display->framebuffer,nwindowGetDefault(),
        IZ_MENU_WIDTH,IZ_MENU_HEIGHT,PIXEL_FORMAT_RGBA_8888,2);
    if(R_SUCCEEDED(rc)) rc=framebufferMakeLinear(&display->framebuffer);
    if(R_SUCCEEDED(rc)) display->graphical=true;
    else {
        if(display->framebuffer.has_init)framebufferClose(&display->framebuffer);
        display->text=consoleInit(NULL)!=NULL;
    }
}
static void display_close(MenuDisplay *display) {
    if(display->graphical)framebufferClose(&display->framebuffer);
    else if(display->text)consoleExit(NULL);
}
static void display_draw(MenuDisplay *display,const IzMenuView *view) {
    if(display->graphical) {
        u32 stride=0;uint32_t *pixels=framebufferBegin(&display->framebuffer,&stride);
        bool drawn=pixels&&iz_menu_draw(pixels,stride,view);
        if(pixels)framebufferEnd(&display->framebuffer);
        if(drawn)return;
        framebufferClose(&display->framebuffer);display->graphical=false;
        display->text=consoleInit(NULL)!=NULL;
    }
    /* Preserve a usable menu if the graphical surface cannot be created. */
    if(!display->text)return;
    consoleClear();
    if(view->settings) {
        printf("\n  Startup menu\n\n  %s DualBoot\n  %s IZ2S only\n  %s KaiHEN only\n\n  A: save    B: cancel\n",
            view->selected==IZ_MODE_DUAL?">":" ",view->selected==IZ_MODE_IZ2S?">":" ",
            view->selected==IZ_MODE_KAIHEN?">":" ");
        if(view->error) printf("  Could not save. Check the SD card.\n");
        consoleUpdate(NULL);
        return;
    }
    printf("\n  IZ2S / KaiHEN\n  DualBoot menu\n\n");
    printf("  %s IZ2S%s\n\n",view->selected==0?">":" ",view->launcher?"":"  [unavailable]");
    printf("  %s Original KaiHEN menu%s\n\n",view->selected==1?">":" ",view->stock?"":"  [unavailable]");
    if(!view->fatal)printf("  D-pad: choose    A: open    B: select KaiHEN\n\n");
    else if(view->stock)printf("  Release the buttons, then press A for the original KaiHEN menu.\n\n");
    printf("  Close this application from HOME to return to the console.\n");
    if(view->invalid_mode)printf("\n  Invalid mode setting. Choose a mode in the launcher settings.\n");
    if(!view->launcher||!view->stock)printf("\n  Repair missing menu files using IZ2S Panel.\n");
    if(view->error)printf("\n  Could not open menu: 0x%08lx\n",(unsigned long)view->error);
    consoleUpdate(NULL);
}

static int show_error(Result result, bool stock) {
    MenuDisplay display;display_open(&display);
    IzMenuView view={.selected=1,.stock=stock&&envHasNextLoad(),.fatal=true,.error=result};
    display_draw(&display,&view);
    PadState pad;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    bool released=false;
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (!(padGetButtons(&pad)&HidNpadButton_A)) released=true;
        if (released && stock && envHasNextLoad() && (padGetButtonsDown(&pad)&HidNpadButton_A)) {
            Result rc=envSetNextLoad(STOCK_MENU,STOCK_MENU);
            if (R_SUCCEEDED(rc)) { display_close(&display); return 0; }
            view.error=rc;display_draw(&display,&view);
        }
        svcSleepThread(16666667);
    }
    display_close(&display);
    return (int)result;
}

/* Both choices are ordinary NRO launches under the existing KaiHEN loader.
 * No game interception, services, worker threads or recurring SD scans. */
static int choose_menu(bool launcher, bool stock, bool invalid_mode) {
    MenuDisplay display;display_open(&display);
    PadState pad;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    unsigned selected=launcher ? 0 : 1;
    bool released=false, redraw=true;
    Result error=0;
    const uint64_t controls=HidNpadButton_A|HidNpadButton_B|
        HidNpadButton_Up|HidNpadButton_Down|HidNpadButton_Left|HidNpadButton_Right;
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (!(padGetButtons(&pad)&controls)) released=true;
        uint64_t down=released ? padGetButtonsDown(&pad) : 0;
        unsigned previous=selected;
        const bool left=(down&(HidNpadButton_Left|HidNpadButton_Up))!=0;
        const bool right=(down&(HidNpadButton_Right|HidNpadButton_Down))!=0;
        if(left!=right)selected=right?1:0;
        if (down&HidNpadButton_B)selected=1;
        if(selected!=previous)redraw=true;
        if ((down&HidNpadButton_A) && (selected==0 ? launcher : stock)) {
            const char *path=selected==0 ? IZ_APP : STOCK_MENU;
            error=envSetNextLoad(path,path);
            if (R_SUCCEEDED(error)) { display_close(&display); return 0; }
            redraw=true;
        }
        if (redraw) {
            IzMenuView view={.selected=selected,.launcher=launcher,.stock=stock,
                .invalid_mode=invalid_mode,.error=error};
            display_draw(&display,&view);
            redraw=false;
        }
        svcSleepThread(16666667);
    }
    display_close(&display);
    return 0;
}

static int startup_settings(bool stock) {
    MenuDisplay display;display_open(&display);
    PadState pad;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    enum IzMenuMode mode=iz_read_menu_mode();
    IzMenuView view={.settings=true,.current=mode,.selected=mode==IZ_MODE_INVALID?IZ_MODE_DUAL:mode,
                     .launcher=true,.stock=true};
    bool released=false, redraw=true, done=false;
    const u64 left=HidNpadButton_Left|HidNpadButton_Up, right=HidNpadButton_Right|HidNpadButton_Down;
    while(appletMainLoop()){
        if(redraw){display_draw(&display,&view);redraw=false;}
        padUpdate(&pad);
        if(!(padGetButtons(&pad)&(left|right|HidNpadButton_A|HidNpadButton_B)))released=true;
        const u64 down=released?padGetButtonsDown(&pad):0;
        if(down&HidNpadButton_B){done=true;break;}
        if(down&(left|right)){
            if(!!(down&left)!=!!(down&right))
                view.selected=iz_step_startup(view.selected,(down&left)!=0);
            view.error=0;redraw=true;
        }else if(down&HidNpadButton_A){
            if(iz_save_menu_mode((enum IzMenuMode)view.selected)){done=true;break;}
            view.error=1;redraw=true;
        }
        svcSleepThread(16666667);
    }
    display_close(&display);
    if(done && stock && envHasNextLoad())envSetNextLoad(STOCK_MENU,STOCK_MENU);
    return 0;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    const bool stock=nro_available(STOCK_MENU);
    if (IZ_STOCK_SHORTCUT==2) return startup_settings(stock);
    if (IZ_STOCK_SHORTCUT) {
        if (!stock || !envHasNextLoad()) return show_error(0xe901,stock);
        Result rc=envSetNextLoad(STOCK_MENU,STOCK_MENU);
        return R_FAILED(rc) ? show_error(rc,stock) : 0;
    }
    const uint32_t last=envGetLastLoadResult();
    const bool launcher=nro_available(IZ_APP);
    const bool resources=regular_file(IZ_IMAGE,512) && regular_file(IZ_ROMFS,80);
    const enum IzMenuMode mode=iz_read_menu_mode();
    enum IzMenuRoute route=iz_menu_start(mode,envHasNextLoad(),launcher,resources,stock,last);
    route=iz_consume_app_return(route,mode,launcher && resources);
    if (route==IZ_ROUTE_ERROR) return show_error(last ? last : 0xe901,stock);
    if (route==IZ_ROUTE_CHOOSE) return choose_menu(launcher&&resources,stock,mode==IZ_MODE_INVALID);
    const char *path=route==IZ_ROUTE_LAUNCHER ? IZ_APP : STOCK_MENU;
    Result rc=envSetNextLoad(path,path);
    if (R_FAILED(rc)) return show_error(rc,stock);
    return 0;
}
