#pragma once
#include <dirent.h>
#include <sys/stat.h>
#define CHEESE_ROOT "sdmc:/iz2s/iz2s-cheese"
#define CHEESE_APP "sdmc:/switch/iz2s-cheese/iz2s-cheese.nro"
extern unsigned iz_tool_token(const char *);
static bool app_slug(const char *path,char slug[48]){
 if(strncmp(path,"sdmc:/switch/",13))return false;
 const char *start=path+13,*end=strchr(start,'/');
 if(!end||end==start||end-start>47)return false;
 size_t n=end-start;
 if(strlen(end+1)!=n+4||strncmp(start,end+1,n)||strcasecmp(end+1+n,".nro"))return false;
 memcpy(slug,start,n);slug[n]=0;return true;
}
static bool cheese_managed(const char *slug){
 FILE *in=fopen(CHEESE_ROOT "/installed-nro.tsv","rb");if(!in)return false;
 char line[196],prefix[64];snprintf(prefix,sizeof prefix,"%s\tnro\t",slug);
 bool found=false;
 for(unsigned i=0;i<4096&&fgets(line,sizeof line,in);i++){
  const char *hash=line+strlen(prefix);
  if(!strncmp(line,prefix,strlen(prefix))&&strspn(hash,"0123456789abcdef")==64){found=true;break;}
 }
 fclose(in);return found;
}
static bool cheese_version(const char *file,const char *slug,char version[24]){
 FILE *in=fopen(file,"rb");if(!in)return false;
 char line[512],prefix[64];snprintf(prefix,sizeof prefix,"app\t%s\t",slug);
 bool found=false;
 for(unsigned i=0;i<16384&&fgets(line,sizeof line,in);i++){
  if(strncmp(line,prefix,strlen(prefix)))continue;
  const char *s=line+strlen(prefix);
  if(!strncmp(s,"nro\t",4))s+=4;
  else if(!strncmp(s,"nro-zip\t",8))s+=8;
  else continue;
  size_t n=strcspn(s,"\t\n\r");
  if(!n||n>=24||s[n]!='\t')continue;
  memcpy(version,s,n);version[n]=0;found=true;break;
 }
 fclose(in);return found;
}
static void cheese_summary(const char *app,char result[3][80]){
 char slug[48],v[24]={0};
 strcpy(result[0],"No matching Cheese receipt");
 strcpy(result[1],"Updates and repair are managed in Cheese.");
 strcpy(result[2],"Check the selected build before updating.");
 if(!app_slug(app,slug)||!cheese_managed(slug))return;
 snprintf(result[0],80,"Cheese  /  %.34s",slug);
 DIR *dir=opendir(CHEESE_ROOT);
 if(dir){
  unsigned seen=0;
  struct dirent *e;
  while(!*v&&seen<8&&(e=readdir(dir))){
   if(strncmp(e->d_name,"catalog-",8)||strlen(e->d_name)!=76||strcmp(e->d_name+72,".tsv"))continue;
   char path[146];snprintf(path,sizeof path,CHEESE_ROOT "/%.76s",e->d_name);
   cheese_version(path,slug,v);seen++;
  }
  closedir(dir);
 }
 if(!*v)cheese_version(CHEESE_ROOT "/remote.tsv",slug,v);
 if(*v)snprintf(result[1],80,"Cached catalog version   %s",v);
}
