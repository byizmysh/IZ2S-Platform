#pragma once
#include <dirent.h>
#include <sys/stat.h>
#include <strings.h>
#include <ctype.h>
// Four visible rows and two navigation actions. Paths never come from
// rendered, abbreviated labels. No file operation follows a link.
static struct {
 char dir[512],file[512],name[4][256],text[3][80];
 unsigned off;
 bool folder[4],more;
 uint64_t bytes;
} browser;
static bool file_folder(const char *path){
 if(strncmp(path,"sdmc:/",6)||strlen(path)>=512)return false;
 if(!path[6])return true;
 char tmp[512];strcpy(tmp,path);
 for(char *s=tmp+6;;){
  char *q=strchr(s,'/');if(q)*q=0;
  struct stat st;
  if(!*s||*s=='.'||strpbrk(s,"\\:")||lstat(tmp,&st)||!S_ISDIR(st.st_mode))return false;
  if(!q)return true;
  *q='/';s=q+1;
 }
}
static bool files_read(const char *dir,unsigned offset){
 if(!file_folder(dir))return false;
 DIR *in=opendir(dir);if(!in)return false;
 char current[512];strcpy(current,dir);
 memset(&browser,0,sizeof browser);
 strcpy(browser.dir,current);browser.off=offset;
 unsigned seen=0;
 struct dirent *e;
 while((e=readdir(in))){
  const char *s=e->d_name;
  if(*s=='.'||strlen(s)>255||strpbrk(s,"\\:\n\r"))continue;
  char full[512];
  int len=snprintf(full,sizeof full,"%s%s%s",current,current[6]?"/":"",s);
  struct stat st;
  if(len<0||len>=512||lstat(full,&st)||(!S_ISDIR(st.st_mode)&&!S_ISREG(st.st_mode)))continue;
  if(seen++<offset)continue;
  unsigned i=seen-offset-1;
  if(i==4){browser.more=true;break;}
  strcpy(browser.name[i],s);browser.folder[i]=S_ISDIR(st.st_mode);
 }
 closedir(in);
 return true;
}
static bool files_up(void){
 char path[512];strcpy(path,browser.dir);
 if(!path[6])return false;
 char *slash=strrchr(path,'/');if(slash==path+5)slash++;
 *slash=0;return files_read(path,0);
}
static bool files_select(unsigned i){
 if(i>=4||!*browser.name[i]||!file_folder(browser.dir))return false;
 char full[512];
 int n=snprintf(full,sizeof full,"%s%s%s",browser.dir,browser.dir[6]?"/":"",browser.name[i]);
 if(n<0||n>=512)return false;
 if(browser.folder[i])return files_read(full,0);
 struct stat st;if(lstat(full,&st)||!S_ISREG(st.st_mode))return false;
 strcpy(browser.file,full);browser.bytes=st.st_size;
 snprintf(browser.text[0],80,"%.40s",browser.name[i]);
 snprintf(browser.text[1],80,"%llu bytes",(unsigned long long)browser.bytes);
 browser.text[2][0]=0;
 const char *ext=strrchr(full,'.');
 if(ext&&(!strcasecmp(ext,".txt")||!strcasecmp(ext,".log")||!strcasecmp(ext,".ini")||!strcasecmp(ext,".cfg")||!strcasecmp(ext,".json"))){
  FILE *in=fopen(full,"rb");
  if(in){
   for(unsigned row=1;row<3;row++){
    char line[43]={0};if(!fgets(line,sizeof line,in))break;
    for(char *s=line;*s;s++)if((unsigned char)*s<32)*s=' ';
    strcpy(browser.text[row],line);
   }
   fclose(in);
  }
 }
 return true;
}
