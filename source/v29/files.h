/* NUPlay: what the file browser (folders.h) can do with the card's files: a new folder, copy, cut, paste and delete. The work is
 * done a piece at a time between two frames, so the screen shows how it goes and B stops it. A copy is written beside its place as
 * "<name>.nuplay-part" and takes its name when it is whole; what it replaces is there until then. */
#define FOP_PATH 1000
#define FOP_ITEMS 50000
#define FOP_CHUNK (2u<<20)
enum {FOP_NONE,FOP_MENU,FOP_DELETE,FOP_OVER,FOP_WAIT,FOP_RUN};
enum {FOP_NEW,FOP_COPY,FOP_CUT,FOP_PASTE,FOP_COVER,FOP_BIN,FOP_ROWS};
static void cov_begin(int sys,const char *file,const char *name,const char *dir);  /* covers.h */
enum {JOB_COPY,JOB_MOVE,JOB_DELETE};
typedef struct {char *rel;int dir;uint64_t size;} FopItem;  /* rel: "" the file or the folder itself, "/a/b" what it has */
static int fop,fop_pos,fop_job;
static char clip_path[FOP_PATH];static int clip_cut;       /* what was copied or cut ("" nothing) */
static char fop_from[FOP_PATH],fop_to[FOP_PATH];
static FopItem *fop_item;static int fop_n,fop_cap,fop_at,fop_bad;static uint64_t fop_total,fop_done;
static FILE *fop_in,*fop_out;static unsigned char *fop_buf;static double fop_drawn,fop_since;
static char fop_note[300];static int fop_red,fop_changed;  /* the line under the list: how the last thing ended */

static __attribute__((format(printf,2,3))) void fop_say(int red,const char *fmt,...){
 va_list a;va_start(a,fmt);vsnprintf(fop_note,sizeof(fop_note),fmt,a);va_end(a);fop_red=red;dirty=1;}

/* ---- what is not touched: the console's own folders, kaiHEN's, and those NUPlay lives in ---- */
static int fop_under(const char *path,const char *dir){size_t n=strlen(dir);return !strncasecmp(path,dir,n)&&(!path[n]||path[n]=='/');}
static int fop_guarded(const char *path){
 static const char *const tree[]={"/Nintendo","/emuMMC","/kaihen","/atmosphere","/bootloader","/nx2","/nx2-flow","/nx2-relink"};
 static const char *const one[]={"","/","/hbmenu.nro","/switch","/switch/NUPlay","/switch/NUPlay/NUPlay.nro","/switch/NUPlay/emulators","/switch/NUPlay/switch1","/switch/GAMES","/switch/GAMES/emulators"};
 const char *p=sd_less(path);
 for(size_t i=0;i<sizeof(tree)/sizeof(*tree);i++)if(fop_under(p,tree[i]))return 1;
 for(size_t i=0;i<sizeof(one)/sizeof(*one);i++)if(!strcasecmp(p,one[i]))return 1;
 for(int i=0;i<EMU_SYSTEMS;i++)if(!strcasecmp(path,emu_systems[i].folder))return 1;  /* (the saves are there) */
 return 0;}

/* ---- the list of what a job has to do ---- */
static void fop_clear(void){for(int i=0;i<fop_n;i++)free(fop_item[i].rel);fop_n=fop_at=0;fop_total=fop_done=0;fop_bad=0;}
static int fop_add(const char *rel,const struct stat *st){
 if(fop_n==FOP_ITEMS)return 0;
 if(fop_n==fop_cap){int cap=fop_cap?fop_cap*2:256;FopItem *p=realloc(fop_item,(size_t)cap*sizeof(*p));if(!p)return 0;fop_item=p;fop_cap=cap;}
 char *s=strdup(rel);if(!s)return 0;
 int dir=S_ISDIR(st->st_mode);fop_item[fop_n++]=(FopItem){s,dir,dir?0:(uint64_t)st->st_size};if(!dir)fop_total+=(uint64_t)st->st_size;return 1;}
static int fop_walk(const char *rel,int depth){  /* (a folder goes before what it has) */
 char p[FOP_PATH],r[FOP_PATH];struct stat st;struct dirent *e;
 if(depth>24||snprintf(p,sizeof(p),"%s%s",fop_from,rel)>=(int)sizeof(p)||stat(p,&st)||!fop_add(rel,&st))return 0;
 if(!S_ISDIR(st.st_mode))return 1;
 DIR *d=opendir(p);if(!d)return 0;
 int ok=1;while(ok&&(e=readdir(d))){if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
  ok=snprintf(r,sizeof(r),"%s/%s",rel,e->d_name)<(int)sizeof(r)&&fop_walk(r,depth+1);}
 closedir(d);return ok;}

