/* NUPlay: the Emulators section. Each system has its games in /switch/GAMES/emulators/<system>/ (and one level of folders
 * below it), and its own emulator, a program NUPlay starts through hbmenu's next-load API:
 *   "<emulator NRO>" "<game file>" "menu=<NUPlay.nro>"
 * The list shows the files a player would pick: a .cue, not the .bin tracks it names; an .m3u, not the discs it lists. */
#include <ctype.h>
#define EMU_MAX 512
typedef struct {
 const char *name,*folder,*nro,*exts;  /* exts: "|cue|chd|...|" */
 const char *hide;                      /* folders of its own in the games folder, not games: "|bios|saves|states|covers|" */
 const char *tag;                       /* its short name (PSX, GB...) */
 const unsigned char *icon;unsigned icon_len;  /* its icon (PNG) */
 int kind;                              /* how its emulator is started: EMU_OWN, EMU_RETROARCH */
 int bios;                              /* its BIOS, in its bios/ folder: 0 a file of 512 KB, which it can do without (it has its
                                         * own); n>0 a file of n KB, which it needs; -1 none (it uses none) */
} EmuSystem;
/* EMU_OWN: NUPlay's own emulator ("<nro>" "<game>" "home=" "menu="). EMU_RETROARCH: a core of RetroArch for Switch 2, given the
 * game's path ("<nro>" "<game>"). */
enum {EMU_OWN,EMU_RETROARCH};

/* the first of a system's emulator's places ("a|b|c") that is there; "" when none is */
static __attribute__((unused)) void emu_find_nro(const char *list,char *out,size_t cap){
 const char *p=list;out[0]=0;
 while(p&&*p){
  const char *bar=strchr(p,'|');size_t n=bar?(size_t)(bar-p):strlen(p);char path[700];struct stat st;
  snprintf(path,sizeof(path),"%.*s",(int)(n<sizeof(path)-1?n:sizeof(path)-1),p);
  if(!stat(path,&st)&&S_ISREG(st.st_mode)){snprintf(out,cap,"%s",path);return;}
  p=bar?bar+1:NULL;
 }
}

/* where its games are: its folder, or the one the user chose (folders.h) */
static const char *emu_games(const EmuSystem *s);
typedef struct {char rel[400];char name[200];char ext[8];char cover[700];int crypt;} EmuGame;  /* crypt: a 3DS game's, below */
typedef struct {EmuGame *g;int n;int bios;char bios_name[120];} EmuList;

static __attribute__((unused)) const char *emu_ext(const char *name){
 const char *d=strrchr(name,'.');
 return d&&d!=name?d+1:"";
}
static __attribute__((unused)) int emu_has_ext(const EmuSystem *s,const char *name){
 const char *e=emu_ext(name);char want[16];size_t n=strlen(e);
 if(!n||n>8)return 0;
 want[0]='|';
 for(size_t i=0;i<n;i++)want[i+1]=(char)tolower((unsigned char)e[i]);
 want[n+1]='|';want[n+2]=0;
 return strstr(s->exts,want)!=NULL;
}
static __attribute__((unused)) int emu_icmp(const void *a,const void *b){
 const EmuGame *x=a,*y=b;int c=strcasecmp(x->name,y->name);
 return c?c:strcmp(x->rel,y->rel);
}

/* the names a .cue or an .m3u names in its folder (FILE "x.bin" BINARY; an .m3u: one file a line) */
typedef struct {char (*names)[256];int n,cap;} EmuRefs;
static __attribute__((unused)) void emu_ref_add(EmuRefs *r,const char *name){
 if(!*name)return;
 const char *b=strrchr(name,'/');
 if(!b)b=strrchr(name,'\\');
 b=b?b+1:name;
 if(r->n==r->cap){
  int cap=r->cap?r->cap*2:64;void *p=realloc(r->names,(size_t)cap*256);
  if(!p)return;
  r->names=p;r->cap=cap;
 }
 snprintf(r->names[r->n++],256,"%s",b);
}
static __attribute__((unused)) void emu_refs_of(const char *path,int m3u,EmuRefs *r){
 FILE *f=fopen(path,"r");char line[600];
 if(!f)return;
 while(fgets(line,sizeof(line),f)){
  char *s=line;size_t n;
  while(*s==' '||*s=='\t')s++;
  n=strlen(s);
  while(n&&(s[n-1]=='\r'||s[n-1]=='\n'||s[n-1]==' '))s[--n]=0;
  if(m3u){
   if(*s&&*s!='#')emu_ref_add(r,s);
   continue;
  }
  if(strncasecmp(s,"FILE",4)||(s[4]!=' '&&s[4]!='\t'))continue;
  s+=5;
  while(*s==' '||*s=='\t')s++;
  if(*s=='"'){
   char *q=strchr(s+1,'"');
   if(!q)continue;
   *q=0;emu_ref_add(r,s+1);
  }else{
   char *sp=strpbrk(s," \t");
   if(sp)*sp=0;
   emu_ref_add(r,s);
  }
 }
 fclose(f);
}
static __attribute__((unused)) int emu_refd(const EmuRefs *r,const char *name){
 for(int i=0;i<r->n;i++)if(!strcasecmp(r->names[i],name))return 1;
 return 0;
}

