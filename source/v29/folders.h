/* NUPlay: a folder of the user's own for the games of Switch 2, of Switch 1 and of each emulator, chosen in a file browser (ZL in
 * each of those screens) and kept in folders.txt ("PS2<tab>/roms/ps2"). It is read in place of the usual one. What NUPlay and its
 * emulators write themselves (saves, states, settings, BIOS files, the .nx2 folder) stays in the usual folders. */
#define FOLD_ROWS 9
#define FOLD_MAX 4000
#define FOLD_Y(r) (128+(r)*46)
static char fold_own[34][FOLDER_CAP];              /* as chosen ("" none), from SD_PREFIX on: Switch 2, Switch 1, the emulators */
static int fold_hb;
static void hb_choose_file(const char *path);
static int fold_pick;  /* it is a cover that is being chosen (pick.h): only folders and pictures are shown */
static int pick_image(const char *name);static void pick_draw(void);static void pick_keys(uint64_t k,int dx,int dy);static uint64_t pick_touch(int x,int y);static int pick_open(void);
static int fold_on,fold_where,fold_n,fold_pos,fold_games;static double fold_moved;
typedef struct {char name[256];int dir;uint64_t size;} FoldRow;
static FoldRow *fold_names;static char fold_dir[FOLDER_CAP];  /* what the folder shown has: folders, then files; "" the card's root */

static const char *emu_games(const EmuSystem *s){const char *own=fold_own[(s-emu_systems)+2];return own[0]?own:s->folder;}
static const char *fold_usual(int where){return where==HOME_SW2?GAMES_DIR:where==HOME_SW1?GAMES_DIR "/Switch1":emu_systems[where].folder;}
static const char *fold_now(int where){return fold_own[where+2][0]?fold_own[where+2]:fold_usual(where);}
/* a console's folder from now on; the usual one, or "", takes the user's own away */
static void fold_put(int where,const char *dir){
 snprintf(fold_own[where+2],FOLDER_CAP,"%s",strcasecmp(dir,fold_usual(where))?dir:"");
 /* (Switch 1 games are also looked for in GAMES itself, unless there is a folder for them) */
 if(where<0)snprintf(where==HOME_SW2?folder_sw2:folder_sw1,FOLDER_CAP,"%s",fold_own[where+2][0]?fold_own[where+2]:GAMES_DIR);}
static const char *fold_shown(const char *dir){const char *s=sd_less(dir);return *s?s:"/";}  /* (the card's root is SD_PREFIX alone) */
static int fold_save(void){  /* (rename() does not replace a file on the console: see prefs_save) */
 FILE *f=fopen(ROOT "/folders.tmp","w");if(!f)return 0;
 int ok=1;for(int i=HOME_SW2;i<EMU_SYSTEMS&&ok;i++)if(fold_own[i+2][0])ok=fprintf(f,"%s\t%s\n",home_tag(i),fold_shown(fold_own[i+2]))>0;
 if(fclose(f))ok=0;
 if(ok){remove(ROOT "/folders.txt");ok=!rename(ROOT "/folders.tmp",ROOT "/folders.txt");}
 return ok;}
static void fold_load(void){
 FILE *f=fopen(ROOT "/folders.txt","r");if(!f)f=fopen(ROOT "/folders.tmp","r");if(!f)return;
 char line[400],p[FOLDER_CAP];
 while(fgets(line,sizeof(line),f)){
  line[strcspn(line,"\r\n")]=0;char *t=strchr(line,'\t');if(!t)continue;
  *t++=0;int where=home_where(line);size_t n=strlen(t);while(n>1&&t[n-1]=='/')t[--n]=0;
  int root=n==1&&*t=='/';if(root)*t=0;
  if(where!=-99&&(root||(n>1&&*t=='/'))&&!strstr(t,"/../")&&snprintf(p,sizeof(p),"%s%s",SD_PREFIX,t)<(int)sizeof(p))fold_put(where,p);}
 fclose(f);}