/* ---- the work ---- */
static void fop_part(char *out,size_t cap,const char *path){snprintf(out,cap,"%s.nuplay-part",path);}
static void fop_close(int drop){
 if(fop_in){fclose(fop_in);fop_in=NULL;}
 if(fop_out){fclose(fop_out);fop_out=NULL;if(drop&&fop_at<fop_n){char p[FOP_PATH],q[FOP_PATH+20];snprintf(p,sizeof(p),"%s%s",fop_to,fop_item[fop_at].rel);fop_part(q,sizeof(q),p);remove(q);}}}
static void fop_sleep(int off){
#ifndef UI_PREVIEW
 appletSetAutoSleepDisabled(off);
#else
 (void)off;
#endif
}
static void fop_end(void){
 fop_close(1);fop_clear();free(fop_buf);fop_buf=NULL;fop=FOP_NONE;fop_changed=1;fop_sleep(0);space_at=-99;dirty=1;
 char at[256]="";const char *to=fop_job==JOB_DELETE?"":ftp_base(fop_to);snprintf(at,sizeof(at),"%s",to);
 int keep=fold_pos;fold_read(*at?at:NULL);if(!*at)fold_pos=clampi(keep,0,fold_n?fold_n-1:0);}
/* a file takes a place that another may have: that one is kept until the new one is in it */
static int fop_replace(const char *from,const char *to){
 char old[FOP_PATH+20];struct stat st;
 if(stat(to,&st))return !rename(from,to);
 if(!S_ISREG(st.st_mode))return 0;
 snprintf(old,sizeof(old),"%s.nuplay-old",to);remove(old);
 if(rename(to,old))return 0;
 if(rename(from,to)){rename(old,to);return 0;}
 remove(old);return 1;}
static int fop_make_dir(const char *p){struct stat st;return stat(p,&st)?!mkdir(p,0777):S_ISDIR(st.st_mode);}
/* one piece of the job: 1 there is more, 0 it is done, -1 it failed on fop_item[fop_at] */
static int fop_step(void){
 char a[FOP_PATH],b[FOP_PATH],part[FOP_PATH+20];
 if(fop_at>=fop_n)return 0;
 FopItem *it=&fop_item[fop_job==JOB_DELETE?fop_n-1-fop_at:fop_at];
 if(snprintf(a,sizeof(a),"%s%s",fop_from,it->rel)>=(int)sizeof(a))return -1;
 if(fop_job==JOB_DELETE){if(it->dir?rmdir(a):remove(a))return -1;fop_done+=it->size;fop_at++;return 1;}
 if(snprintf(b,sizeof(b),"%s%s",fop_to,it->rel)>=(int)sizeof(b))return -1;
 if(it->dir){if(!fop_make_dir(b))return -1;fop_at++;return 1;}
 if(fop_job==JOB_MOVE){if(!fop_replace(a,b))return -1;fop_done+=it->size;fop_at++;return 1;}
 fop_part(part,sizeof(part),b);
 if(!fop_in){
  if(!(fop_in=fopen(a,"rb")))return -1;
  if(!(fop_out=fopen(part,"wb")))return -1;
  setvbuf(fop_in,NULL,_IONBF,0);setvbuf(fop_out,NULL,_IONBF,0);}
 size_t n=fread(fop_buf,1,FOP_CHUNK,fop_in);
 if(n){if(fwrite(fop_buf,1,n,fop_out)!=n)return -1;fop_done+=n;}
 if(n==FOP_CHUNK)return 1;
 if(ferror(fop_in))return -1;
 struct stat st;fclose(fop_in);fop_in=NULL;int ok=!fclose(fop_out);fop_out=NULL;
 if(!ok||stat(part,&st)||(uint64_t)st.st_size!=it->size||!fop_replace(part,b)){remove(part);return -1;}
 fop_at++;return 1;}
