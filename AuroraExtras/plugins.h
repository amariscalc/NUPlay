#include <dirent.h>
#include <strings.h>
#define AU_DIR ROOT "/plugins"
enum {AU_BASE=sizeof(auBuiltins)/sizeof(*auBuiltins),AU_EXTRA=2};
static EmuSystem emu_systems[AU_BASE+AU_EXTRA];
static int auCount;
#define EMU_SYSTEMS auCount
typedef struct {char name[25],tag[7],folder[256],nro[320],extensions[128];} AuExternal;
static AuExternal auExt[AU_EXTRA];
static char *auTrim(char *s){
 while(isspace((unsigned char)*s))s++;
 size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;
 return s;
}
static int auParsePlugin(FILE *f,AuExternal *p){
 char line[384];int enabled=0,section=0,seen=0;
 memset(p,0,sizeof *p);
 while(fgets(line,sizeof line,f)){
  if(!strchr(line,'\n')&&!feof(f))return 0;
  char *k=auTrim(line);if(!*k||*k=='#'||*k==';')continue;
  if(*k=='['){if(strcmp(k,"[plugin]")||section)return 0;section=1;continue;}
  char *v=strchr(k,'=');if(!section||!v)return 0;
  *v++=0;k=auTrim(k);v=auTrim(v);if(!*v)return 0;
  int bit=0;
  if(!strcmp(k,"enabled")){bit=1;enabled=!strcasecmp(v,"true")||!strcmp(v,"1");}
  else if(!strcmp(k,"name")){
   bit=2;if(strlen(v)>=sizeof p->name)return 0;
   for(char *s=v;*s;s++)if(!isalnum((unsigned char)*s)&&*s!=' '&&*s!='-')return 0;
   strcpy(p->name,v);
  }else if(!strcmp(k,"tag")){
   bit=4;if(strlen(v)<2||strlen(v)>=sizeof p->tag||v[strspn(v,"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")])return 0;
   strcpy(p->tag,v);
  }else if(!strcmp(k,"nro")){
   bit=8;size_t n=strlen(v);
   if(n<13||strncmp(v,"/switch/",8)||strcmp(v+n-4,".nro")||strstr(v,"//")||v[n-5]=='/')return 0;
   for(size_t i=8;i<n-4;i++)if(!isalnum((unsigned char)v[i])&&!strchr("/_-",v[i]))return 0;
   int len=snprintf(p->nro,sizeof p->nro,SD_PREFIX "%s",v);
   if(len<0||(size_t)len>=sizeof p->nro)return 0;
  }else if(!strcmp(k,"extensions")){
   bit=16;if(strlen(v)>sizeof p->extensions-3)return 0;
   int l=0,n=1;p->extensions[0]='|';
   for(;*v;v++){
    if(*v==','){if(!l)return 0;l=0;p->extensions[n++]='|';}
    else if(isalnum((unsigned char)*v)&&++l<=8)p->extensions[n++]=(char)tolower((unsigned char)*v);
    else return 0;
   }
   if(!l)return 0;
   p->extensions[n++]='|';p->extensions[n]=0;
  }else return 0;
  if(seen&bit)return 0;
  seen|=bit;
 }
 if(ferror(f)||!enabled||seen!=31)return 0;
 snprintf(p->folder,sizeof p->folder,EMU_ROOT "/%s",p->tag);
 for(int i=0;i<auCount;i++)if(!strcasecmp(p->name,emu_systems[i].name)||!strcasecmp(p->tag,emu_systems[i].tag))return 0;
 struct stat st;return !stat(p->nro,&st)&&S_ISREG(st.st_mode)&&st.st_size>=128;
}
static void auPlugins(void){
 memcpy(emu_systems,auBuiltins,sizeof auBuiltins);auCount=AU_BASE;
 mkdir(AU_DIR,0777);DIR *d=opendir(AU_DIR);if(!d)return;
 struct dirent *e;char names[32][96];int count=0;
 while(count<32&&(e=readdir(d))){
  size_t n=strlen(e->d_name);if(n<5||n>=96||e->d_name[0]=='.'||strcasecmp(e->d_name+n-4,".ini"))continue;
  int j=count++;while(j&&strcmp(names[j-1],e->d_name)>0){strcpy(names[j],names[j-1]);j--;}
  strcpy(names[j],e->d_name);
 }
 closedir(d);
 for(int i=0;i<count&&auCount<AU_BASE+AU_EXTRA;i++){
  char path[512];snprintf(path,sizeof path,AU_DIR "/%s",names[i]);
  FILE *f=fopen(path,"r");if(!f)continue;
  AuExternal *p=&auExt[auCount-AU_BASE];int ok=auParsePlugin(f,p);fclose(f);
  if(ok)emu_systems[auCount++]=(EmuSystem){p->name,p->folder,p->nro,p->extensions,EMU_HIDE,p->tag,NULL,0,EMU_RETROARCH,-1};
 }
}
