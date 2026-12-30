/* "Dump games": a section with nothing but the cartridge that is in the console, the player's own Switch 2 one, read from the console and kept as one NUP file in the
 * games' folder, ready to play. Written from the format's specification (https://github.com/a55uka/nup, SPEC.md). The files are
 * kept as they are (codec raw): they are read as fast as the card goes when the game runs, and a cartridge's are packed already.
 *
 * Only what the console opens by itself is read, decrypted by it: no keys are used, nothing of the console's memory is changed.
 * The program's files (exefs) come from the loader's service, its data (romfs) and its name and icon from the file system's. An
 * installed update is only there whole for the game that is running, so it goes in when NUPlay was opened over that very game; else
 * it is the cartridge's own version. DM_LOG says each step and its result.
 *
 * The section reads the cartridge when it is opened, and again when one is put in (dm_watch).
 * It is done a piece at a time between two frames, as files.h's work. Into "<name>.nup.nuplay-part", which gets its name when whole. */
#define DM_LOG ROOT "/dump-log.txt"
#define DM_CHUNK (4u<<20)
#define DM_FILE 0x80000000u
#define DM_NONE 0xFFFFFFFFu
enum {DM_OFF,DM_WAIT,DM_NOCARD,DM_ASK,DM_RUN,DM_DONE,DM_FAILED};
enum {DM_ROOT,DM_EXEFS,DM_ROMFS};
typedef struct {uint32_t name,len,first,count,src;int kind;} DmDir;
typedef struct {uint32_t name,len;uint64_t size,at,src;unsigned char sha[32];int kind;} DmFile;
typedef struct {
 uint64_t id,update_id;uint32_t version,left_out;  /* left_out: the version of an installed update that can't go in */
 int joined;                                       /* the update is in */
 uint64_t romfs_size;
 unsigned char *nacp,*icon,*npdm;size_t nacp_n,icon_n,npdm_n;
 char name[200],publisher[200],display[17];
} DmGame;
static int dm,dm_card_in,dm_tries,dm_have;static double dm_seen_at,dm_enter;static uint32_t *dm_px;static int dm_px_w,dm_px_h;static char dm_name_is[200],dm_why[300],dm_to[FOP_PATH],dm_part[FOP_PATH+20];
static DmGame dg;
static DmDir *dm_dir;static DmFile *dm_file;static uint32_t *dm_kid,*dm_order;static char *dm_pool;
static uint32_t dm_ndir,dm_nfile,dm_nkid,dm_npool,dm_cdir,dm_cfile,dm_ckid,dm_cpool;
static unsigned char *dm_dt,*dm_ft;static uint64_t dm_dn,dm_fn,dm_data;  /* the romfs's folders and files, and where their data is */
static uint64_t dm_total,dm_done,dm_toc,dm_blobs,dm_end,dm_in;static uint32_t dm_at;
static unsigned char *dm_buf,*dm_out,*dm_win;static uint64_t dm_out_at,dm_win_at;static size_t dm_out_n,dm_win_n;
static uint32_t *dm_seen,dm_seen_n;static Hash dm_hash;static double dm_since,dm_drawn;

static __attribute__((format(printf,1,2))) void dm_log(const char *fmt,...){
 FILE *f=fopen(DM_LOG,"a");if(!f)return;va_list a;va_start(a,fmt);vfprintf(f,fmt,a);va_end(a);fputc('\n',f);fclose(f);}
static uint32_t dm_r32(const unsigned char *p){return p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t dm_r64(const unsigned char *p){return dm_r32(p)|(uint64_t)dm_r32(p+4)<<32;}
static void dm_w32(unsigned char *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>8*i);}
static void dm_w64(unsigned char *p,uint64_t v){for(int i=0;i<8;i++)p[i]=(unsigned char)(v>>8*i);}
static uint64_t dm_up(uint64_t v){return (v+15)&~15ull;}

/* ---- the console's part: dm_open (0 no cartridge, 1 opened, -1 dm_why), reading, and the file on the card ---- */
#define DM_EXEFS_MAX 64
static struct {char name[64];uint64_t size;} dm_exe[DM_EXEFS_MAX];static int dm_nexe;
static int mem_only(uint64_t id);static void mem_aside(uint64_t id,int away);
static int dm_open(void);static void dm_shut(void);static int dm_inserted(void);  /* 0, a number of the cartridge's, or -1: the console doesn't say */
static int dm_read(int kind,uint64_t src,uint64_t off,void *b,size_t n);  /* (src: the file's number in dm_exe, or its place in the romfs) */
static int dm_make(uint64_t size);static int dm_write(uint64_t at,const void *b,size_t n);static int dm_close(void);
#ifdef HOST_TEST
#include "dump_host.h"
#else
#include "dump_console.h"
#endif

