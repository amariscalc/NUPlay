/* NUPlay: the first screen (the last games played, and the favourites, of every console), the menu of a game (play, favourite,
 * delete), the card's free space, and the clock and the battery. */
#include <sys/statvfs.h>
#include <unistd.h>
#define HOME_ROW 5            /* covers in a row */
#define HOME_BOX 160
#define HOME_X(c) (LEFT+(c)*192)
#define HOME_Y(r) (142+(r)*280)
#define HOME_RECENT 20
#define HOME_FAVS 100
enum {HOME_SW2=-2,HOME_SW1=-1};   /* a game's console: these, or its place in emu_systems */
typedef struct {int where;char file[400],name[200];long long when;} HomeGame;  /* file: from its console's folder; when: last played */
typedef struct {HomeGame g[HOME_FAVS];int n,cap;const char *path;} HomeList;
static HomeList home_recent={.cap=HOME_RECENT,.path=ROOT "/recent"},home_favs={.cap=HOME_FAVS,.path=ROOT "/favourites"};
/* what the screen shows: the games of both lists that are on the card now */
static int home_at[2][HOME_FAVS],home_n[2],home_row,home_pos[2];

/* ---- the lists, each a text file: console, time, file and name, with a tab between them ---- */
static const char *home_tag(int where){return where==HOME_SW2?"NX2":where==HOME_SW1?"NX1":emu_systems[where].tag;}
static int home_where(const char *tag){
 for(int i=HOME_SW2;i<EMU_SYSTEMS;i++)if(!strcmp(tag,home_tag(i)))return i;
 return -99;}
static void home_load(HomeList *l){
 char p[300],line[900];snprintf(p,sizeof(p),"%s.txt",l->path);FILE *f=fopen(p,"r");
 if(!f){snprintf(p,sizeof(p),"%s.tmp",l->path);f=fopen(p,"r");}  /* (a save cut in between leaves it whole) */
 l->n=0;if(!f)return;
 while(l->n<l->cap&&fgets(line,sizeof(line),f)){
  char *part[4],*s=line;int n=0;line[strcspn(line,"\r\n")]=0;
  while(n<4&&s){part[n++]=s;s=n<4?strchr(s,'\t'):NULL;if(s)*s++=0;}
  if(n<4||!*part[2])continue;
  HomeGame *g=&l->g[l->n];g->where=home_where(part[0]);if(g->where==-99)continue;  /* (a plugin that is no longer there) */
  g->when=strtoll(part[1],NULL,10);snprintf(g->file,sizeof(g->file),"%s",part[2]);snprintf(g->name,sizeof(g->name),"%s",part[3]);l->n++;}
 fclose(f);
}
static int home_save(const HomeList *l){  /* (rename() does not replace a file on the console: see prefs_save) */
 char p[300],to[300];snprintf(p,sizeof(p),"%s.tmp",l->path);snprintf(to,sizeof(to),"%s.txt",l->path);
 FILE *f=fopen(p,"w");if(!f)return 0;
 int ok=1;for(int i=0;i<l->n&&ok;i++)ok=fprintf(f,"%s\t%lld\t%s\t%s\n",home_tag(l->g[i].where),l->g[i].when,l->g[i].file,l->g[i].name)>0;
 if(fclose(f))ok=0;
 if(ok){remove(to);ok=!rename(p,to);}
 return ok;}
static int home_find(const HomeList *l,int where,const char *file){
 for(int i=0;i<l->n;i++)if(l->g[i].where==where&&!strcmp(l->g[i].file,file))return i;
 return -1;}
static void home_drop(HomeList *l,int i){if(i<0)return;memmove(&l->g[i],&l->g[i+1],(size_t)(l->n-i-1)*sizeof(l->g[0]));l->n--;}
static int home_loved(int where,const char *file){return home_find(&home_favs,where,file)>=0;}
static void home_played(const HomeGame *g){
 home_drop(&home_recent,home_find(&home_recent,g->where,g->file));
 if(home_recent.n==home_recent.cap)home_recent.n--;
 memmove(&home_recent.g[1],&home_recent.g[0],(size_t)home_recent.n*sizeof(home_recent.g[0]));
 home_recent.g[0]=*g;home_recent.g[0].when=(long long)time(NULL);home_recent.n++;home_save(&home_recent);}
static void home_love(const HomeGame *g){
 int i=home_find(&home_favs,g->where,g->file);
 if(i>=0)home_drop(&home_favs,i);else if(home_favs.n<home_favs.cap)home_favs.g[home_favs.n++]=*g;
 home_save(&home_favs);}

