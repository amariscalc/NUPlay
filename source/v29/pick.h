/* NUPlay: "Add cover from the SD card" and "Restore original cover", in a game's menu. The user chooses a PNG or JPG in the file browser
 * (folders.h) and sees it before it is saved. What is saved is a square copy of it in NUPlay's own folder (pick_path, nup_cover.h),
 * which goes before any other cover the game has; the picture chosen and the game's other covers are not touched. */
#define PICK_EDGE 512
#define PICK_FILE (32u<<20)
#define PICK_MAX 8192              /* the largest side, and in all the pixels of a 50 megapixel camera */
#define PICK_PIXELS 50000000ll
enum {PK_NONE,PK_WAIT,PK_SHOW,PK_FAIL};
static int pk,pk_pos,pk_whole,pk_square;static HomeGame pk_game;static char pk_name[256],pk_at[FOLDER_CAP];static const char *pk_why;
static uint8_t *pk_px[2];          /* the square, RGB: filled, and with the whole picture in it */
static EmuCover pk_pic;

/* ---- the picture ---- */
/* how a camera was held (EXIF, 1 to 8; 1: as it is) */
static int pick_turn(const uint8_t *b,size_t n){
 if(n<4||b[0]!=0xFF||b[1]!=0xD8)return 1;
 for(size_t p=2;p+4<=n&&b[p]==0xFF&&b[p+1]!=0xDA;){
  size_t k=(size_t)b[p+2]<<8|b[p+3];if(k<2||k>n-p-2)return 1;
  const uint8_t *t=b+p+10;size_t z=k>8?k-8:0;
  if(b[p+1]==0xE1&&z>=14&&!memcmp(b+p+4,"Exif\0\0",6)){
   int big=t[0]=='M';
#define PK16(o) (big?t[o]<<8|t[(o)+1]:t[(o)+1]<<8|t[o])
   size_t at=big?(size_t)t[4]<<24|(size_t)t[5]<<16|(size_t)t[6]<<8|t[7]:le32(t+4);if(at>z-2)return 1;
   int c=PK16(at);for(int i=0;i<c&&at+2+12*(size_t)(i+1)<=z;i++)if(PK16(at+2+12*(size_t)i)==0x112){int v=PK16(at+10+12*(size_t)i);return v>=1&&v<=8?v:1;}
#undef PK16
   return 1;}
  p+=2+k;}
 return 1;}
typedef struct {const uint8_t *px;int w,h,turn,tw,th;} PickSrc;  /* tw, th: as it is seen, turned */
static const uint8_t *pick_at(const PickSrc *s,int x,int y){
 int a=x,b=y;switch(s->turn){case 2:a=s->w-1-x;break;case 3:a=s->w-1-x;b=s->h-1-y;break;case 4:b=s->h-1-y;break;case 5:a=y;b=x;break;
  case 6:a=y;b=s->h-1-x;break;case 7:a=s->w-1-y;b=s->h-1-x;break;case 8:a=s->w-1-y;b=x;break;}
 return s->px+((size_t)b*s->w+a)*4;}
/* the part of the picture at sx, sy, sw, sh in a box of the square: each pixel, the average of those it covers, over the menu's colour */
static void pick_box(const PickSrc *s,int sx,int sy,int sw,int sh,uint8_t *o,int ox,int oy,int ow,int oh){
 for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){
  int x0=sx+(int)((int64_t)x*sw/ow),x1=sx+(int)((int64_t)(x+1)*sw/ow),y0=sy+(int)((int64_t)y*sh/oh),y1=sy+(int)((int64_t)(y+1)*sh/oh);
  if(x1<=x0)x1=x0+1;if(y1<=y0)y1=y0+1;
  uint64_t acc[3]={0},k=0;static const unsigned under[3]={17,26,42};
  for(int b=y0;b<y1;b++)for(int a=x0;a<x1;a++){const uint8_t *q=pick_at(s,a,b);for(int j=0;j<3;j++)acc[j]+=(q[j]*q[3]+under[j]*(255u-q[3]))/255;k++;}
  uint8_t *d=o+((size_t)(oy+y)*PICK_EDGE+ox+x)*3;for(int j=0;j<3;j++)d[j]=(uint8_t)(acc[j]/k);}}