/* ---- the list of folders and files ---- */
static int dm_more(void **p,uint32_t n,uint32_t *cap,size_t each,uint32_t add){
 if(n+add<=*cap)return 1;
 uint32_t c=*cap?*cap:1024;while(c<n+add)c*=2;
 void *q=realloc(*p,(size_t)c*each);if(!q)return 0;
 *p=q;*cap=c;return 1;}
static int dm_name(const char *s,uint32_t n,uint32_t *at){
 if(dm_npool+n<dm_npool||!dm_more((void**)&dm_pool,dm_npool,&dm_cpool,1,n+1))return 0;
 *at=dm_npool;memcpy(dm_pool+dm_npool,s,n);dm_npool+=n;return 1;}
static int dm_kid_cmp(const void *a,const void *b){  /* (names as bytes, as the format wants them) */
 uint32_t x=*(const uint32_t*)a,y=*(const uint32_t*)b,xn,xl,yn,yl;
 if(x&DM_FILE)xn=dm_file[x&~DM_FILE].name,xl=dm_file[x&~DM_FILE].len;else xn=dm_dir[x].name,xl=dm_dir[x].len;
 if(y&DM_FILE)yn=dm_file[y&~DM_FILE].name,yl=dm_file[y&~DM_FILE].len;else yn=dm_dir[y].name,yl=dm_dir[y].len;
 int c=memcmp(dm_pool+xn,dm_pool+yn,xl<yl?xl:yl);return c?c:(xl>yl)-(xl<yl);}
static int dm_add_dir(const char *s,uint32_t n,int kind,uint32_t src){
 uint32_t at;if(!dm_name(s,n,&at)||!dm_more((void**)&dm_dir,dm_ndir,&dm_cdir,sizeof(*dm_dir),1)||!dm_more((void**)&dm_kid,dm_nkid,&dm_ckid,4,1))return 0;
 dm_dir[dm_ndir]=(DmDir){at,n,0,0,src,kind};if(dm_ndir)dm_kid[dm_nkid++]=dm_ndir;
 dm_ndir++;return 1;}
static int dm_add_file(const char *s,uint32_t n,int kind,uint64_t src,uint64_t size){
 uint32_t at;if(!dm_name(s,n,&at)||!dm_more((void**)&dm_file,dm_nfile,&dm_cfile,sizeof(*dm_file),1)||!dm_more((void**)&dm_kid,dm_nkid,&dm_ckid,4,1))return 0;
 DmFile *f=&dm_file[dm_nfile];memset(f,0,sizeof(*f));f->name=at;f->len=n;f->size=size;f->src=src;f->kind=kind;
 dm_kid[dm_nkid++]=dm_nfile++|DM_FILE;dm_total+=size;return 1;}
static int dm_romfs_head(void){
 unsigned char h[0x50];
 if(dg.romfs_size<sizeof(h)||!dm_read(DM_ROMFS,0,0,h,sizeof(h))||dm_r64(h)!=0x50)return 0;
 uint64_t dt=dm_r64(h+0x18),ft=dm_r64(h+0x38);dm_dn=dm_r64(h+0x20);dm_fn=dm_r64(h+0x40);dm_data=dm_r64(h+0x48);
 if(dt>dg.romfs_size||dm_dn>dg.romfs_size-dt||ft>dg.romfs_size||dm_fn>dg.romfs_size-ft||dm_data>dg.romfs_size||dm_dn<0x18||dm_dn>(256u<<20)||dm_fn>(256u<<20))return 0;
 dm_dt=malloc(dm_dn);dm_ft=malloc(dm_fn+1);
 return dm_dt&&dm_ft&&dm_read(DM_ROMFS,0,dt,dm_dt,dm_dn)&&(!dm_fn||dm_read(DM_ROMFS,0,ft,dm_ft,dm_fn));}
