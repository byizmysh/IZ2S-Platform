"""Exercise the actual user-space scanner and metadata index under ASan/UBSan."""
from pathlib import Path
from tempfile import TemporaryDirectory
import importlib.util
import json
import subprocess
import sys

sys.dont_write_bytecode = True
menu = Path(__file__).resolve().parents[3]
native = menu / "native-build/native"
baseline = Path(json.loads((menu / "local-links.json").read_text())["baseline-verified.nro"]).parent
spec = importlib.util.spec_from_file_location("catalog", baseline / "tests/catalog.py")
harness = importlib.util.module_from_spec(spec)
spec.loader.exec_module(harness)
harness.native = native

# Compile the console timestamp path against the filesystem shim as well.
harness.instrument += r"""
#ifdef __SWITCH2__
#undef __linux__
typedef struct {u64 modified; bool is_valid;} FsTimeStampRaw;
static bool missing_stamp;
static Result fsFsGetFileTimeStampRaw(FsFileSystem *fs,const char *path,FsTimeStampRaw *out){
    char buf[1024];struct stat st;
    assert(fs);sdk_path(buf,path);
    if(missing_stamp||lstat(buf,&st))return 1;
    out->modified=st.st_mtime;out->is_valid=true;
    return 0;
}
#endif
"""
body = harness.main.split("int main(void)")[0] + r"""
#include <time.h>

static void edit(const char *path,long offset,const char *data);
// Synthetic decoded pixels isolate the real ASET parser, HD packer and cache.
static unsigned decodes;
unsigned char *stbi_load_from_memory(const unsigned char *src,int len,int *w,int *h,int *ch,int out){
    (void)ch;assert(len==4&&out==4);
    decodes++;*w=*h=256;
    u8 *data=malloc(HD_BYTES);assert(data);
    for(unsigned i=0;i<HD_BYTES;i+=4)memcpy(data+i,src,4);
    return data;
}
void stbi_image_free(void *data){free(data);}
static void check_thumbs(void){
    u8 nro[316]={0};memcpy(nro+16,"NRO0",4);
    nro[25]=1;memcpy(nro+256,"ASET",4);nro[264]=56;nro[272]=4;
    nro[312]=30;nro[315]=255;
    FILE *f=tmpfile();assert(f&&fwrite(nro,1,sizeof nro,f)==sizeof nro);
    MenuCover cover={0};
    char path[80];thumb_path(path,1);
    #define DECODE(k) do{rewind(f);assert(hd_nro(f,sizeof nro,&cover,k));}while(0)
    DECODE(1);assert(decodes==1&&access(path,F_OK));
    iz_ounce_apps_after_first_frame();
    struct stat old,now;assert(!stat(path,&old));
    DECODE(1);assert(decodes==1&&!stat(path,&now)&&old.st_ino==now.st_ino);
    assert(!fseek(f,312,SEEK_SET)&&fputc(110,f)!=EOF);
    DECODE(1);assert(decodes==2&&(cover.tint&255u)==110);
    edit(path,sizeof(CatalogThumb)+1,"broken");
    DECODE(1);assert(decodes==3);
    assert(!truncate(path,8));DECODE(1);assert(decodes==4);
    DECODE(8);DECODE(8);assert(decodes==6);
    assert(iz_light_set(true));DECODE(1);assert(decodes==7);
    assert(iz_light_set(false));DECODE(1);assert(decodes==7);
    for(unsigned i=2;i<=7;i++){DECODE(i);DECODE(i);}
    assert(decodes==13);
    iz_catalog_rebuild();assert(access(path,F_OK));
    assert(!fclose(f));
}
static IzPlatformApp page[IZ_MAX_APPS];
static unsigned long long scan(u32 expected){
    u32 count=0,total=0;
    sdk_reads=0;sdk_bytes=0;
    struct timespec t0,t1;
    clock_gettime(CLOCK_MONOTONIC,&t0);
    assert(!iz_ounce_apps_page(page,IZ_MAX_APPS,0,&count,&total));
    clock_gettime(CLOCK_MONOTONIC,&t1);
    assert(total==expected&&count==IZ_MAX_APPS&&!sdk_live);
    return (t1.tv_sec-t0.tv_sec)*1000000LL+(t1.tv_nsec-t0.tv_nsec)/1000;
}
static void edit(const char *path,long offset,const char *data){
    FILE *f=fopen(path,"r+b");
    assert(f&&!fseek(f,offset,SEEK_SET));
    assert(fwrite(data,1,strlen(data),f)==strlen(data));
    assert(!fclose(f));
}
static void restart(void){
    // This simulates a clean restart, not repeated interrupted launches.
    iz_profile_ready();
    iz_ounce_apps_init(NULL);
}
static void check_views(void){
    unsigned nc,nt;
    Program game={.shortcut=1};game.app.token=1;
    shortcuts.cards[0].platform=2;
    assert(iz_games_filter(true)==1&&!matches_game(&game));
    assert(iz_games_filter(true)==2&&matches_game(&game));
    assert(iz_games_filter(true)==3&&!matches_game(&game));
    programs[0].shortcut=1;
    assert(iz_games_filter(true)==4&&!matches_game(&game));
    assert(iz_games_filter(true)==5&&matches_game(&game));
    assert(!iz_games_filter(true)&&matches_game(&game));
    programs[0].shortcut=0;
    assert(iz_filter_changed(0,"aUtHoR"));
    assert(!iz_ounce_apps_page(page,15,105,&nc,&nt)&&nc==15&&nt==128);
    assert(iz_update_card(programs[111].app.id,"Latetest",0,0));
    assert(iz_filter_changed(0,"latetest"));
    assert(!iz_ounce_apps_page(page,15,0,&nc,&nt)&&nc==1&&nt==1&&page[0].token==112);
    assert(iz_filter_changed(0,""));
    IzCursor cursor;unsigned restored;
    assert(iz_cursor_save(programs[111].app.id,3,""));
    assert(iz_restore_cursor(&cursor,&restored)&&restored==7&&cursor.tab==3);
    assert(!iz_restore_cursor(&cursor,&restored));
    cursor_checked=false;
    assert(iz_cursor_save(programs[111].app.id,1,""));
    assert(iz_restore_cursor(&cursor,&restored)&&cursor.tab==0&&restored==7);
    char arg[]="--iz-tab=0";
    char *args[]={"iz2s.nro",arg};
    for(unsigned i=0;i<4;i++){
        arg[9]='0'+i;
        iz_tools_tab_arg(2,args);
        assert(iz_restore_cursor(&cursor,&restored)&&!restored&&cursor.tab==(i==1?0:i)&&!cursor.query[0]);
        assert(!iz_restore_cursor(&cursor,&restored));
    }
    arg[9]='7';iz_tools_tab_arg(2,args);assert(!iz_restore_cursor(&cursor,&restored));
    puts("Tools destinations, filters and repeat navigation passed");
    iz_filter_changed(0,"");
    // IDs from across the whole catalog, in an order unlike display order.
    for(unsigned i=0;i<19;++i)
        assert(iz_update_card(programs[105-5*i].app.id,"",0,1));
    assert(iz_update_card("nro-0000000000000000","",0,1)); // no longer installed
    assert(iz_update_card(programs[1].app.id,"",0,1));
    iz_profile_set_view(2);
    u32 count,total;
    unsigned start_reads=sdk_reads;
    assert(!iz_ounce_apps_page(page,15,0,&count,&total)&&count==15&&total==20);
    for(unsigned i=0;i<count;i++)assert(page[i].token==106-5*i);
    assert(!iz_ounce_apps_page(page,15,15,&count,&total)&&count==5&&total==20);
    assert(page[0].token==31&&page[3].token==16&&page[4].token==2);
    assert(!iz_ounce_apps_page(page,15,UINT32_MAX,&count,&total)&&!count&&total==20);
    assert(iz_group_move(programs[30].app.id,0,-1));
    assert(!iz_ounce_apps_page(page,15,15,&count,&total)&&page[0].token==36);
    iz_profile_set_view(3);
    assert(!iz_ounce_apps_page(page,15,0,&count,&total)&&!count&&!total);
    assert(iz_record_recent(programs[95].app.id)&&iz_record_recent(programs[58].app.id));
    iz_profile_set_view(1);
    assert(!iz_ounce_apps_page(page,15,0,&count,&total)&&count==2&&total==2);
    assert(page[0].token==59&&page[1].token==96&&sdk_reads==start_reads);
    iz_profile_set_view(0);
    assert(!iz_ounce_apps_page(page,15,0,&count,&total)&&total==128&&page[0].token==1);
}
int main(void){
    const unsigned n=128;
    const char *first="sdmc:/switch/000.nro";
    struct stat st,st2;
    restart();
    unsigned long long cold_us=scan(n);
    assert(sdk_reads==3*n&&access(IZ_CATALOG_FILE,F_OK));
    unsigned cold_reads=sdk_reads;unsigned long long cold_bytes=sdk_bytes;
    assert(!strcmp(page[0].name,"First"));
    IzPlatformApp before[IZ_MAX_APPS];memcpy(before,page,sizeof before);
    iz_ounce_apps_after_first_frame();
    assert(!stat(IZ_CATALOG_FILE,&st));
    restart();
    unsigned long long warm_us=scan(n);
    assert(sdk_reads==n&&!memcmp(page,before,sizeof page));
    printf("128 NROs | cold %u reads, %llu B, %llu us | warm %u reads, %llu B + %llu B index, %llu us\n",
        cold_reads,cold_bytes,cold_us,sdk_reads,(unsigned long long)sdk_bytes,
        (unsigned long long)st.st_size,warm_us);
    iz_ounce_apps_after_first_frame();
    assert(!stat(IZ_CATALOG_FILE,&st2)&&st.st_ino==st2.st_ino);
    assert(!catalog_next.rows&&!catalog_previous.rows);
    scan(n);assert(!sdk_reads);
    char author[64],path[512],version[16];u64 size;
    assert(iz_ounce_apps_details(page[0].token,author,path,&size)&&!strcmp(author,"Author"));
    assert(!strcmp(path,first)&&iz_ounce_apps_version(page[0].token,version)&&!strcmp(version,"1.2.3"));
    restart();
    sdk_reads=0;
    iz_ounce_apps_prefetch();
    assert(sdk_reads==n&&!sdk_live&&!iz_ounce_apps_refresh_pending());
    scan(n);assert(!sdk_reads&&!memcmp(page,before,sizeof page));
    iz_ounce_apps_after_first_frame();
    printf("Startup prefetch | 128 headers checked, 0 repeated reads at first page, identical cards\n");
    check_views();
    assert(iz_light_set(true));
    restart();scan(n);assert(sdk_reads==3*n&&iz_light_mode());
    iz_ounce_apps_after_first_frame();
    assert(iz_light_set(false));
    restart();scan(n);assert(sdk_reads==n);
    iz_catalog_rebuild();
    assert(access(IZ_CATALOG_FILE,F_OK)&&iz_ounce_apps_refresh_pending());
    scan(n);assert(sdk_reads==3*n);
    iz_ounce_apps_after_first_frame();

    // New time, same file size. The remaining 127 titles reuse their labels.
    assert(!stat(first,&st));
    edit(first,4096+56,"Alter");
    struct timespec times[2]={st.st_atim,st.st_mtim};
    times[1].tv_sec+=60;
    assert(!utimensat(AT_FDCWD,first,times,0));
    restart();scan(n);
    assert(!strcmp(page[0].name,"Alter")&&sdk_reads==n+2);
    iz_ounce_apps_after_first_frame();

    // Coarse timestamps cannot observe an immediate same-size FTP edit.
    restart();iz_ounce_apps_prefetch();
    assert(!iz_ounce_apps_refresh_pending());
    edit(first,4096+56,"Again");assert(!utimensat(AT_FDCWD,first,times,0));
    iz_ounce_apps_sd_changed(first,false);
    scan(n);assert(!strcmp(page[0].name,"Again")&&sdk_reads>n&&sdk_reads<3*n);
    iz_ounce_apps_after_first_frame();
    restart();scan(n);assert(!strcmp(page[0].name,"Again")&&sdk_reads==n);

    // An unchanged timestamp with a different valid NRO header must miss.
    edit(first,64,"H");assert(!utimensat(AT_FDCWD,first,times,0));
    restart();scan(n);assert(sdk_reads==n+2);
    iz_ounce_apps_after_first_frame();
    edit(first,16,"BAD!");
    assert(iz_ounce_apps_prepare(page[0].token,&(IzOunceLaunch){0})==0xe85c);
    restart();scan(n-1);
    iz_ounce_apps_after_first_frame();
    edit(first,16,"NRO0");restart();scan(n);
    assert(sdk_reads==n+2);
    iz_ounce_apps_after_first_frame();

    // A bad checksum, oversized count and interrupted write trigger a rescan.
    edit(IZ_CATALOG_FILE,sizeof(CatalogIndexHeader)+32,"Bogus");
    restart();scan(n);assert(sdk_reads==n*3&&!strcmp(page[0].name,"Again"));
    iz_ounce_apps_after_first_frame();
    edit(IZ_CATALOG_FILE,8,"XXXX");
    restart();scan(n);assert(sdk_reads==n*3);iz_ounce_apps_after_first_frame();
    assert(!truncate(IZ_CATALOG_FILE,11));
    restart();scan(n);assert(sdk_reads==n*3);iz_ounce_apps_after_first_frame();
    restart();scan(n);assert(sdk_reads==n);
    missing_stamp=true;
    restart();scan(n);assert(sdk_reads==n*3&&!strcmp(page[0].name,"Again"));
    missing_stamp=false;
    restart();scan(n);assert(sdk_reads==n);
    assert(!unlink(first));restart();scan(n-1);
    assert(!strcmp(page[0].name,"First")&&sdk_reads==n-1);
    iz_ounce_apps_after_first_frame();
    assert(!unlink(IZ_CATALOG_FILE)&&!mkdir(IZ_CATALOG_FILE ".tmp",0755));
    restart();scan(n-1);iz_ounce_apps_after_first_frame();
    assert(!catalog_next.rows&&access(IZ_CATALOG_FILE,F_OK));
    restart();scan(n-1);assert(sdk_reads==3*(n-1));
    assert(!sdk_live&&sdk_opens==sdk_closes);
    restart();
    scan(n-1);check_thumbs();
    puts("Catalog invalidation, recovery, paging, thumbnails and launch checks passed.");
}
"""

with TemporaryDirectory(prefix="iz2s-local-index-") as dirname:
    home = Path(dirname)
    harness.compile_catalog(home, native / "apps.c", body, True)
    harness.fixture(home / "seed")
    fixture = (home / "seed/sdmc:/switch/a/first.nro").read_bytes()
    root = home / "sdmc:/switch"
    root.mkdir(parents=True)
    for i in range(128):
        (root / f"{i:03d}.nro").write_bytes(fixture)
    subprocess.run([home / "test"], cwd=home, check=True)