/* ---- one game ---- */
static const char *home_dir(int where){return where==HOME_SW2?ARCHIVES:where==HOME_SW1?NS1_DIR:emu_games(&emu_systems[where]);}
static void home_path(const HomeGame *g,char *out,size_t cap){snprintf(out,cap,"%s/%s",home_dir(g->where),g->file);}
static const char *home_console(int where){  /* its short name, for the line under a cover */
 return where==HOME_SW2?"Switch 2":where==HOME_SW1?"Switch 1":strlen(emu_systems[where].name)<=10?emu_systems[where].name:emu_systems[where].tag;}
static int home_there(HomeGame *g){
 char p[1100],folder[300];struct stat st;home_path(g,p,sizeof(p));if(!stat(p,&st))return 1;
 /* a Switch game whose file was deleted once it was unpacked is its folder now */
 if(g->where==HOME_SW1&&!ns1_ends(g->file,".nuplay")&&ns1_folder_for(g->file,folder,sizeof(folder))){
  snprintf(p,sizeof(p),"%s/%s",NS1_DIR,folder);if(ns1_info(p,NULL,0)){snprintf(g->file,sizeof(g->file),"%s",folder);return 1;}}
 return 0;}
static int home_of_archive(int i,HomeGame *g){
 if(i<0||i>=narch)return 0;
 Artwork *a=art_get(i);memset(g,0,sizeof(*g));g->where=HOME_SW2;snprintf(g->file,sizeof(g->file),"%s",files[i]);
 if(a&&a->title[0])snprintf(g->name,sizeof(g->name),"%s",a->title);else snprintf(g->name,sizeof(g->name),"%.*s",(int)(strlen(files[i])-4),files[i]);
 return 1;}
static int home_of_switch1(int i,HomeGame *g){
 if(i<0||i>=ns1_count)return 0;
 memset(g,0,sizeof(*g));g->where=HOME_SW1;snprintf(g->file,sizeof(g->file),"%s",ns1_files[i]);snprintf(g->name,sizeof(g->name),"%s",ns1_names[i]);return 1;}
static int home_of_emu(int i,HomeGame *g){
 if(i<0||i>=emu_list.n)return 0;
 memset(g,0,sizeof(*g));g->where=emu_sys;snprintf(g->file,sizeof(g->file),"%s",emu_list.g[i].rel);snprintf(g->name,sizeof(g->name),"%s",emu_list.g[i].name);return 1;}
/* the game that has the focus on this screen */
static int home_chosen(HomeGame *g){
 if(!content_focus)return 0;
 if(tab==0)return home_of_archive(selected,g);
 if(tab==SWITCH1_TAB)return home_of_switch1(ns1_pos,g);
 if(tab==EMU_TAB)return !emu_top&&home_of_emu(emu_pos,g);
 if(tab!=HOME_TAB||home_pos[home_row]>=home_n[home_row])return 0;
 *g=(home_row?&home_favs:&home_recent)->g[home_at[home_row][home_pos[home_row]]];return 1;}
