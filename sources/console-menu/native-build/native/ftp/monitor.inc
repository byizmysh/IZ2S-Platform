// Only the FTP worker reads g_ftp. Never wait for the UI from the socket loop.
#include "monitor.h"
#include <stdatomic.h>
static atomic_flag monitor_lock=ATOMIC_FLAG_INIT;
static IzTransfer monitor;
static char latest[64];
static size_t last_ms;
static uint64_t last_bytes,rate;
bool iz_transfer_read(IzTransfer *dst){
    if(atomic_flag_test_and_set_explicit(&monitor_lock,memory_order_acquire))return false;
    *dst=monitor;
    atomic_flag_clear_explicit(&monitor_lock,memory_order_release);
    return true;
}
static const char *base_name(const char *s){
    const char *p=strrchr(s,'/');return p?p+1:s;
}
static void monitor_update(bool stopping){
    IzTransfer x={0};
    if(!stopping){
        x.clients=g_ftp.session_count;x.sent=g_ftp.sent;x.received=g_ftp.received;
        for(unsigned i=0;i<FTP_MAX_SESSIONS;i++){
            struct FtpTransfer *t=&g_ftp.sessions[i].transfer;
            if(!t->file_vfs.fd||(t->mode!=FTP_TRANSFER_MODE_STOR&&t->mode!=FTP_TRANSFER_MODE_RETR))continue;
            if(x.active++)continue;
            x.upload=t->mode==FTP_TRANSFER_MODE_STOR;
            x.bytes=t->offset;x.total=x.upload?0:t->size;
            snprintf(x.name,sizeof x.name,"%.63s",base_name(t->file_vfs.target));
        }
        size_t now=ftp_get_timestamp_ms();
        if(now-last_ms>=500){
            uint64_t sum=x.sent+x.received;
            rate=last_ms&&sum>=last_bytes?(sum-last_bytes)*1000/(now-last_ms):0;
            last_bytes=sum;last_ms=now;
        }
        x.speed=x.active?rate:0;
    }else{last_ms=0;rate=last_bytes=0;}
    memcpy(x.last,latest,sizeof latest);
    if(!atomic_flag_test_and_set_explicit(&monitor_lock,memory_order_acquire)){
        monitor=x;atomic_flag_clear_explicit(&monitor_lock,memory_order_release);
    }
}