static void pick_fill(const PickSrc *s,uint8_t *o){
 int e=s->tw<s->th?s->tw:s->th;pick_box(s,(s->tw-e)/2,(s->th-e)/2,e,e,o,0,0,PICK_EDGE,PICK_EDGE);}
/* all of it, and behind it itself, dark and out of focus: as tile() shows a cover that isn't square */
static void pick_fit(const PickSrc *s,const uint8_t *full,uint8_t *o){
 enum {SOFT=8,STEP=PICK_EDGE/SOFT};uint32_t c[SOFT][SOFT][3];memset(c,0,sizeof(c));
 for(int y=0;y<PICK_EDGE;y++)for(int x=0;x<PICK_EDGE;x++)for(int j=0;j<3;j++)c[y/STEP][x/STEP][j]+=full[((size_t)y*PICK_EDGE+x)*3+j];
 for(int y=0;y<PICK_EDGE;y++)for(int x=0;x<PICK_EDGE;x++){
  int fx=clampi(x-STEP/2,0,(SOFT-1)*STEP),fy=clampi(y-STEP/2,0,(SOFT-1)*STEP),i=fx/STEP,k=fy/STEP,u=fx%STEP,v=fy%STEP,i1=i<SOFT-1?i+1:i,k1=k<SOFT-1?k+1:k;
  for(int j=0;j<3;j++){uint64_t t=(uint64_t)c[k][i][j]*(STEP-u)*(STEP-v)+(uint64_t)c[k][i1][j]*u*(STEP-v)+(uint64_t)c[k1][i][j]*(STEP-u)*v+(uint64_t)c[k1][i1][j]*u*v;
   o[((size_t)y*PICK_EDGE+x)*3+j]=(uint8_t)(t*2/((uint64_t)STEP*STEP*STEP*STEP*5));}}
 int m=s->tw>s->th?s->tw:s->th,w=(int)((int64_t)PICK_EDGE*s->tw/m),h=(int)((int64_t)PICK_EDGE*s->th/m);if(w<1)w=1;if(h<1)h=1;
 pick_box(s,0,0,s->tw,s->th,o,(PICK_EDGE-w)/2,(PICK_EDGE-h)/2,w,h);}

/* ---- a PNG of the square, its bytes as they are (deflate's stored blocks) ---- */
static uint32_t pick_crc(uint32_t c,const uint8_t *b,size_t n){while(n--){c^=*b++;for(int i=0;i<8;i++)c=c>>1^(0xEDB88320u&(0u-(c&1)));}return c;}
static uint8_t *pick_be(uint8_t *p,uint32_t v){p[0]=(uint8_t)(v>>24);p[1]=(uint8_t)(v>>16);p[2]=(uint8_t)(v>>8);p[3]=(uint8_t)v;return p+4;}
static uint8_t *pick_chunk(uint8_t *start,uint8_t *end){  /* its size before it, its sum after it. start: where its name is */
 pick_be(start-4,(uint32_t)(end-start-4));return pick_be(end,~pick_crc(~0u,start,(size_t)(end-start)));}
static uint8_t *pick_png(const uint8_t *rgb,size_t *size){
 const size_t row=PICK_EDGE*3+1,all=row*PICK_EDGE;uint8_t *o=malloc(all+all/65535*5+200),*p=o,*s;if(!o)return NULL;
 memcpy(p,"\x89PNG\r\n\x1a\n",8);p+=12;s=p;memcpy(p,"IHDR",4);p=pick_be(pick_be(p+4,PICK_EDGE),PICK_EDGE);*p++=8;*p++=2;*p++=0;*p++=0;*p++=0;p=pick_chunk(s,p);
 p+=4;s=p;memcpy(p,"IDAT\x78\x01",6);p+=6;uint32_t a=1,b=0;
 for(size_t at=0;at<all;){
  size_t n=all-at<65535?all-at:65535;*p++=at+n==all;*p++=(uint8_t)n;*p++=(uint8_t)(n>>8);*p++=(uint8_t)~n;*p++=(uint8_t)(~n>>8);
  for(size_t e=at+n;at<e;at++){uint8_t v=at%row?rgb[at/row*(row-1)+at%row-1]:0;*p++=v;a=(a+v)%65521;b=(b+a)%65521;}}
 p=pick_be(p,b<<16|a);p=pick_chunk(s,p);p+=4;s=p;memcpy(p,"IEND",4);p=pick_chunk(s,p+4);
 *size=(size_t)(p-o);return o;}