/* ---- the browser ---- */
static int fold_cmp(const void *a,const void *b){const FoldRow *x=a,*y=b;return x->dir!=y->dir?y->dir-x->dir:strcasecmp(x->name,y->name);}
static void fold_read(const char *at){  /* what fold_dir has; the focus on `at` */
 char p[FOLDER_CAP+300];struct stat st;struct dirent *e;fold_n=0;fold_pos=0;
 if(!fold_names&&!(fold_names=malloc(FOLD_MAX*sizeof(*fold_names))))return;
 if(fold_dir[0]||(!fold_pick&&!fold_hb))fold_names[fold_n++]=fold_dir[0]?(FoldRow){"..",1,0}:(FoldRow){"/",1,0};  /* (in the root, itself: it can be chosen too) */
 snprintf(p,sizeof(p),"%s%s/",SD_PREFIX,fold_dir);DIR *d=opendir(p);
 while(d&&fold_n<FOLD_MAX&&(e=readdir(d))){
  int ok=e->d_name[0]!='.';for(const unsigned char *q=(const unsigned char*)e->d_name;*q;q++)if(*q<32||*q==127||*q=='"'||*q=='\\')ok=0;
  if(!ok)continue;
  snprintf(p,sizeof(p),"%s%s/%s",SD_PREFIX,fold_dir,e->d_name);
  if(stat(p,&st)||(fold_hb&&!S_ISDIR(st.st_mode)&&!hb_name(e->d_name))||(fold_pick&&!S_ISDIR(st.st_mode)&&!pick_image(e->d_name)))continue;
  FoldRow *w=&fold_names[fold_n++];snprintf(w->name,sizeof(w->name),"%s",e->d_name);w->dir=S_ISDIR(st.st_mode)!=0;w->size=w->dir?0:(uint64_t)st.st_size;}
 if(d)closedir(d);
 int up=fold_dir[0]||(!fold_pick&&!fold_hb);if(fold_n>up)qsort(fold_names+up,(size_t)(fold_n-up),sizeof(*fold_names),fold_cmp);
 if(!fold_dir[0]&&!fold_pick&&!fold_hb&&fold_n>1)fold_pos=1;
 for(int i=0;at&&i<fold_n;i++)if(!strcasecmp(at,fold_names[i].name))fold_pos=i;
 fold_games=-1;fold_moved=now();dirty=1;}
/* the folder that X takes: the one with the focus, or the one shown when that is "..", "/" or a file; 0 when its path is too long */
static int fold_chosen(char *out){
 const char *name=fold_n?fold_names[fold_pos].name:"..";int up=!fold_n||!fold_names[fold_pos].dir||!strcmp(name,"..")||*name=='/';
 out[0]=0;
 return snprintf(out,FOLDER_CAP,"%s%s%s%s",SD_PREFIX,fold_dir,up?"":"/",up?"":name)<FOLDER_CAP;}
static int fold_is_game(int where,const char *n){
 size_t l=strlen(n);
 if(where==HOME_SW2)return l>4&&!strcasecmp(n+l-4,".nup");
 if(where==HOME_SW1)return ns1_kind(n)&&!ns1_is_update(n);
 return emu_has_ext(&emu_systems[where],n);}
/* how many games it has, there and one folder down: a disc's tracks (.bin beside .cue) are not counted */
static void fold_count_in(int where,const char *dir,int depth,int *games,int *tracks){
 DIR *d=dir_open(dir);struct dirent *e;int discs=where>=0&&strstr(emu_systems[where].exts,"|cue|")!=NULL;
 while(d&&(e=readdir(d))){char p[FOLDER_CAP+600],h[300];struct stat st;const char *n=e->d_name;if(n[0]=='.')continue;
  if(fold_is_game(where,n)){const char *x=emu_ext(n);if(discs&&(!strcasecmp(x,"bin")||!strcasecmp(x,"img")))++*tracks;else ++*games;continue;}
  if(depth||where==HOME_SW2||strchr(n,'.'))continue;
  snprintf(h,sizeof(h),"|%s|",n);if(where>=0?strstr(emu_systems[where].hide,h)!=NULL:strcasecmp(n,"Switch1")!=0)continue;
  if(snprintf(p,sizeof(p),"%s/%s",dir,n)<(int)sizeof(p)&&!stat(p,&st)&&S_ISDIR(st.st_mode))fold_count_in(where,p,1,games,tracks);}
 if(d)closedir(d);}
