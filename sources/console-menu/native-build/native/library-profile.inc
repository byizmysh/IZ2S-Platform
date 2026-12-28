/* Kept separate from favorites so a lost profile cannot unpin applications.
 * Only preferences + a small, bounded history live here. No app is modified. */
#define IZ_PROFILE_DIR "sdmc:/iz2s/config/"
#define IZ_PROFILE_FILE IZ_PROFILE_DIR "cards.v1"
#define IZ_RECENT_FILE IZ_PROFILE_DIR "recent.v1"
#define IZ_LIGHT_FILE IZ_PROFILE_DIR "light-mode"
#define IZ_START_FILE IZ_PROFILE_DIR "starting"
enum { IZ_GROUPS=13, IZ_RECENTS=5, IZ_PROFILE_LIMIT=1024 };
typedef struct {
    char id[64], title[17];
    unsigned char style;
    uint16_t order[IZ_GROUPS];
} IzPersonalCard;
typedef struct {
    uint32_t magic, crc, used;
    char groups[IZ_GROUPS][17];
    IzPersonalCard items[IZ_PROFILE_LIMIT];
} IzCardProfile;
typedef struct {uint32_t magic,crc;char ids[IZ_RECENTS][64];} IzHistory;
static IzCardProfile personal;
static IzHistory recent;
static bool personal_loaded,history_loaded,personal_bad,history_bad;
static unsigned current_view;
static bool light,marked_start;

static bool profile_dir(void){
    return (!mkdir("sdmc:/iz2s",0777)||errno==EEXIST)&&
           (!mkdir("sdmc:/iz2s/config",0777)||errno==EEXIST);
}
static bool short_label(const char *text){
    if(!text||strnlen(text,17)>16)return false;
    for(;*text;text++)if(*text<' '||*text>'~')return false;
    return true;
}
static size_t personal_size(const IzCardProfile *p){
    return sizeof(*p)-(IZ_PROFILE_LIMIT-p->used)*sizeof(*p->items);
}
/* The array is keyed by ID, not by display order. Keep it sorted to make
 * per-tile lookups logarithmic and duplicate checks a single pass. */