/* ---- choosing it ---- */
static int pick_image(const char *n){const char *x=strrchr(n,'.');return x&&x!=n&&(!strcasecmp(x,".png")||!strcasecmp(x,".jpg")||!strcasecmp(x,".jpeg"));}
static void pick_drop(void){for(int i=0;i<2;i++){free(pk_px[i]);pk_px[i]=NULL;}free(pk_pic.px);pk_pic=(EmuCover){0};pk=PK_NONE;dirty=1;}
static void pick_view(void){  /* the one that would be saved, as the screen draws it */
 enum {N=EMU_COVER};free(pk_pic.px);pk_pic=(EmuCover){malloc(N*N*4),N,N,1};const uint8_t *s=pk_px[pk_whole];dirty=1;if(!pk_pic.px)return;
 for(int y=0;y<N;y++)for(int x=0;x<N;x++){unsigned c[3]={0},k=0;
  for(int b=y*PICK_EDGE/N;b<(y+1)*PICK_EDGE/N;b++)for(int a=x*PICK_EDGE/N;a<(x+1)*PICK_EDGE/N;a++){for(int j=0;j<3;j++)c[j]+=s[(b*PICK_EDGE+a)*3+j];k++;}
  pk_pic.px[y*N+x]=C(c[0]/k,c[1]/k,c[2]/k);}}
static const char *pick_read(const char *path){  /* NULL, or why not */
 static const char *const bad="It is not a PNG or JPG that NUPlay can read.",*const big="The picture is too large. Try a smaller one.";
 FILE *f=fopen(path,"rb");if(!f)return bad;
 uint8_t *b=NULL;long n=0;const char *why=bad;int w=0,h=0;PickSrc s={0};
 if(!fseek(f,0,SEEK_END)&&(n=ftell(f))>0){
  if((unsigned long)n>PICK_FILE)why=big;
  else if(!fseek(f,0,SEEK_SET)&&(b=malloc((size_t)n))&&fread(b,1,(size_t)n,f)==(size_t)n&&image_magic(b,(size_t)n)){
   image_edge=PICK_MAX;image_pixels=PICK_PIXELS;s.px=image_decode(b,(size_t)n,&w,&h);image_edge=ART_EDGE;image_pixels=0;
   if(!s.px&&w>0&&h>0&&(w>ART_EDGE||h>ART_EDGE))why=big;}}
 fclose(f);
 if(s.px){
  s.w=w;s.h=h;s.turn=pick_turn(b,(size_t)n);s.tw=s.turn>4?h:w;s.th=s.turn>4?w:h;
  for(int i=0;i<2;i++)pk_px[i]=malloc(PICK_EDGE*PICK_EDGE*3);
  if(pk_px[0]&&pk_px[1]){
   pick_fill(&s,pk_px[0]);pick_fit(&s,pk_px[0],pk_px[1]);why=NULL;
   pk_square=abs(s.tw-s.th)*50<=s.tw;pk_whole=s.tw*10<s.th*9||s.th*10<s.tw*9;}
  else why=big;
  image_free((void*)s.px);}
 free(b);return why;}
static int pick_open(void){return pk!=PK_NONE;}
static void pick_waiting(void);
static void pick_load(void){
 char p[FOP_PATH];pick_drop();snprintf(pk_name,sizeof(pk_name),"%s",fold_names[fold_pos].name);
 pk=PK_WAIT;pick_waiting();
 pk_why=snprintf(p,sizeof(p),"%s%s/%s",SD_PREFIX,fold_dir,pk_name)<(int)sizeof(p)?pick_read(p):"This path is too long";
 pk=pk_why?PK_FAIL:PK_SHOW;pk_pos=1;if(!pk_why)pick_view();dirty=1;}