/* "Game (Disc 2).cue": its disc's number (2), and the game's name without it ("Game") in base; 0 when the name has no disc in it.
 * Disc, Disco, Disk and CD are understood: "Game (Disco 1) (ES).cue" is disc 1 of "Game (ES)". */
static __attribute__((unused)) int emu_disc_of(const char *name,char *base,size_t cap){
 static const char *words[]={"disc ","disco ","disk ","cd "};
 const char *x=emu_ext(name);size_t len=*x?(size_t)(x-name)-1:strlen(name);
 for(size_t i=0;i<len;i++){
  const char *p=name+i+1;size_t w=0;int n=0;
  if(name[i]!='(')continue;
  for(size_t k=0;k<sizeof(words)/sizeof(*words);k++)if(!strncasecmp(p,words[k],strlen(words[k]))){w=strlen(words[k]);break;}
  if(!w||!isdigit((unsigned char)p[w]))continue;
  p+=w;
  while(isdigit((unsigned char)*p)&&n<1000)n=n*10+(*p++-'0');
  if(*p!=')'||!n)continue;
  p++;
  size_t pre=i;
  while(pre&&name[pre-1]==' ')pre--;
  snprintf(base,cap,"%.*s%.*s",(int)pre,name,(int)(name+len-p),p);
  return n;
 }
 return 0;
}
typedef struct {const char *name;char base[200];int disc;} EmuDisc;
static int emu_disc_cmp(const void *a,const void *b){const EmuDisc *x=a,*y=b;int c=strcasecmp(x->base,y->base);if(c)return c;c=strcasecmp(emu_ext(x->name),emu_ext(y->name));return c?c:x->disc-y->disc;}
/* the discs of one game in a folder ("... (Disc 1).cue", "... (Disc 2).cue") get an .m3u of their own, written beside them when there
 * is none: the game is listed once, and the emulator can change its discs. Its discs are then the .m3u's (added to refs). */
static void emu_group_discs(const char *dir,const EmuRefs *cands,EmuRefs *refs){
 EmuDisc *v=calloc((size_t)(cands->n?cands->n:1),sizeof(EmuDisc));int n=0;
 if(!v)return;
 for(int i=0;i<cands->n;i++){
  if(emu_refd(refs,cands->names[i]))continue;
  v[n].name=cands->names[i];v[n].disc=emu_disc_of(v[n].name,v[n].base,sizeof(v[n].base));
  if(v[n].disc)n++;
 }
 qsort(v,(size_t)n,sizeof(*v),emu_disc_cmp);
 for(int i=0;i<n;){
  int j=i+1;
  while(j<n&&!strcasecmp(v[j].base,v[i].base)&&!strcasecmp(emu_ext(v[j].name),emu_ext(v[i].name)))j++;
  if(j-i>=2){
   char m3u[1100];struct stat st;int ok;
   snprintf(m3u,sizeof(m3u),"%s/%.200s.m3u",dir,v[i].base);
   ok=!stat(m3u,&st);
   if(!ok){FILE *f=fopen(m3u,"w");if(f){for(int k=i;k<j;k++)fprintf(f,"%s\n",v[k].name);ok=fclose(f)==0;}}
   if(ok)for(int k=i;k<j;k++)emu_ref_add(refs,v[k].name);
  }
  i=j;
 }
 free(v);
}

