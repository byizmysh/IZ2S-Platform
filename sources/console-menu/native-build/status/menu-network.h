#pragma once
static const char *iz_network_name = "Local";
const char *iz_ftp_transport(void) { return iz_network_name; }

// Capture the address actually bound by the listener. Never probe other hosts.
static void iz_network_log(bool listening, uint32_t result, unsigned retries, bool retry_pending) {
    char ip[INET_ADDRSTRLEN] = "-";
    iz_network_name = "Local";
    if (listening) {
        struct in_addr addr = {.s_addr=iz_ftp_address()};
        inet_ntop(AF_INET,&addr,ip,sizeof ip);
        NifmInternetConnectionType link;
        NifmInternetConnectionStatus state;
        u32 strength;
        if (R_SUCCEEDED(nifmGetInternetConnectionStatus(&link,&strength,&state))) {
            if(link==NifmInternetConnectionType_WiFi) iz_network_name="Wi-Fi";
            if(link==NifmInternetConnectionType_Ethernet) iz_network_name="LAN";
        }
    }
    FILE *f=fopen("sdmc:/iz2s/ftp-status.txt","w");
    if(f){
        fprintf(f,"state=%s link=%s address=%s port=%u result=%08X retries=%u\n",
            listening?"listening":retry_pending?"retry":result?"failed":"off",
            iz_network_name,ip,IZ_FTP_PORT,result,retries);
        fclose(f);
    }
}