static int pick_write(const char *to,const uint8_t *rgb){
 char dir[600],part[700];size_t n=0;snprintf(dir,sizeof(dir),"%s",to);*strrchr(dir,'/')=0;mkdir(ROOT "/covers",0777);mkdir(dir,0777);
 uint8_t *b=pick_png(rgb,&n);if(!b)return 0;
 snprintf(part,sizeof(part),"%s.nuplay-part",to);FILE *f=fopen(part,"wb");int ok=f&&fwrite(b,1,n,f)==n;if(f&&fclose(f))ok=0;free(b);
 if(ok)ok=fop_replace(part,to);
 if(!ok)remove(part);
 return ok;}
/* the screens show a cover that changed */
static void covers_changed(int where){
 home_covers_drop();if(where==HOME_SW2){art_clear();cover_load();}else if(where==HOME_SW1)ns1_reset_art();
 if(where>=0&&tab==EMU_TAB&&!fold_on){int at=emu_pos;emu_refresh();emu_pos=clampi(at,0,emu_list.n?emu_list.n-1:0);}
 dirty=1;}
static void pick_save(void){
 char to[600];pick_path(to,sizeof(to),home_tag(pk_game.where),pk_game.file);
 int ok=pick_write(to,pk_px[pk_whole]);input_log(ok?"cover chosen":"cover NOT saved",0,pk_game.where,0);
 if(!ok){pk=PK_FAIL;pk_pos=1;pk_why="The cover could not be saved";dirty=1;return;}
 pick_drop();snprintf(pk_at,sizeof(pk_at),"%s",fold_dir);fold_on=fold_pick=0;covers_changed(pk_game.where);}
static void pick_begin(const HomeGame *g){  /* (from the folder of the last one) */
 struct stat st;char p[FOLDER_CAP+20];pk_game=*g;pick_drop();fold_open(g->where);fold_pick=1;
 snprintf(p,sizeof(p),"%s%s",SD_PREFIX,pk_at);if(pk_at[0]&&!stat(p,&st)&&S_ISDIR(st.st_mode))snprintf(fold_dir,sizeof(fold_dir),"%s",pk_at);
 fold_read(NULL);}
static void pick_leave(void){pick_drop();fold_on=fold_pick=0;dirty=1;}
static __attribute__((unused)) void pick_keys(uint64_t k,int dx,int dy){
 if(pk){
  if(dx){pk_pos=dx>0;dirty=1;}
  if(k&HidNpadButton_B){pick_drop();return;}
  if(!(k&HidNpadButton_A))return;
  if(pk==PK_FAIL||(!pk_pos&&pk_square))pick_drop();
  else if(pk_pos)pick_save();
  else{pk_whole=!pk_whole;pick_view();}
  return;}
 if(dy&&fold_n){fold_pos=clampi(fold_pos+dy,0,fold_n-1);dirty=1;}
 else if(dx&&fold_n){fold_pos=clampi(fold_pos+dx*FOLD_ROWS,0,fold_n-1);dirty=1;}
 if(k&HidNpadButton_B){if(fold_dir[0])fold_up();else pick_leave();dirty=1;return;}
 if(!(k&HidNpadButton_A)||!fold_n)return;
 const FoldRow *w=&fold_names[fold_pos];char p[FOLDER_CAP];
 if(!strcmp(w->name,".."))fold_up();
 else if(!w->dir)pick_load();
 else if(fold_chosen(p)){snprintf(fold_dir,sizeof(fold_dir),"%s",sd_less(p));fold_read(NULL);}}