static void fop_finish(void){
 if(fop_job==JOB_MOVE)for(int i=fop_n-1;i>=0;i--)if(fop_item[i].dir){char p[FOP_PATH];snprintf(p,sizeof(p),"%s%s",fop_from,fop_item[i].rel);rmdir(p);}
 const char *name=ftp_base(fop_job==JOB_DELETE?fop_from:fop_to);
 fop_say(0,fop_job==JOB_COPY?T("Copied: %s"):fop_job==JOB_MOVE?T("Moved: %s"):T("Deleted: %s"),name);
 if(fop_job==JOB_MOVE||(fop_job==JOB_DELETE&&fop_under(clip_path,fop_from)))clip_path[0]=0;
 fop_end();}
static void fop_fail(void){
 int i=fop_job==JOB_DELETE?fop_n-1-fop_at:fop_at;const FopItem *it=&fop_item[clampi(i,0,fop_n-1)];const char *name=ftp_base(it->rel[0]?it->rel:fop_from);
 if(fop_job==JOB_DELETE)fop_say(1,T("%s could not be deleted (is it in use?)"),name);
 else if(fop_job==JOB_COPY&&it->size>0xFFFFFFFFull)fop_say(1,T("%s could not be copied: a FAT32 card has a limit of 4 GB for each file"),name);
 else fop_say(1,fop_job==JOB_COPY?T("%s could not be copied"):T("%s could not be moved"),name);
 fop_end();}
static void fop_run(void){  /* called at each turn of the main loop */
 if(fop!=FOP_RUN)return;
 double t=now();int r=1;while(r>0&&now()-t<0.08)r=fop_step();
 if(r<0)fop_fail();else if(!r)fop_finish();else if(now()-fop_drawn>0.2){fop_drawn=now();dirty=1;}}
static void fop_stop(void){fop_say(1,"%s",fop_job==JOB_DELETE?T("Stopped. What was already deleted can't be recovered."):T("Stopped. What was already done stays."));fop_end();}

/* ---- starting it ---- */
static void fop_waiting(void);  /* the screen says to wait: counting a large folder takes a moment */
static int fop_count(const char *from){
 snprintf(fop_from,sizeof(fop_from),"%s",from);fop_clear();fop_waiting();
 if(fop_walk("",0))return 1;
 fop_say(1,fop_n>=FOP_ITEMS?T("There are too many files in that folder"):T("%s could not be read"),ftp_base(from));fop_clear();fop=FOP_NONE;return 0;}
static void fop_start(void){fop_at=0;fop_done=0;fop_drawn=fop_since=now();fop=FOP_RUN;fop_sleep(1);dirty=1;}
static void fop_paste_go(void){
 struct stat st;
 fop_job=clip_cut?JOB_MOVE:JOB_COPY;snprintf(fop_from,sizeof(fop_from),"%s",clip_path);
 if(clip_cut&&stat(fop_to,&st)){  /* (all of it at once, when its place is free) */
  if(rename(clip_path,fop_to)){fop_say(1,T("%s could not be moved"),ftp_base(clip_path));fop=FOP_NONE;return;}
  fop_clear();fop_finish();return;}
 if(!fop_count(clip_path))return;
 if(!clip_cut){
  space_read(0);char need[40],left[40];fmt_space(need,sizeof(need),fop_total);fmt_space(left,sizeof(left),space_free);
  if(space_total&&fop_total>space_free){fop_say(1,T("It does not fit: it needs %s and there are %s free"),need,left);fop_clear();fop=FOP_NONE;return;}
  if(!(fop_buf=malloc(FOP_CHUNK))){fop_say(1,T("%s could not be copied"),ftp_base(clip_path));fop_clear();fop=FOP_NONE;return;}}
 fop_start();}
static void fop_paste(void){
 struct stat a,b;const char *name=ftp_base(clip_path);fop=FOP_NONE;
 if(!clip_path[0])return;
 if(stat(clip_path,&a)){fop_say(1,T("%s is no longer there"),name);clip_path[0]=0;return;}
 if(snprintf(fop_to,sizeof(fop_to),"%s%s/%s",SD_PREFIX,fold_dir,name)>=(int)sizeof(fop_to)){fop_say(1,"%s",T("This path is too long"));return;}
 if(!strcasecmp(fop_to,clip_path)){
  if(clip_cut){fop_say(1,T("%s is already here"),name);return;}
  /* (a copy beside the original: "name (2).ext") */
  const char *dot=S_ISDIR(a.st_mode)?NULL:strrchr(name,'.');int stem=dot&&dot!=name?(int)(dot-name):(int)strlen(name);
  for(int i=2;i<100;i++){if(snprintf(fop_to,sizeof(fop_to),"%s%s/%.*s (%d)%s",SD_PREFIX,fold_dir,stem,name,i,name+stem)>=(int)sizeof(fop_to))return;if(stat(fop_to,&b))break;}
  if(!stat(fop_to,&b)){fop_say(1,T("%s could not be copied"),name);return;}
 }else if(fop_under(fop_to,clip_path)||fop_under(clip_path,fop_to)){fop_say(1,"%s",T("A folder can't be pasted into itself or over the one that has it"));return;}
 if(fop_guarded(fop_to)||(clip_cut&&fop_guarded(clip_path))){fop_say(1,"%s",T("The system's folders and NUPlay's can't be changed here"));return;}
 if(!stat(fop_to,&b)){
  if(S_ISDIR(a.st_mode)!=S_ISDIR(b.st_mode)){fop_say(1,T("There is a file and a folder with the same name: %s"),name);return;}
  fop=FOP_OVER;fop_pos=0;dirty=1;return;}
 fop_paste_go();}