/* a folder of the romfs: its folders and its files. Each entry is met once: more than the tables can hold is a loop */
static int dm_romfs_dir(uint32_t at){
 if((uint64_t)at+0x18>dm_dn)return 0;
 for(uint32_t d=dm_r32(dm_dt+at+8);d!=DM_NONE;){
  if((uint64_t)d+0x18>dm_dn||dm_ndir>dm_dn/0x18+3)return 0;
  uint32_t n=dm_r32(dm_dt+d+0x14);if((uint64_t)d+0x18+n>dm_dn||!n)return 0;
  if(!dm_add_dir((char*)dm_dt+d+0x18,n,DM_ROMFS,d))return 0;
  d=dm_r32(dm_dt+d+4);}
 for(uint32_t f=dm_r32(dm_dt+at+0xC);f!=DM_NONE;){
  if((uint64_t)f+0x20>dm_fn||dm_nfile>dm_fn/0x20+DM_EXEFS_MAX)return 0;
  uint64_t off=dm_r64(dm_ft+f+8),size=dm_r64(dm_ft+f+16);uint32_t n=dm_r32(dm_ft+f+0x1C);
  if((uint64_t)f+0x20+n>dm_fn||!n||off>dg.romfs_size-dm_data||size>dg.romfs_size-dm_data-off)return 0;
  if(!dm_add_file((char*)dm_ft+f+0x20,n,DM_ROMFS,dm_data+off,size))return 0;
  f=dm_r32(dm_ft+f+4);}
 return 1;}
static int dm_order_cmp(const void *a,const void *b){  /* (as they lie in the cartridge) */
 const DmFile *x=&dm_file[*(const uint32_t*)a],*y=&dm_file[*(const uint32_t*)b];
 return x->kind!=y->kind?x->kind-y->kind:(x->src>y->src)-(x->src<y->src);}
static int dm_list(void){
 dm_ndir=dm_nfile=dm_nkid=dm_npool=0;dm_total=0;
 if(!dm_add_dir("",0,DM_ROOT,0))return 0;
 for(uint32_t i=0;i<dm_ndir;i++){  /* (what a folder has goes together: its folders are looked into later) */
  uint32_t first=dm_nkid;int kind=dm_dir[i].kind,ok=1;
  if(kind==DM_ROOT)ok=dm_add_dir("exefs",5,DM_EXEFS,0)&&(!dg.romfs_size||dm_add_dir("romfs",5,DM_ROMFS,0));
  else if(kind==DM_EXEFS)for(int k=0;k<dm_nexe&&ok;k++)ok=dm_add_file(dm_exe[k].name,(uint32_t)strlen(dm_exe[k].name),DM_EXEFS,(uint64_t)k,dm_exe[k].size);
  else ok=dm_romfs_dir(dm_dir[i].src);
  if(!ok)return 0;
  dm_dir[i].first=first;dm_dir[i].count=dm_nkid-first;qsort(dm_kid+first,dm_nkid-first,4,dm_kid_cmp);}
 free(dm_dt);free(dm_ft);dm_dt=dm_ft=NULL;
 if(!(dm_order=malloc((size_t)dm_nfile*4)))return 0;
 for(uint32_t i=0;i<dm_nfile;i++)dm_order[i]=i;
 qsort(dm_order,dm_nfile,4,dm_order_cmp);
 dm_toc=0x30+0x40+0x18ull*dm_ndir+0x50ull*dm_nfile+4ull*dm_nkid+dm_npool;dm_blobs=dm_up(0x80+dm_toc);
 return dm_toc<=GAMES_TOC_CAP;}

/* ---- what it is called ---- */
/* the names of the control data (NACP): 16 of 0x300 bytes, or, as Switch 2 games have them, 32 packed (raw deflate) */
static void dm_names(void){
 if(!dg.nacp||dg.nacp_n<0x4000)return;
 const unsigned char *t=dg.nacp;unsigned char *own=NULL;int count=16;
 if(dg.nacp[0x3215]==1){unsigned n=dg.nacp[0]|(unsigned)dg.nacp[1]<<8;t=NULL;count=0;
  if(n&&n<=0x3000-2&&(own=malloc(32*0x300))){
#ifdef NX2_STB_IMAGE
   int k=stbi_zlib_decode_noheader_buffer((char*)own,32*0x300,(const char*)dg.nacp+2,(int)n);if(k>0){t=own;count=k/0x300;}
#endif
  }}
 const int es[]={6,5,0,1},en[]={0,1,6,5};const int *first=ui_lang==LANG_ES?es:en;int pick=-1;
 for(int i=0;i<4&&pick<0;i++)if(first[i]<count&&t[first[i]*0x300])pick=first[i];
 for(int i=0;i<count&&pick<0;i++)if(t[i*0x300])pick=i;
 if(pick>=0){char s[0x201];memcpy(s,t+pick*0x300,0x200);s[0x200]=0;ns1_copy(dg.name,sizeof(dg.name),s);
  memcpy(s,t+pick*0x300+0x200,0x100);s[0x100]=0;ns1_copy(dg.publisher,sizeof(dg.publisher),s);}
 memcpy(dg.display,dg.nacp+0x3060,16);dg.display[16]=0;free(own);
 for(char *c=dg.name;*c;c++)if(*c=='\n'||*c=='\r')*c=' ';}
