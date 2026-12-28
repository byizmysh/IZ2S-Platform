/* Link basic-launcher/nro-format.c and -lcrypto. Run from an empty temp dir. */
#define OPENSSL_API_COMPAT 0x10100000L
#include <openssl/sha.h>
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#define IZ_ROLLBACK_TEST 1
typedef SHA256_CTX Sha256Context;
#define sha256CalculateHash(dst,src,n) SHA256((const unsigned char *)(src),n,dst)
#define sha256ContextCreate(ctx) SHA256_Init(ctx)
#define sha256ContextUpdate(ctx,p,n) SHA256_Update(ctx,p,n)
#define sha256ContextGetHash(ctx,digest) SHA256_Final(digest,ctx)

static int fail_at,stop_after,moves;
static int test_move(const char *a,const char *b){
    if(++moves==fail_at){errno=EIO;return -1;}
    int result=rename(a,b);
    if(!result&&moves==stop_after)_exit(17);
    return result;
}
#define rename test_move
#include "../../native/menu-rollback.h"
#undef rename

static const char app[]="sdmc:/switch/Example/Example.nro";
static void put32(unsigned char *p,unsigned n){
    for(int i=0;i<4;i++)p[i]=(n>>(8*i))&255;
}
static void install(const char *name,const char *author,const char *version){
    unsigned char f[4096+56+0x4000]={0};
    memcpy(f+16,"NRO0",4);put32(f+4,128);
    put32(f+24,4096);put32(f+36,4096);put32(f+40,4096);put32(f+48,4096);
    memcpy(f+4096,"ASET",4);put32(f+4096+24,56);put32(f+4096+32,0x4000);
    unsigned char *nacp=f+4096+56;
    memcpy(nacp,name,strlen(name));memcpy(nacp+512,author,strlen(author));
    memcpy(nacp+0x3060,version,strlen(version));
    FILE *out=fopen(app,"wb");assert(out);
    assert(fwrite(f,1,sizeof f,out)==sizeof f);assert(!fclose(out));
}
static void check(const char *version){
    IzRbImage active;
    assert(iz_rb_inspect(app,&active,true));assert(!strcmp(active.version,version));
}
static void interrupt_restore(int step){
    pid_t pid=fork();assert(pid>=0);
    if(!pid){
        moves=0;stop_after=step;
        iz_rollback_apply(app,2,"2.0","1.0");
        _exit(1);
    }
    int status;
    assert(waitpid(pid,&status,0)==pid);
    assert(WIFEXITED(status)&&WEXITSTATUS(status)==17);
    assert(!iz_rb_absent(IZ_RB_TXN));
    iz_rollback_recover();
    assert(iz_rb_absent(IZ_RB_TXN)&&iz_rb_absent(IZ_RB_STAGE)&&iz_rb_absent(IZ_RB_HOLD));
}
int main(void){
    assert(!mkdir("sdmc:",0700));assert(!mkdir("sdmc:/switch",0700));
    assert(!mkdir("sdmc:/iz2s",0700));assert(!mkdir("sdmc:/switch/Example",0700));
    char prev[16],backup[128];
    assert(!iz_rb_path("sdmc:/hbmenu.nro"));assert(!iz_rb_path("sdmc:/switch/hbmenu.nro"));
    assert(!iz_rb_path("sdmc:/switch/nx2-brerun.nro"));
    assert(!iz_rb_path("sdmc:/switch/foo .nro"));
    assert(!iz_rb_path("sdmc:/switch/.foo.nro"));assert(!iz_rb_path("sdmc:/switch/../...nro"));
    assert(!iz_rb_path("sdmc:/switch/Example/Other.nro"));
    assert(!iz_rb_path("sdmc:/switch/Example/test/Example.nro"));
    assert(!iz_rb_path("sdmc:/switch/example.nro/../../x.nro"));
    assert(!iz_rb_path("sdmc:/switch/a\\example.nro"));
    assert(!symlink("Example","sdmc:/switch/Link"));
    assert(!iz_rb_path("sdmc:/switch/Link/Link.nro"));
    assert(iz_rb_path("sdmc:/switch/Example.nro"));
    install("Example","Tester","");assert(!iz_rollback_probe(app,prev));
    install("Example","","1.0");assert(!iz_rollback_probe(app,prev));
    install("Example","Tester","1.0");
    const char extra[]="sdmc:/switch/Example/runtime.nso";
    assert(!close(open(extra,O_CREAT|O_WRONLY,0600)));
    assert(!iz_rollback_probe(app,prev));assert(!unlink(extra));
    assert(iz_rollback_probe(app,prev)==1&&!prev[0]);
    assert(!iz_rollback_apply(app,1,"stale",NULL));check("1.0");
    assert(!close(open(IZ_RB_STAGE,O_CREAT|O_WRONLY,0600)));
    assert(!close(open(IZ_RB_TXN_TMP,O_CREAT|O_WRONLY,0600)));
    assert(iz_rollback_apply(app,1,"1.0",NULL));
    assert(!iz_rb_absent(IZ_RB_STAGE ".interrupted-1"));
    assert(!iz_rb_absent(IZ_RB_TXN_TMP ".interrupted-1"));
    assert(iz_rollback_probe(app,prev)==3&&!strcmp(prev,"1.0"));
    assert(!iz_rollback_apply(app,1,"1.0",NULL));
    install("Other","Tester","2.0");assert(!iz_rollback_probe(app,prev));
    install("Example","Other","2.0");assert(!iz_rollback_probe(app,prev));
    install("Example","Tester","2.0");
    assert(iz_rollback_probe(app,prev)==2&&!strcmp(prev,"1.0"));
    assert(!iz_rollback_apply(app,2,"2.0","stale"));
    assert(!iz_rollback_apply(app,2,"stale","1.0"));check("2.0");
    for(int i=1;i<=3;i++){
        moves=0;fail_at=i;
        assert(!iz_rollback_apply(app,2,"2.0","1.0"));check("2.0");
        assert(iz_rollback_probe(app,prev)==2);
    }
    fail_at=0;
    interrupt_restore(1);check("2.0");assert(iz_rollback_probe(app,prev)==2);
    interrupt_restore(2);check("2.0");assert(iz_rollback_probe(app,prev)==2);
    interrupt_restore(3);check("1.0");assert(iz_rollback_probe(app,prev)==1);
    assert(iz_rollback_apply(app,1,"1.0",NULL));install("Example","Tester","2.0");
    assert(iz_rollback_apply(app,2,"2.0","1.0"));check("1.0");
    assert(iz_rollback_apply(app,1,"1.0",NULL));install("Example","Tester","2.0");
    iz_rb_name(app,backup);
    FILE *bad=fopen(backup,"r+b");assert(bad);
    assert(!fseek(bad,200,SEEK_SET));assert(fputc(1,bad)==1);assert(!fclose(bad));
    assert(!iz_rollback_apply(app,2,"2.0","1.0"));check("2.0");
    assert(!truncate(backup,512));assert(!iz_rollback_probe(app,prev));
    puts("NRO snapshot, metadata, bounds, stale versions, corrupt backup and interrupted restores passed");
    return 0;
}
