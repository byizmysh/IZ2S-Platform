#pragma once
#include "menu-media.h"

/* The picker belongs to the UI thread. A refresh invalidates the selection,
 * including when a different app gets the same catalog token. */
static IzMedia media_pins[IZ_MEDIA_MAX];
static struct {
    IzMedia *rows;
    IzMediaStamp handler;
    char id[48];
    int count,index;
    bool valid;
} media_picker;
void iz_media_cancel(void) {
    free(media_picker.rows);memset(&media_picker,0,sizeof media_picker);
}
bool iz_is_media(u32 token) {
    return token&&token<=program_count&&programs[token-1].media;
}
bool iz_can_media(u32 token) {
    if(!token||token>program_count)return false;
    const Program *p=programs+token-1;
    return !p->media&&!p->shortcut&&!p->kaihen_menu&&media_handler(p->path);
}
static bool media_selected(u32 token) {
    return media_picker.rows&&media_picker.count>0&&iz_can_media(token)
        &&!atomic_load_explicit(&catalog_dirty,memory_order_acquire)
        &&!strcmp(programs[token-1].app.id,media_picker.id);
}
int iz_media_pick(u32 token,int delta,char label[128]) {
    if(!label)return EINVAL;
    label[0]=0;
    media_picker.valid=false;
    if(!delta){
        iz_media_cancel();
        if(!iz_can_media(token))return ENOTSUP;
        const Program *p=programs+token-1;
        media_picker.rows=calloc(IZ_MEDIA_PAGE,sizeof(IzMedia));
        if(!media_picker.rows)return ENOMEM;
        int n=iz_media_list(NULL,media_picker.rows,IZ_MEDIA_PAGE);
        if(n<=0){iz_media_cancel();return n<0?-n:ENOENT;}
        int err=media_stamp(p->path,true,&media_picker.handler);
        if(err||media_picker.handler.size!=p->bytes){iz_media_cancel();return err?err:EIO;}
        memcpy(media_picker.id,p->app.id,sizeof media_picker.id);
        media_picker.count=n;
    }
    if(!media_selected(token)){iz_media_cancel();return EAGAIN;}
    int n=media_picker.count;
    int index=(media_picker.index+delta%n+n)%n;
    IzMedia *m=media_picker.rows+index;
    IzMediaStamp stamp;
    int err=media_stamp(m->path,false,&stamp);if(err)return err;
    if(stamp.size!=m->file.size||stamp.modified!=m->file.modified)return EIO;
    m->file=stamp;
    media_picker.index=index;
    media_picker.valid=true;
    media_title(label,64,strrchr(m->path,'/')+1);
    return 0;
}
int iz_media_confirm(u32 token) {
    if(!media_picker.valid||!media_selected(token)){iz_media_cancel();return EAGAIN;}
    IzMedia *m=media_picker.rows+media_picker.index;
    IzMediaStamp previous=m->file;
    int err=iz_media_bind(m,programs[token-1].path);
    if(!err&&(memcmp(&previous,&m->file,sizeof previous)||
              memcmp(&media_picker.handler,&m->app,sizeof m->app)))err=EIO;
    if(!err)err=iz_media_pin(m);
    iz_media_cancel();
    if(!err)iz_ounce_apps_invalidate();
    return err;
}
static void add_media(void) {
    iz_media_cancel();
    int n=iz_media_pins(media_pins);
    const u32 handlers=program_count;
    for(int i=0;i<n;i++){
        const IzMedia *m=media_pins+i;
        Program row={0};
        for(u32 j=0;j<handlers;j++){
            if(strcmp(programs[j].path,m->handler))continue;
            row=programs[j];
            break;
        }
        /* A missing app leaves a reference the user can remove. Never substitute
         * a different handler based on its title or the file extension. */
        media_title(row.author,sizeof row.author,row.app.name[0]?row.app.name:"App missing");
        row.media=(u8)(i+1);
        strcpy(row.app.id,m->id);
        media_title(row.app.name,sizeof row.app.name,strrchr(m->path,'/')+1);
        if(append_program(&row))break;
    }
}

// Offer a handler from an existing pin, but never auto-launch on extension.
unsigned iz_file_handler(const char *path,char name[64]){
    name[0]=0;
    if(!media_path(path)||!media_allowed(path))return 0;
    const char *ext=strrchr(path,'.');
    for(unsigned i=0;i<program_count;i++){
        if(!programs[i].media)continue;
        const IzMedia *m=&media_pins[programs[i].media-1];
        const char *other=strrchr(m->path,'.');
        if(!other||strcasecmp(ext,other))continue;
        for(unsigned j=0;j<program_count;j++)
            if(iz_can_media(j+1)&&!strcmp(programs[j].path,m->handler)){
                snprintf(name,64,"%.63s",programs[j].app.name);return j+1;
            }
    }
    return 0;
}
bool iz_file_supported(const char *p){return media_path(p)&&media_allowed(p);}
static IzMedia one_file;
static unsigned file_request;
void iz_file_reset(void){file_request=0;}
unsigned iz_file_pending(void){return file_request;}
bool iz_file_action(unsigned token,const char *path,bool pin){
    if(!iz_can_media(token)||!iz_file_supported(path)||atomic_load(&catalog_dirty))return false;
    IzMedia m={0};strcpy(m.path,path);
    if(iz_media_bind(&m,programs[token-1].path))return false;
    if(!pin){one_file=m;file_request=token;return true;}
    if(iz_media_pin(&m))return false;
    iz_ounce_apps_invalidate();iz_ounce_apps_order_changed();return true;
}