/* the file's name: letters every card and computer takes (accents are left out), with the game's number and its version */
static void dm_file_name(char *out,size_t cap){
 static const char latin[]="AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo-ouuuuyty";char s[100];size_t n=0;
 for(const unsigned char *p=(const unsigned char*)dg.name;*p&&n<80;){
  char c=0;if(*p<0x80)c=(char)*p++;else if(*p==0xC3&&p[1]>=0x80&&p[1]<0xC0){c=latin[p[1]-0x80];p+=2;}else{p++;while((*p&0xC0)==0x80)p++;}
  if(c==':')c='-';
  if(c>=32&&c<127&&!strchr("\\/*?\"<>|[]",c)&&!(c==' '&&(!n||s[n-1]==' ')))s[n++]=c;}
 while(n&&(s[n-1]==' '||s[n-1]=='.'))n--;
 s[n]=0;size_t i=0;while(s[i]=='.')i++;
 snprintf(out,cap,"%s%s[%016" PRIX64 "][v%u].nup",s+i,s[i]?" ":"",dg.id,dg.version);}

/* ---- the work ---- */
static void dm_free(void){
 free(dg.nacp);free(dg.icon);free(dg.npdm);memset(&dg,0,sizeof(dg));
 free(dm_dir);free(dm_file);free(dm_kid);free(dm_pool);free(dm_order);free(dm_dt);free(dm_ft);free(dm_buf);free(dm_out);free(dm_win);free(dm_seen);
 dm_dir=NULL;dm_file=NULL;dm_kid=dm_order=dm_seen=NULL;dm_pool=NULL;dm_dt=dm_ft=dm_buf=dm_out=dm_win=NULL;
 dm_ndir=dm_nfile=dm_nkid=dm_npool=dm_cdir=dm_cfile=dm_ckid=dm_cpool=0;}
static void dm_stop(int next){  /* (whatever is left of it goes) */
 if(dm==DM_RUN){dm_close();remove(dm_part);fop_sleep(0);space_at=-99;}
 dm_shut();dm_free();dm=next;dirty=1;
 if(next==DM_OFF||next==DM_NOCARD){free(dm_px);dm_px=NULL;}}
static void dm_fail(const char *why){snprintf(dm_why,sizeof(dm_why),"%s",why);dm_log("FAILED: %s",dm_why);dm_stop(DM_FAILED);}
static int dm_flush(void){if(dm_out_n&&!dm_write(dm_out_at,dm_out,dm_out_n))return 0;dm_out_at+=dm_out_n;dm_out_n=0;return 1;}
static int dm_put(const void *b,size_t n){  /* the next bytes of the file, kept until there are enough for the card */
 const unsigned char *p=b;
 while(n){size_t k=DM_CHUNK-dm_out_n;if(k>n)k=n;
  memcpy(dm_out+dm_out_n,p,k);dm_out_n+=k;p+=k;n-=k;if(dm_out_n==DM_CHUNK&&!dm_flush())return 0;}
 return 1;}
static int dm_pad(void){static const unsigned char zero[16];uint64_t to=dm_up(dm_end);int ok=dm_put(zero,(size_t)(to-dm_end));dm_end=to;return ok;}
static void dm_rewind(uint64_t to){if(to>=dm_out_at)dm_out_n=(size_t)(to-dm_out_at);else{dm_out_at=to;dm_out_n=0;}}
/* a piece of a file. Small ones lie one after the other in the romfs, and are taken from one read of it */
static const unsigned char *dm_piece(const DmFile *f,size_t n){
 if(f->kind==DM_EXEFS)return dm_read(DM_EXEFS,f->src,dm_in,dm_buf,n)?dm_buf:NULL;
 uint64_t at=f->src+dm_in;
 if(n==DM_CHUNK)return dm_read(DM_ROMFS,0,at,dm_buf,n)?dm_buf:NULL;
 if(!dm_win_n||at<dm_win_at||at+n>dm_win_at+dm_win_n){
  uint64_t left=dg.romfs_size-at;dm_win_n=left<DM_CHUNK?(size_t)left:DM_CHUNK;dm_win_at=at;
  if(!dm_read(DM_ROMFS,0,at,dm_win,dm_win_n)){dm_win_n=0;return NULL;}}
 return dm_win+(at-dm_win_at);}