static int profile_card_cmp(const void *a,const void *b){
    return strcmp(((const IzPersonalCard *)a)->id,((const IzPersonalCard *)b)->id);
}
static bool profile_cards_valid(IzCardProfile *p){
    unsigned char seen[IZ_GROUPS][(IZ_PROFILE_LIMIT+7)/8]={{0}};
    unsigned members[IZ_GROUPS]={0},last[IZ_GROUPS]={0};
    bool sorted=true;
    for(unsigned i=0;i<p->used;i++){
        IzPersonalCard *item=&p->items[i];
        if(!key_valid(item->id)||!short_label(item->title)||item->style>3)return false;
        if(i&&strcmp(p->items[i-1].id,item->id)>0)sorted=false;
        for(unsigned g=0;g<IZ_GROUPS;g++){
            unsigned rank=item->order[g];
            if(!rank)continue;
            if(rank>p->used)return false;
            unsigned byte=(rank-1)/8,bit=1u<<((rank-1)%8);
            if(seen[g][byte]&bit)return false;
            seen[g][byte]|=bit;
            members[g]++;
            if(rank>last[g])last[g]=rank;
        }
    }
    for(unsigned g=0;g<IZ_GROUPS;g++)if(last[g]!=members[g])return false;
    if(!sorted)qsort(p->items,p->used,sizeof p->items[0],profile_card_cmp);
    for(unsigned i=1;i<p->used;i++)if(!strcmp(p->items[i-1].id,p->items[i].id))return false;
    return true;
}
static bool profile_decode(const char *path,bool hist,void *out){
    FILE *in=fopen(path,"rb");
    if(!in)return false;
    size_t limit=hist?sizeof(IzHistory):sizeof(IzCardProfile);
    memset(out,0,limit);
    size_t len=fread(out,1,limit,in);
    bool eof=fgetc(in)==EOF&&!ferror(in);fclose(in);
    uint32_t hdr[2];memcpy(hdr,out,sizeof hdr);
    // Upgrade the packed 3-collection file in memory. Leave the original
    // intact until the next explicit save has been verified.
    if(!hist&&eof&&len>=64&&hdr[0]==0x3150495au&&hdr[1]==crc32_bytes((unsigned char*)out+8,len-8)){
        typedef struct {char id[64],title[17];unsigned char style;uint16_t order[3];} Old;
        IzCardProfile *p=out;
        if(p->used>IZ_PROFILE_LIMIT||len!=64+p->used*sizeof(Old))return false;
        for(unsigned i=p->used;i>0;i--){
            Old old;memcpy(&old,(unsigned char*)out+64+(i-1)*sizeof old,sizeof old);
            memset(p->items+i-1,0,sizeof *p->items);memcpy(p->items+i-1,&old,sizeof old);
        }
        memset(p->groups+3,0,17*(IZ_GROUPS-3));
        for(unsigned i=0;i<3;i++)if(!short_label(p->groups[i]))return false;
        return profile_cards_valid(p);
    }
    if(!eof||len<8||hdr[0]!=(hist?0x3152495au:0x3250495au)||
       hdr[1]!=crc32_bytes((unsigned char*)out+8,len-8))return false;
    if(hist){
        IzHistory *h=out;
        for(unsigned i=0;i<IZ_RECENTS;i++){
            if(!h->ids[i][0])continue;
            if(!key_valid(h->ids[i])||(i&&!h->ids[i-1][0]))return false;
            for(unsigned j=0;j<i;j++)if(!strcmp(h->ids[i],h->ids[j]))return false;
        }
        return len==limit;
    }
    IzCardProfile *p=out;
    if(p->used>IZ_PROFILE_LIMIT||len!=personal_size(p))return false;
    for(unsigned j=0;j<IZ_GROUPS;j++)if(!short_label(p->groups[j]))return false;
    return profile_cards_valid(p);
}
static bool profile_load(bool hist,void *out){
    const char *path=hist?IZ_RECENT_FILE:IZ_PROFILE_FILE;
    const char *bak=hist?IZ_RECENT_FILE ".bak":IZ_PROFILE_FILE ".bak";
    if(profile_decode(path,hist,out)||profile_decode(bak,hist,out))return true;
    memset(out,0,hist?sizeof(IzHistory):sizeof(IzCardProfile));
    return access(path,F_OK)&&errno==ENOENT&&access(bak,F_OK)&&errno==ENOENT;
}
static void profile_need(bool hist){
    if(hist&&!history_loaded){history_bad=!profile_load(true,&recent);history_loaded=true;}
    if(!hist&&!personal_loaded){personal_bad=!profile_load(false,&personal);personal_loaded=true;}
}
static bool profile_write(bool hist,void *next,size_t len){
    if(!profile_dir())return false;
    const char *path=hist?IZ_RECENT_FILE:IZ_PROFILE_FILE;
    const char *tmp=hist?IZ_RECENT_FILE ".tmp":IZ_PROFILE_FILE ".tmp";
    const char *bak=hist?IZ_RECENT_FILE ".bak":IZ_PROFILE_FILE ".bak";
    uint32_t hdr[]={hist?0x3152495au:0x3250495au,crc32_bytes((unsigned char*)next+8,len-8)};
    memcpy(next,hdr,8);
    FILE *fp=fopen(tmp,"wb");if(!fp)return false;
    bool good=fwrite(next,1,len,fp)==len&&!fflush(fp)&&!fsync(fileno(fp));
    if(fclose(fp))good=false;
    void *verify=malloc(hist?sizeof(IzHistory):sizeof(IzCardProfile));
    good=good&&verify&&profile_decode(tmp,hist,verify)&&!memcmp(next,verify,len);
    bool moved=false;
    if(good&&profile_decode(path,hist,verify)){
        good=(!remove(bak)||errno==ENOENT);
        if(good)good=moved=!rename(path,bak);
    }else if(good&&!access(path,F_OK)){
        // Never discard the only readable backup.
        good=profile_decode(bak,hist,verify)&&!remove(path);
    }
    free(verify);
    if(good)good=!rename(tmp,path);
    if(!good){
        if(moved)rename(bak,path);
        remove(tmp);return false;
    }
    if(hist)memcpy(&recent,next,len);else memcpy(&personal,next,len);
    return true;
}
static IzPersonalCard *personal_find(IzCardProfile *p,const char *id){
    if(!id||!*id)return NULL;
    unsigned lo=0,hi=p->used;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        int cmp=strcmp(id,p->items[mid].id);
        if(!cmp)return &p->items[mid];
        if(cmp<0)hi=mid;
        else lo=mid+1;
    }
    return NULL;
}
static IzCardProfile *personal_copy(void){
    profile_need(false);
    if(personal_bad)return NULL;
    IzCardProfile *p=calloc(1,sizeof *p);
    if(p)memcpy(p,&personal,personal_size(&personal));
    return p;
}
static bool personal_save(IzCardProfile *p){
    unsigned n=0;
    for(unsigned i=0;i<p->used;i++){
        IzPersonalCard *a=p->items+i;
        bool used=false;for(unsigned g=0;g<IZ_GROUPS;g++)used|=a->order[g]!=0;
        if(a->style||*a->title||used)p->items[n++]=*a;
    }
    p->used=n;
    if(!profile_cards_valid(p)){free(p);return false;}
    bool ok=profile_write(false,p,personal_size(p));free(p);return ok;
}
const char *iz_profile_title(const char *id){
    profile_need(false);
    IzPersonalCard *a=personal_find(&personal,id);return a?a->title:"";
}
unsigned iz_card_style(const char *id){
    profile_need(false);
    IzPersonalCard *a=personal_find(&personal,id);return a?a->style:0;
}
unsigned iz_card_groups(const char *id){
    profile_need(false);
    IzPersonalCard *a=personal_find(&personal,id);unsigned mask=0;
    if(a)for(unsigned i=0;i<IZ_GROUPS;i++)if(a->order[i])mask|=1u<<i;
    return mask;
}
const char *iz_group_title(unsigned g){
    static const char *names[]={"Weekend","Travel","Play later","Folder 4","Folder 5","Folder 6","Folder 7","Folder 8","Folder 9","Folder 10","Folder 11","Folder 12","Home"};
    profile_need(false);
    if(g>=IZ_GROUPS)return "";
    return *personal.groups[g]?personal.groups[g]:names[g];
}
static void personal_remove(IzCardProfile *p,IzPersonalCard *a,unsigned g){
    unsigned old=a->order[g];a->order[g]=0;
    if(old)for(unsigned i=0;i<p->used;i++)if(p->items[i].order[g]>old)p->items[i].order[g]--;
}
bool iz_update_card(const char *id,const char *name,unsigned style,unsigned groups){
    if(!id||!key_valid(id)||!short_label(name)||style>3||groups>=8192)return false;
    IzCardProfile *p=personal_copy();if(!p)return false;
    IzPersonalCard *a=personal_find(p,id);
    if(!a){
        if(p->used==IZ_PROFILE_LIMIT){free(p);return false;}
        a=p->items+p->used++;strcpy(a->id,id);
    }
    strcpy(a->title,name);a->style=style;
    for(unsigned g=0;g<IZ_GROUPS;g++){
        if(!(groups&(1u<<g)))personal_remove(p,a,g);
        else if(!a->order[g]){
            unsigned max=0;
            for(unsigned i=0;i<p->used;i++)if(max<p->items[i].order[g])max=p->items[i].order[g];
            if(max>=IZ_PROFILE_LIMIT){free(p);return false;}
            a->order[g]=max+1;
        }
    }
    return personal_save(p);
}
bool iz_group_edit(unsigned g,const char *name,bool clear){
    if(g>=IZ_GROUPS||!short_label(name))return false;
    IzCardProfile *p=personal_copy();if(!p)return false;
    strcpy(p->groups[g],name);
    if(clear)for(unsigned i=0;i<p->used;i++)p->items[i].order[g]=0;
    return personal_save(p);
}
bool iz_group_move(const char *id,unsigned g,int delta){
    if(!id||!key_valid(id)||g>=IZ_GROUPS||(delta!=1&&delta!=-1))return false;
    IzCardProfile *p=personal_copy();if(!p)return false;
    IzPersonalCard *a=personal_find(p,id);
    if(a&&a->order[g])for(unsigned i=0;i<p->used;i++){
        IzPersonalCard *other=p->items+i;
        if(other->order[g]&&other->order[g]==a->order[g]+delta){
            other->order[g]=a->order[g];a->order[g]+=delta;
            return personal_save(p);
        }
    }
    free(p);return false;
}
bool iz_record_recent(const char *id){
    if(!id||!key_valid(id))return false;
    profile_need(true);if(history_bad)return false;
    if(!strcmp(id,recent.ids[0]))return true;
    IzHistory h={0};strcpy(h.ids[0],id);
    unsigned n=1;
    for(unsigned i=0;i<IZ_RECENTS&&n<IZ_RECENTS;i++)
        if(*recent.ids[i]&&strcmp(recent.ids[i],id))strcpy(h.ids[n++],recent.ids[i]);
    return profile_write(true,&h,sizeof h);
}
unsigned iz_profile_view(void){return current_view;}
void iz_profile_set_view(unsigned v){current_view=v<=IZ_GROUPS+1?v:0;}
unsigned iz_profile_rank(const char *id){
    if(!id||!*id)return 0;
    if(current_view==1){
        profile_need(true);
        for(unsigned i=0;i<IZ_RECENTS;i++)if(!strcmp(id,recent.ids[i]))return i+1;
        return 0;
    }
    if(current_view<2)return 0;
    profile_need(false);
    IzPersonalCard *a=personal_find(&personal,id);
    return a?a->order[current_view-2]:0;
}
// An incomplete launch is only a signal to offer the lightweight UI.
// Successful entry into an app must never count as a launcher failure.
static bool profile_flag(const char *file,unsigned v){
    if(!v)return !remove(file)||errno==ENOENT;
    if(!profile_dir())return false;
    FILE *out=fopen(file,"wb");if(!out)return false;
    bool ok=fputc(v,out)!=EOF&&!fflush(out)&&!fsync(fileno(out));
    return fclose(out)==0&&ok;
}
static bool simple_view;
bool iz_simple_mode(void){return simple_view;}
bool iz_simple_set(bool enabled){
    if(!profile_flag(IZ_PROFILE_DIR "simple-view",enabled?1:0))return false;
    simple_view=enabled;return true;
}
void iz_profile_begin(void){
    simple_view=!access(IZ_PROFILE_DIR "simple-view",F_OK);
    current_view=0;personal_loaded=history_loaded=false;
    if(!IZ_LIGHT_VIEW){light=marked_start=false;return;}
    FILE *f=fopen(IZ_START_FILE,"rb");
    int previous=f?fgetc(f):0;if(f)fclose(f);
    light=previous==2||!access(IZ_LIGHT_FILE,F_OK);
    marked_start=profile_flag(IZ_START_FILE,previous==1||previous==2?2:1);
}
void iz_profile_ready(void){
    if(marked_start){marked_start=false;profile_flag(IZ_START_FILE,0);}
}
bool iz_light_mode(void){return light;}
bool iz_light_set(bool enabled){
    if(!profile_flag(IZ_LIGHT_FILE,enabled?1:0))return false;
    light=enabled;return true;
}