/* one folder: its games into l (rel names start with prefix) */
static __attribute__((unused)) void emu_scan_dir(const EmuSystem *s,const char *dir,const char *prefix,EmuList *l,int depth){
 DIR *d=dir_open(dir);struct dirent *e;EmuRefs refs={0},discs={0};
 if(!d)return;
 /* the files the folder's .cue and .m3u files name, first; and the discs that may be one game's */
 while((e=readdir(d))){
  const char *x=emu_ext(e->d_name);int m3u=!strcasecmp(x,"m3u");char p[1100],base[200];
  if(e->d_name[0]=='.')continue;
  if((!strcasecmp(x,"cue")||!strcasecmp(x,"chd")||!strcasecmp(x,"pbp"))&&emu_disc_of(e->d_name,base,sizeof(base)))emu_ref_add(&discs,e->d_name);
  if(!m3u&&strcasecmp(x,"cue"))continue;
  snprintf(p,sizeof(p),"%s/%s",dir,e->d_name);
  emu_refs_of(p,m3u,&refs);
 }
 emu_group_discs(dir,&discs,&refs);free(discs.names);
 /* (opened again: libnx's SD card has no rewinddir, it fails with ENOSYS and the second pass would see nothing) */
 closedir(d);d=dir_open(dir);
 if(!d){free(refs.names);return;}
 while((e=readdir(d))&&l->n<EMU_MAX){
  const char *n=e->d_name,*x;char p[1100];struct stat st;
  if(n[0]=='.')continue;
  snprintf(p,sizeof(p),"%s/%s",dir,n);
  if(stat(p,&st))continue;
  if(S_ISDIR(st.st_mode)){
   char h[80],pre[300];
   snprintf(h,sizeof(h),"|%.70s|",n);
   if(depth==0&&!strstr(s->hide,h)){snprintf(pre,sizeof(pre),"%.100s%.180s/",prefix,n);emu_scan_dir(s,p,pre,l,1);}
   continue;
  }
  if(!emu_has_ext(s,n)||emu_refd(&refs,n))continue;
  /* a .bin or an .img beside a .cue of its name is that .cue's (one a cue sheet names otherwise is hidden above) */
  x=emu_ext(n);
  if(!strcasecmp(x,"bin")||!strcasecmp(x,"img")){
   char cue[1100];struct stat cs;
   snprintf(cue,sizeof(cue),"%s/%.*scue",dir,(int)(x-n),n);
   if(!stat(cue,&cs))continue;
  }
  EmuGame *g=&l->g[l->n++];size_t k=(size_t)(x-n)-1,xl=strlen(x);
  snprintf(g->rel,sizeof(g->rel),"%.120s%.270s",prefix,n);
  snprintf(g->name,sizeof(g->name),"%.*s",(int)(k<sizeof(g->name)-1?k:sizeof(g->name)-1),n);
  /* a game of the PSP's own layout (<game>/EBOOT.PBP): named by its folder */
  if(prefix[0]&&k==5&&!strncasecmp(n,"EBOOT",5)){size_t pl=strlen(prefix)-1;snprintf(g->name,sizeof(g->name),"%.*s",(int)(pl<sizeof(g->name)-1?pl:sizeof(g->name)-1),prefix);}
  for(size_t i=0;i<xl&&i<sizeof(g->ext)-1;i++){g->ext[i]=(char)toupper((unsigned char)x[i]);g->ext[i+1]=0;}
 }
 closedir(d);free(refs.names);
}

/* a game's cover: covers/<its name>.png (or .jpg), else beside it (<its name>.png), else its folder's cover.png */
static void emu_cover_of(const EmuSystem *s,EmuGame *g){
 static const char *ext[]={"png","jpg","jpeg","PNG","JPG"};
 char dir[700],p[700];const char *slash=strrchr(g->rel,'/');struct stat st;
 snprintf(dir,sizeof(dir),"%.250s%s%.*s",emu_games(s),slash?"/":"",slash?(int)(slash-g->rel):0,g->rel);
 g->cover[0]=0;
 pick_path(p,sizeof(p),s->tag,g->rel);if(!stat(p,&st)&&S_ISREG(st.st_mode)){memcpy(g->cover,p,strlen(p)+1);return;}  /* (the one the user chose, pick.h) */
 for(int pass=-1;pass<3;pass++)for(size_t k=0;k<sizeof(ext)/sizeof(*ext);k++){
  if(pass<=0)snprintf(p,sizeof(p),"%.250s/covers/%.190s.%s",pass?emu_games(s):s->folder,g->name,ext[k]);
  else if(pass==1)snprintf(p,sizeof(p),"%.480s/%.190s.%s",dir,g->name,ext[k]);
  else if(slash)snprintf(p,sizeof(p),"%.480s/cover.%s",dir,ext[k]);
  else continue;
  if(!stat(p,&st)&&S_ISREG(st.st_mode)&&st.st_size>0){memcpy(g->cover,p,strlen(p)+1);return;}
 }
}

/* a Nintendo 3DS game's file: EMU_CLEAR when its program is decrypted, EMU_CRYPT when it is encrypted (the emulator runs only the
 * first), 0 when the file doesn't say (a .3dsx, a compressed one). A .3ds or .cci (NCSD) has its program (NCCH) in a partition; a
 * .cxi or .app is the program. Both have their mark at 0x100, and the NCCH says "no crypto" in the third bit of its byte 0x18F. */
