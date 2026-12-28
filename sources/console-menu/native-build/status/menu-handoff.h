#pragma once
#include <string.h>
/* Use the selector's path / argv pair for plain applications only.
 * Keep quoting for spaces and preserve explicit file and game arguments. */
static inline const char *iz_next_arguments(const char *path,const char *args) {
    size_t n=strlen(path);
    if(!strpbrk(path," \t\"") && strlen(args)==n+2 && args[0]=='"' &&
       args[n+1]=='"' && !memcmp(args+1,path,n))return path;
    return args;
}
