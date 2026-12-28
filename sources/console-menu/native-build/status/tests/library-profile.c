/* Run this host-only test from an empty temporary directory. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
static unsigned moves,fail_move,interrupt_move,fail_sync;
static int test_move(const char *from,const char *to){
    if(++moves==fail_move){errno=EIO;return -1;}
    int result=rename(from,to);
    if(!result && moves==interrupt_move)_exit(17);
    return result;
}
static int test_sync(int fd){
    if(fail_sync){errno=ENOSPC;return -1;}
    return fsync(fd);
}
#define rename test_move
#define fsync test_sync
#include "../../native/menu-favorites.c"
#undef rename
#undef fsync
static void reload(void){
    iz_profile_begin();
    assert(iz_profile_view()==0);
    iz_profile_ready();
    iz_favorites_reset();
    assert(iz_favorite_has("alpha"));
}
static void damage(const char *path){
    FILE *fp=fopen(path,"rb+");assert(fp);
    assert(!fseek(fp,4,SEEK_SET));int v=fgetc(fp);assert(v!=EOF);
    assert(!fseek(fp,4,SEEK_SET));assert(fputc(v^1,fp)==(v^1));
    assert(!fclose(fp));
}
static void group_test(void){
    assert(!strcmp(iz_group_title(0),"Weekend"));
    assert(!*iz_group_title(13));assert(!iz_group_edit(13,"No",true));
    assert(!iz_update_card("bad/id","Title",0,0));
    assert(!iz_update_card("alpha","ABCDEFGHIJKLMNOPQ",0,0));
    assert(!iz_update_card("alpha","a\nb",0,0));
    assert(!iz_update_card("alpha","Good",4,0));
    assert(!iz_update_card("alpha","Good",0,8192));
    assert(iz_group_edit(0,"Casual",false));
    assert(iz_update_card("alpha","A",1,3));
    assert(iz_update_card("beta","B",2,3));
    assert(iz_update_card("gamma","C",3,5));
    reload();
    assert(!strcmp(iz_group_title(0),"Casual"));
    assert(!strcmp(iz_profile_title("gamma"),"C"));
    assert(iz_card_style("gamma")==3 && iz_card_groups("gamma")==5);
    iz_profile_set_view(2);
    assert(iz_profile_rank("alpha")==1&&iz_profile_rank("beta")==2&&iz_profile_rank("gamma")==3);
    assert(!iz_group_move("alpha",0,-1));assert(!iz_group_move("gamma",0,1));
    assert(!iz_group_move("gamma",0,-2));assert(!iz_group_move("alpha",3,1));
    assert(iz_group_move("beta",0,-1));
    assert(iz_profile_rank("beta")==1&&iz_profile_rank("alpha")==2);
    iz_profile_set_view(3);
    assert(iz_profile_rank("beta")==2&&iz_profile_rank("alpha")==1&&!iz_profile_rank("gamma"));
    assert(iz_update_card("alpha","A",1,2));
    reload();iz_profile_set_view(2);
    assert(!iz_profile_rank("alpha")&&iz_profile_rank("gamma")==2);
    assert(iz_group_edit(0,"",true));
    assert(!strcmp(iz_group_title(0),"Weekend"));
    assert(!iz_profile_rank("gamma")&&iz_card_groups("gamma")==4);
    assert(iz_update_card("gamma","",0,0));
    assert(!*iz_profile_title("gamma")&&!iz_card_style("gamma"));
    iz_profile_set_view(99);assert(!iz_profile_view());
}
static void history_test(void){
    assert(!iz_record_recent(NULL));assert(!iz_record_recent("foo/bar"));
    const char *items[]={"one","two","three","four","five","six"};
    for(int i=0;i<6;i++)assert(iz_record_recent(items[i]));
    reload();iz_profile_set_view(1);
    assert(!iz_profile_rank("one"));
    for(int i=1;i<6;i++)assert(iz_profile_rank(items[i])==(unsigned)(6-i));
    assert(iz_record_recent("three"));assert(iz_record_recent("three"));
    reload();iz_profile_set_view(1);
    assert(iz_profile_rank("three")==1&&iz_profile_rank("six")==2&&iz_profile_rank("two")==5);
    assert(!iz_profile_rank("alpha"));
}
static void failed_save(void){
    for(unsigned i=0;i<3;i++){
        moves=0;fail_move=i;fail_sync=i==0;
        assert(!iz_update_card("alpha","Lost",2,4));
        assert(!strcmp(iz_profile_title("alpha"),"A"));
        moves=0;
        assert(!iz_record_recent("lost"));
        fail_move=fail_sync=0;
        reload();iz_profile_set_view(1);
        assert(!strcmp(iz_profile_title("alpha"),"A"));
        assert(!iz_profile_rank("lost")&&iz_profile_rank("three")==1);
        assert(access(IZ_PROFILE_FILE ".tmp",F_OK)&&access(IZ_RECENT_FILE ".tmp",F_OK));
    }
    pid_t pid=fork();assert(pid>=0);
    if(!pid){
        moves=0;interrupt_move=1;iz_update_card("alpha","Interrupted",1,2);_exit(1);
    }
    int status=0;assert(waitpid(pid,&status,0)==pid);
    assert(WIFEXITED(status)&&WEXITSTATUS(status)==17);
    reload();assert(!strcmp(iz_profile_title("alpha"),"A"));
    assert(iz_update_card("alpha","New",2,2));
    reload();assert(!strcmp(iz_profile_title("alpha"),"New"));
}
static void profile_integrity(void){
    IzCardProfile *p=calloc(1,sizeof *p);assert(p);
    p->used=IZ_PROFILE_LIMIT;
    for(unsigned i=0;i<p->used;i++){
        snprintf(p->items[i].id,sizeof p->items[i].id,"card-%04u",p->used-i);
        p->items[i].order[0]=i+1;
    }
    assert(profile_cards_valid(p));
    assert(personal_find(p,"card-0001")->order[0]==1024);
    assert(personal_find(p,"card-1024")->order[0]==1);
    assert(!personal_find(p,"card-2000"));
    p->items[0].order[0]=0xffff;
    assert(!profile_cards_valid(p));
    p->items[0].order[0]=1;
    assert(!profile_cards_valid(p));
    p->items[0].order[0]=0;
    p->items[1].order[0]=1024;
    assert(!profile_cards_valid(p));
    p->items[1].order[0]=1023;
    strcpy(p->items[0].id,p->items[1].id);
    assert(!profile_cards_valid(p));
    free(p);
    assert(!iz_group_move(NULL,0,1));assert(!*iz_profile_title(NULL));
    iz_profile_set_view(1);assert(!iz_profile_rank(NULL));assert(!iz_profile_rank(""));
    assert(!iz_card_groups(NULL)&&!iz_card_style(NULL));
    IzHistory h={.magic=0x3152495au,.ids={"one","one"}},decoded;
    h.crc=crc32_bytes((unsigned char*)&h+8,sizeof h-8);
    FILE *fp=fopen("bad-history","wb");assert(fp);
    assert(fwrite(&h,1,sizeof h,fp)==sizeof h);assert(!fclose(fp));
    assert(!profile_decode("bad-history",true,&decoded));
}
static void damaged_files(void){
    assert(iz_record_recent("new"));
    damage(IZ_PROFILE_FILE);damage(IZ_RECENT_FILE);
    reload();iz_profile_set_view(1);
    assert(!strcmp(iz_profile_title("alpha"),"A"));
    assert(!iz_profile_rank("new")&&iz_profile_rank("three")==1);
    assert(iz_update_card("alpha","Recovered",0,1));
    assert(iz_record_recent("recovered"));
    reload();iz_profile_set_view(1);
    assert(!strcmp(iz_profile_title("alpha"),"Recovered"));
    assert(iz_profile_rank("recovered")==1);
    damage(IZ_PROFILE_FILE);damage(IZ_PROFILE_FILE ".bak");
    assert(!truncate(IZ_RECENT_FILE,7));assert(!truncate(IZ_RECENT_FILE ".bak",3));
    reload();iz_profile_set_view(1);
    assert(!*iz_profile_title("alpha"));assert(!iz_profile_rank("recovered"));
    assert(!iz_update_card("alpha","Unsafe",1,1));assert(!iz_record_recent("unsafe"));
    assert(iz_favorite_has("alpha"));
}
int main(void){
    assert(!mkdir("sdmc:",0700));
    assert(iz_favorite_set("alpha",true));
    iz_profile_begin();assert(!iz_light_mode());
    iz_profile_begin();assert(!iz_light_mode());
    iz_profile_begin();assert(iz_light_mode());iz_profile_ready();
    reload();assert(!iz_light_mode());
    assert(iz_light_set(true));reload();assert(iz_light_mode());
    assert(iz_light_set(false));reload();assert(!iz_light_mode());
    group_test();history_test();failed_save();profile_integrity();damaged_files();
    puts("Card settings, groups, history, light mode, write failures and recovery passed");
    return 0;
}