enum {EMU_CLEAR=1,EMU_CRYPT};
static __attribute__((unused)) int emu_3ds_crypt(const char *path){
 unsigned char h[0x200];int r=0;FILE *f=fopen(path,"rb");
 if(!f)return 0;
 setvbuf(f,NULL,_IONBF,0);
 if(fread(h,1,sizeof(h),f)==sizeof(h)){
  if(!memcmp(h+0x100,"NCSD",4)){
   unsigned long at=(unsigned long)h[0x120]|(unsigned long)h[0x121]<<8|(unsigned long)h[0x122]<<16|(unsigned long)h[0x123]<<24;
   if(fseeko(f,(off_t)at*0x200,SEEK_SET)||fread(h,1,sizeof(h),f)!=sizeof(h))memset(h,0,sizeof(h));
  }
  if(!memcmp(h+0x100,"NCCH",4))r=h[0x18F]&4?EMU_CLEAR:EMU_CRYPT;
 }
 fclose(f);return r;
}

/* the system's games, sorted by name; and whether a BIOS file is in its bios folder (one of its size: 512 KB, or s->bios KB) */
static __attribute__((unused)) int emu_scan(const EmuSystem *s,EmuList *l){
 char b[700];DIR *d;
 if(!l->g){l->g=calloc(EMU_MAX,sizeof(EmuGame));if(!l->g)return 0;}
 l->n=0;l->bios=0;l->bios_name[0]=0;
 /* (of the card's root, only the games that are loose in it: its folders are the console's, and other programs') */
 emu_scan_dir(s,emu_games(s),"",l,!strcmp(emu_games(s),SD_PREFIX));
 qsort(l->g,(size_t)l->n,sizeof(EmuGame),emu_icmp);
 for(int i=0;i<l->n;i++)emu_cover_of(s,&l->g[i]);
 for(int i=0;i<l->n;i++){l->g[i].crypt=0;if(!strcmp(s->tag,"3DS")){char p[1000];snprintf(p,sizeof(p),"%.250s/%s",emu_games(s),l->g[i].rel);l->g[i].crypt=emu_3ds_crypt(p);}}
 snprintf(b,sizeof(b),"%s/bios",s->folder);
 d=s->bios<0?NULL:opendir(b);
 if(d){
  struct dirent *e;
  while((e=readdir(d))){
   char p[1000];struct stat st;
   if(e->d_name[0]=='.')continue;
   snprintf(p,sizeof(p),"%s/%s",b,e->d_name);
   if(!stat(p,&st)&&S_ISREG(st.st_mode)&&st.st_size==(off_t)(s->bios>0?s->bios:512)*1024){
    l->bios++;
    if(!l->bios_name[0])snprintf(l->bios_name,sizeof(l->bios_name),"%.110s",e->d_name);
   }
  }
  closedir(d);
 }
 return 1;
}

/* the launch line: "<emulator>" "<game>" "home=<the system's folder>" "menu=<NUPlay>"; 0 when it doesn't fit */
static __attribute__((unused)) int emu_args(char *out,size_t cap,const char *nro,const char *game,const char *home,const char *menu){
 int n=snprintf(out,cap,"\"%s\" \"%s\" \"home=%s\" \"menu=%s\"",nro,game,home,menu);
 return n>0&&(size_t)n<cap;
}

/* the folders a system needs, made when NUPlay starts: the player sees where to put the games */

#include <errno.h>
#include <sys/stat.h>

static void nuplay_ensure_dir(const char *path)
{
    struct stat st;

    if (stat(path, &st) == 0) {
        if (!S_ISDIR(st.st_mode))
            fprintf(stderr, "NUPlay: not a directory: %s\n", path);
        return;
    }

    if (mkdir(path, 0777) != 0 && errno != EEXIST)
        fprintf(stderr, "NUPlay: mkdir failed: %s (%d)\n",
                path, errno);
}

static __attribute__((unused)) void emu_dirs(const EmuSystem *s)
{
    char p[1024];

    static const char *subdirs[] = {
        "bios",
        "covers",
        "saves",
        "states"
    };

    if (!s || !s->folder || !s->folder[0])
        return;

    const char *slash = strrchr(s->folder, '/');

    if (slash) {
        int n = snprintf(p, sizeof(p), "%.*s",
                         (int)(slash - s->folder), s->folder);

        if (n > 0 && n < (int)sizeof(p))
            nuplay_ensure_dir(p);
    }

    nuplay_ensure_dir(s->folder);

    for (size_t i = 0;
         i < sizeof(subdirs) / sizeof(subdirs[0]);
         i++) {

        int n = snprintf(p, sizeof(p), "%s/%s",
                         s->folder, subdirs[i]);

        if (n > 0 && n < (int)sizeof(p))
            nuplay_ensure_dir(p);
    }
}