static void fold_tick(void){  /* (counted once the focus rests, so that moving stays quick) */
 char p[FOLDER_CAP];int games=0,tracks=0;if(!fold_on||fold_pick||fold_hb||fold_games>=0||now()-fold_moved<0.2)return;
 if(fold_chosen(p))fold_count_in(fold_where,p,fold_where>=0&&!strcmp(p,SD_PREFIX),&games,&tracks);
 fold_games=games?games:tracks;dirty=1;}
#include "files.h"
static void fold_open(int where){fold_where=where;fold_pick=0;fold_hb=0;fop=FOP_NONE;fop_note[0]=fold_dir[0]=0;fold_read(NULL);fold_on=1;}  /* (from the card's root) */
static void draw_folders(void){
 if(fold_pick){pick_draw();return;}
 char v[600],p[FOLDER_CAP];const char *console=fold_where==HOME_SW2?"Switch 2":fold_where==HOME_SW1?"Switch 1":emu_systems[fold_where].name;
 snprintf(v,sizeof(v),T("Custom path · %s"),console);heading(fold_hb?T("Find homebrews"):v,fold_dir[0]?fold_dir:T("SD card"));
 int base=fold_pos/FOLD_ROWS*FOLD_ROWS,ok=fold_chosen(p);
 for(int i=base;i<fold_n&&i<base+FOLD_ROWS;i++){int y=FOLD_Y(i-base),on=i==fold_pos,up=!strcmp(fold_names[i].name,".."),root=fold_names[i].name[0]=='/';const FoldRow *w=&fold_names[i];
  if(on)soft(LEFT-20,y,WIDE+40,43,12,1);
  icon(w->dir?I_FOLDER:I_FILE,0,LEFT,y+9,w->dir?ACCENT:QUIET,255);text(LEFT+38,y+22,650,root?T("Root of the SD card"):w->name,on?F_BOLD:F_BODY,w->dir?WHITE:MUTED);
  if(!w->dir){fmt_space(v,sizeof(v),w->size);text_right(RIGHT,y+22,200,v,F_TEXT,MUTED);}
  else if(on&&fold_games>=0&&!up){snprintf(v,sizeof(v),T("%d game%s"),fold_games,fold_games==1?"":"s");text_right(RIGHT,y+22,240,v,F_TEXT,fold_games?ACCENT:MUTED);}
  else if(up)text_right(RIGHT,y+22,240,T("Up"),F_TEXT,MUTED);}
 if(!fold_n)text(LEFT,170,WIDE,T("There is nothing here"),F_BODY,MUTED);
 if(fold_hb)return;
 snprintf(v,sizeof(v),T("In use now: %s"),fold_shown(fold_now(fold_where)));text(LEFT,570,WIDE,v,F_SMALL,QUIET);
 if(fop_note[0])text(LEFT,606,WIDE,fop_note,F_TEXT,fop_red?RED:GREEN);
 else if(clip_path[0]){snprintf(v,sizeof(v),clip_cut?T("Ready to paste (cut): %s"):T("Ready to paste (copy): %s"),ftp_base(clip_path));text(LEFT,606,WIDE,v,F_TEXT,ACCENT);}
 else if(!ok)text(LEFT,606,WIDE,T("This path is too long"),F_TEXT,RED);
 else if(ok){snprintf(v,sizeof(v),T("X will use %s"),fold_shown(p));text(LEFT,606,WIDE,v,F_TEXT,MUTED);}
 if(fop)fop_draw();
}
static void fold_use(const char *dir);static void fold_leave(void);
#ifndef UI_PREVIEW
static void archives_read(void);
static void fold_use(const char *dir){
 char old[FOLDER_CAP];snprintf(old,sizeof(old),"%s",fold_own[fold_where+2]);fold_put(fold_where,dir);
 if(!fold_save()){fold_put(fold_where,old);fop_say(1,"%s",T("The path could not be saved. Check the space on the SD card."));return;}
 input_log("games folder changed",0,fold_where,0);
 fold_leave();}
