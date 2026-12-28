"""Exercise the local file picker, pinned catalog entries and native argv under sanitizers."""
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

body = harness.main.split("int main(void)")[0] + r"""
static unsigned find_file(const char *path){
    for(u32 i=0;i<program_count;i++)if(!programs[i].media&&!strcmp(programs[i].path,path))return i+1;
    return 0;
}
static unsigned find_pin(void){
    for(u32 i=1;i<=program_count;i++)if(iz_is_media(i))return i;
    return 0;
}
static void replace(const char *path,const char *text){
    FILE *f=fopen(path,"wb");assert(f);assert(fputs(text,f)>=0);assert(!fclose(f));
}
int main(void){
    const char *handler="sdmc:/switch/a/first.nro",*file="sdmc:/media/a song.mp3";
    const char *alt="sdmc:/switch/b/last.NRO";
    iz_ounce_apps_init(NULL);
    IzPlatformApp list[IZ_MAX_APPS];u32 count=0,total=0;
    #define SCAN(n) do {assert(!iz_ounce_apps_page(list,IZ_MAX_APPS,0,&count,&total));assert(total==(n));} while(0)
    SCAN(5);
    u32 token=find_file(handler);char label[128];
    char short_name[23];media_title(short_name,sizeof short_name,"Длинное название аудиозаписи.mp3");
    assert(brerun_text(short_name,sizeof short_name,false)&&strstr(short_name,".mp3"));
    assert(iz_can_media(token)&&!iz_can_media(0)&&!iz_can_media(find_file(BRERUN_NRO)));
    assert(!media_path("sdmc:/media/../escape")&&!media_path("sdmc://media")&&!media_path("sdmc:/media/a:b"));
    assert(!iz_media_pick(token,0,label)&&!strcmp(label,"a song.mp3"));
    iz_media_cancel();assert(!media_picker.rows&&iz_media_confirm(token)==EAGAIN);
    assert(!iz_media_pick(token,0,label));
    assert(!iz_media_pick(token,-1,label)&&!strcmp(label,"книга.pdf"));
    assert(!iz_media_pick(token,1,label)&&!strcmp(label,"a song.mp3"));
    assert(iz_media_confirm(find_file(alt)));
    assert(!iz_media_pick(token,0,label));iz_ounce_apps_invalidate();
    assert(iz_media_confirm(token)==EAGAIN);SCAN(5);token=find_file(handler);
    assert(!iz_media_pick(token,0,label));replace(file,"new");
    assert(iz_media_confirm(token));
    assert(!iz_media_pick(token,0,label)&&!iz_media_confirm(token));
    SCAN(6);
    char match[64];
    unsigned choice=iz_file_handler(file,match);
    assert(choice==find_file(handler)&&*match);
    assert(iz_file_action(choice,file,false));
    IzOunceLaunch once;
    assert(!iz_ounce_apps_prepare(iz_file_pending(),&once)&&strstr(once.arguments,"a song.mp3"));
    iz_file_reset();assert(!iz_file_pending());
    unsigned pin=find_pin();assert(pin&&!iz_can_media(pin));
    assert(!iz_ounce_apps_split_candidate(pin,programs[pin-1].app.id));
    char author[64],path[512];u64 size;
    assert(iz_ounce_apps_details(pin,author,path,&size)&&!strcmp(path,file)&&size==3);
    IzOunceLaunch launch;
    assert(!iz_ounce_apps_prepare(pin,&launch)&&!strcmp(handler,launch.path));
    assert(!strcmp(launch.arguments,"\"sdmc:/switch/a/first.nro\" \"sdmc:/media/a song.mp3\""));
    char id[48];strcpy(id,programs[pin-1].app.id);
    assert(!rename(IZ_MEDIA_FILE,IZ_MEDIA_FILE ".bak"));
    iz_ounce_apps_invalidate();SCAN(6);
    assert(!iz_media_pick(find_file(alt),0,label)&&!iz_media_confirm(find_file(alt)));
    SCAN(6);
    pin=find_pin();assert(pin&&!strcmp(id,programs[pin-1].app.id));
    assert(!iz_ounce_apps_prepare(pin,&launch)&&!strcmp(launch.path,alt));
    char report[3][80];
    iz_app_diagnostic(find_file(alt),report);assert(strstr(report[0],"match"));
    FILE *f=fopen(alt,"r+b");assert(f&&!fseek(f,1024,SEEK_SET));assert(fputc(1,f)==1&&!fclose(f));
    assert(iz_ounce_apps_prepare(pin,&launch)&&!launch.path[0]);
    assert(!iz_ounce_apps_remove(pin)&&!access(alt,F_OK)&&!access(file,F_OK));
    SCAN(5);
    replace(IZ_MEDIA_ROOT,"/books/\n");token=find_file(handler);
    assert(!iz_media_pick(token,0,label)&&!strcmp(label,"guide.txt"));
    assert(!iz_media_confirm(token));
    SCAN(6);pin=find_pin();
    replace("sdmc:/books/guide.txt","new");
    assert(iz_ounce_apps_prepare(pin,&launch)&&!launch.arguments[0]);
    const char *big="sdmc:/books/clip.mp4";
    f=fopen(big,"wb");assert(f&&!fseek(f,500000,SEEK_SET));assert(fputc(1,f)==1&&!fclose(f));
    IzMediaStamp before,after;
    assert(!media_stamp(big,false,&before));
    f=fopen(big,"r+b");assert(f&&!fseek(f,250000,SEEK_SET));assert(fputc(1,f)==1&&!fclose(f));
    assert(!media_stamp(big,false,&after));assert(memcmp(before.digest,after.digest,32));
    replace(IZ_MEDIA_ROOT,"/media/../switch");
    assert(iz_media_pick(find_file(handler),0,label));
    replace(IZ_MEDIA_FILE,"invalid");
    assert(iz_ounce_apps_remove(pin)&&!access(handler,F_OK));
    iz_ounce_apps_invalidate();SCAN(5);
    assert(!mkdir("sdmc:/switch/fixture",0755));
    const char *mtp="sdmc:/switch/fixture/fixture.nro";
    assert(!rename("usb.fixture",mtp));
    iz_ounce_apps_invalidate();SCAN(6);
    unsigned usb=iz_tool_token(mtp);assert(usb&&iz_can_media(usb));
    assert(!iz_ounce_apps_prepare(usb,&launch)&&!strcmp(launch.path,mtp));
    char space[80],summary[80];
    iz_storage_summary(space,summary);assert(strstr(summary,"6 NROs"));
    const char *saved="sdmc:/switch/fixture/fixture.nro.iztrash";
    assert(iz_archive_app(usb)&&!access(saved,F_OK)&&access(mtp,F_OK));
    replace(mtp,"keep");
    assert(!iz_restore_app(saved)&&!access(saved,F_OK));
    assert(!unlink(mtp)&&iz_restore_app(saved)&&!access(mtp,F_OK));
    assert(!iz_restore_app("sdmc:/switch/../other.nro.iztrash"));
    assert(!rename(mtp,"usb.fixture"));
    iz_app_diagnostic(usb,report);assert(strstr(report[0],"missing"));
    assert(!mkdir("sdmc:/brewstore",0755)&&!mkdir("sdmc:/brewstore/apps",0755));
    const char *external="sdmc:/brewstore/apps/usb.nro";
    assert(!rename("usb.fixture",external));
    replace("sdmc:/switch/shortcuts.txt","USB=sdmc:/brewstore/apps/usb.nro\nAgain=sdmc:/brewstore/apps/usb.nro\nSkip=sdmc:/brewstore/apps/../x.nro\n");
    iz_ounce_apps_invalidate();SCAN(6);
    unsigned store=find_file(external);assert(store&&!iz_archive_app(store));
    puts("media picker, catalog and external NRO: PASS");
}
"""
for sdk in (False, True):
    with TemporaryDirectory() as tmp:
        home = Path(tmp)
        harness.fixture(home)
        (home/"usb.fixture").write_bytes((home/"sdmc:/switch/a/first.nro").read_bytes())
        media = home / "sdmc:/media"
        media.mkdir()
        for name in ("a song.mp3", "книга.pdf", "movie.nro", 'bad"name.mp3', ".hidden.pdf"):
            (media / name).write_bytes(b"abc")
        (media / "link.mp3").symlink_to("a song.mp3")
        (media / "folder.mp4").mkdir()
        books = home / "sdmc:/books"
        books.mkdir()
        (books / "guide.txt").write_bytes(b"abc")
        harness.compile_catalog(home, native / "apps.c", body, sdk)
        subprocess.run([home / "test"], cwd=home, check=True)
