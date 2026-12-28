#include "../src/menu-view.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void save_ppm(const char *file,const uint32_t *pixels,size_t stride) {
    FILE *f=fopen(file,"wb");assert(f);
    fprintf(f,"P6\n%d %d\n255\n",IZ_MENU_WIDTH,IZ_MENU_HEIGHT);
    for(unsigned y=0;y<IZ_MENU_HEIGHT;y++) {
        unsigned char row[IZ_MENU_WIDTH*3];
        for(unsigned x=0;x<IZ_MENU_WIDTH;x++) {
            uint32_t p=pixels[y*stride+x];row[x*3]=p&255;row[x*3+1]=(p>>8)&255;row[x*3+2]=(p>>16)&255;
        }
        assert(fwrite(row,1,sizeof(row),f)==sizeof(row));
    }
    assert(!fclose(f));
}
int main(int argc,char **argv) {
    const size_t stride=IZ_MENU_WIDTH+17,guard=64,count=stride*IZ_MENU_HEIGHT;
    uint32_t *all=malloc((count+guard*2)*sizeof(*all));assert(all);
    for(size_t i=0;i<count+guard*2;i++)all[i]=0x12345678;
    uint32_t *pixels=all+guard;
    IzMenuView cases[]={
        {.selected=0,.launcher=true,.stock=true},
        {.selected=1,.launcher=true,.stock=true},
        {.selected=0,.launcher=false,.stock=true},
        {.selected=1,.launcher=true,.stock=false},
        {.selected=0,.launcher=true,.stock=true,.invalid_mode=true},
        {.selected=1,.stock=true,.fatal=true,.error=0xe901},
        {.selected=1,.fatal=true,.error=0xe901},
        {.settings=true,.launcher=true,.stock=true},
        {.settings=true,.launcher=true,.stock=true,.current=1,.selected=1},
        {.settings=true,.launcher=true,.stock=true,.current=2,.selected=2},
        {.settings=true,.launcher=true,.stock=true,.current=3,.error=1}
    };
    assert(!iz_menu_draw(NULL,stride*4,cases));
    assert(!iz_menu_draw(pixels,stride*4,NULL));
    assert(!iz_menu_draw(pixels,IZ_MENU_WIDTH*4-1,cases));
    clock_t start=clock();
    for(size_t n=0;n<sizeof(cases)/sizeof(*cases);n++) {
        assert(iz_menu_draw(pixels,stride*4,&cases[n]));
        for(size_t i=0;i<guard;i++)assert(all[i]==0x12345678&&all[count+guard+i]==0x12345678);
        for(size_t y=0;y<IZ_MENU_HEIGHT;y++)for(size_t x=IZ_MENU_WIDTH;x<stride;x++)assert(pixels[y*stride+x]==0x12345678);
        if(argc==2){char file[4096];snprintf(file,sizeof(file),"%s/menu-%zu.ppm",argv[1],n);save_ppm(file,pixels,stride);}
    }
    printf("11 display states passed; guarded padded stride; %.2f ms/state on this PC (including preview writes when requested)\n",1000.0*(clock()-start)/CLOCKS_PER_SEC/11);
    free(all);
    return 0;
}