/* a file that is there already, whole and equal (by its SHA-256), or -1; and this one is known from now on */
static int64_t dm_same(uint32_t k){
 const DmFile *f=&dm_file[k];uint32_t h=dm_r32(f->sha)&(dm_seen_n-1);
 for(;dm_seen[h]!=DM_NONE;h=(h+1)&(dm_seen_n-1)){const DmFile *o=&dm_file[dm_seen[h]];if(o->size==f->size&&!memcmp(o->sha,f->sha,32))return dm_seen[h];}
 dm_seen[h]=k;return -1;}
static int dm_tlv(unsigned type,const void *b,size_t n){
 unsigned char h[8]={(unsigned char)type,(unsigned char)(type>>8)};if(!n)return 1;
 dm_w32(h+4,(uint32_t)n);dm_end+=8+n;return dm_put(h,8)&&dm_put(b,n);}
static int dm_head(uint64_t meta,uint32_t meta_n){
 unsigned char *b=calloc(1,(size_t)dm_blobs);if(!b)return 0;
 unsigned char *t=b+0x80,*p=t+0x30,*q=p+0x40;uint32_t exefs=DM_NONE,romfs=DM_NONE;
 for(uint32_t i=1;i<dm_ndir&&i<3;i++){if(dm_dir[i].kind==DM_EXEFS)exefs=i;else if(dm_dir[i].kind==DM_ROMFS&&romfs==DM_NONE)romfs=dg.romfs_size?i:DM_NONE;}
 memcpy(t,"TOC\1",4);dm_w32(t+4,1);dm_w64(t+8,dm_ndir);dm_w64(t+0x10,dm_nfile);dm_w64(t+0x18,dm_toc-dm_npool);dm_w64(t+0x20,dm_npool);
 dm_w64(p,dg.id);dm_w32(p+0xC,exefs);dm_w32(p+0x10,romfs);dm_w32(p+0x14,dg.version);dm_w64(p+0x20,meta);dm_w32(p+0x28,meta_n);
 for(uint32_t i=0;i<dm_ndir;i++,q+=0x18){dm_w32(q,dm_dir[i].name);dm_w32(q+4,dm_dir[i].len);dm_w32(q+8,dm_dir[i].first);dm_w32(q+12,dm_dir[i].count);}
 for(uint32_t i=0;i<dm_nfile;i++,q+=0x50){const DmFile *f=&dm_file[i];dm_w32(q,f->name);dm_w32(q+4,f->len);dm_w64(q+8,f->size);dm_w64(q+0x10,f->at);dm_w64(q+0x18,f->size);memcpy(q+0x20,f->sha,32);}
 for(uint32_t i=0;i<dm_nkid;i++,q+=4)dm_w32(q,dm_kid[i]&DM_FILE?(dm_kid[i]&~DM_FILE)+dm_ndir:dm_kid[i]);
 memcpy(q,dm_pool,dm_npool);
 memcpy(b,"NUP\1",4);b[4]=0x80;b[6]=1;dm_w64(b+8,0x80);dm_w64(b+0x10,dm_toc);dm_w64(b+0x38,dm_blobs);dm_w64(b+0x40,dm_end);dm_w32(b+0x48,1);
 Hash h;unsigned char sum[32],id[13]={0};start(&h);update(&h,t,(size_t)dm_toc);finish(&h,b+0x18);
 dm_w64(id,dg.id);dm_w32(id+8,dg.version);start(&h);update(&h,id,13);finish(&h,sum);memcpy(b+0x50,sum,16);
 int ok=1;for(uint64_t at=0;at<dm_blobs&&ok;at+=DM_CHUNK){uint64_t n=dm_blobs-at;ok=dm_write(at,b+at,n<DM_CHUNK?(size_t)n:DM_CHUNK);}
 free(b);return ok;}
static int dm_last(void){  /* the game's description, then the start of the file, which needs all the rest */
 uint64_t meta=dm_end;unsigned char id[0x20];int ok=1;
 ok=dm_tlv(1,dg.npdm,dg.npdm_n)&&dm_tlv(2,dg.nacp,dg.nacp_n)&&dm_tlv(3,dg.icon,dg.icon_n)&&dm_tlv(4,dg.display,strlen(dg.display))&&dm_tlv(5,dg.name,strlen(dg.name))&&dm_tlv(6,dg.publisher,strlen(dg.publisher));
 for(int k=0;k<dm_nexe&&ok;k++)if(!strcmp(dm_exe[k].name,"main")&&dm_exe[k].size>=0x60)ok=dm_read(DM_EXEFS,(uint64_t)k,0x40,id,sizeof(id))&&dm_tlv(7,id,sizeof(id));
 ok=ok&&dm_tlv(8,"NUPlay",6);uint32_t n=(uint32_t)(dm_end-meta);
 return ok&&dm_pad()&&dm_flush()&&dm_head(meta,n)&&dm_close();}
