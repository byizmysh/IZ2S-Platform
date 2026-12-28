#pragma once
/* Filter the complete in-memory NRO catalog before taking a page. A page
 * contains only stable program tokens, never copies of artwork. */
typedef struct {unsigned tab;char query[17];} LibraryFilter;
static LibraryFilter library_filter;
static unsigned library_total,game_filter;
bool iz_games_tab(void){return library_filter.tab==2;}
unsigned iz_games_filter(bool cycle){
    if(cycle)game_filter=(game_filter+1)%6;
    return game_filter;
}
static bool matches_game(const Program *p);
bool iz_filter_changed(unsigned tab,const char *text){
    LibraryFilter next={.tab=tab==2||tab==3?tab:0};
    snprintf(next.query,sizeof next.query,"%.16s",text);
    if(library_filter.tab==next.tab&&!strcmp(library_filter.query,next.query))return false;
    library_filter=next;
    return true;
}
static bool contains_fold(const char *text,const char *key){
    size_t n=strlen(key);
    while(*text){if(!strncasecmp(text,key,n))return true;text++;}
    return !n;
}
static bool catalog_matches(Program *p){
    unsigned tab=iz_profile_view()?0:library_filter.tab;
    if(tab==2&&(!p->shortcut||!matches_game(p)))return false;
    if(tab==3&&p->shortcut)return false;
    const char *key=library_filter.query;
    return !*key||contains_fold(p->app.name,key)||contains_fold(p->author,key)||
           contains_fold(iz_profile_title(p->app.id),key);
}
unsigned iz_visible_count(void){return library_total;}
static bool cursor_checked;
static unsigned requested_tab;
void iz_tools_tab_arg(int argc, char **argv){
    requested_tab=0;
    if(argc!=2 || !argv || !argv[1])return;
    const char *p=argv[1];
    if(!strncmp(p,"--iz-tab=",9)&&p[9]>='0'&&p[9]<='3'&&!p[10])
        requested_tab=1u+(unsigned)(p[9]-'0');
}
bool iz_restore_cursor(IzCursor *out,unsigned *page){
    if(requested_tab){
        *out=(IzCursor){.tab=requested_tab==2?0:requested_tab-1};
        requested_tab=0;cursor_checked=true;*page=0;
        iz_profile_set_view(0);iz_filter_changed(out->tab,"");
        return true;
    }
    if(cursor_checked||!shortcuts_enabled||iz_light_mode())return false;
    cursor_checked=true;
    IzCursor cursor;
    if(!iz_cursor_read(&cursor))return false;
    // Retired Favorites tab. Preserve the saved item, search and folder view.
    if(cursor.tab==1)cursor.tab=cursor.view>=2?3:0;
    iz_profile_set_view(cursor.view);
    iz_filter_changed(cursor.tab,cursor.query);
    IzPlatformApp slice[IZ_MAX_APPS];
    u32 n,total;
    for(u32 pos=0;pos<MAX_PROGRAMS;pos+=IZ_MAX_APPS){
        if(iz_ounce_apps_page(slice,IZ_MAX_APPS,pos,&n,&total))break;
        for(unsigned i=0;i<n;i++)if(!strcmp(slice[i].id,cursor.id)){
            *out=cursor;*page=pos/IZ_MAX_APPS;return true;
        }
        if(pos+n>=total||!n)break;
    }
    iz_profile_set_view(0);iz_filter_changed(0,"");return false;
}