/* back to the games, read again: their folder is another, or its files have changed */
static void fold_leave(void){
 fold_on=0;fop_changed=0;home_covers_drop();
 if(fold_where==HOME_SW2)archives_read();else if(fold_where==HOME_SW1)ns1_refresh_ui();else{emu_pos=0;emu_refresh();emu_top=0;}
 content_focus=1;dirty=1;}
#endif
static void fold_up(void){char at[256];char *s=strrchr(fold_dir,'/');if(!s)return;snprintf(at,sizeof(at),"%s",s+1);*s=0;fold_read(at);}
static __attribute__((unused)) void fold_keys(uint64_t k,int dx,int dy){
 char p[FOLDER_CAP];
 if(fold_pick){pick_keys(k,dx,dy);return;}
 if(fold_hb){
  if(dy&&fold_n)fold_pos=clampi(fold_pos+dy,0,fold_n-1);
  else if(dx&&fold_n)fold_pos=clampi(fold_pos+dx*FOLD_ROWS,0,fold_n-1);
  if(k&HidNpadButton_B){if(fold_dir[0])fold_up();else fold_on=fold_hb=0;}
  else if((k&HidNpadButton_A)&&fold_n){const FoldRow *w=&fold_names[fold_pos];
   if(!strcmp(w->name,".."))fold_up();
   else if(w->dir){if(fold_chosen(p)){snprintf(fold_dir,sizeof(fold_dir),"%s",sd_less(p));fold_read(NULL);}}
   else {char file[600];if(hb_path(file,sizeof(file),SD_PREFIX,w->name)&&snprintf(file,sizeof(file),"%s%s/%s",SD_PREFIX,fold_dir,w->name)<(int)sizeof(file))hb_choose_file(file);}
  }dirty=1;return;
 }
 if(fop){fop_keys(k,dx,dy);return;}
 if(k&HidNpadButton_Minus){fop_note[0]=0;fop_open();return;}
 if(dy&&fold_n){fold_pos=clampi(fold_pos+dy,0,fold_n-1);fold_games=-1;fop_note[0]=0;fold_moved=now();dirty=1;}
 else if(dx&&fold_n){fold_pos=clampi(fold_pos+dx*FOLD_ROWS,0,fold_n-1);fold_games=-1;fop_note[0]=0;fold_moved=now();dirty=1;}
 if(k&HidNpadButton_B){if(fold_dir[0])fold_up();else if(fop_changed)fold_leave();else fold_on=0;dirty=1;}
 else if(k&HidNpadButton_Y)fold_use("");
 else if(k&HidNpadButton_X){if(fold_chosen(p))fold_use(p);}
 else if((k&HidNpadButton_A)&&fold_n){
  fop_note[0]=0;
  if(!strcmp(fold_names[fold_pos].name,".."))fold_up();
  else if(fold_names[fold_pos].name[0]=='/')fold_use(SD_PREFIX);
  else if(!fold_names[fold_pos].dir)fop_open();
  else if(fold_chosen(p)){snprintf(fold_dir,sizeof(fold_dir),"%s",sd_less(p));fold_read(NULL);}}
}
static __attribute__((unused)) uint64_t fold_touch(int x,int y){
 if(pick_open())return pick_touch(x,y);
 if(fop)return fop_touch(x,y);
 uint64_t button=bar_hit(x,y);if(button)return button;
 int r=(y-FOLD_Y(0))/46,i=fold_pos/FOLD_ROWS*FOLD_ROWS+r;
 if(x<LEFT-20||y<FOLD_Y(0)||r>=FOLD_ROWS||i>=fold_n)return 0;
 if(i==fold_pos)return HidNpadButton_A;
 fold_pos=i;fold_games=-1;fold_moved=now();dirty=1;return 0;}