/* one piece: 1 there is more, 0 it is whole, -1 the cartridge, -2 the SD card */
static int dm_step(void){
 if(dm_at==dm_nfile)return dm_last()?0:-2;
 DmFile *f=&dm_file[dm_order[dm_at]];
 if(!dm_in){start(&dm_hash);f->at=dm_end;}
 if(dm_in<f->size){
  uint64_t left=f->size-dm_in;size_t n=left<DM_CHUNK?(size_t)left:DM_CHUNK;const unsigned char *b=dm_piece(f,n);if(!b)return -1;
  update(&dm_hash,b,n);if(!dm_put(b,n))return -2;
  dm_in+=n;dm_done+=n;if(dm_in<f->size)return 1;}
 finish(&dm_hash,f->sha);dm_in=0;
 if(!f->size)f->at=0;
 else{int64_t same=dm_same(dm_order[dm_at]);
  if(same>=0){dm_rewind(f->at);f->at=dm_file[same].at;}else{dm_end=f->at+f->size;if(!dm_pad())return -2;}}
 dm_at++;return 1;}
static void dm_tick(void){
 if(dm!=DM_RUN)return;
 double t=now();int r=1;while(r>0&&now()-t<0.08)r=dm_step();
 if(r>0){if(now()-dm_drawn>0.2){dm_drawn=now();dirty=1;}return;}
 if(r<0){char m[300];snprintf(m,sizeof(m),r==-1?T("The cartridge could not be read (%s). Take it out, put it in again and try once more."):T("The SD card could not be written (%s)."),dm_code());dm_fail(m);return;}
 if(!fop_replace(dm_part,dm_to)){dm_fail(T("The SD card can't be written."));return;}
 dm_log("done: %s, %" PRIu64 " bytes in %d s",dm_to,dm_end,(int)(now()-dm_since));
 dm=DM_DONE;dm_shut();dm_free();fop_sleep(0);space_at=-99;archives_read();dirty=1;}

/* ---- starting it ---- */
static void dm_cover(void){  /* the game's icon, on the page until another cartridge is read */
 int w=0,h=0;unsigned char *v=dg.icon?image_decode(dg.icon,dg.icon_n,&w,&h):NULL;if(!v)return;
 if((dm_px=malloc((size_t)w*h*4))){memcpy(dm_px,v,(size_t)w*h*4);dm_px_w=w;dm_px_h=h;}
 image_free(v);}
static void dm_begin(void){
 dm_stop(DM_OFF);dm=DM_WAIT;dm_name_is[0]=0;draw();present();remove(DM_LOG);
 {time_t t=time(NULL);dm_log("NUPlay, dumping a cartridge [%lld]",(long long)t);}
 int r=dm_open();
 if(!r){dm_stop(DM_NOCARD);return;}
 if(r<0){char m[300];snprintf(m,sizeof(m),"%s",dm_why);dm_fail(m);return;}
 if((dg.romfs_size&&!dm_romfs_head())||!dm_list()){dm_fail(T("The list of the game's files could not be read."));return;}
 dm_names();char name[200];dm_file_name(name,sizeof(name));if(!dg.name[0])snprintf(dg.name,sizeof(dg.name),"%016" PRIX64,dg.id);
 dm_log("%s, version %u (%s), %u folders, %u files, %" PRIu64 " bytes",dg.name,dg.version,dg.display,dm_ndir,dm_nfile,dm_total);
 if(snprintf(dm_to,sizeof(dm_to),"%s/%s",ARCHIVES,name)>=(int)sizeof(dm_to)){dm_fail(T("This path is too long"));return;}
 {struct stat st;dm_have=!stat(dm_to,&st);}
 fop_part(dm_part,sizeof(dm_part),dm_to);space_read(0);dm_cover();ns1_copy(dm_name_is,sizeof(dm_name_is),dg.name);dm=DM_ASK;dirty=1;}
