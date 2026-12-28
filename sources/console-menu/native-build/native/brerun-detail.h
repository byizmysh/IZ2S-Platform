#pragma once
/* Optional display record from the BreRun v1 export. Contains no launch arguments. */
typedef struct {
    char magic[8], provider[16], id[33], revision[33], title_id[17];
    unsigned char platform, warning, direct, reserved[2];
    char format[40], size[32], version[40], route[128], accounts[128], mods[200], profile[96];
    char modified[40], snapshot[40], source[512], hint[96], title[128];
    unsigned char checksum[8];
} BrerunDetail;
_Static_assert(sizeof(BrerunDetail)==1600,"BreRun detail v1 wire size");
extern bool iz_ounce_apps_read_detail(u32 token,BrerunDetail *detail);