/* a game of the emulator whose path is being chosen gets a cover: beside its games' covers if it is one of them, else in the
 * emulator's usual folder, where it is found from any path */
static int fop_is_game(void){return fold_where>=0&&cov_can(fold_where)&&fold_n&&!fold_names[fold_pos].dir&&emu_has_ext(&emu_systems[fold_where],fold_names[fold_pos].name);}
static void fop_cover(const char *path){
 char name[200];const EmuSystem *s=&emu_systems[fold_where];const char *file=ftp_base(path),*x=emu_ext(file),*games=emu_games(s);
 snprintf(name,sizeof(name),"%.*s",(int)(x-file)-1,file);
 if(!strcasecmp(name,"EBOOT")&&fold_dir[0])snprintf(name,sizeof(name),"%s",ftp_base(fold_dir));  /* (the PSP's own layout) */
 int in=fop_under(path,games);cov_begin(fold_where,in?path+strlen(games)+1:file,name,in?games:s->folder);}
/* the file or the folder with the focus; 0 on ".." and "/" */
static int fop_focus(char *out){
 if(!fold_n||!strcmp(fold_names[fold_pos].name,"..")||fold_names[fold_pos].name[0]=='/')return 0;
 return snprintf(out,FOP_PATH,"%s%s/%s",SD_PREFIX,fold_dir,fold_names[fold_pos].name)<FOP_PATH;}
static int fop_can(int row){
 char p[FOP_PATH];if(row==FOP_NEW)return 1;if(row==FOP_PASTE)return clip_path[0]!=0;if(row==FOP_COVER)return fop_is_game();
 return fop_focus(p)&&(row==FOP_COPY||!fop_guarded(p));}
static void fop_new_folder(const char *typed){
 char name[128],p[FOP_PATH];struct stat st;snprintf(name,sizeof(name),"%s",typed+strspn(typed," "));
 size_t n=strlen(name);while(n&&(name[n-1]==' '||name[n-1]=='.'))name[--n]=0;
 if(!n)return;
 int ok=name[0]!='.';for(const unsigned char *q=(const unsigned char*)name;*q;q++)if(*q<32||*q>126||strchr("\\/:*?\"<>|",*q))ok=0;  /* (the console's card does not list names with accents) */
 if(!ok){fop_say(1,"%s",T("Use letters without accents, numbers and spaces, and don't start with a dot"));return;}
 if(snprintf(p,sizeof(p),"%s%s/%s",SD_PREFIX,fold_dir,name)>=(int)sizeof(p)){fop_say(1,"%s",T("This path is too long"));return;}
 if(!stat(p,&st)){fop_say(1,T("%s already exists"),name);return;}
 if(fop_guarded(p)||mkdir(p,0777)){fop_say(1,"%s",T("The folder could not be created"));return;}
 fop_say(0,T("Folder created: %s"),name);fold_read(name);}
static int fop_ask_name(char *out,size_t cap);  /* the console's keyboard */
static int ask_text(const char *head,const char *guide,const char *was,int most,char *out,size_t cap);
static void fop_choose(void){
 char p[FOP_PATH],name[128];int row=fop_pos;if(!fop_can(row))return;
 fop=FOP_NONE;dirty=1;fop_note[0]=0;
 if(row==FOP_NEW){if(fop_ask_name(name,sizeof(name)))fop_new_folder(name);}
 else if(row==FOP_PASTE)fop_paste();
 else if(fop_focus(p)){
  if(row==FOP_COVER)fop_cover(p);
  else if(row==FOP_BIN){fop_job=JOB_DELETE;if(fop_count(p)){fop=FOP_DELETE;fop_pos=0;}}
  else{snprintf(clip_path,sizeof(clip_path),"%s",p);clip_cut=row==FOP_CUT;
   fop_say(0,clip_cut?T("Cut: %s. Open a folder and choose Paste."):T("Copied to paste: %s. Open a folder and choose Paste."),ftp_base(p));}}}