/* ---- the original ---- */
/* a cover of the game's in covers/, k 0 to 5: 1 if it is there */
static int pick_other(const HomeGame *g,int k,char *p,size_t cap){struct stat st;return covers_path(p,cap,k<3?home_dir(g->where):GAMES_DIR,g->file,k%3)&&!stat(p,&st)&&S_ISREG(st.st_mode);}
/* whether there is something to restore: a chosen cover; or, for a Switch game that has a picture of its own, one in covers/ in its place */
static int pick_restorable(const HomeGame *g,int *other){
 char p[1200];struct stat st;*other=0;
 if(g->where<0)for(int k=0;k<6&&!*other;k++)if(pick_other(g,k,p,sizeof(p))){EmuCover c={0};home_cover_own(&c,g);*other=c.px!=NULL;free(c.px);break;}
 pick_path(p,sizeof(p),home_tag(g->where),g->file);return !stat(p,&st)||*other;}
static int pick_restore(const HomeGame *g,int other){  /* (one in covers/ is kept beside its place, as .old: it may be the user's) */
 char p[1200],old[1210];struct stat st;int ok=1;
 pick_path(p,sizeof(p),home_tag(g->where),g->file);if(!stat(p,&st)&&remove(p))ok=0;
 for(int k=0;other&&k<6;k++)if(pick_other(g,k,p,sizeof(p))){snprintf(old,sizeof(old),"%s.old",p);if(!fop_replace(p,old))ok=0;}
 covers_changed(g->where);return ok;}

/* ---- how it looks ---- */
static void pick_draw(void){
 char v[600];
 if(!pk){
  snprintf(v,sizeof(v),T("Choose a cover · %s"),pk_game.name);heading(v,fold_dir[0]?fold_dir:T("SD card"));
  int base=fold_pos/FOLD_ROWS*FOLD_ROWS,images=0;
  for(int i=0;i<fold_n;i++)images+=!fold_names[i].dir;
  for(int i=base;i<fold_n&&i<base+FOLD_ROWS;i++){int y=FOLD_Y(i-base),on=i==fold_pos,up=!strcmp(fold_names[i].name,"..");const FoldRow *w=&fold_names[i];
   if(on)soft(LEFT-20,y,WIDE+40,43,12,1);
   icon(w->dir?I_FOLDER:I_MEDIA,0,LEFT,y+9,ACCENT,255);text(LEFT+38,y+22,650,w->name,on?F_BOLD:F_BODY,WHITE);
   if(up)text_right(RIGHT,y+22,240,T("Up"),F_TEXT,MUTED);else if(!w->dir){fmt_space(v,sizeof(v),w->size);text_right(RIGHT,y+22,200,v,F_TEXT,MUTED);}}
  text(LEFT,592,WIDE,images?T("Choose a PNG or JPG. It is fitted to the size of the covers."):T("There are no PNG or JPG pictures in this folder. Open another one."),F_TEXT,MUTED);
  return;}
 ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);
 if(pk==PK_WAIT){pop_panel(380,290,520,140);text_mid(409,360,462,T("Reading the picture..."),F_BOLD,WHITE);return;}
 pop_panel(380,206,520,326);fop_title(T("Cover of %s"),pk_game.name,246);
 if(pk==PK_FAIL){cov_lines(409,300,464,3,T(pk_why),F_BODY,MUTED);pop_button(647,T("Close"),1,ACCENT);return;}
 if(pk_pic.px)tile(pk_pic.px,pk_pic.w,pk_pic.h,409,274,160,12);
 cov_lines(589,288,282,2,pk_name,F_BOLD,WHITE);
 if(!pk_square)cov_lines(589,350,282,2,pk_whole?T("The whole picture is shown."):T("It fills the cover; the edges are cut."),F_TEXT,MUTED);
 pop_button(409,pk_square?T("Another one"):pk_whole?T("Fill"):T("Whole picture"),!pk_pos,ACCENT);pop_button(647,T("Save"),pk_pos,ACCENT);}
static __attribute__((unused)) uint64_t pick_touch(int x,int y){  /* (the preview; the list is fold_touch's) */
 uint64_t b=bar_hit(x,y);if(b)return b;
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54||pk==PK_WAIT)return 0;
 if(pk!=PK_FAIL&&x>=409&&x<633){pk_pos=0;return HidNpadButton_A;}
 if(x>=647&&x<871){pk_pos=1;return HidNpadButton_A;}
 return 0;}
#ifndef UI_PREVIEW
static void pick_waiting(void){draw();present();}
#else
static void pick_waiting(void){}
#endif
