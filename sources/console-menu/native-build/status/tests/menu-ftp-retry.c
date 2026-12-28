#include "menu-ftp-retry.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    IzFtpRetry r = {0};
    iz_ftp_retry_result(&r, 0, 10, 0, true);
    assert(!iz_ftp_retry_due(&r, 30, 10, false, false, true));
    assert(!iz_ftp_retry_due(&r, 39, 10, false, false, true));
    assert(!iz_ftp_retry_due(&r, 40, 10, false, false, false));
    assert(iz_ftp_retry_due(&r, 41, 10, false, false, true));
    iz_ftp_retry_result(&r, 41, 10, 0x2586e, false);
    assert(!iz_ftp_retry_due(&r, 60, 10, false, false, true));
    assert(iz_ftp_retry_due(&r, 61, 10, false, false, true));
    iz_ftp_retry_result(&r, 61, 10, 0, true);
    assert(!iz_ftp_retry_due(&r, 162, 10, true, false, true));
    assert(!r.attempts);
    assert(!iz_ftp_retry_due(&r, 170, 10, true, true, true));
    iz_ftp_retry_result(&r, 170, 10, 0, false);
    assert(!iz_ftp_retry_due(&r, 999, 10, false, false, true));
    for(unsigned i=0;i<5;i++){
        iz_ftp_retry_result(&r, 1000*i, 10, EADDRNOTAVAIL, false);
        assert(iz_ftp_retry_due(&r, 1000*i+999, 10, false, false, true));
    }
    iz_ftp_retry_result(&r, 6000, 10, EADDRNOTAVAIL, false);
    assert(!iz_ftp_retry_due(&r, 9999, 10, false, false, true));
    assert(!iz_ftp_retry_due(&r, 10000, 10, false, true, true));
    iz_ftp_retry_result(&r, 10000, 10, EACCES, false);
    assert(!iz_ftp_retry_due(&r, 12000, 10, false, false, true));
    puts("PASS FTP address change, DHCP retries, pauses, cap and explicit stop");
}
