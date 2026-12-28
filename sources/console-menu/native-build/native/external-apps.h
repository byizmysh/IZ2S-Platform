#pragma once
// Read-only integration. Ignore aliases to folders, menu backups or arbitrary
// files outside the store. Match paths case-insensitively on FAT.
static void external_apps(void){
 const char *list="sdmc:/switch/shortcuts.txt";
 struct stat st;
 if(media_stat(list,false,&st)||st.st_size>256*1024)return;
 FILE *in=fopen(list,"rb");if(!in)return;
 char line[608];
 while(fgets(line,sizeof line,in)&&program_count<MAX_PROGRAMS){
  if(!strchr(line,'\n')&&!feof(in)){int ch;while((ch=getc(in))!=EOF&&ch!='\n'){}continue;}
  if(*line=='#')continue;
  char *p=strchr(line,'=');if(!p||p==line)continue;
  p++;p[strcspn(p,"\r\n")]=0;
  if(strlen(p)>=512||strncasecmp(p,"sdmc:/brewstore/apps/",21)||!iz_nro_suffix(p)||media_stat(p,false,&st))continue;
  bool duplicate=false;
  for(u32 i=0;i<program_count;i++)if(!strcasecmp(p,programs[i].path)){duplicate=true;break;}
  if(!duplicate)add_program(p,strrchr(p,'/')+1);
 }
 fclose(in);
}