static uint64_t dm_need(void){return dm_blobs+dm_total+16ull*dm_nfile+dg.nacp_n+dg.icon_n+dg.npdm_n+4096;}
static void dm_start(void){
 for(dm_seen_n=1024;dm_seen_n<dm_nfile*2;)dm_seen_n*=2;
 dm_buf=malloc(DM_CHUNK);dm_out=malloc(DM_CHUNK);dm_win=malloc(DM_CHUNK);dm_seen=malloc((size_t)dm_seen_n*4);
 if(!dm_buf||!dm_out||!dm_win||!dm_seen){dm_fail(T("There is not enough memory. Open NUPlay again and retry."));return;}
 memset(dm_seen,0xFF,(size_t)dm_seen_n*4);mkdir(ARCHIVES,0777);
 dm=DM_WAIT;draw();present();remove(dm_part);
 dm=DM_RUN;if(!dm_make(dm_need())){char m[200];snprintf(m,sizeof(m),T("The SD card could not be written (%s)."),dm_code());dm_fail(m);return;}
 dm_at=0;dm_in=dm_done=0;dm_win_n=dm_out_n=0;dm_end=dm_out_at=dm_blobs;dm_since=dm_drawn=now();fop_sleep(1);dirty=1;}
static int dm_fits(void){return !space_total||dm_need()<=space_free;}
/* at each turn of the main loop: the cartridge is read once the section has been open for a moment (not on the way to another), and
 * again when one is put in; a cartridge just put in may need a few seconds. Out of the section nothing of it stays open. */
static void dm_watch(void){
 if(dm==DM_RUN){dm_tick();return;}
 double t=now();
 if(tab!=DUMP_TAB){if(dm)dm_stop(DM_OFF);dm_enter=0;return;}
 if(!dm){if(!dm_enter)dm_enter=t;if(t-dm_enter>.4){dm_card_in=dm_inserted();dm_tries=0;dm_seen_at=t;dm_begin();}return;}
 if(t-dm_seen_at<1)return;
 dm_seen_at=t;int in=dm_inserted(),was=dm_card_in;dm_card_in=in;
 if(in<0)return;
 if(!in){if(dm!=DM_NOCARD&&dm!=DM_DONE)dm_stop(DM_NOCARD);return;}
 if(was!=in)dm_tries=0;
 if(was!=in||(dm==DM_NOCARD&&dm_tries<8)){dm_tries++;dm_begin();dm_seen_at=now();}}
static void dm_show(void){  /* the game that was dumped, in its list */
 char name[200];snprintf(name,sizeof(name),"%s",ftp_base(dm_to));change_tab(0);content_focus=1;
 for(int i=0;i<narch;i++)if(!strcmp(files[i],name))select_archive(i);
 dirty=1;}
static void dm_action(void){  /* A */
 if(dm==DM_ASK&&dm_fits())dm_start();else if(dm==DM_DONE)dm_show();else if(dm==DM_FAILED)dm_begin();}
static void dm_cancel(void){dm_log("stopped by the player");dm_stop(DM_OFF);dm_enter=0;}

/* ---- how it looks: the cover at the left, and the rest beside it ---- */
#define DM_X 594
#define DM_W (RIGHT-DM_X)
#define DM_Y 150
#define DM_BOX 256
static int dm_text(int y,const char *s,int font,uint32_t color,int most){
 while(*s&&most--){char line[300];size_t n=0,cut=0;
  for(;;){size_t k=n;while(s[k]&&s[k]!=' ')k++;if(k>=sizeof(line))k=sizeof(line)-1;
   memcpy(line,s,k);line[k]=0;if(textwidth(line,font)>DM_W&&cut)break;cut=k;if(!s[k]||k==sizeof(line)-1)break;n=k+1;}
  memcpy(line,s,cut);line[cut]=0;text(DM_X,y,DM_W,line,font,color);y+=font==F_HEAD?36:26;s+=cut;while(*s==' ')s++;}
 return y;}