static void fop_open(void){fop=FOP_MENU;fop_pos=clip_path[0]?FOP_PASTE:fop_can(FOP_COPY)?FOP_COPY:FOP_NEW;dirty=1;}
static void fop_keys(uint64_t k,int dx,int dy){
 if(fop==FOP_RUN){if(k&HidNpadButton_B)fop_stop();return;}
 if(fop==FOP_MENU){
  for(int i=fop_pos+dy;dy&&i>=0&&i<FOP_ROWS;i+=dy)if(fop_can(i)){fop_pos=i;break;}
  if(dy)dirty=1;
  if(k&(HidNpadButton_B|HidNpadButton_Minus)){fop=FOP_NONE;dirty=1;}else if(k&HidNpadButton_A)fop_choose();
  return;}
 if(dx){fop_pos=dx>0;dirty=1;}
 if((k&HidNpadButton_B)||((k&HidNpadButton_A)&&!fop_pos)){fop_clear();fop=FOP_NONE;dirty=1;}
 else if(k&HidNpadButton_A){if(fop==FOP_DELETE)fop_start();else fop_paste_go();}}

/* ---- how it looks ---- */
#define FOP_X 460
#define FOP_ROW_Y(i) (232+(i)*54)
static void fop_title(const char *fmt,const char *name,int y){
 char v[600],cut[260],s[270];snprintf(cut,sizeof(cut),"%s",name);snprintf(v,sizeof(v),fmt,cut);size_t n=strlen(cut);
 while(n>3&&textwidth(v,F_HEAD)>462){do n--;while(n&&((unsigned char)cut[n]&0xC0)==0x80);cut[n]=0;snprintf(s,sizeof(s),"%s...",cut);snprintf(v,sizeof(v),fmt,s);}
 text(409,y,464,v,F_HEAD,WHITE);}