#define CURSOR_PATH IZ_PROFILE_DIR "position.v1"
bool iz_cursor_save(const char *id,unsigned tab,const char *query){
    if(!id||strnlen(id,48)>=48||!key_valid(id)||tab>3||!short_label(query)||!profile_dir())return false;
    IzCursor x={.tab=tab,.view=current_view};
    strcpy(x.id,id);strcpy(x.query,query);
    x.crc=crc32_bytes(&x,sizeof x);
    FILE *f=fopen(CURSOR_PATH ".tmp","wb");
    if(!f)return false;
    bool ok=fwrite(&x,sizeof x,1,f)==1&&!fflush(f)&&!fsync(fileno(f));
    if(fclose(f))ok=false;
    if(ok&&!rename(CURSOR_PATH ".tmp",CURSOR_PATH))return true;
    remove(CURSOR_PATH ".tmp");return false;
}
bool iz_cursor_read(IzCursor *out){
    FILE *f=fopen(CURSOR_PATH,"rb");if(!f)return false;
    IzCursor x;
    bool ok=fread(&x,sizeof x,1,f)==1&&fgetc(f)==EOF&&!ferror(f);
    fclose(f);
    if(!ok||x.tab>3||x.view>13||x.id[47]||x.query[16]||!key_valid(x.id)||!short_label(x.query))return false;
    uint32_t crc=x.crc;x.crc=0;
    if(crc!=crc32_bytes(&x,sizeof x))return false;
    *out=x;return true;
}

unsigned iz_home_rank(const char *id){
    profile_need(false);
    IzPersonalCard *a=personal_find(&personal,id);
    return a&&a->order[12]?a->order[12]:IZ_PROFILE_LIMIT+1;
}