static void dm_row(int y,const char *name,const char *value,uint32_t color){text(DM_X,y,250,name,F_BODY,MUTED);text_right(RIGHT,y,300,value,F_BOLD,color);}
static void draw_dump(void){
 char v[300],a[40],b[40];int y;heading(T("Dump game"),T("The cartridge that is in the console"));
 if(dm_px)tile(dm_px,dm_px_w,dm_px_h,LEFT,DM_Y,DM_BOX,14);
 else{tile_empty(LEFT,DM_Y,DM_BOX,14);icon(I_CART,1,LEFT+DM_BOX/2-32,DM_Y+DM_BOX/2-32,MUTED,200);}
 if(!dm||dm==DM_WAIT){dm_text(DM_Y+24,T("Reading the cartridge..."),F_HEAD,WHITE,1);return;}
 if(dm==DM_NOCARD){y=dm_text(DM_Y+24,T("Put in a Switch 2 cartridge"),F_HEAD,WHITE,2);
  dm_text(y+6,T("There is none in the console, or it isn't ready yet. Put in one of yours and its game appears here by itself."),F_BODY,MUTED,4);return;}
 if(dm==DM_FAILED){y=dm_text(DM_Y+24,T("The cartridge could not be dumped"),F_HEAD,WHITE,2);y=dm_text(y+6,dm_why,F_BODY,MUTED,5);
  text(DM_X,y+10,DM_W,"/switch/NUPlay/dump-log.txt",F_BOLD,WHITE);pop_button(DM_X,T("Retry"),content_focus,ACCENT);return;}
 y=dm_text(DM_Y+18,dm_name_is,F_HEAD,WHITE,2);
 if(dm==DM_ASK){int fits=dm_fits();
  snprintf(v,sizeof(v),"%s%s%s",dg.publisher,dg.publisher[0]&&dg.display[0]?" · ":"",dg.display);text(DM_X,y,DM_W,v,F_BODY,MUTED);
  fmt_space(a,sizeof(a),dm_need());dm_row(y+44,T("Size"),a,WHITE);fmt_space(b,sizeof(b),space_free);dm_row(y+78,T("Free space"),b,fits?GREEN:RED);
  box(BOX_FILL,DM_X,y+104,DM_W,1,0,0,C(52,68,92),255);
  if(!fits)dm_text(y+130,T("It does not fit on the SD card. Free some space first."),F_TEXT,RED,2);
  else if(dg.left_out)dm_text(y+130,T("Without its installed update: to include it, open hbmenu over this same game."),F_TEXT,MUTED,2);
  else dm_text(y+130,dm_have?T("You already have it: the file is replaced when the new one is whole."):dg.joined?T("Its installed update goes in too. Only for your own use."):T("From your own cartridge and only for your own use."),F_TEXT,MUTED,2);
  if(fits)pop_button(DM_X,T("Dump"),content_focus,ACCENT);
  return;}
 if(dm==DM_RUN){
  int part=dm_total?(int)(dm_done*100/dm_total):0;if(part>100)part=100;
  if(dm_at<dm_nfile){const DmFile *f=&dm_file[dm_order[dm_at]];size_t n=f->len<sizeof(v)-1?f->len:sizeof(v)-1;memcpy(v,dm_pool+f->name,n);v[n]=0;text(DM_X,y,DM_W,v,F_TEXT,MUTED);}
  draw_bar(DM_X,y+34,DM_W,10,part/100.,ACCENT);
  snprintf(v,sizeof(v),"%d %%",part);text(DM_X,y+74,100,v,F_BOLD,WHITE);
  fmt_space(a,sizeof(a),dm_done);fmt_space(b,sizeof(b),dm_total);snprintf(v,sizeof(v),T("%s of %s"),a,b);text_right(RIGHT,y+74,400,v,F_BODY,MUTED);
  double secs=now()-dm_since;if(secs>2&&dm_done){double left=(double)(dm_total-dm_done)*secs/(double)dm_done;
   if(left>=90)snprintf(v,sizeof(v),T("%d min left"),(int)(left/60+.5));else snprintf(v,sizeof(v),T("%d s left"),(int)left+1);text_right(RIGHT,y+108,300,v,F_TEXT,MUTED);
   snprintf(v,sizeof(v),"%.1f MB/s",(double)dm_done/secs/1e6);text(DM_X,y+108,250,v,F_TEXT,MUTED);}
  text(DM_X,y+148,DM_W,T("Don't take out the cartridge or the SD card."),F_BOLD,ACCENT);
  pop_button(DM_X,T("Cancel"),1,ACCENT);return;}
 y=dm_text(y+6,T("The game is dumped"),F_BOLD,GREEN,1);
 dm_text(y+6,T("It is in your list of Switch 2 games, ready to play without the cartridge."),F_BODY,MUTED,3);
 pop_button(DM_X,T("See it in Switch 2"),content_focus,ACCENT);}
/* a touch on the page: on its button only */
static __attribute__((unused)) uint64_t dm_touch(int x,int y){
 if(x<DM_X||x>=DM_X+224||y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 return dm==DM_RUN?HidNpadButton_B:HidNpadButton_A;}
