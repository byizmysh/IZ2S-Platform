/* Host harness for the exact return record and selector functions. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
typedef uint64_t u64;
typedef struct { int64_t time_point; unsigned char source_id[16]; } TimeSteadyClockTimePoint;
static u64 pid=10, applet=22;
static int unavailable=0, read_only=0;
static unsigned char clock_id=8;
static int timeGetStandardSteadyClockTimePoint(TimeSteadyClockTimePoint *point) {
    point->source_id[0]=clock_id;
    return unavailable;
}
static u64 appletGetAppletResourceUserId(void) { return applet; }
static int svcGetProcessId(u64 *out, int handle) { assert(handle==1); *out=pid;return 0; }
static int try_remove(const char *file) {return read_only ? -1 : remove(file);}
#define remove try_remove
#define R_FAILED(x) ((x)!=0)
#define CUR_PROCESS_HANDLE 1
#define IZ_CONFIG_DIR "./"
#include "../src/menu-return.h"
#undef remove
static void save(const char *path,const char *text) {
    FILE *f=fopen(path,"wb"); assert(f);assert(fputs(text,f)>=0);assert(!fclose(f));
}
static enum IzMenuRoute enter(int ready,int rc) {
    enum IzMenuMode mode=iz_read_menu_mode();
    return iz_consume_app_return(iz_menu_start(mode,true,true,ready,true,rc),mode,ready);
}
int main(void) {
    save("menu-mode.txt","dual\n");
    assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    for(int i=0;i<5;i++){
        iz_arm_app_return(); assert(enter(1,0)==IZ_ROUTE_LAUNCHER);
        assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    }
    iz_arm_app_return();pid++;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();clock_id++;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();applet++;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();assert(enter(0,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();assert(enter(1,1)==IZ_ROUTE_ERROR);
    assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();unavailable=1;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();unavailable=0;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();read_only=1;assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    read_only=0;remove(IZ_RETURN_FILE);
    save(IZ_RETURN_FILE,"cut");assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();FILE *f=fopen(IZ_RETURN_FILE,"ab");assert(f);fputc(1,f);fclose(f);
    assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    iz_arm_app_return();save("menu-mode.txt","???");assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    save("menu-mode.txt","iz2s\n");
    iz_arm_app_return();assert(access(IZ_RETURN_FILE,F_OK));
    assert(enter(1,0)==IZ_ROUTE_LAUNCHER);
    assert(enter(0,0)==IZ_ROUTE_UPSTREAM);
    assert(remove("menu-mode.txt")==0);
    assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    for(int i=0;i<5;i++){
        assert(iz_save_menu_mode(IZ_MODE_IZ2S));assert(enter(1,0)==IZ_ROUTE_LAUNCHER);
        assert(iz_save_menu_mode(IZ_MODE_DUAL));assert(enter(1,0)==IZ_ROUTE_CHOOSE);
        iz_arm_app_return();
        assert(iz_save_menu_mode(IZ_MODE_KAIHEN));assert(enter(1,0)==IZ_ROUTE_UPSTREAM);
        assert(iz_save_menu_mode(IZ_MODE_DUAL));assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    }
    assert(!iz_save_menu_mode(IZ_MODE_INVALID));assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    assert(iz_save_menu_mode(IZ_MODE_KAIHEN));
    assert(!rename(IZ_MODE_FILE,IZ_MODE_FILE ".bak"));
    save(IZ_MODE_FILE ".new","iz2");
    assert(enter(1,0)==IZ_ROUTE_UPSTREAM);
    assert(iz_save_menu_mode(IZ_MODE_DUAL));
    assert(access(IZ_MODE_FILE ".bak",F_OK)!=0);
    assert(!mkdir(IZ_MODE_FILE ".new",0700));
    assert(!iz_save_menu_mode(IZ_MODE_KAIHEN));
    assert(enter(1,0)==IZ_ROUTE_CHOOSE);
    assert(!rmdir(IZ_MODE_FILE ".new"));
    assert(remove(IZ_MODE_FILE)==0);
    puts("PASS: return once, repeated launches, new sessions, bad files, modes and errors");
}