/* "hoy", "ayer", the day of the week, or the date */
static void home_when(long long when,char *out,size_t cap){
 static const char *const day[7]={"Sunday","Monday","Tuesday","Wednesday","Thursday","Friday","Saturday"};
 static const char *const month[12]={"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
 time_t t=(time_t)when,n=time(NULL);struct tm a,b;out[0]=0;
 if(when<=0||!localtime_r(&t,&a)||!localtime_r(&n,&b))return;
 struct tm x=a;x.tm_hour=12;x.tm_min=x.tm_sec=0;x.tm_isdst=-1;b.tm_hour=12;b.tm_min=b.tm_sec=0;b.tm_isdst=-1;
 long days=lround(difftime(mktime(&b),mktime(&x))/86400);
 if(days<=0)snprintf(out,cap,"%s",T("today"));else if(days==1)snprintf(out,cap,"%s",T("yesterday"));
 else if(days<7)snprintf(out,cap,"%s",T(day[a.tm_wday]));else if(ui_lang==LANG_JA)snprintf(out,cap,"%d月%d日",a.tm_mon+1,a.tm_mday);else snprintf(out,cap,T("%d %s"),a.tm_mday,T(month[a.tm_mon]));}

/* ---- covers: the ten on the screen, and the menu's ---- */
static EmuCover home_cover[2*HOME_ROW+1];static char home_key[2*HOME_ROW+1][440];
static void home_covers_drop(void){for(int i=0;i<=2*HOME_ROW;i++){free(home_cover[i].px);home_cover[i]=(EmuCover){0};home_key[i][0]=0;}}
static void home_cover_art(EmuCover *c,const Artwork *a){
 if(!a->art||!(c->px=malloc(sizeof(a->pixels))))return;
 memcpy(c->px,a->pixels,sizeof(a->pixels));c->w=c->h=THUMB;}
/* a Switch game's own picture, without those of the user's */
static void home_cover_own(EmuCover *c,const HomeGame *g){
 static const char *const ext[]={"jpg","png","jpeg"};char p[1100],stem[400],*dot;
 if(g->where==HOME_SW2){static Artwork a;home_path(g,p,sizeof(p));cover_own(p,&a);home_cover_art(c,&a);return;}
 if(ns1_folder_for(g->file,stem,sizeof(stem))){snprintf(p,sizeof(p),"%s/%s/icon.jpg",NS1_DIR,ns1_ends(g->file,".nuplay")?g->file:stem);cover_read(c,p);}
 snprintf(stem,sizeof(stem),"%s",g->file);size_t n=strlen(stem);if(n>4&&!strcasecmp(stem+n-4,".001"))stem[n-4]=0;
 for(int k=0;k<6&&!c->px;k++){if(k==3&&(dot=strrchr(stem,'.')))*dot=0;snprintf(p,sizeof(p),"%s/%s.%s",NS1_DIR,stem,ext[k%3]);cover_read(c,p);}}
static void home_cover_load(EmuCover *c,const HomeGame *g){
 char p[1100];
 if(g->where>=0){static EmuGame e;memset(&e,0,sizeof(e));snprintf(e.rel,sizeof(e.rel),"%s",g->file);snprintf(e.name,sizeof(e.name),"%s",g->name);
  emu_cover_of(&emu_systems[g->where],&e);if(e.cover[0])cover_read(c,e.cover);return;}
 pick_path(p,sizeof(p),home_tag(g->where),g->file);cover_read(c,p);  /* (the one the user chose) */
 for(int k=0;k<6&&!c->px;k++)if(covers_path(p,sizeof(p),k<3?home_dir(g->where):GAMES_DIR,g->file,k%3))cover_read(c,p);
 if(!c->px)home_cover_own(c,g);}
static void home_tile(int slot,const HomeGame *g,int x,int y,int size,int *loads){
 char key[440];snprintf(key,sizeof(key),"%s/%s",home_tag(g->where),g->file);EmuCover *c=&home_cover[slot];
 if(strcmp(key,home_key[slot])){free(c->px);*c=(EmuCover){0};snprintf(home_key[slot],sizeof(home_key[slot]),"%s",key);
  for(int i=0;i<=2*HOME_ROW&&!c->px;i++)if(i!=slot&&!strcmp(home_key[i],key)&&home_cover[i].tried){  /* (the same game in the other row) */
   EmuCover *o=&home_cover[i];c->tried=1;if(o->px&&(c->px=malloc((size_t)o->w*o->h*4))){memcpy(c->px,o->px,(size_t)o->w*o->h*4);c->w=o->w;c->h=o->h;}else break;}}
 if(!c->tried){if((*loads)++<2){c->tried=1;home_cover_load(c,g);}else dirty=1;}
 float r=size<70?9:14;
 if(c->px){tile(c->px,c->w,c->h,x,y,size,r);return;}
 tile_empty(x,y,size,r);
 if(g->where>=0)emu_icon_draw(g->where,x+size/4,y+size/4,size/2);
 else icon(g->where==HOME_SW2?I_SW2:I_SW1,size>=70,x+size/2-(size<70?12:32),y+size/2-(size<70?12:32),MUTED,size<70?255:200);}

/* ---- the card's space ---- */
static uint64_t space_free,space_total;static double space_at=-99;
/* read again when what is known is older than `age` seconds */
static void space_read(double age){
 if(now()-space_at<age)return;
 space_at=now();struct statvfs v;if(statvfs(SD_PREFIX "/",&v))return;
 uint64_t f=(uint64_t)v.f_bavail*v.f_frsize,t=(uint64_t)v.f_blocks*v.f_frsize;
 if(f/50000000!=space_free/50000000||t!=space_total)dirty=1;
 space_free=f;space_total=t;}
/* "62,4 GB", with the decimal mark of the language */
static void fmt_space(char *o,size_t n,uint64_t v){
 if(v>=100000000000ULL)snprintf(o,n,"%.0f GB",v/1e9);else if(v>=1000000000ULL)snprintf(o,n,"%.1f GB",v/1e9);
 else if(v>=1000000)snprintf(o,n,"%.0f MB",v/1e6);else snprintf(o,n,"%.0f KB",ceil(v/1e3));
 if(ui_lang==LANG_ES||ui_lang==LANG_FR){char *p=strchr(o,'.');if(p)*p=',';}
 if(ui_lang==LANG_FR&&*o)o[strlen(o)-1]='o';}  /* (Go, Mo, Ko) */

/* ---- the clock and the battery ---- */
static int clock_shown=-1,battery=-1;
static int clock_now(void){time_t t=time(NULL);struct tm a;return localtime_r(&t,&a)?a.tm_hour*60+a.tm_min:-1;}
static void clock_draw(void){
 char v[16];int x=RIGHT;clock_shown=clock_now();
 if(battery>=0){
  snprintf(v,sizeof(v),"%d %%",battery);int w=textwidth(v,F_BODY);text(x-w,65,w+2,v,F_BODY,WHITE);x-=w+42;
  uint32_t c=battery<=15?RED:GREEN;box(BOX_LINE,x,57,26,16,5,1.6f,MUTED,255);box(BOX_FILL,x+27.5f,62,2,6,1,0,MUTED,255);
  box(BOX_FILL,x+3.2f,60.2f,fmaxf(19.6f*battery/100,2),9.6f,2.4f,0,c,255);x-=24;}
 if(clock_shown>=0){snprintf(v,sizeof(v),"%02d:%02d",clock_shown/60,clock_shown%60);int w=textwidth(v,F_BODY);text(x-w,65,w+2,v,F_BODY,WHITE);}}

/* ---- the screen ---- */
static void home_refresh(void){
 for(int r=0;r<2;r++){HomeList *l=r?&home_favs:&home_recent;home_n[r]=0;
  for(int i=0;i<l->n&&(r||home_n[r]<HOME_ROW);i++)if(home_there(&l->g[i]))home_at[r][home_n[r]++]=i;
  home_pos[r]=clampi(home_pos[r],0,home_n[r]?home_n[r]-1:0);}
 if(!home_n[home_row]&&home_n[!home_row])home_row=!home_row;
 dirty=1;}
static void star_draw(int x,int y,int size){box(BOX_FILL,x+size-34,y+8,26,26,13,0,C(4,9,20),215);icon(I_STARRED,0,x+size-33,y+9,C(255,212,106),255);}
static void draw_home(void){
 int loads=0;char v[120],when[40];text(LEFT,65,600,T("Home"),F_TITLE,WHITE);
 for(int r=0;r<2;r++){HomeList *l=r?&home_favs:&home_recent;int y=HOME_Y(r),base=home_pos[r]/HOME_ROW*HOME_ROW;
  text(LEFT,r?399:112,500,r?T("Favourites"):T("Last played"),F_BOLD,WHITE);
  if(home_n[r]>HOME_ROW){snprintf(v,sizeof(v),"%d / %d",home_pos[r]+1,home_n[r]);text_right(RIGHT,399,200,v,F_TEXT,MUTED);}
  if(!home_n[r]){soft(LEFT,y,WIDE,HOME_BOX,14,0);
   text_mid(LEFT+20,y+66,WIDE-40,r?T("You have no favourites yet"):T("The games you play will be here"),F_BOLD,WHITE);
   text_mid(LEFT+20,y+96,WIDE-40,r?T("Press X on any game to add it"):T("Choose one in Switch 2, Switch 1 or Emulators"),F_TEXT,MUTED);continue;}
  if(content_focus&&home_row==r)ring(HOME_X(home_pos[r]-base),y,HOME_BOX);
  for(int i=base;i<home_n[r]&&i<base+HOME_ROW;i++){const HomeGame *g=&l->g[home_at[r][i]];int x=HOME_X(i-base),on=content_focus&&home_row==r&&i==home_pos[r];
   home_tile(r*HOME_ROW+i-base,g,x,y,HOME_BOX,&loads);
   if(!r&&home_loved(g->where,g->file))star_draw(x,y,HOME_BOX);
   text(x,y+HOME_BOX+24,HOME_BOX+18,g->name,on?F_BOLD:F_TEXT,on?WHITE:MUTED);
   when[0]=0;if(!r)home_when(g->when,when,sizeof(when));
   snprintf(v,sizeof(v),"%s%s%s",home_console(g->where),when[0]?" · ":"",when);text(x,y+HOME_BOX+47,HOME_BOX+18,v,F_SMALL,QUIET);}}}
/* how the focus moves in it; 0 when it goes back to the sidebar */
static int home_move(int dx,int dy){
 int *p=&home_pos[home_row];
 if(dx<0){if(*p%HOME_ROW==0&&!(*p&&home_n[home_row]>HOME_ROW))return 0;--*p;}
 else if(dx>0)*p=clampi(*p+1,0,home_n[home_row]?home_n[home_row]-1:0);
 else if(dy&&home_n[dy>0]&&home_row!=(dy>0)){int c=*p%HOME_ROW;home_row=dy>0;p=&home_pos[home_row];*p=clampi(*p/HOME_ROW*HOME_ROW+c,0,home_n[home_row]-1);}
 return 1;}

/* ---- what a game is on the card: only its own files, never saves, states, a BIOS or covers ---- */
#define GONE_MAX 512
typedef struct {char (*path)[1100];int n,full;uint64_t bytes;} Gone;
static void gone_add(Gone *d,const char *path){
 struct stat st;if(stat(path,&st)||!S_ISREG(st.st_mode))return;
 for(int i=0;i<d->n;i++)if(!strcasecmp(d->path[i],path))return;
 if(d->n==GONE_MAX||strlen(path)>=sizeof(d->path[0])){d->full=1;return;}
 strcpy(d->path[d->n++],path);d->bytes+=(uint64_t)st.st_size;}
static void gone_tree(Gone *d,const char *dir,int depth){  /* a folder NUPlay unpacked a Switch game into */
 DIR *o=depth<8?opendir(dir):NULL;struct dirent *e;if(!o)return;
 while((e=readdir(o))){char p[1100];struct stat st;if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
  if(snprintf(p,sizeof(p),"%s/%s",dir,e->d_name)>=(int)sizeof(p)||stat(p,&st)){d->full=1;continue;}
  if(S_ISDIR(st.st_mode))gone_tree(d,p,depth+1);else gone_add(d,p);}
 closedir(o);}
static int gone_sheet(const char *name){const char *x=emu_ext(name);return !strcasecmp(x,"cue")?1:!strcasecmp(x,"m3u")?2:!strcasecmp(x,"gdi")?3:0;}
static void gone_refs(const char *path,EmuRefs *r){
 int kind=gone_sheet(path);if(kind&&kind<3){emu_refs_of(path,kind==2,r);return;}
 FILE *f=kind?fopen(path,"r"):NULL;char line[600];if(!f)return;  /* a .gdi: "1 0 4 2352 track01.bin 0", the name maybe in quotes */
 while(fgets(line,sizeof(line),f)){char *s=line;int k=0;
  for(;k<4;k++){s+=strspn(s," \t");if(!isdigit((unsigned char)*s))break;s+=strcspn(s," \t\r\n");}
  if(k<4)continue;
  s+=strspn(s," \t");if(*s=='"'){s++;s[strcspn(s,"\"\r\n")]=0;}else s[strcspn(s," \t\r\n")]=0;
  if(*s)emu_ref_add(r,s);}
 fclose(f);}
static int gone_image(const char *name){  /* the files a disc's image is made of, all with one name */
 static const char *const ext[]={"cue","ccd","mds","toc","bin","img","mdf","sub","sbi"};
 for(size_t i=0;i<sizeof(ext)/sizeof(*ext);i++)if(!strcasecmp(emu_ext(name),ext[i]))return 1;
 return 0;}
static void gone_emu(Gone *d,const char *path){
 char dir[1100],p[1100];snprintf(dir,sizeof(dir),"%s",path);char *slash=strrchr(dir,'/');if(!slash)return;
 *slash=0;struct dirent *e;DIR *o;gone_add(d,path);
 /* what its sheet names, and what those name (an .m3u, its .cue files, their tracks) */
 for(int i=0;i<d->n;i++){EmuRefs r={0};gone_refs(d->path[i],&r);
  for(int k=0;k<r.n;k++){snprintf(p,sizeof(p),"%s/%s",dir,r.names[k]);gone_add(d,p);}
  free(r.names);
  const char *name=ftp_base(d->path[i]);size_t stem=(size_t)(emu_ext(name)-name);
  if(!gone_image(name)||!(o=dir_open(dir)))continue;
  while((e=readdir(o)))if(gone_image(e->d_name)&&(size_t)(emu_ext(e->d_name)-e->d_name)==stem&&!strncasecmp(e->d_name,name,stem)){snprintf(p,sizeof(p),"%s/%s",dir,e->d_name);gone_add(d,p);}
  closedir(o);}
 /* a file another game's sheet names too stays */
 if((o=dir_open(dir))){EmuRefs r={0};
  while((e=readdir(o))){int mine=0;if(!gone_sheet(e->d_name))continue;
   snprintf(p,sizeof(p),"%s/%s",dir,e->d_name);for(int i=0;i<d->n;i++)mine|=!strcasecmp(d->path[i],p);
   if(!mine)gone_refs(p,&r);}
  closedir(o);
  for(int i=d->n-1;i>0;i--)if(emu_refd(&r,ftp_base(d->path[i]))){struct stat st;if(!stat(d->path[i],&st))d->bytes-=(uint64_t)st.st_size;memmove(d->path[i],d->path[i+1],(size_t)(d->n-i-1)*sizeof(d->path[0]));d->n--;}
  free(r.names);}}
static void gone_switch1(Gone *d,const HomeGame *g,char *folder,size_t cap){
 char path[1100],dir[1100],mine[300],other[300];home_path(g,path,sizeof(path));folder[0]=0;
 if(ns1_ends(g->file,".nuplay")){snprintf(folder,cap,"%s",path);gone_tree(d,folder,0);return;}
 gone_add(d,path);snprintf(dir,sizeof(dir),"%s",path);char *slash=strrchr(dir,'/');*slash=0;const char *name=slash+1;
 size_t n=strlen(name),stem=n>4&&!strcmp(name+n-4,".001")?n-4:0;DIR *o=dir_open(dir);struct dirent *e;
 int shared=0,has=ns1_folder_for(g->file,mine,sizeof(mine));size_t pre=(size_t)(ftp_base(g->file)-g->file);
 size_t plain=(stem?stem:n)-4;  /* its name without .001 and its ending */
 while(o&&(e=readdir(o))){const char *q=e->d_name;size_t l=strlen(q);
  if(stem&&l==n&&!strncasecmp(q,name,stem)&&q[stem]=='.'&&strspn(q+stem+1,"0123456789")==3){snprintf(path,sizeof(path),"%s/%s",dir,q);gone_add(d,path);}
  else if(l>plain+8&&!strncasecmp(q,name,plain)&&!strncasecmp(q+plain,".update.",8)){snprintf(path,sizeof(path),"%s/%s",dir,q);gone_add(d,path);}
  /* (the same game in two files has one unpacked folder: it stays with the other) */
  else if(has&&strcasecmp(q,name)&&ns1_kind(q)&&!ns1_ends(q,".nuplay")&&!ns1_is_update(q)){char rel[700];snprintf(rel,sizeof(rel),"%.*s%s",(int)pre,g->file,q);shared|=ns1_folder_for(rel,other,sizeof(other))&&!strcasecmp(other,mine);}}
 if(o)closedir(o);
 if(!has||shared)return;
 snprintf(path,sizeof(path),"%s/%s",NS1_DIR,mine);if(ns1_info(path,NULL,0)){snprintf(folder,cap,"%s",path);gone_tree(d,folder,0);}}
static int gone_list(const HomeGame *g,Gone *d,char *folder,size_t cap){
 char path[1100];memset(d,0,sizeof(*d));folder[0]=0;d->path=malloc(GONE_MAX*sizeof(d->path[0]));if(!d->path)return 0;
 home_path(g,path,sizeof(path));
 if(g->where==HOME_SW2)gone_add(d,path);else if(g->where==HOME_SW1)gone_switch1(d,g,folder,cap);else gone_emu(d,path);
 return d->n>0;}
static void gone_dirs(const char *dir,int depth){  /* the folders left empty; one that isn't stays */
 DIR *o=depth<8?opendir(dir):NULL;struct dirent *e;char sub[16][256];int n=0;
 while(o&&n<16&&(e=readdir(o))){char p[1100];struct stat st;if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
  if(snprintf(p,sizeof(p),"%s/%s",dir,e->d_name)<(int)sizeof(p)&&!stat(p,&st)&&S_ISDIR(st.st_mode))snprintf(sub[n++],sizeof(sub[0]),"%s",e->d_name);}
 if(o)closedir(o);
 for(int i=0;i<n;i++){char p[1100];if(snprintf(p,sizeof(p),"%s/%s",dir,sub[i])<(int)sizeof(p))gone_dirs(p,depth+1);}
 rmdir(dir);}
static int home_delete(const HomeGame *g){
 Gone d;char folder[1100];int ok=gone_list(g,&d,folder,sizeof(folder))&&!d.full;
 /* the file the lists show goes last: if one before it can't be deleted, the game is still there to try again */
 for(int i=d.n-1;ok&&i>=0;i--)ok=!remove(d.path[i]);
 free(d.path);if(!ok)return 0;
 {char p[600];pick_path(p,sizeof(p),home_tag(g->where),g->file);remove(p);}  /* (the cover the user chose for it) */
 if(folder[0])gone_dirs(folder,0);
 if(g->where>=0&&strchr(g->file,'/')){  /* the folder a game had for itself, when only its cover is left in it */
  char dir[1100],cover[1100]="";home_path(g,dir,sizeof(dir));*strrchr(dir,'/')=0;DIR *o=opendir(dir);struct dirent *e;int left=0;
  while(o&&(e=readdir(o))){if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;left++;if(!strncasecmp(e->d_name,"cover.",6))snprintf(cover,sizeof(cover),"%.800s/%.250s",dir,e->d_name);}
  if(o)closedir(o);
  if(left==1&&cover[0]&&!remove(cover))left=0;
  if(o&&!left)rmdir(dir);}
 home_drop(&home_recent,home_find(&home_recent,g->where,g->file));home_drop(&home_favs,home_find(&home_favs,g->where,g->file));
 home_save(&home_recent);home_save(&home_favs);space_at=-99;return 1;}

/* ---- the menu of a game, over the screen it was opened on ---- */
enum {POP_NONE,POP_MENU,POP_DELETE,POP_BUSY,POP_FAILED};
enum {POP_PLAY,POP_WAY,POP_LOVE,POP_COVER,POP_PICK,POP_ORIG,POP_BIN,POP_ROWS};
static int cov_can(int sys);  /* covers.h */
static int pick_restorable(const HomeGame *g,int *other);static int pop_orig,pop_other;  /* pick.h: it has a cover that can be taken away */
static int pop,pop_pos;static HomeGame pop_game;static uint64_t pop_size;static char pop_why[200];
#define POP_X 440
#define POP_Y pop_top()  /* (a menu of more than five rows begins higher) */
#define POP_ROW_Y(i) (POP_Y+107+(i)*56)
#define POP_BUTTON_Y 455
/* the rows its menu has: a cover is looked for only where one can be */
static int pop_rows(int *row){int n=0;for(int i=0;i<POP_ROWS;i++)if((i!=POP_COVER||cov_can(pop_game.where))&&(i!=POP_ORIG||pop_orig)&&(i!=POP_WAY||pop_game.where==HOME_SW1||pop_game.where==HOME_SW2))row[n++]=i;return n;}
static int pop_top(void){int row[POP_ROWS],n=pop_rows(row);return n>5?196-(n-5)*42:196;}
static int pop_open(void){
 Gone d;char folder[1100];if(!home_chosen(&pop_game))return 0;
 pop_size=gone_list(&pop_game,&d,folder,sizeof(folder))?d.bytes:0;free(d.path);
 pop_orig=pick_restorable(&pop_game,&pop_other);
 space_read(5);pop=POP_MENU;pop_pos=0;dirty=1;return 1;}
static void pop_panel(float x,float y,float w,float h){
 box(BOX_GLOW,x,y+8,w,h,20,46,C(0,0,0),150);box(BOX_FILL,x,y,w,h,20,0,C(17,26,42),255);box(BOX_LINE,x,y,w,h,20,1,C(68,86,114),255);}
static void pop_button(int x,const char *s,int on,uint32_t color){
 if(on){box(BOX_GLOW,x,POP_BUTTON_Y,224,48,24,24,color,70);box(BOX_FILL,x,POP_BUTTON_Y,224,48,24,0,color,255);}else box(BOX_LINE,x,POP_BUTTON_Y,224,48,24,1.4f,color,220);
 text_mid(x+12,POP_BUTTON_Y+24,200,s,F_BOLD,on?C(7,19,28):color);}
static void pop_draw(void){
 if(ring_on&&using_gpu){box(BOX_GLOW,ring_to.x,ring_to.y,ring_to.w,ring_to.h,21,24,ACCENT,150);box(BOX_LINE,ring_to.x,ring_to.y,ring_to.w,ring_to.h,21,4,WHITE,255);}
 ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);
 char v[300],size[40];fmt_space(size,sizeof(size),pop_size);
 if(pop==POP_MENU){
  int loads=0,row[POP_ROWS],rows=pop_rows(row);pop_panel(POP_X,POP_Y,400,128+rows*56);home_tile(2*HOME_ROW,&pop_game,POP_X+25,POP_Y+25,64,&loads);
  int sw1bits=pop_game.where==HOME_SW1?nd_bits(pop_game.file):0;
  text(POP_X+105,POP_Y+44,275,pop_game.name,F_BOLD,WHITE);
  if(sw1bits)snprintf(v,sizeof(v),"%s · %s · %s",home_console(pop_game.where),size,sw1bits==64?T("64-bit"):T("32-bit"));
  else snprintf(v,sizeof(v),"%s · %s",home_console(pop_game.where),size);
  text(POP_X+105,POP_Y+73,275,v,F_TEXT,MUTED);
  int loved=home_loved(pop_game.where,pop_game.file);
  const char *name[POP_ROWS]={T("Play"),pop_game.where==HOME_SW2?nd_old(pop_game.file)?T("Loader: previous"):T("Loader: new"):sw1bits==32?T("Mode: with a donor (32-bit)"):nd_find(pop_game.file)>=0?T("Mode: direct (test)"):T("Mode: with a donor"),loved?T("Remove from favourites"):T("Add to favourites"),T("Download cover"),T("Add cover from the SD card"),T("Restore original cover"),T("Delete from the card")};
  static const int ic[POP_ROWS]={I_PLAY,I_SW1,I_STAR,I_COVER,I_FOLDER,I_MOVE,I_BIN};
  for(int j=0;j<rows;j++){int i=row[j],y=POP_ROW_Y(j),on=j==pop_pos,off=i==POP_WAY&&sw1bits==32;uint32_t c=on?C(7,19,28):off?MUTED:i==POP_BIN?RED:WHITE;
   if(on)box(BOX_FILL,POP_X+21,y,358,56,12,0,i==POP_BIN?RED:ACCENT,255);
   icon(ic[i],0,POP_X+38,y+16,c,255);text(POP_X+77,y+28,290,name[i],on?F_BOLD:F_BODY,c);}
  return;}
 if(pop==POP_FAILED)pop_panel(380,290,520,242);else pop_panel(380,206,520,326);
 snprintf(v,sizeof(v),pop==POP_FAILED?T("%s was not deleted"):T("Delete %s?"),pop_game.name);
 if(textwidth(v,F_HEAD)>462){  /* (a long name is cut, not the question) */
  char cut[200];snprintf(cut,sizeof(cut),"%s",pop_game.name);size_t n=strlen(cut);
  while(n>3&&textwidth(v,F_HEAD)>462){do n--;while(n&&((unsigned char)cut[n]&0xC0)==0x80);cut[n]=0;char s[210];snprintf(s,sizeof(s),"%s...",cut);snprintf(v,sizeof(v),pop==POP_FAILED?T("%s was not deleted"):T("Delete %s?"),s);}}
 text(409,pop==POP_FAILED?336:252,464,v,F_HEAD,WHITE);
 if(pop==POP_FAILED){text(409,380,464,T(pop_why),F_TEXT,MUTED);pop_button(409,T("Close"),1,ACCENT);return;}
 text(409,291,464,T("The game is deleted from the SD card and can't be"),F_TEXT,MUTED);text(409,316,464,T("recovered. Your saved games are kept."),F_TEXT,MUTED);
 box(BOX_FILL,409,347,462,1,0,0,C(52,68,92),255);box(BOX_FILL,409,394,462,1,0,0,C(52,68,92),255);
 text(409,371,250,T("Size"),F_BODY,MUTED);text_right(871,371,200,size,F_BOLD,WHITE);
 text(409,418,300,T("Free space afterwards"),F_BODY,MUTED);fmt_space(v,sizeof(v),space_free+pop_size);text_right(871,418,160,v,F_BOLD,GREEN);
 if(pop==POP_BUSY){text_mid(409,POP_BUTTON_Y+24,462,T("Deleting..."),F_BOLD,ACCENT);return;}
 pop_button(409,T("Cancel"),!pop_pos,ACCENT);pop_button(647,T("Delete"),pop_pos==1,RED);}
/* a touch while it is open: what it chooses is confirmed at once */
static __attribute__((unused)) uint64_t pop_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 dirty=1;
 if(pop==POP_MENU){int row[POP_ROWS],rows=pop_rows(row);if(x<POP_X||x>=POP_X+400||y<POP_Y||y>=POP_Y+128+rows*56)return HidNpadButton_B;
  if(y>=POP_ROW_Y(0)&&y<POP_ROW_Y(rows)){pop_pos=(y-POP_ROW_Y(0))/56;return HidNpadButton_A;}return 0;}
 if(x<380||x>=900||y<206||y>=532)return HidNpadButton_B;
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 if(x>=409&&x<633){pop_pos=0;return HidNpadButton_A;}
 if(pop==POP_DELETE&&x>=647&&x<871){pop_pos=1;return HidNpadButton_A;}
 return 0;}
