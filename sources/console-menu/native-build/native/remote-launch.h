#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* Authenticated PC Link E request: SD path NUL optional arguments NUL.
 * No upload, directory walk, extra listener or worker is required. */
static inline bool iz_remote_parse(const unsigned char *data,size_t bytes,
                                   char path[512],char arguments[516]) {
    if(!data||bytes<9||bytes>1028||data[bytes-1])return false;
    const unsigned char *end=memchr(data,0,bytes-1);
    if(!end)return false;
    size_t n=(size_t)(end-data),a=bytes-n-2;
    if(n>=512||a>=516||memchr(end+1,0,a))return false;
    if(n<10||memcmp(data,"sdmc:/",6)||memcmp(data+n-4,".nro",4))return false;
    for(size_t i=6,start=6;i<=n;i++){
        if(i==n||data[i]=='/'){
            size_t length=i-start;
            if(!length||(length==1&&data[start]=='.')||
               (length==2&&data[start]=='.'&&data[start+1]=='.'))return false;
            start=i+1;
        }else if(data[i]<32||data[i]>126||data[i]=='\\'||data[i]==':'||data[i]=='"')return false;
    }
    for(size_t i=0;i<a;i++)if(end[1+i]<32||end[1+i]>126)return false;
    memcpy(path,data,n+1);memcpy(arguments,end+1,a+1);
    return true;
}