static void fop_draw(void){
 char v[300],a[40],b[40];ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);
 if(fop==FOP_MENU){
  static const int ic[FOP_ROWS]={I_FOLDER,I_COPY,I_CUT,I_PASTE,I_COVER,I_BIN};
  const char *name[FOP_ROWS]={T("New folder"),T("Copy"),T("Cut"),T("Paste here"),T("Download cover"),T("Delete it")};char p[FOP_PATH];
  pop_panel(FOP_X,170,360,404);text(FOP_X+28,202,304,fop_focus(p)?ftp_base(p):fold_dir[0]?fold_dir:T("SD card"),F_BOLD,WHITE);
  for(int i=0;i<FOP_ROWS;i++){int y=FOP_ROW_Y(i),on=i==fop_pos,can=fop_can(i);uint32_t c=on?C(7,19,28):!can?C(92,106,128):i==FOP_BIN?RED:WHITE;
   if(on)box(BOX_FILL,FOP_X+18,y,324,52,12,0,i==FOP_BIN?RED:ACCENT,255);
   icon(ic[i],0,FOP_X+34,y+14,c,255);text(FOP_X+74,y+26,250,name[i],on?F_BOLD:F_BODY,c);}
  return;}
 if(fop==FOP_WAIT){pop_panel(380,290,520,140);text_mid(409,360,462,T("Reading the files..."),F_BOLD,WHITE);return;}
 pop_panel(380,206,520,326);
 if(fop==FOP_RUN){
  int part=fop_total?(int)(fop_done*100/fop_total):fop_n?fop_at*100/fop_n:0;if(part>100)part=100;
  fop_title(fop_job==JOB_COPY?T("Copying %s"):fop_job==JOB_MOVE?T("Moving %s"):T("Deleting %s"),ftp_base(fop_from),252);
  if(fop_at<fop_n){const FopItem *it=&fop_item[fop_job==JOB_DELETE?fop_n-1-fop_at:fop_at];text(409,296,464,ftp_base(it->rel[0]?it->rel:fop_from),F_TEXT,MUTED);}
  draw_bar(409,330,462,10,part/100.,ACCENT);
  snprintf(v,sizeof(v),"%d %%",part);text(409,370,100,v,F_BOLD,WHITE);
  fmt_space(a,sizeof(a),fop_done);fmt_space(b,sizeof(b),fop_total);snprintf(v,sizeof(v),T("%s of %s"),a,b);if(fop_total)text_right(871,370,340,v,F_BODY,MUTED);
  double secs=now()-fop_since;if(fop_job==JOB_COPY&&secs>2&&fop_done){double left=(double)(fop_total-fop_done)*secs/(double)fop_done;
   if(left>=90)snprintf(v,sizeof(v),T("%d min left"),(int)(left/60+.5));else snprintf(v,sizeof(v),T("%d s left"),(int)left+1);text_right(871,404,340,v,F_TEXT,MUTED);}
  snprintf(v,sizeof(v),T("%d of %d"),fop_at<fop_n?fop_at+1:fop_n,fop_n);text(409,404,200,v,F_TEXT,MUTED);
  pop_button(528,T("Cancel"),1,ACCENT);return;}
 if(fop==FOP_DELETE){
  int files=0;for(int i=0;i<fop_n;i++)files+=!fop_item[i].dir;
  fop_title(T("Really delete %s?"),ftp_base(fop_from),252);
  text(409,296,464,T("It is deleted from the SD card for good:"),F_TEXT,MUTED);text(409,321,464,T("there is no recycle bin to recover it from."),F_TEXT,MUTED);
  box(BOX_FILL,409,352,462,1,0,0,C(52,68,92),255);
  text(409,378,250,T("Files"),F_BODY,MUTED);snprintf(v,sizeof(v),"%d",files);text_right(871,378,200,v,F_BOLD,WHITE);
  text(409,418,250,T("Size"),F_BODY,MUTED);fmt_space(v,sizeof(v),fop_total);text_right(871,418,200,v,F_BOLD,WHITE);
  pop_button(409,T("No"),!fop_pos,ACCENT);pop_button(647,T("Yes, delete"),fop_pos==1,RED);return;}
 struct stat st;int dir=!stat(fop_to,&st)&&S_ISDIR(st.st_mode);
 fop_title(T("Overwrite %s?"),ftp_base(fop_to),252);
 text(409,300,464,dir?T("There is already a folder with that name here."):T("There is already a file with that name here."),F_TEXT,MUTED);
 text(409,328,464,dir?T("Files with the same name are replaced, and"):T("It is replaced by the one you paste, and it"),F_TEXT,MUTED);
 text(409,353,464,dir?T("the rest of what it has is kept."):T("can't be recovered."),F_TEXT,MUTED);
 pop_button(409,T("No"),!fop_pos,ACCENT);pop_button(647,T("Yes, overwrite"),fop_pos==1,RED);}
static __attribute__((unused)) uint64_t fop_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 if(fop==FOP_MENU){
  if(x<FOP_X||x>=FOP_X+360||y<170||y>=574)return HidNpadButton_B;
  int r=(y-FOP_ROW_Y(0))/54;if(y>=FOP_ROW_Y(0)&&r<FOP_ROWS&&fop_can(r)){fop_pos=r;return HidNpadButton_A;}return 0;}
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 if(fop==FOP_RUN)return x>=528&&x<752?HidNpadButton_B:0;
 if(x>=409&&x<633){fop_pos=0;return HidNpadButton_A;}
 if(x>=647&&x<871){fop_pos=1;return HidNpadButton_A;}
 return 0;}
#ifndef UI_PREVIEW
static void draw(void);static int present(void);
static void fop_waiting(void){fop=FOP_WAIT;draw();present();}
static int ask_text(const char *head,const char *guide,const char *was,int most,char *out,size_t cap){
 SwkbdConfig c;out[0]=0;Result r=swkbdCreate(&c,0);
 if(R_SUCCEEDED(r)){
  swkbdConfigMakePresetDefault(&c);swkbdConfigSetHeaderText(&c,head);swkbdConfigSetGuideText(&c,guide);if(*was)swkbdConfigSetInitialText(&c,was);
  swkbdConfigSetStringLenMax(&c,(u32)most);swkbdConfigSetReturnButtonFlag(&c,0);
  r=swkbdShow(&c,out,cap);swkbdClose(&c);}
 input_log("keyboard",r,0,0);dirty=1;
 return R_SUCCEEDED(r)&&out[0];}
static int fop_ask_name(char *out,size_t cap){return ask_text(T("New folder"),T("Name"),"",60,out,cap);}
#endif
