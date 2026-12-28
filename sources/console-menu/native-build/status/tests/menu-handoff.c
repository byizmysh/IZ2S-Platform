#include <assert.h>
#include <stdio.h>
#include "menu-handoff.h"

int main(void){
    const char *p[]={"sdmc:/switch/iz2s-cheese/iz2s-cheese.nro",
                     "sdmc:/switch/cemu-nx/cemu-nx.nro",
                     "sdmc:/switch/ounceshell/ounceshell.nro"};
    char args[516];
    for(unsigned i=0;i<3;i++){
        snprintf(args,sizeof args,"\"%s\"",p[i]);
        assert(iz_next_arguments(p[i],args)==p[i]);
        strcat(args," \"song name.ogg\"");
        assert(iz_next_arguments(p[i],args)==args);
    }
    const char *space="sdmc:/switch/Example App.nro";
    snprintf(args,sizeof args,"\"%s\"",space);
    assert(iz_next_arguments(space,args)==args);
    assert(iz_next_arguments(p[0],args)==args);
    puts("PASS Cheese, Cemu and OunceShell argument format, spaces and extra parameters");
}
