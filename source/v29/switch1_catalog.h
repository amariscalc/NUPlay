#ifndef NUPLAY_SWITCH1_CATALOG_H
#define NUPLAY_SWITCH1_CATALOG_H
/* NUPlay's Switch 1 section: the Switch games of /switch/GAMES and /switch/GAMES/Switch1/. A game is its file (NSP, NSZ, XCI, XCZ;
 * whole, or in parts: name.nsp.001, .002...) or, once NUPlay Switch 1 has unpacked it, its folder beside it (<name>.nuplay/: exefs/,
 * romfs.bin, info.txt, icon.jpg), which starts at once; a folder whose file was deleted is listed by itself. An update beside its
 * game (<name>.update.nsp, or a name with its title id, which ends in 800) isn't a game: NUPlay Switch 1 lays it over its game. */
#include <dirent.h>
#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#define NS1_MAX 256
static char ns1_files[NS1_MAX][256];   /* from /switch/GAMES/: "Switch1/Game.nsz", "Game.nsp.001", "Switch1/Game.nuplay" */
static char ns1_names[NS1_MAX][128];   /* as shown: the game's own name once unpacked (info.txt), else its file's */
static unsigned char ns1_ready[NS1_MAX];  /* its folder is there: it starts without unpacking */
static int ns1_count,ns1_pos;
static int ns1_ends(const char *s,const char *end){size_t n=strlen(s),m=strlen(end);return n>=m&&!strcasecmp(s+n-m,end);}
static const char *ns1_kind(const char *name){
 if(ns1_ends(name,".nuplay"))return T("Unpacked");
 size_t n=strlen(name);
 if(n>4&&!strcmp(name+n-4,".001"))n-=4;
 if(n<=4)return NULL;
 const char *e=name+n-4;
 if(!strncasecmp(e,".nsp",4))return "NSP";
 if(!strncasecmp(e,".nsz",4))return "NSZ";
 if(!strncasecmp(e,".xci",4))return "XCI";
 if(!strncasecmp(e,".xcz",4))return "XCZ";
 return NULL;
}
/* text copied into a smaller place: cut, when it must be, before a whole UTF-8 character */
static void ns1_copy(char *out,size_t cap,const char *s){
 size_t n=strlen(s);if(n>=cap){n=cap-1;while(n&&((unsigned char)s[n]&0xC0)==0x80)n--;}
 memcpy(out,s,n);out[n]=0;
}
/* the title id in a name, "[0100ABCD12345000]", or 0 */
static unsigned long long ns1_id_in(const char *name){
 for(const char *p=strchr(name,'[');p;p=strchr(p+1,'[')){
  int ok=1;for(int k=1;k<=16&&ok;k++){char c=p[k];ok=(c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F');}
  if(ok&&p[17]==']')return strtoull(p+1,NULL,16);
 }
 return 0;
}
/* an update (laid over its game by NUPlay Switch 1, never a game of its own) */
static int ns1_is_update(const char *name){
 for(const char *p=name;*p;p++)if(!strncasecmp(p,".update.",8))return 1;
 return (ns1_id_in(name)&0x800)!=0;
}
/* the folder a game's file is unpacked into (NUPlay Switch 1 names it the same way: its FolderFor): the file's name without .001
 * and its ending, at most 100 bytes (a whole UTF-8 character at the end), no space or dot at its end, then .nuplay */
static int ns1_folder_for(const char *file,char *out,size_t cap){
 char stem[256];ns1_copy(stem,sizeof(stem),file);size_t n=strlen(stem);
 if(n>4&&!strcasecmp(stem+n-4,".001"))stem[n-=4]=0;
 if(n>4&&ns1_kind(stem)&&!ns1_ends(stem,".nuplay"))stem[n-=4]=0;
 const char *slash=strrchr(stem,'/');size_t dir=slash?(size_t)(slash-stem)+1:0;
 if(n-dir>100){n=dir+100;while(n>dir&&((unsigned char)stem[n]&0xC0)==0x80)n--;stem[n]=0;}
 while(n>dir&&(stem[n-1]==' '||stem[n-1]=='.'))stem[--n]=0;
 int w=snprintf(out,cap,"%s.nuplay",stem);return w>0&&(size_t)w<cap;
}
/* a folder's info.txt: whether it is there, and the game's name in it */
static int ns1_info(const char *folder,char *title,size_t cap){
 char p[900];snprintf(p,sizeof(p),"%s/info.txt",folder);FILE *f=fopen(p,"r");if(!f)return 0;
 char line[300];if(title&&cap)title[0]=0;
 while(fgets(line,sizeof(line),f))if(title&&cap&&!strncmp(line,"title=",6)){line[strcspn(line,"\r\n")]=0;ns1_copy(title,cap,line+6);}
 fclose(f);return 1;
}
static void ns1_plain(const char *rel,char *out,size_t cap){  /* a file's name as shown: without its folder, .001 and ending */
 const char *name=strrchr(rel,'/');name=name?name+1:rel;
 char s[256];snprintf(s,sizeof(s),"%s",name);size_t n=strlen(s);
 if(n>4&&!strcasecmp(s+n-4,".001"))s[n-=4]=0;
 if(ns1_ends(s,".nuplay"))s[n-=7]=0;else if(n>4&&ns1_kind(s))s[n-=4]=0;
 ns1_copy(out,cap,s);
}
static int ns1_cmp(const void *a,const void *b){return strcasecmp(a,b);}
static void ns1_scan_dir(const char *root,const char *prefix){
 char dir[768];int dn=snprintf(dir,sizeof(dir),"%s%s%.*s",root,*prefix?"/":"",(int)(*prefix?strlen(prefix)-1:0),prefix);
 if(dn<0||(size_t)dn>=sizeof(dir))return;
 DIR *d=dir_open(dir);if(!d)return;struct dirent *e;
 while(ns1_count<NS1_MAX&&(e=readdir(d))){
  if(e->d_name[0]=='.'||!ns1_kind(e->d_name))continue;
  int valid=1;for(const unsigned char *q=(const unsigned char*)e->d_name;*q;q++)if(*q<32||*q==127||*q=='/'||*q=='\\')valid=0;
  if(!valid)continue;
  char path[1100],name[256];struct stat st;
  int n=snprintf(path,sizeof(path),"%s/%s",dir,e->d_name),m=snprintf(name,sizeof(name),"%s%s",prefix,e->d_name);
  if(n<0||(size_t)n>=sizeof(path)||m<0||(size_t)m>=sizeof(name)||stat(path,&st))continue;
  int folder=ns1_ends(e->d_name,".nuplay");
  if(folder?!S_ISDIR(st.st_mode)||!ns1_info(path,NULL,0):!S_ISREG(st.st_mode)||ns1_is_update(e->d_name))continue;
  memcpy(ns1_files[ns1_count++],name,(size_t)m+1);
 }
 closedir(d);
}
/* the list again: the games' files and the folders unpacked from them; a folder whose file is listed is that file's card */
static void ns1_refresh(const char *root){
 ns1_count=0;ns1_pos=0;
 ns1_scan_dir(root,"");ns1_scan_dir(root,"Switch1/");
 qsort(ns1_files,(size_t)ns1_count,sizeof(ns1_files[0]),ns1_cmp);
 char folder[300],path[1100];int kept=0;
 for(int i=0;i<ns1_count;i++){
  int dup=0;
  if(ns1_ends(ns1_files[i],".nuplay"))for(int j=0;j<ns1_count&&!dup;j++)dup=j!=i&&!ns1_ends(ns1_files[j],".nuplay")&&ns1_folder_for(ns1_files[j],folder,sizeof(folder))&&!strcmp(folder,ns1_files[i]);
  if(dup)continue;
  if(kept!=i)memcpy(ns1_files[kept],ns1_files[i],sizeof(ns1_files[0]));
  kept++;
 }
 ns1_count=kept;
 for(int i=0;i<ns1_count;i++){
  char title[128]="";int ready;
  if(ns1_ends(ns1_files[i],".nuplay")){snprintf(path,sizeof(path),"%s/%s",root,ns1_files[i]);ready=ns1_info(path,title,sizeof(title));}
  else{ready=ns1_folder_for(ns1_files[i],folder,sizeof(folder))&&(snprintf(path,sizeof(path),"%s/%s",root,folder),ns1_info(path,title,sizeof(title)));}
  ns1_ready[i]=(unsigned char)ready;
  if(title[0])ns1_copy(ns1_names[i],sizeof(ns1_names[i]),title);else ns1_plain(ns1_files[i],ns1_names[i],sizeof(ns1_names[i]));
 }
}
#endif
