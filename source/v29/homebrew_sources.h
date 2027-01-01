#ifndef NX2_HOMEBREW_SOURCES_H
#define NX2_HOMEBREW_SOURCES_H
#include "homebrew_library.h"
#include "homebrew_upstream.h"
typedef struct {char path[600];HbUpstream upstream;} HbSource;
typedef struct {int count;HbSource entries[128];} HbSources;
static int hb_source_find(const HbSources *s,const char *path){
 for(int i=0;i<s->count;i++)if(!strcasecmp(s->entries[i].path,path))return i;
 return -1;
}
static int hb_source_set(HbSources *s,const char *path,const HbUpstream *u){
 if(!hb_library_path(path)||!u||!hb_repo_valid(u->repo)||!mm_safe_value(u->asset)||
 (!mm_suffix(u->asset,".nro")&&!mm_suffix(u->asset,".zip")))return 0;
 int i=hb_source_find(s,path);
 if(i<0){if(s->count>=128)return 0;i=s->count++;}
 strcpy(s->entries[i].path,path);s->entries[i].upstream=*u;return 1;
}
static int hb_sources_load(HbSources *s,const char *file){
 s->count=0;FILE *f=fopen(file,"r");if(!f)return 0;
 char line[1200];
 while(fgets(line,sizeof(line),f)){
  size_t n=strlen(line);if(n&&line[n-1]!='\n'&&!feof(f)){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}
  line[strcspn(line,"\r\n")]=0;
  char *repo=strchr(line,'\t');if(!repo)continue;*repo++=0;
  char *asset=strchr(repo,'\t');if(!asset)continue;*asset++=0;
  HbUpstream u={0};if(strlen(repo)>=sizeof(u.repo)||strlen(asset)>=sizeof(u.asset))continue;
  strcpy(u.repo,repo);strcpy(u.asset,asset);hb_source_set(s,line,&u);
 }
 int ok=!ferror(f);fclose(f);return ok;
}
static int hb_sources_stage(const HbSources *s,const char *temp){
 FILE *f=fopen(temp,"w");if(!f)return 0;
 int ok=1;
 for(int i=0;i<s->count&&ok;i++){const HbSource *e=&s->entries[i];ok=fprintf(f,"%s\t%s\t%s\n",e->path,e->upstream.repo,e->upstream.asset)>0;}
 if(!mm_sync(f))ok=0;
 if(!ok)remove(temp);
 return ok;
}
#endif
