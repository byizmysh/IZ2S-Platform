#pragma once
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint64_t sent,received,bytes,total,speed;
    unsigned clients,active;
    bool upload;
    char name[64],last[64];
} IzTransfer;
bool iz_transfer_read(IzTransfer *dst);
