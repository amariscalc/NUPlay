#include "aurora_version.h"
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <inttypes.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <dirent.h>
#include <zstd.h>
#ifdef HOST_TEST
#include <openssl/sha.h>
#define ROOT "."
typedef SHA256_CTX Hash;
static void start(Hash *h){SHA256_Init(h);}
static void update(Hash *h,const void *p,size_t n){SHA256_Update(h,p,n);}
static void finish(Hash *h,unsigned char *o){SHA256_Final(o,h);}
#else
#include <switch.h>
#include "closing.h"
#define ROOT "sdmc:/switch/NUPlay"
typedef Sha256Context Hash;
static void start(Hash *h){sha256ContextCreate(h);}
static void update(Hash *h,const void *p,size_t n){sha256ContextUpdate(h,p,n);}
static void finish(Hash *h,unsigned char *o){sha256ContextGetHash(h,o);}
#endif
static FILE *logfile;
#ifndef HOST_TEST
static PadState app_pad;
static int touch_down;
static int touch_press(int *x,int *y);
static void input_log(const char *kind,uint64_t k,int x,int y);
#endif
static int cancelled;
#ifndef HOST_TEST
static void ui_tick(void);
static void ui_row(unsigned depth,int dir,const char *name,size_t len,uint64_t bytes,unsigned codec,uint64_t ordinal);
static void ui_summary(uint64_t size,unsigned pk,uint64_t nd,uint64_t nf);
static void ui_packages(unsigned b,unsigned u,unsigned d,unsigned o);
static void ui_file(uint64_t i,uint64_t count);
static void ui_bytes(uint64_t done,uint64_t total);
#endif
static int poll_cancel(void){
#ifndef HOST_TEST
 if(!app_running()){cancelled=1;return 1;}
 ui_tick();
 padUpdate(&app_pad);
 uint64_t keys=padGetButtonsDown(&app_pad);
 int x,y;
 int tapped=touch_press(&x,&y);
 if(keys&(HidNpadButton_B|HidNpadButton_Plus)||
    (tapped&&y>=664&&y<698&&x>=768)){
  cancelled=1;
  return 1;
 }
#endif
 return 0;
}
static void report(const char *fmt,...){va_list a;
#ifdef HOST_TEST
va_start(a,fmt);vprintf(fmt,a);va_end(a);
#endif
if(logfile){va_start(a,fmt);vfprintf(logfile,fmt,a);va_end(a);fflush(logfile);}}
static double now(void){struct timespec t;if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;return t.tv_sec+t.tv_nsec/1e9;}
#define CHUNK (128u*1024u)
#define TOC_CAP (64u*1024u*1024u)  /* (8 MB was too little for a NUP with very many small files) */
#define DATA_CAP UINT64_C(68719476736)
#define MAX_WINDOW_LOG 27
static uint32_t le32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static uint64_t le64(const uint8_t *p){return le32(p)|((uint64_t)le32(p+4)<<32);}
static int within(uint64_t off,uint64_t n,uint64_t size){return off<=size&&n<=size-off;}
typedef struct {const uint8_t *dirs,*files,*children,*pool; uint64_t nd,nf,nc,np; uint8_t *seen;} Tree;
static int valid_name(const Tree *t,const uint8_t *r){uint32_t o=le32(r),n=le32(r+4);if(!n||n>255||!within(o,n,t->np))return 0;if((n==1&&t->pool[o]=='.')||(n==2&&t->pool[o]=='.'&&t->pool[o+1]=='.'))return 0;for(uint32_t i=0;i<n;i++){unsigned ch=t->pool[o+i];if(ch<32||ch==127||ch=='/'||ch=='\\')return 0;}return 1;}
#include "lang.h"
#include "artwork.h"
#include "mtp/mtp.h"
#include "mtp/usb.h"
static const uint8_t *node(const Tree *t,uint32_t id){return id<t->nd?t->dirs+(uint64_t)id*24:t->files+((uint64_t)id-t->nd)*80;}
static int walk(Tree *t,uint32_t id,unsigned depth){
 if(depth>32||id>=t->nd+t->nf||t->seen[id])return 0;
 t->seen[id]=1;const uint8_t *r=node(t,id);
 if(depth==0&&id<t->nd&&le32(r+4)==0){if(!within(le32(r),0,t->np))return 0;}else if(!valid_name(t,r))return 0;
#ifndef HOST_TEST
 ui_row(depth,id<t->nd,(const char*)t->pool+le32(r),le32(r+4),id<t->nd?0:le64(r+8),id<t->nd?0:r[64],id<t->nd?UINT64_MAX:id-t->nd);
#endif
 report("%*s%.*s%s\n",(int)(depth*2),"",(int)le32(r+4),(const char*)t->pool+le32(r),id<t->nd?"/":"");
 if(id>=t->nd)return 1;
 uint32_t first=le32(r+8),n=le32(r+12);if(!within(first,n,t->nc))return 0;
 for(uint32_t i=0;i<n;i++)if(!walk(t,le32(t->children+((uint64_t)first+i)*4),depth+1))return 0;
 return 1;
}
/* A read-only archive integrity checker. Decoded bytes are only hashed. */
static int payload(FILE *f,const uint8_t *r,uint8_t *in,uint8_t *out){
 uint64_t size=le64(r+8),pos=le64(r+16),left=le64(r+24),stored=left,total=0;
 uint8_t digest[32];Hash h;start(&h);double t=now(),last=t;int rc=0;
 ZSTD_DCtx *d=NULL;int ended=0,first=1;
 if(left&&fseeko(f,(off_t)pos,SEEK_SET))return -1;
 if(r[64]){d=ZSTD_createDCtx();if(!d)return -1;if(ZSTD_isError(ZSTD_DCtx_setParameter(d,ZSTD_d_windowLogMax,MAX_WINDOW_LOG))){rc=-1;goto done;}}
while(left){
  if(poll_cancel()){rc=-2;goto done;}
  double tm=now();
  if(tm-last>=0.1){
#ifndef HOST_TEST
   ui_tick();
#endif
   last=tm;
  } 
  size_t n=left>CHUNK?CHUNK:(size_t)left;if(fread(in,1,n,f)!=n){rc=-1;goto done;}left-=n;
#ifndef HOST_TEST
  ui_bytes(stored-left,stored);
#endif
  if(!d){update(&h,in,n);total+=n;continue;}
  if(first){first=0;if(ZSTD_getFrameContentSize(in,n)!=size)goto done;}
  if(ended)goto done;
  ZSTD_inBuffer ib={in,n,0};
  for(;;){ZSTD_outBuffer ob={out,CHUNK,0};size_t before=ib.pos;
   size_t z=ZSTD_decompressStream(d,&ob,&ib);
   if(ZSTD_isError(z)){report("  ZSTD: %s\n",ZSTD_getErrorName(z));goto done;}
   if(total>size||ob.pos>size-total)goto done;
   if(poll_cancel()){rc=-2;goto done;}
   update(&h,out,ob.pos);total+=ob.pos;
   if(!z){if(ib.pos!=ib.size||left)goto done;ended=1;break;}
   if(ib.pos==ib.size&&ob.pos<CHUNK)break;
   if(ib.pos==before&&!ob.pos)goto done;
  }
 }
 if((d&&!ended)||total!=size)goto done;
 finish(&h,digest);if(memcmp(digest,r+32,32))goto done;
 rc=1;double dt=now()-t;report("  %s SHA256 PASS; stored=%" PRIu64 "; decoded=%" PRIu64 "\n",d?"ZSTD":"RAW",stored,total);
 if(dt>0&&total>=1048576)report("  %.3f s; %.2f MiB/s\n",dt,total/(1048576.0*dt));
 done:ZSTD_freeDCtx(d);return rc;
}
/* Read-only module audit: ordinary data buffers, no executable mapping. */
#define MODULE_CAP (128u*1024u*1024u)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#include "zbic.h"
#pragma GCC diagnostic pop
#include "symbols.h"
#include "relink_plan.h"
#include "homebrew.h"
#include "port.h"
#include "games.h"
#include "ftp.h"
#include "emus_hybrid.h"
#include "emu_icons.h"
/* v0.29: the games are the NUPs of /switch/GAMES; the one NUP loader and each game's own folder are in its hidden .nx2 folder. */
#define GAMES_SD "/switch/GAMES"
#define GAMES_DIR SD_PREFIX GAMES_SD
#define LOADER_DIR GAMES_DIR "/.nx2"
#define LOADER_NRO LOADER_DIR "/nx2-game.nro"  /* (nx2-flow's game loader, Olmectron, MIT: built with NUPlay's folders) */
extern int own_relink_selftest(void);
extern int own_runtime_selftest(void);
typedef struct {unsigned dirs,files,modules,passed,failed,partial,other;} AuditStats;
static AuditStats audit;
static int name_eq(const Tree *t,const uint8_t *r,const char *s){size_t n=strlen(s);return le32(r+4)==n&&!memcmp(t->pool+le32(r),s,n);}
static int lz4_len(const uint8_t *src,size_t n,size_t *i,size_t *v){
 if(*v!=15)return 1;
 unsigned b;do{if(*i>=n)return 0;b=src[(*i)++];if(*v>SIZE_MAX-b)return 0;*v+=b;}while(b==255);return 1;
}
static int lz4_checked(const uint8_t *src,size_t n,uint8_t *dst,size_t cap){
 size_t i=0,o=0;
 while(i<n){unsigned token=src[i++];size_t lit=token>>4,match=token&15;
  if(!lz4_len(src,n,&i,&lit)||lit>n-i||lit>cap-o)return 0;
  memcpy(dst+o,src+i,lit);i+=lit;o+=lit;
  if(i==n)return o==cap;
  if(n-i<2)return 0;
  size_t off=(size_t)src[i]|((size_t)src[i+1]<<8);i+=2;
  if(!off||off>o||!lz4_len(src,n,&i,&match)||match>SIZE_MAX-4)return 0;
  match+=4;if(match>cap-o)return 0;
  for(size_t k=0;k<match;k++)dst[o+k]=dst[o+k-off];
  o+=match;
 }
 return n==0&&cap==0;
}
/* Return 1 verified, 0 invalid, -1 unsupported/limit, -2 cancelled. */
static int module_blob(FILE *f,const uint8_t *r,uint8_t **result,size_t *size_out){
 uint64_t size=le64(r+8),stored=le64(r+24),pos=le64(r+16);unsigned codec=r[64];
 uint8_t *buf=NULL,*in=NULL,digest[32];ZSTD_DCtx *d=NULL;int rc=0;Hash h;*result=NULL;*size_out=0;
 if(size>MODULE_CAP||stored>MODULE_CAP)return -1;
 buf=malloc(size?(size_t)size:1);if(!buf)return -1;
 if(stored&&fseeko(f,(off_t)pos,SEEK_SET))goto end;
 if(!codec){size_t o=0;while(o<size){if(poll_cancel()){rc=-2;goto end;}size_t n=size-o>CHUNK?CHUNK:(size_t)size-o;if(fread(buf+o,1,n,f)!=n)goto end;o+=n;}}
 else {d=ZSTD_createDCtx();in=malloc(CHUNK);if(!d||!in){rc=-1;goto end;}
  if(ZSTD_isError(ZSTD_DCtx_setParameter(d,ZSTD_d_windowLogMax,MAX_WINDOW_LOG)))goto end;
  ZSTD_outBuffer ob={buf,(size_t)size,0};int ended=0,first=1;
  while(stored){if(poll_cancel()){rc=-2;goto end;}size_t n=stored>CHUNK?CHUNK:(size_t)stored;if(fread(in,1,n,f)!=n)goto end;stored-=n;
   if(first){first=0;if(ZSTD_getFrameContentSize(in,n)!=size)goto end;}ZSTD_inBuffer ib={in,n,0};
   while(ib.pos<ib.size){size_t a=ib.pos,b=ob.pos;size_t z=ZSTD_decompressStream(d,&ob,&ib);if(ZSTD_isError(z))goto end;
    if(!z){if(ib.pos!=ib.size||stored)goto end;ended=1;break;}if(ib.pos==a&&ob.pos==b)goto end;}
  }if(!ended||ob.pos!=size)goto end;
 }
 start(&h);update(&h,buf,(size_t)size);finish(&h,digest);if(memcmp(digest,r+32,32))goto end;
 *result=buf;*size_out=(size_t)size;buf=NULL;rc=1;
 end:free(buf);free(in);ZSTD_freeDCtx(d);return rc;
}
static int audit_segments(const uint8_t *p,size_t n,const char *mname,size_t mlen){
 if(n<256)return 0;
 unsigned flags=le32(p+12);uint64_t off[3],stored[3],decoded[3];int partial=0,failed=0;
 static const char *names[]={"text","rodata","data"};
 report("NSO flags %08X; BSS %u; dynsym header bytes %u\n",flags,le32(p+60),le32(p+156));
 for(unsigned i=0;i<3;i++){
  off[i]=le32(p+16+16*i);decoded[i]=le32(p+24+16*i);stored[i]=le32(p+96+4*i);
  if((stored[i]==0)!=(decoded[i]==0)||(stored[i]&&(off[i]<256||!within(off[i],stored[i],n)))||(!((flags>>i)&1)&&stored[i]!=decoded[i])){report("  %s bounds INVALID\n",names[i]);return 0;}
 }
 for(unsigned i=0;i<3;i++)for(unsigned j=i+1;j<3;j++)if(stored[i]&&stored[j]&&off[i]<off[j]+stored[j]&&off[j]<off[i]+stored[i]){report("  overlapping segment ranges\n");return 0;}
 const uint8_t *parts[3]={NULL,NULL,NULL};uint8_t *keep[3]={NULL,NULL,NULL};
 for(unsigned i=0;i<3;i++){
  if(poll_cancel()){for(unsigned j=0;j<3;j++)free(keep[j]);return -2;}
  const uint8_t *part=stored[i]?p+off[i]:p;uint8_t *owned=NULL,digest[32];Hash h;const char *packing="RAW";
  if(decoded[i]>MODULE_CAP){report("  %s size limit: UNCHECKED\n",names[i]);partial=1;continue;}
  if((flags>>i)&1){
   int is_zbic=(flags&0x80)&&stored[i]>=4&&!memcmp(part,"ZBIC",4);
   packing=is_zbic?"ZBIC":"LZ4";owned=malloc(decoded[i]?(size_t)decoded[i]:1);if(!owned){partial=1;report("  %s allocation failed: UNCHECKED\n",names[i]);continue;}
   int decode=is_zbic?zbic_decode(part,(size_t)stored[i],owned,(size_t)decoded[i]):lz4_checked(part,(size_t)stored[i],owned,(size_t)decoded[i]);
   if(decode!=1){free(owned);if(decode<0||is_zbic){partial=1;report("  %s %s: UNCHECKED (decoder rejected or limit)\n",names[i],packing);}else{failed=1;report("  %s LZ4 decode FAIL\n",names[i]);}continue;}part=owned;
  }
  start(&h);update(&h,part,(size_t)decoded[i]);finish(&h,digest);
  int has_hash=(flags>>(i+3))&1,match=has_hash&&!memcmp(digest,p+160+i*32,32);
  report("  %s %s decoded=%" PRIu64 " SHA256 %s\n",names[i],packing,decoded[i],has_hash?(match?"PASS":"FAIL"):"NOT PROVIDED");
  if(!has_hash)partial=1;else if(!match)failed=1;
  if(match){parts[i]=part;keep[i]=owned;}else free(owned);
 }
 if(!failed&&!partial){symbol_summary(p,parts,decoded);rp_analyze(mname,mlen,p,parts,decoded);}
 for(unsigned j=0;j<3;j++)free(keep[j]);
 return failed?0:partial?-1:1;
}
static int audit_exefs(FILE *f,const Tree *t){
 memset(&audit,0,sizeof(audit));
 int own=own_relink_selftest();report("Own static link (separate authored objects): %s\n",own?"PASS":"FAIL");
 int zb=zbic_selftest();report("ZBIC synthetic self-test (raw/RLE/compressed literals/table/truncation): %s\n",zb?"PASS":"FAIL");
 int rt=own_runtime_selftest();report("Own runtime ABI/lifecycle/bounds/isolation: %s (1024 comparisons, negative paths)\n",rt?"PASS":"FAIL");
 if(!own||!zb||!rt)return 0;
 for(uint64_t di=0;di<t->nd;di++){
  const uint8_t *dir=t->dirs+di*24;if(!name_eq(t,dir,"exefs"))continue;
  audit.dirs++;uint32_t first=le32(dir+8),count=le32(dir+12);int rtld=0;memset(&rp_set,0,sizeof(rp_set));
  report("ExeFS directory #%" PRIu64 ": %u children\n",di,count);
  for(uint32_t j=0;j<count;j++){
   uint32_t id=le32(t->children+((uint64_t)first+j)*4);if(id<t->nd)continue;
   if(poll_cancel())return -2;
   const uint8_t *r=node(t,id);audit.files++;rtld|=name_eq(t,r,"rtld");
   report("File: %.*s\n",(int)le32(r+4),(const char*)t->pool+le32(r));
   uint8_t *buf=NULL;size_t size=0;int rc=module_blob(f,r,&buf,&size);
   if(rc==-2)return -2;
   if(rc!=1){report("  NUP SHA256 %s\n",rc==0?"FAIL":"UNCHECKED (limit or memory)");if(rc==0)audit.failed++;else audit.partial++;continue;}
   report("  NUP SHA256 PASS\n");
   if(size<4||memcmp(buf,"NSO0",4)){audit.other++;report("  Not NSO; payload verified\n");free(buf);continue;}
   audit.modules++;rc=audit_segments(buf,size,(const char*)t->pool+le32(r),le32(r+4));free(buf);if(rc==-2)return -2;
   if(rc==1)audit.passed++;else if(rc==0)audit.failed++;else audit.partial++;
  }
  report("rtld in this ExeFS: %s (the NUP loader does not use rtld; it replaces it)\n",rtld?"present":T("not found"));rp_report();
 }
 report("Module audit: ExeFS=%u files=%u NSO=%u PASS=%u FAIL=%u UNCHECKED=%u other=%u\n",audit.dirs,audit.files,audit.modules,audit.passed,audit.failed,audit.partial,audit.other);
 report("Module integrity summary: %s (not a signature or execution check)\n",audit.failed?"FAIL":(!audit.dirs||!audit.modules||audit.partial)?"INCOMPLETE":"PASS");
 return 1;
}

static int inspect(const char *path,int deep){
 cancelled=0;memset(&audit,0,sizeof(audit));
 FILE *f=fopen(path,"rb");uint8_t h[128],digest[32],*toc=NULL,*in=NULL,*out=NULL;Tree t={0};Hash hash;
 int rc=0;const char *why="header";
 if(!f){report("Open failed (%d): %s\n",errno,path);return -1;}
 if(fseeko(f,0,SEEK_END)){rc=-1;goto done;}off_t end=ftello(f);if(end<0){rc=-1;goto done;}
 if(end<128)goto done;
 if(fseeko(f,0,SEEK_SET)||fread(h,1,128,f)!=128){rc=-1;goto done;}
 if(memcmp(h,"NUP\1",4)||le32(h+4)!=0x00010080u||le32(h+76))goto done;
 uint64_t off=le64(h+8),n=le64(h+16),blob=le64(h+56),len=le64(h+64);uint32_t pk=le32(h+72);
 report("Archive size: %" PRIu64 " bytes\n",(uint64_t)end);
 why="superblock bounds";if(len!=(uint64_t)end||off!=128||!pk||n<48||n>TOC_CAP||!within(off,n,len)||blob<off+n||blob>len||(blob&15))goto done;
 toc=malloc((size_t)n);if(!toc||fseeko(f,(off_t)off,SEEK_SET)||fread(toc,1,(size_t)n,f)!=n){rc=-1;goto done;}
 start(&hash);update(&hash,toc,(size_t)n);finish(&hash,digest);why="TOC hash";if(memcmp(digest,h+24,32))goto done;report("TOC SHA256: PASS\n");
 why="TOC layout";if(memcmp(toc,"TOC\1",4)||le32(toc+4)!=pk)goto done;
 t.nd=le64(toc+8);t.nf=le64(toc+16);uint64_t pool=le64(toc+24);t.np=le64(toc+32);uint64_t p=48;
 if(pk>(n-p)/64)goto done;
 p+=(uint64_t)pk*64;if(!t.nd||t.nd>(n-p)/24)goto done;
 t.dirs=toc+p;p+=t.nd*24;if(t.nf>(n-p)/80)goto done;
 t.files=toc+p;p+=t.nf*80;if(pool<p||!within(pool,t.np,n)||(pool-p)%4)goto done;
 t.children=toc+p;t.nc=(pool-p)/4;t.pool=toc+pool;
 t.seen=calloc((size_t)(t.nd+t.nf),1);in=malloc(CHUNK);out=malloc(CHUNK);if(!t.seen||!in||!out){rc=-1;goto done;}
 report("Packages: %u; directories: %" PRIu64 "; files: %" PRIu64 "\n",pk,t.nd,t.nf);
 unsigned base_count=0,update_count=0,dlc_count=0,other_count=0;
 for(uint32_t i=0;i<pk;i++){
  const uint8_t *q=toc+48+(uint64_t)i*64;unsigned kind=q[24];
  const char *kindname=kind==0?"base":kind==1?"update":kind==2?"DLC":"unknown";
  base_count+=kind==0;update_count+=kind==1;dlc_count+=kind==2;other_count+=kind>2;
  report("Package %u: %s | title %016" PRIX64 " | version %u\n",i+1,kindname,le64(q),le32(q+20));
 }
 report("Package inventory: base=%u update=%u DLC=%u other=%u (no merge performed)\n",base_count,update_count,dlc_count,other_count);
#ifndef HOST_TEST
 ui_packages(base_count,update_count,dlc_count,other_count);
#endif
#ifndef HOST_TEST
 ui_summary(len,pk,t.nd,t.nf);
#endif
 why="invalid directory tree";
 for(uint32_t i=0;i<pk;i++){uint32_t root=le32(toc+48+(uint64_t)i*64+8);if(root>=t.nd||!walk(&t,root,0))goto done;}
 for(uint64_t i=0;i<t.nd+t.nf;i++)if(!t.seen[i])goto done;
 for(uint64_t i=0;i<t.nf;i++){
  if(poll_cancel()){rc=-2;goto done;}
  const uint8_t *r=t.files+i*80;uint64_t size=le64(r+8),pos=le64(r+16),count=le64(r+24);unsigned codec=r[64];
  why="file bounds";if(codec>1||r[65]||size>DATA_CAP||(size==0?(pos||count||codec):(pos<blob||(pos&15)||!within(pos,count,len)||!count))||(!codec&&count!=size))goto done;
  report("File %" PRIu64 "/%" PRIu64 ": %.*s [%s; %" PRIu64 " bytes]\n",i+1,t.nf,(int)le32(r+4),(const char*)t.pool+le32(r),codec?"ZSTD":"RAW",size);
  if(deep!=1)continue;
#ifndef HOST_TEST
  ui_file(i+1,t.nf);
#endif
#ifndef HOST_TEST
  ui_tick();
#endif
  why="payload or SHA256";int pr=payload(f,r,in,out);if(pr!=1){rc=pr;goto done;}
 }
 if(deep==2){rc=audit_exefs(f,&t);if(rc!=1)goto done;}
 rc=1;
 done:if(rc==-2)report("Cancelled by user\n");else if(rc!=1)report("%s: %s\n",rc<0?"IO/SETUP ERROR":"Rejected",why);else report("%s: PASS\n",deep==1?"Full verification":"Index and file bounds");free(t.seen);free(in);free(out);free(toc);fclose(f);return rc;
}
/* Bounded, read-only format identification. Never maps or executes content. */
#define DETAIL_CAP (512u*1024u)
#define DETAIL_INPUT_CAP (4u*1024u*1024u)
typedef struct {char line[5][160];} DetailInfo;
static int read_prefix(const char *path,uint64_t ordinal,uint8_t *out,size_t *got,uint64_t *original){
 FILE *f=fopen(path,"rb");uint8_t h[128],digest[32],*toc=NULL,*in=NULL;ZSTD_DCtx *d=NULL;int ok=0;Hash hash;*got=0;*original=0;
 if(!f)return 0;
 if(fseeko(f,0,SEEK_END))goto end;
 off_t end=ftello(f);if(end<128||fseeko(f,0,SEEK_SET)||fread(h,1,128,f)!=128)goto end;
 if(memcmp(h,"NUP\1",4)||le32(h+4)!=0x00010080u||le32(h+76))goto end;
 uint64_t n=le64(h+16),blob=le64(h+56),len=le64(h+64);uint32_t pk=le32(h+72);
 if(len!=(uint64_t)end||le64(h+8)!=128||!pk||n<48||n>TOC_CAP||!within(128,n,len)||blob<128+n||blob>len||(blob&15))goto end;
 toc=malloc((size_t)n);if(!toc||fread(toc,1,(size_t)n,f)!=n)goto end;
 start(&hash);update(&hash,toc,(size_t)n);finish(&hash,digest);if(memcmp(digest,h+24,32)||memcmp(toc,"TOC\1",4)||le32(toc+4)!=pk)goto end;
 uint64_t nd=le64(toc+8),nf=le64(toc+16),p=48;
 if(pk>(n-p)/64)goto end;
 p+=(uint64_t)pk*64;if(nd>(n-p)/24)goto end;p+=nd*24;
 if(nf>(n-p)/80||ordinal>=nf)goto end;
 const uint8_t *r=toc+p+ordinal*80;
 uint64_t size=le64(r+8),pos=le64(r+16),stored=le64(r+24);unsigned codec=r[64];
 if(codec>1||r[65]||!size||size>DATA_CAP||!stored||pos<blob||(pos&15)||!within(pos,stored,len)||(!codec&&stored!=size))goto end;
 *original=size;size_t target=size<DETAIL_CAP?(size_t)size:DETAIL_CAP;
 if(fseeko(f,(off_t)pos,SEEK_SET))goto end;
 if(!codec){*got=fread(out,1,target,f);ok=*got==target;goto end;}
 d=ZSTD_createDCtx();in=malloc(CHUNK);if(!d||!in||ZSTD_isError(ZSTD_DCtx_setParameter(d,ZSTD_d_windowLogMax,MAX_WINDOW_LOG)))goto end;
 size_t budget=DETAIL_INPUT_CAP;ZSTD_outBuffer ob={out,target,0};
 while(stored&&budget&&ob.pos<target){size_t k=stored<CHUNK?(size_t)stored:CHUNK;if(k>budget)k=budget;if(fread(in,1,k,f)!=k)goto end;budget-=k;stored-=k;ZSTD_inBuffer ib={in,k,0};
  while(ib.pos<ib.size&&ob.pos<target){size_t a=ib.pos,b=ob.pos;size_t z=ZSTD_decompressStream(d,&ob,&ib);if(ZSTD_isError(z)||(!z&&ob.pos<target)||(a==ib.pos&&b==ob.pos))goto end;}
 }
 *got=ob.pos;ok=*got==target;
 end:free(toc);free(in);ZSTD_freeDCtx(d);fclose(f);return ok;
}
static int ebml_vint(const uint8_t *p,size_t n,int id,uint64_t *v,size_t *used,int *unknown){
 if(!n||!p[0])return 0;
 unsigned k=1,mask=128;while(!(p[0]&mask)){mask>>=1;k++;}if(k>n||k>(id?4u:8u))return 0;
 uint64_t x=id?p[0]:p[0]&(mask-1);for(unsigned i=1;i<k;i++)x=(x<<8)|p[i];*v=x;*used=k;*unknown=!id&&x==((UINT64_C(1)<<(7*k))-1);return 1;
}
typedef struct {char doc[24],video[40],audio[40];uint64_t w,h,scale;double duration;} MediaInfo;
static uint64_t beuint(const uint8_t *p,size_t n){uint64_t v=0;for(size_t i=0;i<n;i++)v=(v<<8)|p[i];return v;}
static double befloat(const uint8_t *p,size_t n){if(n==4){uint32_t u=(uint32_t)beuint(p,n);float f;memcpy(&f,&u,4);return f;}if(n==8){uint64_t u=beuint(p,n);double f;memcpy(&f,&u,8);return f;}return 0;}
static void printable_copy(char *dst,size_t cap,const uint8_t *p,size_t n){if(n>=cap)n=cap-1;for(size_t i=0;i<n;i++)dst[i]=p[i]>=32&&p[i]<127?(char)p[i]:'?';dst[n]=0;}
static void ebml_scan(const uint8_t *p,size_t n,unsigned depth,MediaInfo *m){
 if(depth>6)return;
 size_t at=0;while(at<n){uint64_t id,z;size_t a,b;int u,unknown;
  if(!ebml_vint(p+at,n-at,1,&id,&a,&u))break;
  at+=a;if(!ebml_vint(p+at,n-at,0,&z,&b,&unknown))break;at+=b;
  size_t left=n-at,k=unknown||z>left?left:(size_t)z;const uint8_t *q=p+at;int whole=!unknown&&z<=left;
  if(id==0x1f43b675)break; /* Cluster: media frames are not parsed. */
  if(id==0x1a45dfa3||id==0x18538067||id==0x1549a966||id==0x1654ae6b||id==0xae||id==0xe0||id==0xe1)ebml_scan(q,k,depth+1,m);
  else if(whole){if(id==0x4282)printable_copy(m->doc,sizeof(m->doc),q,k);
   if(id==0x86&&k>=2){if(q[0]=='V'&&q[1]=='_'&&!m->video[0])printable_copy(m->video,sizeof(m->video),q,k);if(q[0]=='A'&&q[1]=='_'&&!m->audio[0])printable_copy(m->audio,sizeof(m->audio),q,k);}
   if(k&&k<=8){if(id==0xb0&&!m->w)m->w=beuint(q,k);if(id==0xba&&!m->h)m->h=beuint(q,k);if(id==0x2ad7b1)m->scale=beuint(q,k);if(id==0x4489)m->duration=befloat(q,k);}}
  if(!whole)break;
  at+=k;
 }
}
static int file_details(const char *path,uint64_t ordinal,DetailInfo *info){
 memset(info,0,sizeof(*info));uint8_t *buf=malloc(DETAIL_CAP);size_t n=0;uint64_t size=0;
 if(!buf||!read_prefix(path,ordinal,buf,&n,&size)){snprintf(info->line[0],160,T("Header unavailable or unsupported"));free(buf);return 0;}
 if(n>=256&&!memcmp(buf,"NSO0",4)){
  uint32_t flags=le32(buf+12);unsigned valid=1;const char *packing[3];
  static const char *segname[]={"text","rodata","data"};
  uint64_t ends[3]={0},starts[3]={0};
  for(unsigned i=0;i<3;i++){
   const uint8_t *q=buf+16+16*i;uint64_t off=le32(q),decoded=le32(q+8),stored=le32(buf+96+4*i);
   int compressed=(flags>>i)&1;
   starts[i]=off;ends[i]=off+stored;
   if((decoded==0)!=(stored==0)||(stored&&(off<256||!within(off,stored,size)))||(!compressed&&stored!=decoded))valid=0;
   if(!compressed)packing[i]="RAW";
   else if(!(flags&0x80))packing[i]="LZ4";
   else if(stored>=4&&within(off,4,n))packing[i]=!memcmp(buf+off,"ZBIC",4)?"ZBIC":"LZ4?";
   else packing[i]="ZBIC/LZ4?";
   report("NSO %s: stored=%" PRIu64 " decoded=%" PRIu64 " packing=%s\n",segname[i],stored,decoded,packing[i]);
  }
  for(unsigned i=0;i<3;i++)for(unsigned j=i+1;j<3;j++)if(ends[i]>starts[i]&&ends[j]>starts[j]&&starts[i]<ends[j]&&starts[j]<ends[i])valid=0;
  snprintf(info->line[0],160,"NSO0 | flags %08X | ranges %s",flags,valid?"PASS":"INVALID");
  snprintf(info->line[1],160,"Packing: text %s / rodata %s / data %s",packing[0],packing[1],packing[2]);
  snprintf(info->line[2],160,"Data %u bytes / BSS %u bytes",le32(buf+56),le32(buf+60));
  snprintf(info->line[3],160,"Text %u / rodata %u | dynsym %u bytes",le32(buf+24),le32(buf+40),le32(buf+156));
  snprintf(info->line[4],160,T("Header only; no segment decompression or execution."));
  report("NSO build ID: ");for(unsigned i=0;i<32;i++)report("%02X",buf[64+i]);report("\nNSO ranges: %s\n",valid?"PASS":"INVALID");
 }else if(n>=4&&!memcmp(buf,"ZBIC",4)){
  strcpy(info->line[0],T("ZBIC signature detected"));
  snprintf(info->line[1],160,T("File size: %" PRIu64 " bytes"),size);
  strcpy(info->line[4],T("Identification only; decompression not implemented."));
 }else if(n>=4&&!memcmp(buf,"\x1a\x45\xdf\xa3",4)){
  MediaInfo m={0};m.scale=1000000;ebml_scan(buf,n,0,&m);
  snprintf(info->line[0],160,T("EBML container: %s"),m.doc[0]?m.doc:T("type not found"));
  snprintf(info->line[1],160,T("Video: %s | Audio: %s"),m.video[0]?m.video:T("not found"),m.audio[0]?m.audio:T("not found"));
  if(m.w&&m.h)snprintf(info->line[2],160,T("Video dimensions: %" PRIu64 " x %" PRIu64),m.w,m.h);else strcpy(info->line[2],T("Video dimensions unavailable in header prefix"));
  double seconds=m.duration*(double)m.scale/1e9;if(seconds>0&&seconds<1e12)snprintf(info->line[3],160,T("Declared duration: %.2f s"),seconds);else strcpy(info->line[3],T("Duration unavailable"));
  strcpy(info->line[4],T("Metadata only; see Media for supported playback."));
 }else{
  snprintf(info->line[0],160,"%s",n>=8&&!memcmp(buf,"\x89PNG\r\n\x1a\n",8)?T("PNG image"):n>=3&&buf[0]==255&&buf[1]==216&&buf[2]==255?T("JPEG image"):n>=12&&!memcmp(buf,"RIFF",4)&&!memcmp(buf+8,"WAVE",4)?T("WAV audio"):T("Unknown or unsupported format"));
  snprintf(info->line[1],160,T("File size: %" PRIu64 " bytes"),size);strcpy(info->line[4],T("Header only; run Verify for complete SHA-256."));
 }
 free(buf);return 1;
}

#if defined(HOST_TEST) && !defined(UI_PREVIEW)
static int run(void){report(AURORA_NAME " inspector v" AURORA_VERSION "\nZSTD %s; offset=%zu; buffers=256 KiB\n",ZSTD_versionString(),sizeof(off_t));
 const char *names[]={"sample.nup","bad-toc.nup","bad-payload.nup","truncated.nup","bad-tree.nup","bad-zstd.nup"};int ok=1;
 for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++){char path[256];snprintf(path,sizeof(path),"%s/%s",ROOT,names[i]);report("\n%s\n",names[i]);int r=inspect(path,1);if(r!=(i==0?1:0))ok=0;}
 report("\nSparse archive beyond 4 GiB\n");if(inspect(ROOT "/large.nup",1)!=1)ok=0;
 report("\nSelf-test: %s\n",ok?"PASS":"FAIL");return !ok;}
int main(int argc,char **argv){if(argc==3&&!strcmp(argv[1],"--game-info")){GameInfo g;int ok=game_info(argv[2],&g);printf("game=%d program=%d kind=%u version=%u title=%s home=%s modules=%u modmb=%" PRIu64 " why=%s\n",ok,g.program,g.kind,g.version,g.title_hex,g.home_hex,g.modules,g.modmb,g.why);return !ok;}if(argc==6&&!strcmp(argv[1],"--game-launch")){games_conf=getenv("NUPLAY_CONF");GameInfo g;int ok=game_info(argv[2],&g);char home[700],a[1200];snprintf(home,sizeof(home),"%s/%s",argv[3],g.home_hex);mkdir(home,0777);GameCfg c;int w=game_cfg(home,g.home_hex,&c,1);uint64_t old=game_old_files(home,1);int fits=game_args(a,sizeof(a),argv[4],argv[2],argv[5],c.room);printf("game=%d home=%s cfg=%d mine=%s known=%s old=%" PRIu64 "\nargs=%s\n",ok,g.home_hex,w,c.mine,c.known,old,a);return ok&&w&&fits?0:1;}if(argc==3&&!strcmp(argv[1],"--port-slug")){char o[PORT_NAME_CAP];port_slug(argv[2],o,sizeof(o));puts(o);return 0;}if(argc==4&&!strcmp(argv[1],"--port-status")){PortStatus p;port_status(argv[3],argv[2],&p);printf("slug=%s nro=%d romfs=%d parts=%u bytes=%" PRIu64 " crash=%d log=%d\n",p.slug,p.nro_ok,p.romfs_ok,p.romfs_parts,p.romfs_bytes,p.crash,p.log);return 0;}if(argc==3&&!strcmp(argv[1],"--port-tail")){PortTail t;if(!port_tail(argv[2],&t))return 1;printf("size=%" PRIu64 " lines=%d\n",t.size,t.count);for(int i=0;i<t.count;i++)printf("|%s\n",t.line[i]);return 0;}if(argc==4&&!strcmp(argv[1],"--details")){DetailInfo d;char *end;errno=0;uint64_t i=strtoull(argv[3],&end,10);if(errno||*end||end==argv[3]||argv[3][0]=='-')return 1;int ok=file_details(argv[2],i,&d);for(int j=0;j<5;j++)puts(d.line[j]);return !ok;}if(argc==3&&!strcmp(argv[1],"--artwork")){Artwork *a=calloc(1,sizeof(*a));if(!a)return 1;int ok=artwork_read(argv[2],a);printf("Metadata: %s; artwork: %s; title=%s; display=%s; publisher=%s; id=%016" PRIx64 "; languages=%x\n",ok?"PASS":"FAIL",a->art?"PASS":"NONE",a->title,a->display,a->publisher,a->id,a->langs);int art=a->art;free(a);return ok&&art?0:1;}if(argc==3){int mode=!strcmp(argv[1],"--modules")?2:!strcmp(argv[1],"--verify")?1:0;int r=inspect(argv[2],mode);return r==1&&(! (mode==2) || (audit.dirs && !audit.failed && !audit.partial))?0:1;}return run();}

#else

#define ARCHIVES GAMES_DIR
#define MAX_ARCHIVES 128
static char files[MAX_ARCHIVES][256];
#include <strings.h>
static int archive_cmp(const void *a,const void *b){int r=strcasecmp((const char*)a,(const char*)b);return r?r:strcmp((const char*)a,(const char*)b);}
static int scan(void){
 int n=0;DIR *d=opendir(ARCHIVES);if(!d)return -1;
 struct dirent *e;
 while(n<MAX_ARCHIVES&&(e=readdir(d))){
  size_t l=strlen(e->d_name);if(l<5||l>=sizeof(files[0]))continue;
  const char *s=e->d_name+l-4;
  if(s[0]!='.'||(s[1]!='n'&&s[1]!='N')||(s[2]!='u'&&s[2]!='U')||(s[3]!='p'&&s[3]!='P'))continue;
  int valid=1;for(size_t j=0;j<l;j++){unsigned char c=(unsigned char)e->d_name[j];if(c<32||c==127||c=='/'||c=='\\')valid=0;}
  if(!valid)continue;
  char path[512];int k=snprintf(path,sizeof(path),"%s/%s",ARCHIVES,e->d_name);struct stat st;
  if(k<0||(size_t)k>=sizeof(path)||stat(path,&st)||!S_ISREG(st.st_mode))continue;
  memcpy(files[n++],e->d_name,l+1);
 }
 closedir(d);qsort(files,(size_t)n,sizeof(files[0]),archive_cmp);return n;
}
/* Read-only archive dashboard. No code loading, no system redirection. */
#include "font.h"
#include <strings.h>
#include <math.h>
#define W 1920
#define H 1080
#define UI_SCALE 1.5f
#define LOG_W 1280
#define LOG_H 720
#define COVER 256
#define ROW_CAP 4096
#define C(r,g,b) ((uint32_t)(r)|((uint32_t)(g)<<8)|((uint32_t)(b)<<16)|0xff000000u)
/* Aurora palette */
#define BG          C(8,13,23)
#define SURFACE     C(12,19,31)
#define PANEL       C(15,24,38)
#define PANEL_HOVER C(19,35,51)
#define LINE        C(38,53,72)
#define WHITE       C(238,244,255)
#define MUTED       C(145,161,183)
#define QUIET       C(123,143,168)
#define NAV         C(168,183,204)
#define CYAN        C(97,221,243)
#define ACCENT      C(97,221,243)
#define ACCENT2     C(58,133,236)
#define GREEN       C(106,228,183)
#define RED         C(255,140,156)
static uint32_t *screen,*bg,*cover;
static unsigned char *glyphs[3];
static const unsigned char *adv[]={glyph18_adv,glyph24_adv,glyph34_adv};
static const unsigned char *rle[]={glyph18_rle,glyph24_rle,glyph34_rle};
static const size_t rlelen[]={sizeof(glyph18_rle),sizeof(glyph24_rle),sizeof(glyph34_rle)};
typedef struct {char name[256];uint64_t bytes,ordinal;unsigned depth,dir,codec,group;} Row;
static DetailInfo selected_info;
static Row rows[ROW_CAP];static unsigned nr,group_stack[34];
static int narch,selected,tab,listpos,busy,dirty=1,index_ok,verified,has_cover,detail;
static int grid=1,motion=1,want_gpu=1,using_gpu=0;
static int content_focus=0,can_play=0;
static double transition=0;
static Artwork *artwork[MAX_ARCHIVES];
static Artwork *current_art;
static void art_clear(void){for(int i=0;i<MAX_ARCHIVES;i++){free(artwork[i]);artwork[i]=NULL;}current_art=NULL;}
static Artwork *art_get(int i){if(i<0||i>=narch)return NULL;if(artwork[i])return artwork[i];Artwork *a=calloc(1,sizeof(*a));if(!a)return NULL;char path[600];int n=snprintf(path,sizeof(path),"%s/%s",ARCHIVES,files[i]);if(n>0&&(size_t)n<sizeof(path))artwork_read(path,a);artwork[i]=a;return a;}
static uint64_t archive_size,dir_count,file_count,packages,cur_file,total_files,cur_done,cur_total;
static double started,last_draw;
static char state[96]="";
static int index_try=-1;
/* v0.31 Transfer (tab 8): games received from a computer by FTP while the screen is open (ftp.h), FTP only */
#define TRANSFER_TAB 8
static Ftp xfer;static int xfer_net,xfer_rescan;static double xfer_drawn;static char xfer_ip[40]="";
static int xfer_mode=0; /* 0 = FTP, 1 = MTP-USB */
static int xfer_row;    /* what has the focus: the FTP / USB choice (0), or the buttons under it (1: start or stop, 2: cancel the copy) */
/* Settings: its rows, top to bottom */
enum {SET_LANG,SET_LAYOUT,SET_MOTION,SET_GPU,SET_N};
#define SET_Y 176
#define SET_STEP 86
#define SET_H 78
static int set_pos;
/* v0.35 Emulators (tab 9): the games of older consoles, each system in /switch/GAMES/emulators/<system>/, run by its emulator (emus.h) */
#define EMU_TAB 9
#define EMU_ROOT GAMES_DIR "/emulators"
#define EMU_HIDE "|bios|saves|states|covers|"
#define EMU_ICON(n) emu_icon_##n,(unsigned)sizeof(emu_icon_##n)
static const EmuSystem emu_systems[]={
 {"PlayStation",EMU_ROOT "/PSX",ROOT "/emulators/nuplay-psx.nro","|cue|chd|pbp|m3u|iso|img|bin|mdf|toc|cbn|exe|",EMU_HIDE,"PSX",EMU_ICON(psx),EMU_OWN,0},
 {"PlayStation 2",EMU_ROOT "/PS2",ROOT "/emulators/nuplay-ps2.nro","|iso|chd|cso|zso|ciso|gz|m3u|cue|",EMU_HIDE,"PS2",EMU_ICON(ps2),EMU_OWN,4096},
 {"PlayStation Portable",EMU_ROOT "/PSP",ROOT "/emulators/nuplay-psp.nro","|iso|cso|chd|pbp|elf|",EMU_HIDE,"PSP",EMU_ICON(psp),EMU_OWN,-1},
 {"Game Boy",EMU_ROOT "/GB",ROOT "/emulators/nuplay-gb.nro","|gb|dmg|",EMU_HIDE,"GB",EMU_ICON(gb),EMU_OWN,0},
 {"Game Boy Color",EMU_ROOT "/GBC",ROOT "/emulators/nuplay-gb.nro","|gbc|gb|",EMU_HIDE,"GBC",EMU_ICON(gbc),EMU_OWN,0},
 {"Game Boy Advance",EMU_ROOT "/GBA",ROOT "/emulators/nuplay-gba.nro","|gba|",EMU_HIDE,"GBA",EMU_ICON(gba),EMU_OWN,0},
 {"NES",EMU_ROOT "/NES",ROOT "/emulators/nuplay-nes.nro","|nes|fds|unf|unif|",EMU_HIDE,"NES",EMU_ICON(nes),EMU_OWN,0},
 {"Super Nintendo",EMU_ROOT "/SNES",ROOT "/emulators/nuplay-snes.nro","|sfc|smc|fig|swc|bs|",EMU_HIDE,"SNES",EMU_ICON(snes),EMU_OWN,0},
 {"Mega Drive",EMU_ROOT "/MD",ROOT "/emulators/nuplay-md.nro","|md|gen|smd|bin|sms|gg|sg|68k|",EMU_HIDE,"MD",EMU_ICON(md),EMU_OWN,0},
 {"Saturn",EMU_ROOT "/SATURN",ROOT "/emulators/nuplay-saturn.nro","|cue|chd|m3u|iso|ccd|mds|",EMU_HIDE,"SATURN",EMU_ICON(saturn),EMU_OWN,0},
 {"Dreamcast",EMU_ROOT "/DC",SD_PREFIX "/retroarch/cores/flycast_libretro_libnx.nro|" SD_PREFIX "/switch/retroarch/cores/flycast_libretro_libnx.nro",
  "|cdi|gdi|chd|cue|m3u|",EMU_HIDE,"DC",EMU_ICON(dc),EMU_RETROARCH,0},
 {"Nintendo 3DS",EMU_ROOT "/3DS",ROOT "/emulators/nuplay-3ds.nro","|3ds|cci|cxi|app|3dsx|zcci|zcxi|z3dsx|",EMU_HIDE,"3DS",EMU_ICON(n3ds),EMU_OWN,-1},
};
#define EMU_SYSTEMS ((int)(sizeof(emu_systems)/sizeof(*emu_systems)))
static EmuList emu_list;static int emu_sys,emu_pos,emu_have;static int emu_top; /* emu_top: the focus is on the row of systems */static char emu_msg[220],emu_nro[700];
/* the covers: read when they are first shown (two a frame), fitted in EMU_COVER px, and dropped when the list is read again */
#define EMU_COVER 200
typedef struct {uint32_t *px;int w,h,tried;} EmuCover;
static EmuCover emu_covers[EMU_MAX];
static uint32_t *emu_icon_px[16];
static void emu_covers_free(void){for(int i=0;i<EMU_MAX;i++){free(emu_covers[i].px);emu_covers[i]=(EmuCover){0};}}
static void emu_cover_load(int i){
 EmuCover *c=&emu_covers[i];c->tried=1;
 if(i>=emu_list.n||!emu_list.g[i].cover[0])return;
 FILE *f=fopen(emu_list.g[i].cover,"rb");if(!f)return;
 unsigned char *b=NULL;long n=0;
 if(!fseek(f,0,SEEK_END)&&(n=ftell(f))>0&&n<16*1024*1024&&!fseek(f,0,SEEK_SET)&&(b=malloc((size_t)n))&&fread(b,1,(size_t)n,f)!=(size_t)n){free(b);b=NULL;}
 fclose(f);if(!b)return;
 int w=0,h=0;unsigned char *v=image_decode(b,(size_t)n,&w,&h);free(b);if(!v)return;
 int ow=EMU_COVER,oh=EMU_COVER;if(w>h)oh=(int)((long)EMU_COVER*h/w);else ow=(int)((long)EMU_COVER*w/h);if(ow<1)ow=1;if(oh<1)oh=1;
 c->px=malloc((size_t)ow*oh*4);
 if(c->px){for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){  /* (the average of the source pixels each one covers) */
  int x0=x*w/ow,x1=(x+1)*w/ow,y0=y*h/oh,y1=(y+1)*h/oh;if(x1<=x0)x1=x0+1;if(y1<=y0)y1=y0+1;unsigned acc[4]={0},k=0;
  for(int yy=y0;yy<y1;yy+=1+(y1-y0)/4)for(int xx=x0;xx<x1;xx+=1+(x1-x0)/4){const unsigned char *q=v+((size_t)yy*w+xx)*4;for(int j=0;j<4;j++)acc[j]+=q[j];k++;}
  c->px[y*ow+x]=(acc[0]/k)|((acc[1]/k)<<8)|((acc[2]/k)<<16)|((acc[3]/k)<<24);}
  c->w=ow;c->h=oh;}
 image_free(v);
}
static void emu_refresh(void){const EmuSystem *s=&emu_systems[emu_sys];emu_dirs(s);emu_covers_free();emu_scan(s,&emu_list);emu_find_nro(s->nro,emu_nro,sizeof(emu_nro));emu_have = emu_nro[0] != 0 ||
    !strcmp(s->name,"Game Boy") ||
    !strcmp(s->name,"Game Boy Color") ||
    !strcmp(s->name,"Game Boy Advance") ||
    !strcmp(s->name,"Mega Drive") ||
    !strcmp(s->name,"NES") ||
    !strcmp(s->name,"Super Nintendo") ||
    !strcmp(s->name,"Saturn");
 if(emu_pos>=emu_list.n)emu_pos=emu_list.n?emu_list.n-1:0;if(emu_pos<0)emu_pos=0;emu_msg[0]=0;dirty=1;}
static void emu_system(int d){emu_sys=(emu_sys+EMU_SYSTEMS+d)%EMU_SYSTEMS;emu_pos=0;emu_refresh();}
#include "switch1_catalog.h"
/* Independent, bounded artwork cache: only the current eight cards. */
static Artwork ns1_art[8];
static unsigned char ns1_tried[8];
static int ns1_page=-1;
static void ns1_reset_art(void){ns1_page=-1;memset(ns1_tried,0,sizeof(ns1_tried));}
static void ns1_title(int i,char *out,size_t cap){snprintf(out,cap,"%s",ns1_names[i]);}
/* a card's picture: its unpacked folder's icon (the game's own), else a picture beside its file (<name>.jpg, .png) */
static Artwork *ns1_cover(int i,int base){
 if(base!=ns1_page){ns1_page=base;memset(ns1_tried,0,sizeof(ns1_tried));}
 int j=i-base;if(j<0||j>=8)return NULL;Artwork *a=&ns1_art[j];
 if(ns1_tried[j])return a;ns1_tried[j]=1;memset(a,0,sizeof(*a));
 char path[1100],stem[300],folder[300];snprintf(stem,sizeof(stem),"%s",ns1_files[i]);
 size_t len=strlen(stem);if(len>4&&!strcasecmp(stem+len-4,".001"))stem[len-=4]=0;
 if(ns1_ends(stem,".nuplay"))stem[len-=7]=0;else if(len>4)stem[len-4]=0;
 int unpacked=ns1_ends(ns1_files[i],".nuplay")?snprintf(folder,sizeof(folder),"%s",ns1_files[i])>0:ns1_ready[i]&&ns1_folder_for(ns1_files[i],folder,sizeof(folder));
 const char *ext[]={".jpg",".png",".jpeg"};
 for(int k=-1;k<6&&!a->art;k++){
  int n=k<0?(unpacked?snprintf(path,sizeof(path),"%s/%s/icon.jpg",ARCHIVES,folder):-1):snprintf(path,sizeof(path),"%s/%s%s",ARCHIVES,k<3?stem:ns1_files[i],ext[k%3]);
  if(n<0||(size_t)n>=sizeof(path))continue;
  FILE *f=fopen(path,"rb");if(!f)continue;long z=0;unsigned char *b=NULL;
  if(!fseek(f,0,SEEK_END)&&(z=ftell(f))>0&&z<=ART_CAP&&!fseek(f,0,SEEK_SET)&&(b=malloc((size_t)z))&&fread(b,1,(size_t)z,f)==(size_t)z)meta_image(a,b,(size_t)z);
  free(b);fclose(f);
 }
 return a;
}
static char ns1_status[200];
/* NUPlay Switch 1: the program that unpacks and starts a Switch game (switch1/, beside NUPlay); its note when what a start moved
 * couldn't be put back yet (a game left open with HOME...): NUPlay then says so, and X tries again */
#define NS1_NRO ROOT "/switch1/nuplay-switch1.nro"
#define NS1_LEFT ROOT "/switch1/put-back-left.txt"
static int ns1_have,ns1_wait;
static void ns1_refresh_ui(void){ns1_refresh(ARCHIVES);ns1_reset_art();ns1_status[0]=0;struct stat st;ns1_have=!stat(NS1_NRO,&st)&&S_ISREG(st.st_mode);ns1_wait=!stat(NS1_LEFT,&st);}

#define SWITCH1_TAB 10
#define SIDE_N 5
static const int side_tabs[SIDE_N]={0,SWITCH1_TAB,EMU_TAB,TRANSFER_TAB,5};static int side_index(int t){return t==5?4:t==TRANSFER_TAB?3:t==EMU_TAB?2:t==SWITCH1_TAB?1:0;}
#ifdef UI_PREVIEW
enum {HidNpadButton_A=1,HidNpadButton_B=2,HidNpadButton_X=4,HidNpadButton_Y=8,HidNpadButton_L=64,HidNpadButton_R=128,HidNpadButton_ZR=512,HidNpadButton_Plus=1024,HidNpadButton_Minus=2048};
#endif
/* v0.29 NUPlay: two places on the left (Games, Settings); a game's own page has its tabs and the PLAY button. */
static const int game_tabs[5]={1,2,3,4,7};static const char *game_tab_names[5]={"Overview","Files","Media","Integrity","Log"};
static int game_tab_index(int t){for(int i=0;i<5;i++)if(game_tabs[i]==t)return i;return -1;}
#define LIST_ROWS 6
#define LOG_ROWS 12
static HbList hb;
static int hbpos=0;
static char hbstate[180]="Select an NRO you built or are authorized to run.";
static int clampi(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static uint32_t mix(uint32_t a,uint32_t b,unsigned t){unsigned q=255-t;return C((((a&255)*q+(b&255)*t)/255),((((a>>8)&255)*q+((b>>8)&255)*t)/255),((((a>>16)&255)*q+((b>>16)&255)*t)/255));}
static int sp(int x){return (int)floorf(x*UI_SCALE+0.5f);}
static unsigned coverage(float v){return (unsigned)(255.f*fminf(1.f,fmaxf(0.f,v))+0.5f);}
static void pixel_hd(int x,int y,uint32_t color,unsigned alpha){if(alpha&&(unsigned)x<W&&(unsigned)y<H)screen[y*W+x]=mix(screen[y*W+x],color,alpha);}
static void rect(int x,int y,int w,int h,uint32_t color,unsigned alpha){for(int j=sp(y);j<sp(y+h);j++)for(int i=sp(x);i<sp(x+w);i++)pixel_hd(i,j,color,alpha);}
static void panel(int x,int y,int w,int h,int r,int active){
 int x0=sp(x),y0=sp(y),ww=sp(x+w)-x0,hh=sp(y+h)-y0;
 float rr=r*UI_SCALE;
 const uint32_t top = active?PANEL_HOVER:PANEL;
 const uint32_t bot = active?C(15,26,39):SURFACE;
 const uint32_t border = active?ACCENT:LINE;
 const unsigned border_alpha = active?230:150;
 const float bw = 1.0f*UI_SCALE;
 for(int j=-6;j<hh+6;j++)for(int i=-6;i<ww+6;i++){
  float dx=fmaxf(fmaxf(rr-i-.5f,i+.5f-(ww-rr)),0);
  float dy=fmaxf(fmaxf(rr-j-.5f,j+.5f-(hh-rr)),0);
  float d=sqrtf(dx*dx+dy*dy)+fminf(fmaxf(dx,dy),0)-rr;
  unsigned outer=coverage(.5f-d);
  if(!outer){
   if(d<5.5f)pixel_hd(x0+i,y0+j,C(1,5,14),(unsigned)((5.5f-d)*10));
   continue;
  }
  float t=(float)clampi(j,0,hh)/(float)(hh?hh:1);
  uint32_t fill=mix(top,bot,(unsigned)(t*255.f));
  pixel_hd(x0+i,y0+j,fill,outer);
  unsigned inner=coverage(.5f-d-bw);
  unsigned bcov=outer-inner;
  if(bcov)pixel_hd(x0+i,y0+j,border,bcov*border_alpha/255);
  if(active){
   unsigned glow=coverage(.5f-d-bw-2.0f*UI_SCALE);
   unsigned g2=inner-glow;
   if(g2)pixel_hd(x0+i,y0+j,ACCENT,(unsigned)(g2*14/255));
  }
 }
}
/* Decode one Unicode scalar, never one question mark per UTF-8 byte. */
static uint32_t utf8_next(const char **s){const unsigned char *p=(const unsigned char*)*s;unsigned a=*p;if(!a)return 0;*s+=1;if(a<128)return a;unsigned n;uint32_t c,min;
 if(a>=0xc2&&a<=0xdf){n=1;c=a&31;min=0x80;}else if(a>=0xe0&&a<=0xef){n=2;c=a&15;min=0x800;}else if(a>=0xf0&&a<=0xf4){n=3;c=a&7;min=0x10000;}else return 0xfffd;
 for(unsigned i=0;i<n;i++){unsigned b=p[i+1];if(!b||(b&0xc0)!=0x80)return 0xfffd;c=(c<<6)|(b&63);}*s+=n;
 return c<min||c>0x10ffff||(c>=0xd800&&c<=0xdfff)?0xfffd:c;}
/* characters the font doesn't have, drawn as the nearest it has (a game's name with a full-width colon, curly quotes, dashes) */
static uint32_t glyph_near(uint32_t c){if(c>=0xFF01&&c<=0xFF5E)return c-0xFEE0;if(c==0x3000||c==0xA0||(c>=0x2000&&c<=0x200A)||c==0x202F)return ' ';
 if(c==0xA789||c==0x02D0||c==0x2236||c==0xFE13||c==0xFE55)return ':';  /* (colons a game's name may have: "Fire Emblem\uA789 Fortune's Weave") */
 if(c>=0x2010&&c<=0x2012)return '-';if(c==0x3001)return ',';if(c==0x3002)return '.';if(c==0x2018||c==0x2019)return '\'';if(c==0x201C||c==0x201D)return '"';if(c==0x2013||c==0x2014)return '-';if(c==0x2122)return 0;return c;}
static unsigned glyph_index(const char **s){uint32_t c=utf8_next(s);const char *next=*s;uint32_t mark=utf8_next(&next);
 for(size_t i=0;i<sizeof(glyph_compose)/sizeof(*glyph_compose);i+=3)if(glyph_compose[i]==c&&glyph_compose[i+1]==mark){c=glyph_compose[i+2];*s=next;break;}
 for(int pass=0;pass<2;pass++){unsigned lo=0,hi=GLYPH_COUNT;while(lo<hi){unsigned mid=lo+(hi-lo)/2;if(glyph_codes[mid]<c)lo=mid+1;else hi=mid;}if(lo<GLYPH_COUNT&&glyph_codes[lo]==c)return lo;uint32_t d=glyph_near(c);if(d==c)break;c=d?d:' ';}
 return GLYPH_COUNT-1;}
static int textwidth(const char *s,int f){int n=0;while(*s)n+=adv[f][glyph_index(&s)];return (n*2+2)/3;}
/* a text that does not fit ends in "..." */
static void text(int x,int y,int maxw,const char *s,int f,uint32_t color){int px=sp(x),py=sp(y),limit=sp(x+maxw),cut=0;
 if(textwidth(s,f)>maxw){const char *dot=".";cut=limit-3*adv[f][glyph_index(&dot)];if(cut<=px)cut=0;}
 while(*s){if(cut){const char *next=s;if(px+adv[f][glyph_index(&next)]>cut){s="...";cut=0;}}unsigned idx=glyph_index(&s);int step=adv[f][idx];if(px+step>limit)break;const unsigned char *g=glyphs[f]+(size_t)idx*GLYPH_W*GLYPH_H;for(int j=0;j<GLYPH_H;j++)for(int i=0;i<GLYPH_W&&px+i<limit;i++)if(g[j*GLYPH_W+i])pixel_hd(px+i,py+j,color,g[j*GLYPH_W+i]);px+=step;}}
/* the y that centres a text's capitals in a box at y, h high */
static int mid(int y,int h,int f){static const int half[]={13,17,23};return y+h/2-half[f];}
static void chip(int x,int y,int w,const char *s,uint32_t color){panel(x,y,w,38,10,0);text(x+12,mid(y,38,0),w-24,s,0,color);}
static void aurora_heading(int x,int y,const char *title,uint32_t accent){
 rect(x,y+10,4,27,accent,255);
 text(x+14,y,906,title,2,WHITE);
}
static void aurora_card(int x,int y,int w,int h,int active,uint32_t accent){
 if(h<=50&&!active)rect(x,y,w,h,SURFACE,220);
 else panel(x,y,w,h,14,active);
 if(active)rect(x+12,y+h-5,w-24,2,accent,255);
}
static void aurora_setting(int x,int y,int w,int h,int active,uint32_t accent){
 panel(x,y,w,h,14,active);
 rect(x+7,y+16,3,h-32,accent,220);
}
static void fmt_size(char *o,size_t n,uint64_t v){if(v>=1000000000ULL)snprintf(o,n,"%.2f GB",v/1e9);else if(v>=1000000)snprintf(o,n,"%.2f MB",v/1e6);else if(v>=1000)snprintf(o,n,"%.1f KB",v/1e3);else snprintf(o,n,"%" PRIu64 " B",v);}
static int media(const char *s){const char *d=strrchr(s,'.');return d&&(!strcasecmp(d,".webm")||!strcasecmp(d,".mp4")||!strcasecmp(d,".wav")||!strcasecmp(d,".ogg")||!strcasecmp(d,".png")||!strcasecmp(d,".jpg")||!strcasecmp(d,".jpeg"));}
static int visible(unsigned i){return tab!=3||(!rows[i].dir&&media(rows[i].name));}
static int count_visible(void){int n=0;for(unsigned i=0;i<nr;i++)if(visible(i))n++;return n;}
static Row *row_at(int ix){for(unsigned i=0;i<nr;i++)if(visible(i)&&ix--==0)return &rows[i];return NULL;}
static void ui_row(unsigned depth,int dir,const char *name,size_t len,uint64_t bytes,unsigned codec,uint64_t ordinal){if(depth<34){unsigned g=depth?group_stack[depth-1]:0;if(depth==1&&len==5&&!memcmp(name,"exefs",5))g=1;if(depth==1&&len==5&&!memcmp(name,"romfs",5))g=2;group_stack[depth]=g;}if(nr>=ROW_CAP)return;Row *r=&rows[nr++];memset(r,0,sizeof(*r));size_t n=len<255?len:255;memcpy(r->name,name,n);if(!n)strcpy(r->name,"/");r->depth=depth;r->dir=dir;r->bytes=bytes;r->codec=codec;r->ordinal=ordinal;r->group=depth<34?group_stack[depth]:0;}
static unsigned package_base,package_update,package_dlc,package_other;
static void ui_packages(unsigned b,unsigned u,unsigned d,unsigned o){package_base=b;package_update=u;package_dlc=d;package_other=o;}
static void ui_summary(uint64_t size,unsigned pk,uint64_t nd,uint64_t nf){archive_size=size;packages=pk;dir_count=nd;file_count=nf;}
static void ui_file(uint64_t i,uint64_t count){cur_file=i;total_files=count;cur_done=cur_total=0;}
static void ui_bytes(uint64_t done,uint64_t total){cur_done=done;cur_total=total;}
#ifndef UI_PREVIEW
static void cover_load(void){current_art=art_get(selected);has_cover=current_art&&current_art->art;if(has_cover)for(int y=0;y<COVER;y++)for(int x=0;x<COVER;x++)cover[y*COVER+x]=current_art->pixels[(y*THUMB/COVER)*THUMB+x*THUMB/COVER];}
#endif
static void art_draw_hd(const uint32_t *img,int side,int x,int y,int size,int radius){int xx=sp(x),yy=sp(y),w=sp(x+size)-xx,h=sp(y+size)-yy;float rr=radius*UI_SCALE;
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){float dx=fmaxf(fmaxf(rr-i-.5f,i+.5f-(w-rr)),0),dy=fmaxf(fmaxf(rr-j-.5f,j+.5f-(h-rr)),0);unsigned mask=coverage(.5f+rr-sqrtf(dx*dx+dy*dy));if(!mask)continue;
 float fx=fmaxf(0,fminf(side-1,(i+.5f)*side/w-.5f)),fy=fmaxf(0,fminf(side-1,(j+.5f)*side/h-.5f));int ix=(int)fx,iy=(int)fy,nx=ix+1<side?ix+1:ix,ny=iy+1<side?iy+1:iy;unsigned u=(unsigned)((fx-ix)*255),v=(unsigned)((fy-iy)*255);uint32_t a=img[iy*side+ix],b=img[iy*side+nx],c=img[ny*side+ix],d=img[ny*side+nx];uint32_t rgb=mix(mix(a,b,u),mix(c,d,u),v);unsigned alpha=(((a>>24)*(255-u)+(b>>24)*u)*(255-v)+((c>>24)*(255-u)+(d>>24)*u)*v)/65025;pixel_hd(xx+i,yy+j,rgb,mask*alpha/255);}}
static void art_draw_cover(const uint32_t *img,int side,int x,int y,int w0,int h0,int radius){
 int xx=sp(x),yy=sp(y),w=sp(x+w0)-xx,h=sp(y+h0)-yy;
 float rr=radius*UI_SCALE;
 float scale=fmaxf((float)w/side,(float)h/side);
 float src_w=w/scale,src_h=h/scale;
 float ox=(side-src_w)*0.5f,oy=(side-src_h)*0.5f;
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){
  float dx=fmaxf(fmaxf(rr-i-.5f,i+.5f-(w-rr)),0);
  float dy=fmaxf(fmaxf(rr-j-.5f,j+.5f-(h-rr)),0);
  unsigned mask=coverage(.5f+rr-sqrtf(dx*dx+dy*dy));
  if(!mask)continue;
  float fx=ox+((i+.5f)/scale)-.5f;
  float fy=oy+((j+.5f)/scale)-.5f;
  fx=fmaxf(0,fminf(side-1,fx));
  fy=fmaxf(0,fminf(side-1,fy));
  int ix=(int)fx,iy=(int)fy,nx=ix+1<side?ix+1:ix,ny=iy+1<side?iy+1:iy;
  unsigned u=(unsigned)((fx-ix)*255),v=(unsigned)((fy-iy)*255);
  uint32_t a=img[iy*side+ix],b=img[iy*side+nx],c=img[ny*side+ix],d=img[ny*side+nx];
  uint32_t rgb=mix(mix(a,b,u),mix(c,d,u),v);
  unsigned alpha=(((a>>24)*(255-u)+(b>>24)*u)*(255-v)+((c>>24)*(255-u)+(d>>24)*u)*v)/65025;
  pixel_hd(xx+i,yy+j,rgb,mask*alpha/255);
 }
}

static void card_cover(const Artwork *a,int x,int y,int w,int h,const char *label,int font){
 panel(x,y,w,h,14,0);
 if(a&&a->art){
  art_draw_cover(a->pixels,THUMB,x+1,y+1,w-2,h-2,13);
  if(label&&*label){
   text(x+11,y+h-19,w-22,label,0,C(4,9,16));
   text(x+10,y+h-20,w-20,label,0,C(229,237,247));
  }
 }else{
  int fh=font==0?18:font==1?24:34;
  int tw=label?textwidth(label,font):0;
  text(x+(w-tw)/2,y+(h-fh)/2,tw>0?tw:w,label?label:"",font,MUTED);
 }
}

static void thumbnail(const Artwork *a,int x,int y,int size){if(!a||!a->art){panel(x,y,size,size,14,0);text(x+8,y+size/2-12,size-16,"NUP",0,MUTED);return;}art_draw_hd(a->pixels,THUMB,x,y,size,9);}
static void cover_draw(int x,int y,int size){if(!current_art||!current_art->art){panel(x,y,size,size,20,1);if(size<120)text(x+18,y+size/2-14,size-24,"NUP",1,WHITE);else text(x+25,y+size/2-24,size-40,"NUP",2,WHITE);return;}art_draw_hd(current_art->pixels,THUMB,x,y,size,16);}

/* ---- Run NUP: NX2 Relink port launcher state (v0.29) ---- */
static PortStatus run_port;static PortTail run_tail;static int run_view=0,run_off=0;static char run_msg[200]="";
static const char *run_files[3]={"crash.txt","log.txt","log.prev.txt"};
/* The game loader (nx2-flow's): a game of /switch/GAMES started with its NUP file named in the launch line; nothing is prepared. */
static int run_loader,run_game_ok,run_saved;static GameInfo run_game;static GameCfg run_cfg;static uint64_t run_old;
static char run_home[200],run_nup[600];
static void run_load_view(void){char p[420];memset(&run_tail,0,sizeof(run_tail));snprintf(p,sizeof(p),"%s/%s",run_port.home,run_files[run_view]);port_tail(p,&run_tail);run_off=run_tail.count>LOG_ROWS?run_tail.count-LOG_ROWS:0;}
static void run_refresh(void){
 if(selected<0||selected>=narch){memset(&run_port,0,sizeof(run_port));memset(&run_tail,0,sizeof(run_tail));run_loader=run_game_ok=0;return;}
 port_status(ROOT "/ports.txt",files[selected],&run_port);
 run_loader=hb_valid(LOADER_NRO);
 if(run_loader){
  char p[420];snprintf(run_nup,sizeof(run_nup),"%s/%s",ARCHIVES,files[selected]);
  run_game_ok=game_info(run_nup,&run_game);
  snprintf(run_home,sizeof(run_home),LOADER_DIR "/%s",run_game_ok?run_game.home_hex:"none");
  game_cfg(run_home,run_game.home_hex,&run_cfg,0);run_old=game_old_files(run_home,0);
  {
    struct stat st;

    snprintf(p,sizeof(p),"%s/save",run_home);
    run_saved = !stat(p,&st) && S_ISDIR(st.st_mode);

    if (!run_saved) {
        snprintf(p,sizeof(p),"%s/saves",run_home);

        DIR *slots = opendir(p);

        if (slots) {
            struct dirent *entry;

            while ((entry = readdir(slots)) != NULL) {
                if (!strcmp(entry->d_name,".") ||
                    !strcmp(entry->d_name,".."))
                    continue;

                char slot_path[768];

                int len = snprintf(slot_path,sizeof(slot_path),
                    "%s/%s",p,entry->d_name);

                if (len < 0 || (size_t)len >= sizeof(slot_path))
                    continue;

                if (!stat(slot_path,&st) && S_ISDIR(st.st_mode)) {
                    run_saved = 1;
                    break;
                }
            }

            closedir(slots);
        }
    }
}
  /* (the loader's log and crash.txt are in the game's own folder) */
  snprintf(run_port.home,sizeof(run_port.home),"%s",run_home);
  snprintf(p,sizeof(p),"%s/crash.txt",run_home);run_port.crash_time=port_mtime(p,NULL);run_port.crash=run_port.crash_time!=(time_t)-1;
  snprintf(p,sizeof(p),"%s/log.txt",run_home);run_port.log_time=port_mtime(p,NULL);run_port.log=run_port.log_time!=(time_t)-1;
 }
 run_view=run_port.crash?0:1;run_load_view();dirty=1;
}
static void run_scroll(int d){int mx=run_tail.count>LOG_ROWS?run_tail.count-LOG_ROWS:0;run_off=clampi(run_off+d,0,mx);}
static void run_row(int y,const char *what,const char *state,uint32_t color){text(290,y,760,what,0,WHITE);text(1060,y,170,state,0,color);}
static int play_ready(void){return selected>=0&&selected<narch&&run_loader&&run_game_ok&&!busy;}
static void draw_game_header(void){
 char v[400],why[260];int have=selected>=0&&selected<narch,ready=play_ready();
 cover_draw(266,120,92);
 text(374,118,630,current_art&&current_art->title[0]?current_art->title:have?files[selected]:T("No game"),2,WHITE);
 char sz[40]="-",ver[40]="";if(current_art&&current_art->ok)fmt_size(sz,sizeof(sz),current_art->size);if(run_game_ok&&run_game.version)snprintf(ver,sizeof(ver),T("  |  update %u"),run_game.version>>16);
 snprintf(v,sizeof(v),"%s  |  %s%s",current_art&&current_art->display[0]?current_art->display:T("Version not supplied"),sz,ver);text(374,162,630,v,0,MUTED);
 const char *st="";uint32_t col=MUTED;
 if(run_msg[0]){st=T(run_msg);col=CYAN;}
 else if(!have)st="";
 else if(!run_loader){st=T("NUP loader missing: extract the NUPlay SD ZIP to the card again");col=RED;}
 else if(!run_game_ok){snprintf(why,sizeof(why),T("Can't be played: %s"),run_game.why[0]?T(run_game.why):T("not read"));st=why;col=RED;}
 else{st=T("Ready to play");col=GREEN;}
 text(374,186,630,st,0,col);
 panel(1024,124,206,58,22,ready);text(1024+(206-textwidth(T("A  PLAY"),2))/2,mid(124,58,2),180,T("A  PLAY"),2,ready?WHITE:MUTED);
 for(int i=0;i<5;i++){int x=266+i*152,on=game_tabs[i]==tab;panel(x,224,144,34,10,on&&content_focus);text(x+16,mid(224,34,1),124,T(game_tab_names[i]),1,on?WHITE:MUTED);if(on)rect(x+16,254,112,2,ACCENT,255);}
 rect(266,264,964,1,LINE,180);
}
static void draw_overview(void){
 char v[256],s[256];(void)s;
 fmt_size(v,sizeof(v),archive_size?archive_size:current_art?current_art->size:0);chip(274,274,150,v,WHITE);
 if(index_ok){snprintf(v,sizeof(v),T("%" PRIu64 " file%s"),file_count,file_count==1?"":"s");chip(434,274,145,v,WHITE);snprintf(v,sizeof(v),T("%" PRIu64 " folder%s"),dir_count,dir_count==1?"":"s");chip(589,274,132,v,WHITE);}
 else{chip(434,274,287,busy?T("Reading contents..."):T("Y  Read contents"),MUTED);}
 chip(731,274,305,index_ok?(verified?T("Full SHA-256 verified"):T("Index verified")):T("Index not verified"),verified?GREEN:index_ok?CYAN:MUTED);
 panel(266,324,964,120,14,0);
 if(run_game_ok){char ver[40];snprintf(ver,sizeof(ver),"%s",T("the game"));if(run_game.version)snprintf(ver,sizeof(ver),T("update %u"),run_game.version>>16);snprintf(v,sizeof(v),T("Program  %s, %u module%s (about %" PRIu64 " MB)"),ver,run_game.modules,run_game.modules==1?"":"s",run_game.modmb);}
 else snprintf(v,sizeof(v),T("Program  %s"),run_game.why[0]?T(run_game.why):T("not read"));
 run_row(334,v,run_game_ok?T("found"):T("none"),run_game_ok?GREEN:RED);
 if(run_old)snprintf(v,sizeof(v),T("Folder  .nx2/%s: %" PRIu64 " MB of NUPlay 0.31's files, removed on play"),run_game.home_hex,(run_old+0xFFFFF)>>20);
 else snprintf(v,sizeof(v),T("Folder  .nx2/%s%s"),run_game_ok?run_game.home_hex:"-",run_saved?T(": saved data, log"):"");
 run_row(368,v,run_saved?T("saved data"):T("new"),run_saved?GREEN:MUTED);
 if(run_cfg.from)snprintf(v,sizeof(v),T("Settings  %s%s%s%s"),run_cfg.mine[0]?T("yours: "):"",run_cfg.mine,run_cfg.mine[0]&&run_cfg.known[0]?"  |  ":"",run_cfg.known[0]?T("known: "):"");
 else snprintf(v,sizeof(v),"%s",T("Settings  none (the loader decides)"));
 if(run_cfg.known[0]){size_t n=strlen(v);snprintf(v+n,sizeof(v)-n,"%s",run_cfg.known);}
 run_row(402,v,run_cfg.from&1?T("its own"):run_cfg.from?T("known"):T("default"),run_cfg.from?CYAN:MUTED);
 panel(266,456,474,84,14,0);panel(756,456,474,84,14,0);text(286,464,420,"ExeFS",1,WHITE);text(776,464,430,"RomFS",1,WHITE);
 unsigned a=0,b=0,m=0;for(unsigned i=0;i<nr;i++)if(!rows[i].dir){a+=rows[i].group==1;b+=rows[i].group==2;m+=media(rows[i].name);}
 if(index_ok){snprintf(v,sizeof(v),T("%u file%s listed"),a,a==1?"":"s");text(286,500,420,v,0,CYAN);snprintf(v,sizeof(v),T("%u file%s listed  |  %u media"),b,b==1?"":"s",m);text(776,500,430,v,0,CYAN);}
 else{text(286,500,420,T("Y: read the contents"),0,MUTED);text(776,500,430,T("Y: read the contents"),0,MUTED);}
 text(274,544,950,T(state),0,index_ok?(audit.failed?RED:verified?GREEN:(audit.modules&&audit.passed==audit.modules&&!audit.partial?GREEN:CYAN)):MUTED);
 if(index_ok){snprintf(v,sizeof(v),T("Base %u | Updates %u | DLC %u | Other %u"),package_base,package_update,package_dlc,package_other);text(274,567,950,v,0,MUTED);}
 if(current_art&&current_art->ok){snprintf(v,sizeof(v),T("Title ID %016" PRIX64 "  |  Content version %u  |  %u package(s)"),current_art->id,current_art->version,current_art->packages);text(274,590,950,v,0,MUTED);}
 {char lang[16];game_lang_get(&run_cfg,lang,sizeof(lang));int li=game_lang_index(lang);
  snprintf(v,sizeof(v),T("Language  %s  (X: change)"),lang[0]?(li>=0?T(game_langs[li].name):lang):T("the console's"));text(274,613,950,v,0,lang[0]?CYAN:MUTED);}
}
static void draw_run(void){  /* the Log tab: the loader's last run */
 char v[200];panel(266,274,964,362,14,0);
 const PortStatus *p=&run_port;char when[40]="";time_t t=p->crash?p->crash_time:p->log_time;if(p->crash||p->log){struct tm *tm=localtime(&t);if(tm)strftime(when,sizeof(when),"%Y-%m-%d %H:%M",tm);}
 snprintf(v,sizeof(v),T("%s  (X: next file)  %s  %s"),run_files[run_view],when,run_tail.size?"":T("- empty or missing"));text(286,282,920,v,0,WHITE);
 for(int i=0;i<LOG_ROWS&&run_off+i<run_tail.count;i++)text(286,310+i*26,926,run_tail.line[run_off+i],0,run_view==0?RED:MUTED);
 if(!run_tail.count)text(286,330,920,T("Nothing recorded yet. After a game runs, the loader writes log.txt, and crash.txt if it ended badly."),0,MUTED);
}
/* MTP inside Transfer: the ounce-mtp responder (asuasu/ounce-mtp) in its own thread. The loop follows its main.c */
enum {MTP_OFF,MTP_WAITING,MTP_CONNECTED,MTP_FAILED};
static int mtp_have,mtp_open,mtp_drawn=-1,mtp_link_drawn=-2;       /* mtp_open: the thread exists and must be joined */
static volatile int mtp_running,mtp_state,mtp_link=-1,mtp_top,mtp_op; /* mtp_op: a file is being copied */
static volatile unsigned mtp_copies,mtp_writes; /* files copied either way, and changes made to the card */
static volatile uint32_t mtp_error;
static Thread mtp_thread_handle;
static void mtp_refresh(void){
 mtp_have = 1;  /* integrado: no hay NRO externo */
}
static volatile int mtp_cancel,mtp_dropped; /* the copy under way is to be dropped; the last one was */
/* asked before each piece of a transfer, and every 250 ms while it waits: cancelling the copy, stopping MTP or leaving NUPlay ends it */
static bool mtp_cancelled(void){return !mtp_running||mtp_cancel;}
static void mtp_thread(void *arg){
 (void)arg;
 if(!mtpInit()){mtpExit();mtp_error=MAKERESULT(Module_Libnx,LibnxError_OutOfMemory);mtp_state=MTP_FAILED;mtp_running=0;return;}
 usbMtpSetWaitHook(mtp_cancelled);
 Result rc=usbMtpInit();
 if(R_FAILED(rc)){mtpExit();mtp_error=rc;mtp_state=MTP_FAILED;mtp_running=0;return;}
 int last=usbMtpState(),posted=0;u32 urb=0;
 while(mtp_running){
  /* after the cable is pulled out usb:ds cannot enumerate again until the device is registered again */
  int st=usbMtpState();
  if(st<0||(st==UsbState_Detached&&last!=UsbState_Detached)){
   posted=0;mtpReset();usbMtpExit();mtp_state=MTP_WAITING;
   rc=usbMtpInit();mtp_error=rc;if(R_FAILED(rc))svcSleepThread(500000000LL);
   mtp_link=last=usbMtpState();continue;
  }
  mtp_link=last=st;if(st>mtp_top&&st<=UsbState_Configured)mtp_top=st;
  if(!usbMtpConfigured()){
   if(posted){usbMtpReadCancel();posted=0;}
   if(mtp_state==MTP_CONNECTED)mtpReset();
   mtp_state=MTP_WAITING;svcSleepThread(50000000LL);continue;
  }
  mtp_state=MTP_CONNECTED;
  if(!posted){
   /* one packet: a command always fits in one, and the buffer is a single page */
   if(R_FAILED(usbMtpReadPost(mtpCommandBuffer(),usbMtpPacketSize(),&urb))){svcSleepThread(50000000LL);continue;}
   posted=1;
  }
  u32 got=0;rc=0;
  if(!usbMtpReadPoll(urb,50000000ULL,&rc,&got))continue;
  posted=0;
  if(R_FAILED(rc))continue;
  unsigned code=got>=12?mtpCommandBuffer()[6]|mtpCommandBuffer()[7]<<8:0;
  /* GetObject, SendObject, GetPartialObject(64) */
  int copy=code==0x1009||code==0x100D||code==0x101B||code==0x95C1;
  mtp_cancel=0;if(copy){mtp_dropped=0;mtp_op=1;}
  if(!mtpHandle(mtpCommandBuffer(),got))mtpReset();
  if(copy){mtp_copies++;mtp_op=0;}
  /* DeleteObject, SendObjectInfo, SendObject, MoveObject, SetObjectPropValue (rename), SendObjectPropList */
  if(code==0x100B||code==0x100C||code==0x100D||code==0x1019||code==0x9804||code==0x9808)mtp_writes++;
  if(mtp_cancel&&mtp_running){  /* the computer may still be sending the file: USB is registered again, and it starts afresh */
   mtp_cancel=0;mtp_dropped=1;mtpReset();usbMtpExit();mtp_state=MTP_WAITING;svcSleepThread(500000000LL);
   rc=usbMtpInit();mtp_error=rc;mtp_link=last=usbMtpState();
  }
 }
 if(posted)usbMtpReadCancel();
 usbMtpExit();mtpExit();mtp_state=MTP_OFF;
}
/* waits for the thread, so USB is released before it is started again or NUPlay exits */
static void mtp_stop_integrated(void){
 if(!mtp_open)return;
 mtp_running=0;threadWaitForExit(&mtp_thread_handle);threadClose(&mtp_thread_handle);mtp_open=0;dirty=1;
}
static int mtp_launch(void){
 if(mtp_running)return 1;
 mtp_stop_integrated();  /* one that ended by itself */
 dirty=1;mtp_error=0;mtp_link=-1;mtp_top=0;mtp_state=MTP_WAITING;mtp_running=1;
 Result rc=threadCreate(&mtp_thread_handle,mtp_thread,NULL,NULL,0x10000,0x2C,-2);
 if(R_SUCCEEDED(rc)){rc=threadStart(&mtp_thread_handle);if(R_FAILED(rc))threadClose(&mtp_thread_handle);}
 if(R_FAILED(rc)){mtp_running=0;mtp_error=rc;mtp_state=MTP_FAILED;return 0;}
 mtp_open=1;return 1;
}
/* USB stays on while the user moves around NUPlay: its line in the sidebar, and the game lists after changes from the computer */
static int mtp_line_drawn,mtp_stale;static unsigned mtp_copies_seen,mtp_writes_seen;static double mtp_copy_at=-10,mtp_write_at;
static int mtp_line(void){return mtp_state==MTP_CONNECTED?(mtp_op||now()-mtp_copy_at<1.5?3:2):mtp_state==MTP_WAITING?1:0;}
static int mtp_percent(const MtpProgress *p){return p->total?(int)(100.*p->done/p->total):-1;}
static void draw_bar(int x,int y,int w,int h,double part,uint32_t color){rect(x,y,w,h,LINE,255);rect(x,y,(int)(w*fmin(fmax(part,0),1)),h,color,255);}
/* the partial file is removed from the card (mtp.c) */
static void mtp_cancel_copy(void){if(mtp_op){mtp_cancel=1;dirty=1;}}
static void draw_mtp_line(void){
 if(xfer.on)text(54,424,155,xfer.busy?(xfer.want==4?T("Wi-Fi  sending"):T("Wi-Fi  receiving")):xfer.cfd>=0?T("Wi-Fi  connected"):T("Wi-Fi  waiting"),0,xfer.busy?CYAN:xfer.cfd>=0?GREEN:MUTED);
 int s=mtp_line();mtp_line_drawn=s;if(!s)return;
 if(s<3){text(54,448,155,s==2?T("USB  connected"):T("USB  waiting"),0,s==2?GREEN:MUTED);return;}
 MtpProgress p;mtpGetProgress(&p);int part=mtp_percent(&p);char v[64];
 if(part>=0){snprintf(v,sizeof(v),T("USB  copy: %d%%"),part);draw_bar(54,474,155,4,part/100.,CYAN);}
 else snprintf(v,sizeof(v),"%s",T("USB  copying..."));
 text(54,448,155,v,0,CYAN);
}
/* the file going over USB, or the last one: its name, a bar, and how much, how fast and how long */
static void draw_mtp_copy(void){
 MtpProgress p;mtpGetProgress(&p);if(!p.name[0])return;
 int part=mtp_percent(&p);char v[320],done[40],total[40],left[60]="";uint32_t color=p.failed?RED:p.active?CYAN:GREEN;
 panel(266,412,964,132,14,0);
 text(290,422,600,p.failed?T(mtp_dropped?"The copy was cancelled":"The copy was interrupted"):p.toDevice?(p.active?T("Copying to the console"):T("Copied to the console")):p.active?T("Copying to the computer"):T("Copied to the computer"),0,color);
 if(p.received){snprintf(v,sizeof(v),T("%u file%s received"),p.received,p.received==1?"":"s");text(1208-textwidth(v,0),422,300,v,0,MUTED);}
 text(290,446,918,p.name,1,WHITE);
 draw_bar(290,488,918,12,part>=0?part/100.:p.active?0:1,color);
 fmt_size(done,sizeof(done),p.done);fmt_size(total,sizeof(total),p.total);
 if(!p.active||part<0)snprintf(v,sizeof(v),"%s   %.1f MB/s",done,p.speed/1e6);
 else{
  double secs=p.speed>0?(p.total-p.done)/p.speed:0;
  if(secs>=90)snprintf(left,sizeof(left),T("%d min left"),(int)(secs/60+.5));else if(secs>=1)snprintf(left,sizeof(left),T("%d s left"),(int)(secs+.5));
  snprintf(v,sizeof(v),"%d%%   %s / %s   %.1f MB/s   %s",part,done,total,p.speed/1e6,left);}
 text(290,508,918,v,0,MUTED);
}
static void draw_transfer(void){
 char v[320];aurora_heading(274,125,T("Transfer"),ACCENT);
 /* mode selector: FTP / MTP-USB */
 for(int i=0;i<2;i++){int x=274+i*170,on=xfer_mode==i;
  panel(x,176,160,36,10,on&&content_focus&&!xfer_row);
  text(x+12,mid(176,36,1),140,i?"USB / MTP":"Wi-Fi / FTP",1,on?WHITE:MUTED);
  if(on)rect(x+12,208,136,2,ACCENT,255);}
 if(xfer_mode==0){
  aurora_card(266,224,964,176,0,ACCENT);
  if(xfer.on){if(xfer.port==FTP_USUAL_PORT)snprintf(v,sizeof(v),"ftp://%s",xfer_ip);else snprintf(v,sizeof(v),"ftp://%s:%d",xfer_ip,xfer.port);text(290,229,900,v,2,CYAN);
   text(290,278,900,T("In FileZilla, WinSCP or Windows Explorer: that address, any user and password, passive mode."),0,WHITE);
   text(290,302,900,T("The whole SD card is there. Games go in /switch/GAMES/ (send a broken one again to finish it)."),0,MUTED);
   text(530,mid(336,42,0),680,T(xfer.status),0,xfer.cfd>=0?GREEN:MUTED);}
  else{
   text(290,234,900,T("Wi-Fi / FTP server"),1,WHITE);
   text(290,268,900,xfer.status[0]?T(xfer.status):T("Status: not running"),1,xfer.status[0]?RED:MUTED);
   text(290,300,900,T("Press A to open the SD card to the computers on the same network."),0,MUTED);}
  panel(290,336,220,42,12,content_focus&&xfer_row==1);
  text(306,mid(336,42,1),190,xfer.on?T("A  Stop FTP"):T("A  Start FTP"),1,WHITE);
  if(xfer.busy){char more[40]="";if(xfer.more)snprintf(more,sizeof(more),T(" (and %d more)"),xfer.more);snprintf(v,sizeof(v),xfer.want==4?T("Sending %.140s%s   %.0f MB   %.1f MB/s"):T("Receiving %.140s%s   %.0f MB   %.1f MB/s"),xfer.name,more,(double)xfer.done/1e6,xfer.speed/1e6);text(274,412,950,v,1,WHITE);}
  else if(xfer.received){snprintf(v,sizeof(v),T("%d game%s received: they are in Games when you leave this screen"),xfer.received,xfer.received==1?"":"s");text(274,412,950,v,1,GREEN);}
  for(int i=0;i<xfer.nlog;i++)text(274,452+i*24,950,xfer.log[i],0,MUTED);
 } else {
  mtp_refresh();
  aurora_card(266,224,964,176,0,ACCENT);
  text(290,234,900,T("USB / MTP connection"),1,WHITE);
  int st=mtp_state,on=st==MTP_WAITING||st==MTP_CONNECTED,link=mtp_link;mtp_drawn=st;mtp_link_drawn=link;
  if(st==MTP_CONNECTED){
   text(290,268,900,T("Status: connected to the computer"),1,GREEN);
   text(290,300,900,T("Open \"Nintendo Switch 2\" on the computer. USB stays on in the rest of NUPlay until you exit."),0,MUTED);
   draw_mtp_copy();
  }else if(on){
   text(290,268,900,T("Status: waiting for the computer"),1,CYAN);
   text(290,300,900,T("Use the USB-C port on the bottom of the console and a USB data cable."),0,MUTED);
   /* the raw usb:ds state (UsbState) tells a cable or port without data from a computer that does not set the device up */
   if(mtp_error)snprintf(v,sizeof(v),T("USB error %08X, trying again"),(unsigned)mtp_error);
   else snprintf(v,sizeof(v),T("USB state %d (highest %d): %s"),link,mtp_top,link<=UsbState_Detached?T("no connection seen"):link<=UsbState_Powered?T("power only, no data from the computer"):link==UsbState_Suspended?T("suspended by the computer"):T("the computer is setting it up"));
   text(274,412,950,v,1,CYAN);
  }else if(st==MTP_FAILED){
   snprintf(v,sizeof(v),T("Status: USB could not start (%08X)"),(unsigned)mtp_error);text(290,268,900,v,1,RED);
   text(290,300,900,T("Press A to try again."),0,MUTED);
  }else{
   text(290,268,900,T("Status: not running"),1,MUTED);
   text(290,300,900,T("Press A to show the SD card on a computer."),0,MUTED);
  }
  if(xfer_row==2&&mtp_line()!=3)xfer_row=1;
  if(mtp_line()==3){panel(530,336,250,42,12,content_focus&&xfer_row==2);text(546,mid(336,42,1),220,T("Y  Cancel copy"),1,WHITE);}
  panel(290,336,220,42,12,content_focus&&xfer_row==1);
  text(306,mid(336,42,1),190,on?T("A  Stop MTP"):T("A  Start MTP"),1,WHITE);
 }
}
/* Emulators: the systems (their icons, L/R), the chosen one's games with their covers, and what it has (its emulator, a BIOS) */
#define EMU_COLS 6
#define EMU_ROWS 2
#define EMU_PAGE (EMU_COLS*EMU_ROWS)
#define EMU_TILE 58
#define EMU_STEP 76
static const char *sd_less(const char *p){size_t n=strlen(SD_PREFIX);return strncmp(p,SD_PREFIX,n)?p:p+n;}
/* an image of iw x ih pixels (RGBA) fitted in w x h, smoothly, with rounded corners */
static void art_draw_wh(const uint32_t *img,int iw,int ih,int x,int y,int w0,int h0,int radius){int xx=sp(x),yy=sp(y),w=sp(x+w0)-xx,h=sp(y+h0)-yy;float rr=radius*UI_SCALE;
 for(int j=0;j<h;j++)for(int i=0;i<w;i++){float dx=fmaxf(fmaxf(rr-i-.5f,i+.5f-(w-rr)),0),dy=fmaxf(fmaxf(rr-j-.5f,j+.5f-(h-rr)),0);unsigned mask=coverage(.5f+rr-sqrtf(dx*dx+dy*dy));if(!mask)continue;
  float fx=fmaxf(0,fminf(iw-1,(i+.5f)*iw/w-.5f)),fy=fmaxf(0,fminf(ih-1,(j+.5f)*ih/h-.5f));int ix=(int)fx,iy=(int)fy,nx=ix+1<iw?ix+1:ix,ny=iy+1<ih?iy+1:iy;unsigned u=(unsigned)((fx-ix)*255),v=(unsigned)((fy-iy)*255);
  uint32_t a=img[iy*iw+ix],b=img[iy*iw+nx],c=img[ny*iw+ix],d=img[ny*iw+nx];uint32_t rgb=mix(mix(a,b,u),mix(c,d,u),v);unsigned alpha=(((a>>24)*(255-u)+(b>>24)*u)*(255-v)+((c>>24)*(255-u)+(d>>24)*u)*v)/65025;pixel_hd(xx+i,yy+j,rgb,mask*alpha/255);}}
static void emu_icon_draw(int k,int x,int y,int size){
 if(!emu_icon_px[k]){int w=0,h=0;unsigned char *v=image_decode(emu_systems[k].icon,emu_systems[k].icon_len,&w,&h);
  if(v&&w==128&&h==128&&(emu_icon_px[k]=malloc(128*128*4)))memcpy(emu_icon_px[k],v,128*128*4);if(v)image_free(v);}
 if(emu_icon_px[k])art_draw_hd(emu_icon_px[k],128,x,y,size,size/5);else{panel(x,y,size,size,12,0);text(x+6,y+size/2-12,size-10,emu_systems[k].tag,0,WHITE);}
}
static void draw_emus(void){
 char v[400];const EmuSystem *s=&emu_systems[emu_sys];
 aurora_heading(274,116,T("Emulators"),C(181,162,255));
 snprintf(v,sizeof(v),"%s   %s/",s->name,sd_less(s->folder));text(560,124,680,v,0,MUTED);
 /* the systems: L / R, or a touch */
 for(int k=0;k<EMU_SYSTEMS;k++){int x=274+k*EMU_STEP;
  panel(x-6,164,EMU_TILE+12,EMU_TILE+12,14,k==emu_sys&&content_focus&&(emu_top||!emu_list.n));
  emu_icon_draw(k,x,170,EMU_TILE);if(k==emu_sys)rect(x+4,229,EMU_TILE-8,3,ACCENT,255);}
 text(274+EMU_SYSTEMS*EMU_STEP+4,186,220,"L / R",0,MUTED);
 /* what it has */
 /* (no emulator's name on the screen: ready, or Not Installed) */
 int bios_missing=emu_have&&s->kind==EMU_OWN&&s->bios>0&&!emu_list.bios;
 if(s->kind!=EMU_OWN||!emu_have||s->bios<0)snprintf(v,sizeof(v),T("%s   %d game%s"),emu_have?T("Emulator ready"):T("Not Installed"),emu_list.n,emu_list.n==1?"":"s");
 else if(emu_list.bios)snprintf(v,sizeof(v),T("Emulator ready   BIOS: %s   %d game%s"),emu_list.bios_name,emu_list.n,emu_list.n==1?"":"s");
 else if(bios_missing)snprintf(v,sizeof(v),T("Emulator ready   BIOS: missing (put yours in %s/bios/)   %d game%s"),sd_less(s->folder),emu_list.n,emu_list.n==1?"":"s");
 else snprintf(v,sizeof(v),T("Emulator ready   BIOS: the emulator's own   %d game%s"),emu_list.n,emu_list.n==1?"":"s");
 panel(266,244,976,32,10,0);
 text(278,mid(244,32,0),950,v,0,emu_have&&!bios_missing?GREEN:RED);
 /* the games: covers, two a frame read */
 int base=emu_pos/EMU_PAGE*EMU_PAGE,loads=0;
 for(int i=base;i<emu_list.n&&i<base+EMU_PAGE;i++){int c=(i-base)%EMU_COLS,r=(i-base)/EMU_COLS,x=270+c*160,y=284+r*164,box=128;
  EmuGame *g=&emu_list.g[i];EmuCover *cv=&emu_covers[i];
  if(!cv->tried&&g->cover[0]&&loads<2){emu_cover_load(i);loads++;}
  if(!cv->tried&&g->cover[0])dirty=1;
  aurora_card(x,y,152,158,i==emu_pos&&content_focus&&!emu_top,C(181,162,255));
  int bx=x+12,by=y+6;
  if(cv->px){int dw=box,dh=box;if(cv->w>cv->h)dh=box*cv->h/cv->w;else dw=box*cv->w/cv->h;art_draw_wh(cv->px,cv->w,cv->h,bx+(box-dw)/2,by+(box-dh)/2,dw,dh,8);}
  else{panel(bx+14,by+6,box-28,box-12,12,0);emu_icon_draw(emu_sys,bx+(box-56)/2,by+24,56);text(bx+(box-textwidth(g->ext,0))/2,by+88,box,g->ext,0,MUTED);}
  if(g->crypt){const char *c=g->crypt==EMU_CRYPT?T("ENCRYPTED"):T("DECRYPTED");rect(bx,by,box,22,BG,225);text(bx+(box-textwidth(c,0))/2,mid(by,22,0),box,c,0,g->crypt==EMU_CRYPT?RED:GREEN);}
  text(x+10,y+129,134,g->name,0,i==emu_pos?WHITE:MUTED);}
 if(!emu_list.n){text(274,300,950,T("No games yet."),1,WHITE);
  snprintf(v,sizeof(v),T("Copy them to %s/ (a game in a folder of its own works too)."),sd_less(s->folder));text(274,344,950,v,0,MUTED);
  text(274,372,950,T("Their covers: covers/<the game's name>.png or .jpg (the build script's --covers fetches them)."),0,MUTED);
  if(s->kind==EMU_OWN&&s->bios>=0){text(274,400,950,T("A BIOS you have dumped from your console goes in its bios/ folder."),0,MUTED);
  text(274,428,950,s->bios>0?T("This emulator needs it: it has none of its own."):T("Without one, the emulator uses its own (where it has one)."),0,MUTED);}}
 if(!emu_have)text(274,608,950,T("Not Installed"),0,RED);
 else if(emu_msg[0])text(274,608,950,T(emu_msg),0,RED);
 else if(emu_list.n&&emu_list.g[emu_pos].crypt==EMU_CRYPT)text(274,608,950,T("This game is encrypted and can't be opened: only decrypted games work."),0,RED);
 else if(emu_list.n){EmuGame *g=&emu_list.g[emu_pos];snprintf(v,sizeof(v),"%s   (%s, %d / %d)",g->name,g->ext,emu_pos+1,emu_list.n);text(274,608,950,v,0,WHITE);}
}
/* the five buttons at the bottom, as drawn and as touched */
static void bar_for(const char **lab,uint64_t *btn){
 const uint64_t A=HidNpadButton_A,X=HidNpadButton_X,Y=HidNpadButton_Y,B=HidNpadButton_B,P=HidNpadButton_Plus,M=HidNpadButton_Minus,ZR=HidNpadButton_ZR,R=HidNpadButton_R;
#define BAR(a,b,c,d,e,f,g,h,i,j) do{lab[0]=a;btn[0]=b;lab[1]=c;btn[1]=d;lab[2]=e;btn[2]=f;lab[3]=g;btn[3]=h;lab[4]=i;btn[4]=j;}while(0)
 if(busy)BAR("",0,"",0,"",0,T("B Cancel"),B,T("+ Exit"),P);
 else if(!content_focus)BAR(T("A Enter"),A,"",0,"",0,tab?T("B Games"):"",tab?B:0,T("+ Exit"),P);
 else if(tab==0)BAR(T("A Open"),A,T("- Play"),M,T("Y Refresh"),Y,"R Switch 1",R,T("+ Exit"),P);
 else if(tab==SWITCH1_TAB)BAR(ns1_have?T("A Play"):"",ns1_have?A:0,ns1_wait?T("X Put back"):"",ns1_wait?X:0,T("Y Refresh"),Y,T("B Games"),B,T("+ Exit"),P);
 else if(tab==5)BAR(T("A Change"),A,T("X Animations"),X,T("Y GPU"),Y,T("B Games"),B,T("+ Exit"),P);
 else if(tab==TRANSFER_TAB)BAR(!xfer_mode?(xfer.on?T("A Stop FTP"):T("A Start FTP")):mtp_have?(xfer_row==2?T("A Cancel copy"):mtp_running?T("A Stop MTP"):T("A Start MTP")):"",!xfer_mode||mtp_have?A:0,T("X FTP / MTP"),X,xfer_mode==1&&mtp_line()==3?T("Y Cancel copy"):"",xfer_mode==1&&mtp_line()==3?Y:0,T("B Games"),B,T("+ Exit"),P);
 else if(tab==EMU_TAB)BAR(!emu_list.n?"":emu_top?T("A Games"):T("A Play"),emu_list.n?A:0,T("L/R System"),0,T("Y Refresh"),Y,T("B Games"),B,T("+ Exit"),P);
 else if((tab==2||tab==3)&&detail)BAR(can_play?T("A Play video"):"",can_play?A:0,T("- Play game"),M,"",0,T("B Close"),B,T("+ Exit"),P);
 else if(tab==2||tab==3)BAR(T("A Details"),A,T("- Play"),M,T("Y Read contents"),Y,T("B Games"),B,T("+ Exit"),P);
 else if(tab==4)BAR(T("A Play"),A,T("X Verify SHA-256"),X,T("ZR Audit modules"),ZR,T("B Games"),B,T("+ Exit"),P);
 else if(tab==7)BAR(T("A Play"),A,T("X Next file"),X,T("Y Refresh"),Y,T("B Games"),B,T("+ Exit"),P);
 else if(tab==1)BAR(T("A Play"),A,T("X Language"),X,T("Y Read contents"),Y,T("B Games"),B,T("+ Exit"),P);
 else BAR(T("A Play"),A,T("L/R Tabs"),0,T("Y Read contents"),Y,T("B Games"),B,T("+ Exit"),P);
#undef BAR
}
static void draw(void){
 memcpy(screen,bg,W*H*4);
 panel(24,20,1232,72,16,0);
 panel(46,32,37,37,11,1);
 for(int yy=41;yy<60;yy++){
  pixel_hd(sp(53),sp(yy),ACCENT,255);
  pixel_hd(sp(67),sp(yy),ACCENT,255);
  int dx=(yy-41)*12/19;
  pixel_hd(sp(53+dx+1),sp(yy),ACCENT,255);
 }
 text(92,17,220,"NUPlay",2,WHITE);
 text(92,59,200,"A U R O R A",0,CYAN);
 {const char *sections[]={"Switch 2","Switch 1",T("Emulators"),T("Transfer"),T("Settings")};
  int section=side_index(tab);
  if(section>=0&&section<5)text(316,mid(20,72,1),650,sections[section],1,MUTED);}
 chip(1104,37,132,"v" AURORA_VERSION,MUTED);
 panel(24,108,208,536,18,0);
 text(44,123,175,T("LIBRARY"),0,QUIET);
 rect(44,151,168,1,LINE,200);
 {int gt=game_tab_index(tab)>=0;const char *side[SIDE_N]={"Switch 2","Switch 1",T("Emulators"),T("Transfer"),T("Settings")};for(int i=0;i<SIDE_N;i++){int y=164+i*40,on=i==side_index(tab);if(on)panel(36,y,184,37,12,!content_focus);if(on)rect(40,y+6,3,25,ACCENT,255);text(54,mid(y,37,1),150,side[i],1,on?(content_focus?WHITE:ACCENT):NAV);}
  if(gt){Artwork *ga=art_get(selected);text(54,376,155,ga&&ga->title[0]?ga->title:selected>=0&&selected<narch?files[selected]:"",0,CYAN);}}
 draw_mtp_line();
 rect(44,484,168,1,LINE,220);
 if(game_tab_index(tab)>=0){text(44,490,170,T("L/R  Tabs"),0,MUTED);text(44,512,170,T("A  Play"),0,CYAN);text(44,534,170,T("B  Back to games"),0,MUTED);}
 else if(tab==5){text(44,490,170,content_focus?T("LEFT  Sidebar"):T("RIGHT  Settings"),0,MUTED);text(44,512,170,T("B  Back to games"),0,MUTED);}
 else if(tab==EMU_TAB){text(44,490,170,content_focus?T("LEFT  Sidebar"):T("RIGHT  Games"),0,MUTED);text(44,512,170,T("A  Play"),0,CYAN);text(44,534,170,T("L/R  System"),0,MUTED);}
 else if(tab==TRANSFER_TAB){text(44,490,170,xfer_mode==1?T("Copy files to the"):T("Send .nup files"),0,MUTED);text(44,512,170,xfer_mode==1?T("SD card by USB"):T("from a computer"),0,MUTED);text(44,534,170,T("B  Back to games"),0,MUTED);}
 else{text(44,490,170,content_focus?T("LEFT  Sidebar"):T("RIGHT  Games"),0,MUTED);text(44,512,170,T("A  Open the game"),0,MUTED);text(44,534,170,T("-  Play it"),0,CYAN);}
 text(44,564,175,"Aurora " AURORA_VERSION,0,CYAN);
 text(44,586,175,"@amariscalc",0,MUTED);
 text(44,608,175,"@Riky_Xerez",0,MUTED);
 panel(248,108,1008,536,20,0);
 char v[256],s[256];
 if(tab==0){
  aurora_heading(274,125,"Switch 2",ACCENT);
  snprintf(v,sizeof(v),T("%d game%s on the SD card  /  %s"),narch<0?0:narch,narch==1?"":"s",grid?T("Cover view"):T("List view"));
  text(274,174,920,v,0,MUTED);
  int base=selected<0?0:(selected/8)*8;
  for(int i=base;i<narch&&i<base+8;i++){
   Artwork *a=art_get(i);
   const char *name=a&&a->title[0]?a->title:files[i];
   if(grid){
    int j=i-base,x=270+(j%4)*240,y=207+(j/4)*210;
    aurora_card(x,y,230,199,i==selected&&content_focus,ACCENT);
    card_cover(a,x+6,y+6,218,137,"NUP",1);
    text(x+12,y+144,206,name,1,WHITE);
    if(a&&a->ok){fmt_size(v,sizeof(v),a->size);text(x+12,y+169,206,v,0,MUTED);}
   }else{
    int y=211+(i-base)*48;
    aurora_card(270,y,960,44,i==selected&&content_focus,ACCENT);
    if(a&&a->art)art_draw_cover(a->pixels,THUMB,280,y+2,40,40,9);
    else{panel(280,y+2,40,40,9,0);text(280+(40-textwidth("NUP",0))/2,mid(y+2,40,0),40,"NUP",0,MUTED);}
    text(332,mid(y,42,1),700,name,1,WHITE);
    text(1090,mid(y,42,0),120,i==selected?T("A Open"):"NUP",0,MUTED);
   }
  }
  if(narch<0)text(274,237,950,T("Cannot open archives directory"),1,RED);
  else if(!narch)text(274,237,950,T("No NUP archives found"),1,MUTED);
 }
 else if(game_tab_index(tab)>=0){draw_game_header();
  if(tab==1)draw_overview();
  else if(tab==7)draw_run();
  else if(tab==2||tab==3){int count=count_visible();
   if(!index_ok)text(274,290,920,busy?T("Reading the game's contents..."):T("Y  Read the game's contents"),1,MUTED);
   else{snprintf(v,sizeof(v),T("%d item%s%s"),count,count==1?"":"s",nr==ROW_CAP?T("  /  display limit reached"):tab==3?T("  /  A: technical details"):"");text(274,270,910,v,0,MUTED);
    int base=(listpos/LIST_ROWS)*LIST_ROWS;for(int i=base;i<count&&i<base+LIST_ROWS;i++){Row *r=row_at(i);if(!r)break;int y=294+(i-base)*56;aurora_card(270,y,960,50,i==listpos&&content_focus,ACCENT);int indent=tab==2?(int)r->depth*16:0;indent=clampi(indent,0,170);text(286+indent,mid(y,48,1),650-indent,r->name,1,WHITE);if(r->dir)strcpy(v,T("FOLDER"));else{fmt_size(s,sizeof(s),r->bytes);snprintf(v,sizeof(v),"%s  %.64s",r->codec?"ZSTD":"RAW",s);}text(1208-textwidth(v,0),mid(y,48,0),260,v,0,MUTED);}
    if(count==0)text(274,320,920,T("No matching files"),1,MUTED);}
   if(detail){Row *r=row_at(listpos);if(r){rect(316,218,870,384,C(1,5,14),255);panel(316,218,870,384,24,1);text(340,233,822,r->name,2,WHITE);fmt_size(v,sizeof(v),r->bytes);snprintf(s,sizeof(s),"%s  |  %s",r->dir?T("Directory"):r->codec?"Zstandard":"Raw",v);text(340,289,822,s,1,MUTED);for(int j=0;j<5;j++)text(340,337+j*39,822,selected_info.line[j],0,j==0?CYAN:WHITE);text(340,565,822,can_play?T("A Play / B Close"):T("B Close details"),0,CYAN);}}}
  else{text(274,276,930,T(state),1,verified?GREEN:index_ok?CYAN:RED);panel(266,316,964,200,20,0);text(290,330,900,busy?T("Checking SHA-256"):T("Full content verification"),1,WHITE);snprintf(v,sizeof(v),T("File %" PRIu64 " / %" PRIu64),cur_file,total_files);text(290,370,900,v,1,MUTED);double frac=total_files?((double)(cur_file?cur_file-1:0)+(cur_total?(double)cur_done/cur_total:0))/total_files:0;if(verified)frac=1;frac=fmin(fmax(frac,0),1);rect(290,420,912,12,SURFACE,255);rect(290,420,(int)(912*frac),12,CYAN,255);snprintf(v,sizeof(v),T("%.0f%% by file count%s"),100*frac,busy?T("  |  B cancel"):"");text(290,446,900,v,0,MUTED);text(274,540,950,T("X  Verify every file (SHA-256)     ZR  Audit the modules (modules.log)"),0,WHITE);}
 }
 else if(tab==SWITCH1_TAB){aurora_heading(274,125,"Switch 1",C(255,154,137));int ready=0;for(int i=0;i<ns1_count;i++)ready+=ns1_ready[i];snprintf(v,sizeof(v),T("%d game%s, %d unpacked  /  Cover view"),ns1_count,ns1_count==1?"":"s",ready);text(274,174,420,v,0,MUTED);
  if(ns1_status[0])text(700,174,530,T(ns1_status),0,CYAN);else if(!ns1_have)text(700,174,530,T("Not Installed"),0,RED);else if(ns1_wait)text(700,174,530,T("The last game was not put back: press X"),0,RED);
  int base=ns1_pos/8*8;
  for(int i=base;i<ns1_count&&i<base+8;i++){
   int j=i-base,x=270+(j%4)*240,y=207+(j/4)*210;
   aurora_card(x,y,230,199,i==ns1_pos&&content_focus,C(255,154,137));
   Artwork *a=ns1_cover(i,base);
   card_cover(a,x+6,y+6,218,137,"Switch 1",1);
   ns1_title(i,s,sizeof(s));
   text(x+12,y+144,206,s,1,WHITE);
   const char *kind=ns1_kind(ns1_files[i]);
   if(ns1_ready[i]&&!ns1_ends(ns1_files[i],".nuplay"))snprintf(s,sizeof(s),T("%s - Ready"),kind);
   else snprintf(s,sizeof(s),"%s",ns1_ready[i]?T("Ready"):kind);
   text(x+12,y+169,206,s,0,ns1_ready[i]?GREEN:MUTED);
  }
  if(!ns1_count){text(274,245,920,T("No NSP / NSZ / XCI files found"),1,MUTED);text(274,300,940,T("Copy them to /switch/GAMES/Switch1/ (whole, or in parts: .001, .002...); your prod.keys to /switch/."),0,MUTED);}}
 else if(tab==TRANSFER_TAB)draw_transfer();
 else if(tab==EMU_TAB)draw_emus();
 else if(tab==6){aurora_heading(274,125,"Homebrew applications",GREEN);text(274,174,920,"Separate from archives / standard hbmenu launch",0,MUTED);int base=hbpos/7*7;for(int i=base;i<hb.count&&i<base+7;i++){int y=212+(i-base)*48;aurora_card(270,y,960,44,i==hbpos,GREEN);text(286,y+5,800,hb.names[i],1,WHITE);text(1120,y+8,100,"NRO",0,MUTED);}if(!hb.count)text(274,245,920,"No NROs in homebrew/",1,MUTED);text(274,570,920,hbstate,0,CYAN);text(274,600,920,"A Launch / Y Refresh / B Back",0,MUTED);}
 else if(tab==5){
  aurora_heading(274,125,T("Settings"),C(181,162,255));
  const uint32_t accents[SET_N]={C(255,154,137),ACCENT,C(181,162,255),GREEN};
  const char *title[SET_N]={ui_lang==LANG_ES?"Idioma / Language: Español":"Idioma / Language: English",grid?T("Library: cover view"):T("Library: list view"),motion?T("Animations: on"):T("Animations: off"),want_gpu?T("GPU on next start"):T("Framebuffer on next start")};
  const char *note[SET_N]={T("Press A to change the language"),T("Switch between layouts"),T("The opening, and screen changes with the GPU"),using_gpu?T("Active: EGL / GLES"):T("Active: framebuffer")};
  for(int i=0;i<SET_N;i++){int y=SET_Y+i*SET_STEP;
   aurora_setting(274,y,956,SET_H,content_focus&&i==set_pos,accents[i]);
   text(295,y+9,900,title[i],1,WHITE);text(295,y+42,900,note[i],0,MUTED);}
  panel(274,526,956,106,14,0);
  snprintf(v,sizeof(v),"%s  /  %s: %s",AURORA_NAME " " AURORA_VERSION,T("Developers"),AURORA_AUTHOR);text(295,546,900,v,1,CYAN);
  text(295,586,900,T("Third-party licenses: /switch/NUPlay/THIRD_PARTY_NOTICES.txt"),0,MUTED);}
 panel(24,660,1232,42,12,0);
 const char *actions[5];uint64_t btns[5];bar_for(actions,btns);
 for(int i=0;i<5;i++){int x=36+i*244;panel(x,664,232,34,9,i==0&&actions[i][0]);text(x+14,mid(664,34,0),206,actions[i],0,i==0?WHITE:MUTED);}
}
#ifdef UI_PREVIEW
#include "intro.h"
#endif
static int graphics_init(void){screen=malloc(W*H*4);bg=malloc(W*H*4);cover=malloc(COVER*COVER*4);if(!screen||!bg||!cover)return 0;for(int f=0;f<3;f++){glyphs[f]=malloc(GLYPH_COUNT*GLYPH_W*GLYPH_H);if(!glyphs[f])return 0;size_t n=0;for(size_t i=0;i<rlelen[f];i+=2){size_t k=rle[f][i];if(k>GLYPH_COUNT*GLYPH_W*GLYPH_H-n)return 0;memset(glyphs[f]+n,rle[f][i+1],k);n+=k;}if(n!=GLYPH_COUNT*GLYPH_W*GLYPH_H)return 0;}
 for(int y=0;y<H;y++)for(int x=0;x<W;x++){
  float lx=x/UI_SCALE,ly=y/UI_SCALE;
  float dx=(lx-960.0f)/760.0f;
  float dy=(ly+72.0f)/420.0f;
  float d=sqrtf(dx*dx+dy*dy);
  float f=fmaxf(0.0f,1.0f-d/0.95f);
  f=f*f*(3.f-2.f*f);
  int rr=(int)(8+(16-8)*f+0.5f);
  int gg=(int)(13+(35-13)*f+0.5f);
  int bb=(int)(23+(55-23)*f+0.5f);
  bg[y*W+x]=C(rr,gg,bb);
 }
 return 1;}
static void graphics_free(void){art_clear();free(screen);free(bg);free(cover);for(int i=0;i<3;i++)free(glyphs[i]);}
#ifndef UI_PREVIEW
static Framebuffer fb;
static int fb_width=W,fb_height=H;
#include "gpu.h"
/* rename() does not replace a file on the console: the old one is removed first. A save cut in between leaves settings.tmp whole,
 * and it is read instead. */
static void input_log(const char *kind,uint64_t k,int x,int y);
static void prefs_load(void){
 FILE *f=fopen(ROOT "/settings.cfg","r");if(!f)f=fopen(ROOT "/settings.tmp","r");if(!f)return;
 int a,b,c,d,e,n=fscanf(f,"%d %d %d %d %d",&a,&b,&c,&d,&e);
 if(n>=3){grid=!!a;want_gpu=!!c;}
 if(n==5)motion=!!b;  /* (older files: from before the opening, and changes to them were lost; animations start on) */
 if(n>=4&&d>=0&&d<LANGS)ui_lang=d;
 fclose(f);
}
static void prefs_save(void){
 FILE *f=fopen(ROOT "/settings.tmp","w");int ok=0;
 if(f){ok=fprintf(f,"%d %d %d %d 1\n",grid,motion,want_gpu,ui_lang)>0;if(fclose(f))ok=0;}
 if(ok){remove(ROOT "/settings.cfg");ok=!rename(ROOT "/settings.tmp",ROOT "/settings.cfg");}
 input_log(ok?"settings saved":"settings NOT saved",0,motion,ui_lang);
}
static FILE *inputfile;
static int touch_press(int *x,int *y){
 HidTouchScreenState ts={0};
 int down=hidGetTouchScreenStates(&ts,1)>0&&ts.count>0;
 int fresh=down&&!touch_down;touch_down=down;
 if(fresh){*x=(int)ts.touches[0].x;*y=(int)ts.touches[0].y;}
 return fresh;
}
static int present(void);
static void xfer_stop(void);
#include "intro.h"
static void input_log(const char *kind,uint64_t k,int x,int y){if(inputfile){fprintf(inputfile,"%s mask=%016" PRIx64 " x=%d y=%d\n",kind,k,x,y);fflush(inputfile);}}
static void hb_refresh(void){hb_scan(ROOT "/homebrew",&hb);hbpos=0;snprintf(hbstate,sizeof(hbstate),"%d application(s) / homebrew folder",hb.count);dirty=1;}
static __attribute__((unused)) int hb_launch(void){char path[600];if(hbpos<0||hbpos>=hb.count)return 0;if(!hb_path(path,sizeof(path),ROOT "/homebrew",hb.names[hbpos])||!hb_valid(path)){snprintf(hbstate,sizeof(hbstate),"Invalid or missing NRO");dirty=1;return 0;}if(!envHasNextLoad()){snprintf(hbstate,sizeof(hbstate),"Current loader does not support next-load");dirty=1;return 0;}Result rc=envSetNextLoad(path,path);if(R_FAILED(rc)){snprintf(hbstate,sizeof(hbstate),T("Next-load failed: %08X"),(unsigned)rc);dirty=1;return 0;}input_log("homebrew handoff requested",0,hbpos,0);return 1;}

/* A game of /switch/GAMES through the game loader: its folder's game.cfg brought up to date (gameconf.txt), what NUPlay 0.31 left
 * there removed, then the loader started with the NUP file, NUPlay to come back to, and the room its settings ask for. */
static int run_launch_loader(void){
 if(!run_game_ok){snprintf(run_msg,sizeof(run_msg),T("This NUP can't be run: %s"),T(run_game.why));dirty=1;return 0;}
 if(!envHasNextLoad()){snprintf(run_msg,sizeof(run_msg),"Current loader does not support next-load (start from hbmenu)");dirty=1;return 0;}
 mkdir(LOADER_DIR,0777);mkdir(run_home,0777);
 char argv[1200];GameCfg c;int cfg=game_cfg(run_home,run_game.home_hex,&c,1);uint64_t old=game_old_files(run_home,1);
 FILE *rl=fopen(ROOT "/run.log","a");
 if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] game archive=%s folder=%s game.cfg=%s mine=[%s] known=[%s]%s\n",(long long)t,files[selected],run_game.home_hex,cfg?"ok":"NOT WRITTEN",c.mine,c.known,old?" (0.31's map and cache removed)":"");}
 if(!game_args(argv,sizeof(argv),LOADER_NRO,run_nup,ROOT "/NUPlay.nro",c.room)){if(rl)fclose(rl);snprintf(run_msg,sizeof(run_msg),"The launch line is too long (a shorter file name?)");dirty=1;return 0;}
 Result r=envSetNextLoad(LOADER_NRO,argv);
 if(rl){fprintf(rl,"  %s\n  envSetNextLoad rc=%08X\n",argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(run_msg,sizeof(run_msg),T("Next-load failed: %08X"),(unsigned)r);dirty=1;return 0;}
 input_log("game loader handoff requested",0,selected,0);return 1;
}
static int run_launch(void){
 if(selected<0||selected>=narch)return 0;
 run_refresh();PortStatus *p=&run_port;
 if(run_loader)return run_launch_loader();
 if(!getenv("NUPLAY_PORTS")){snprintf(run_msg,sizeof(run_msg),"The NUP loader is missing: copy switch/GAMES/.nx2/ from the NUPlay SD ZIP again");dirty=1;return 0;}
 if(!index_ok){snprintf(run_msg,sizeof(run_msg),"Read the archive index first (Overview, A)");dirty=1;return 0;}
 if(!p->nro_ok){snprintf(run_msg,sizeof(run_msg),"Port program missing or invalid NRO: build it on the PC");dirty=1;return 0;}
 if(!p->romfs_ok){snprintf(run_msg,sizeof(run_msg),"Game files (romfs.bin) missing: install the port with the PC script");dirty=1;return 0;}
 if(!envHasNextLoad()){snprintf(run_msg,sizeof(run_msg),"Current loader does not support next-load (start from hbmenu)");dirty=1;return 0;}
 FILE *rl=fopen(ROOT "/run.log","a");
 if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] launch archive=%s port=%s nro=%s plan=%s\n",(long long)t,p->archive,p->slug,p->nro,rp_summary[0]?rp_summary:"(not analyzed)");fflush(rl);}
 port_note_launch(ROOT "/last-port.txt",p);
 Result rc=envSetNextLoad(p->nro,p->nro);
 if(rl){fprintf(rl,"  envSetNextLoad rc=%08X\n",(unsigned)rc);fclose(rl);}
 if(R_FAILED(rc)){snprintf(run_msg,sizeof(run_msg),T("Next-load failed: %08X"),(unsigned)rc);dirty=1;return 0;}
 input_log("port handoff requested",0,selected,0);return 1;
}
/* An emulator's game: the emulator started with the game's file and NUPlay to come back to (run.log says what was asked) */

#include "integrated/multicore.h"


typedef int (*IntegratedRunner)(int, char **);

static IntegratedRunner integrated_runner(const EmuSystem *s)
{
    if (!strcmp(s->name, "Game Boy") ||
        !strcmp(s->name, "Game Boy Color"))
        return nuplay_gb_run;

    if (!strcmp(s->name, "Game Boy Advance"))
        return nuplay_gba_run;

    if (!strcmp(s->name, "Mega Drive"))
        return nuplay_md_run;

    if (!strcmp(s->name, "NES"))
        return nuplay_nes_run;

    if (!strcmp(s->name, "Super Nintendo"))
        return nuplay_snes_run;

    if (!strcmp(s->name, "Saturn"))
        return nuplay_saturn_run;

    return NULL;
}

static int integrated_gb_available(const EmuSystem *s)
{
    return integrated_runner(s) != NULL;
}

static int integrated_gb_launch(const EmuSystem *s, char *game)
{
    char home[1024];

    snprintf(home, sizeof(home), "home=%s", s->folder);

    char *args[] = {
        "NUPlay",
        game,
        home,
        NULL
    };

    /* the emulator runs in here, where nothing would answer the computer */
    xfer_stop();

    int previous_gpu = using_gpu;

#ifdef NX2_GPU
    if (using_gpu)
        gpu_close();
    else
#endif
        framebufferClose(&fb);

    using_gpu = 0;

    int rc = integrated_runner(s)(3, args);

    NWindow *win = nwindowGetDefault();
    if (!win)
        return 1;

    fb_width = W;
    fb_height = H;

#ifdef NX2_GPU
    if (previous_gpu) {
        nwindowSetDimensions(win, W, H);
        using_gpu = gpu_init(win);
    }
#endif

    if (!using_gpu) {
        nwindowSetDimensions(win, W, H);

        Result r = framebufferCreate(
            &fb, win, W, H,
            PIXEL_FORMAT_RGBA_8888, 2
        );

        if (R_FAILED(r)) {
            fb_width = LOG_W;
            fb_height = LOG_H;

            nwindowSetDimensions(win, fb_width, fb_height);

            r = framebufferCreate(
                &fb, win, fb_width, fb_height,
                PIXEL_FORMAT_RGBA_8888, 2
            );
        }

        if (R_FAILED(r))
            return 1;

        r = framebufferMakeLinear(&fb);

        if (R_FAILED(r)) {
            framebufferClose(&fb);
            return 1;
        }
    }

    padConfigureInput(8, HidNpadStyleSet_NpadStandard);
    padInitializeAny(&app_pad);

    snprintf(emu_msg, sizeof(emu_msg),
             T("%s returned (%d)"), s->name, rc);

    dirty = 1;
    return 0;
}

static int emu_launch(void){
 const EmuSystem *s=&emu_systems[emu_sys];
 if(emu_pos<0||emu_pos>=emu_list.n)return 0;
 if(integrated_gb_available(s)){
    char game[900];
    snprintf(game,sizeof(game),"%s/%s",
             s->folder,emu_list.g[emu_pos].rel);
    return integrated_gb_launch(s,game);
 }

 if(!emu_have){snprintf(emu_msg,sizeof(emu_msg),"Not Installed");dirty=1;return 0;}
 if(emu_list.g[emu_pos].crypt==EMU_CRYPT){emu_msg[0]=0;input_log("3DS game encrypted: not opened",0,emu_pos,0);dirty=1;return 0;}  /* (the line under the list says so) */
 if(!envHasNextLoad()){snprintf(emu_msg,sizeof(emu_msg),"Current loader does not support next-load (start from hbmenu)");dirty=1;return 0;}
 char game[900],argv[2000];snprintf(game,sizeof(game),"%s/%s",s->folder,emu_list.g[emu_pos].rel);
 int ok;
 if(s->kind==EMU_RETROARCH)ok=snprintf(argv,sizeof(argv),"\"%s\" \"%s\"",emu_nro,sd_less(game))<(int)sizeof(argv);
 else ok=emu_args(argv,sizeof(argv),emu_nro,game,s->folder,ROOT "/NUPlay.nro");
 if(!ok){snprintf(emu_msg,sizeof(emu_msg),"The launch line is too long (a shorter file name?)");dirty=1;return 0;}
 Result r=envSetNextLoad(emu_nro,argv);
 FILE *rl=fopen(ROOT "/run.log","a");if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] %s game=%s\n  %s\n  envSetNextLoad rc=%08X\n",(long long)t,s->name,emu_list.g[emu_pos].rel,argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(emu_msg,sizeof(emu_msg),T("Next-load failed: %08X"),(unsigned)r);dirty=1;return 0;}
 FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fprintf(b,"emulators %d %d\n",emu_sys,emu_pos);fclose(b);}  /* (NUPlay opens there again) */
 input_log("emulator handoff requested",0,emu_pos,0);return 1;
}
static void boot_note(void){
 char a[300],s[100];time_t when;if(!port_last_launch(ROOT "/last-port.txt",a,sizeof(a),s,sizeof(s),&when))return;
 PortStatus p;port_status(ROOT "/ports.txt",a,&p);
 if(strcmp(p.slug,s)){snprintf(p.slug,sizeof(p.slug),"%s",s);snprintf(p.home,sizeof(p.home),SD_PREFIX "/" PORT_TOOL "/%s",s);}
 char cp[320];snprintf(cp,sizeof(cp),"%s/crash.txt",p.home);struct stat st;
 if(!stat(cp,&st)&&st.st_mtime>=when){snprintf(state,sizeof(state),T("Last port run (%.40s) wrote crash.txt - see Run NUP"),s);report("boot: crash.txt newer than last launch for %s\n",s);}
 else snprintf(state,sizeof(state),T("Last port launched: %.40s (no crash.txt since)"),s);
}
static void xfer_start(void);static void xfer_stop(void);static void refresh_archives(void);
static void change_tab(int t){int was_game=game_tab_index(tab)>=0;if(tab!=t)transition=now();tab=t;detail=0;can_play=0;content_focus=0;listpos=0;dirty=1;if(xfer_rescan&&t!=TRANSFER_TAB&&game_tab_index(t)<0){int target=t;xfer_rescan=0;refresh_archives();if(tab!=target)change_tab(target);return;}if(t==6)hb_refresh();if(t==EMU_TAB){emu_top=0;emu_refresh();}if(t==TRANSFER_TAB)xfer_row=0;if(t==SWITCH1_TAB)ns1_refresh_ui();
 if(t==TRANSFER_TAB)mtp_refresh();
 if(t==7||(game_tab_index(t)>=0&&!was_game)){if(!was_game)run_msg[0]=0;run_refresh();}}
/* ns1: hand-off (test_switch1.py) */
/* A Switch game: NUPlay Switch 1 started with its file or its unpacked folder (the first time it unpacks the game beside its file,
 * then starts it through kaiHEN's LayeredFS), and NUPlay to come back to; with no game, to put back what the last start moved.
 * run.log says what was asked. */
#ifndef NS1_FLOW_STATE
#define NS1_FLOW_STATE "sdmc:/nx2-flow/.layered"   /* (what a start moved: nx2-flow's state, NUPlay Switch 1's too) */
#define NS1_NX2_STATE "sdmc:/nx2/.layered"        /* (nx2-layered's, put back as well) */
#define NS1_OLD_STATE "sdmc:/nx2-relink/.layered"
#endif
static int ns1_handoff(const char *play,char *msg,size_t cap){
 struct stat st;
 if(stat(NS1_NRO,&st)||!S_ISREG(st.st_mode)){snprintf(msg,cap,"Not Installed");return 0;}
 if(!envHasNextLoad()){snprintf(msg,cap,"Current loader does not support next-load (start from hbmenu)");return 0;}
 char argv[1400];int n=play?snprintf(argv,sizeof(argv),"\"%s\" \"play=%s/%s\" \"menu=%s\"",NS1_NRO,ARCHIVES,play,ROOT "/NUPlay.nro")
                           :snprintf(argv,sizeof(argv),"\"%s\" \"restore\" \"menu=%s\"",NS1_NRO,ROOT "/NUPlay.nro");
 if(n<0||(size_t)n>=sizeof(argv)){snprintf(msg,cap,"The launch line is too long (a shorter file name?)");return 0;}
 Result r=envSetNextLoad(NS1_NRO,argv);
 FILE *rl=fopen(ROOT "/run.log","a");if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] Switch 1 %s\n  %s\n  envSetNextLoad rc=%08X\n",(long long)t,play?play:"(put back)",argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(msg,cap,T("Next-load failed: %08X"),(unsigned)r);return 0;}
 return 1;
}
static int ns1_launch(int restore){
 if(!restore&&(ns1_pos<0||ns1_pos>=ns1_count)){snprintf(ns1_status,sizeof(ns1_status),"No game selected");return 0;}
 if(!ns1_handoff(restore?NULL:ns1_files[ns1_pos],ns1_status,sizeof(ns1_status)))return 0;
 FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fprintf(b,"switch1 %d\n",ns1_pos);fclose(b);}  /* (NUPlay opens there again) */
 input_log(restore?"switch 1 put-back handoff requested":"switch 1 handoff requested",0,ns1_pos,0);return 1;
}
/* When NUPlay opens: what a game started through LayeredFS moved (by NUPlay Switch 1, nx2-flow or nx2-layered) is put back first,
 * by NUPlay Switch 1, which then opens NUPlay again; unless its note says it couldn't be yet (NUPlay says so; X tries again). */
static int ns1_put_back_due(void){
 struct stat st;
 if(stat(NS1_NRO,&st)||!stat(NS1_LEFT,&st))return 0;
 return !stat(NS1_FLOW_STATE,&st)||!stat(NS1_NX2_STATE,&st)||!stat(NS1_OLD_STATE,&st);
}
/* ns1: end */
static void open_game(void){if(selected<0||selected>=narch)return;change_tab(1);content_focus=1;}
#ifndef HOST_TEST
long gethostid(void);  /* (libnx: the console's address on its network) */
#endif
/* the FTP server: started and stopped by its button in Transfer, and on meanwhile in the rest of NUPlay */
static void xfer_start(void){
 xfer_stop();
 memset(&xfer,0,sizeof(xfer));xfer.lfd=xfer.cfd=-1;xfer_net=0;xfer_ip[0]=0;
#ifndef HOST_TEST
 xfer_net=R_SUCCEEDED(socketInitializeDefault());
 if(xfer_net){struct in_addr a;a.s_addr=(in_addr_t)gethostid();snprintf(xfer_ip,sizeof(xfer_ip),"%s",inet_ntoa(a));}
#else
 xfer_net=1;snprintf(xfer_ip,sizeof(xfer_ip),"127.0.0.1");
#endif
 if(!xfer_net){snprintf(xfer.status,sizeof(xfer.status),"No network here (is the console on Wi-Fi?)");return;}
 if(!strcmp(xfer_ip,"127.0.0.1")||!strcmp(xfer_ip,"0.0.0.0")){xfer_stop();snprintf(xfer.status,sizeof(xfer.status),"The console is not on a network: connect it to Wi-Fi first");dirty=1;return;}
 mkdir(ARCHIVES,0777);
 /* (the console, or another homebrew, may have a port taken: then the next one, which the screen shows) */
 int up=ftp_start(&xfer,SD_PREFIX,FTP_USUAL_PORT)||ftp_start(&xfer,SD_PREFIX,FTP_SHELL_PORT)||ftp_start(&xfer,SD_PREFIX,FTP_PORT);
 input_log(up?"transfer: ftp listening":"transfer: ftp failed",0,xfer.port,0);
 if(!up){int port=xfer.port;char why[200];snprintf(why,sizeof(why),"%s",xfer.status);xfer_stop();xfer.port=port;snprintf(xfer.status,sizeof(xfer.status),"%s",why);}
 xfer_drawn=0;dirty=1;
}
static void xfer_stop(void){
 if(xfer.on)ftp_stop(&xfer);
#ifndef HOST_TEST
 if(xfer_net)socketExit();
#endif
 xfer_net=0;xfer.busy=0;xfer.status[0]=0;dirty=1;
}
static void select_archive(int ix){
 if(ix<0||ix>=narch||ix==selected)return;
 selected=ix;rp_short[0]=rp_summary[0]=0;memset(&audit,0,sizeof(audit));package_base=package_update=package_dlc=package_other=0;can_play=0;index_ok=verified=detail=0;archive_size=dir_count=file_count=packages=cur_file=total_files=cur_done=cur_total=0;nr=0;strcpy(state,"Y  Read the contents to check the index");cover_load();dirty=1;
}
static void refresh_archives(void){rp_short[0]=rp_summary[0]=0;memset(&audit,0,sizeof(audit));char keep[sizeof(files[0])]={0};if(selected>=0&&selected<narch)memcpy(keep,files[selected],sizeof(keep));art_clear();narch=scan();selected=narch>0?0:-1;for(int i=0;keep[0]&&i<narch;i++){if(!strcmp(keep,files[i])){selected=i;break;}}package_base=package_update=package_dlc=package_other=0;nr=0;index_ok=verified=0;archive_size=dir_count=file_count=packages=cur_file=total_files=cur_done=cur_total=0;change_tab(0);state[0]=0;cover_load();}
/* once the computer has been quiet for a moment, read again the list on screen; the others are read when they are opened */
static void mtp_poll(void){
 static int changed;if(xfer.changed!=changed){if(xfer.changed>changed){mtp_write_at=now();mtp_stale=xfer_rescan=1;}changed=xfer.changed;}
 if(mtp_copies!=mtp_copies_seen){mtp_copies_seen=mtp_copies;mtp_copy_at=now();}
 if(mtp_writes!=mtp_writes_seen){mtp_writes_seen=mtp_writes;mtp_write_at=now();mtp_stale=xfer_rescan=1;}
 {static double drawn;int line=mtp_line();if(line!=mtp_line_drawn||(line==3&&now()-drawn>(tab==TRANSFER_TAB?0.3:1.0))){drawn=now();dirty=1;}}
 if(!mtp_stale||mtp_op||busy||detail||now()-mtp_write_at<1.5)return;
 mtp_stale=0;int focus=content_focus;
 if(tab==0){xfer_rescan=0;refresh_archives();}
 else if(tab==EMU_TAB)emu_refresh();
 else if(tab==SWITCH1_TAB){int pos=ns1_pos;ns1_refresh_ui();ns1_pos=clampi(pos,0,ns1_count>0?ns1_count-1:0);}
 else return;
 content_focus=focus;dirty=1;
}
static void open_game(void);
/* one row up or down in a grid: the last row may be shorter, and the first and last stay where they are */
static int grid_step(int pos,int count,int cols,int d){
 if(d<0)return pos>=cols?pos-cols:pos;
 return pos+cols<count?pos+cols:pos/cols<(count-1)/cols?count-1:pos;
}
static void setting_change(int row){
 if(row==SET_LANG)ui_lang=(ui_lang+1)%LANGS;
 else if(row==SET_LAYOUT)grid=!grid;
 else if(row==SET_MOTION)motion=!motion;
 else if(row==SET_GPU)want_gpu=!want_gpu;
 prefs_save();dirty=1;
}
static uint64_t touch_action(int x,int y){
 if(y>=664&&y<698){int i=(x-36)/244;if(x<36||i<0||i>=5||x>=36+i*244+232)return 0;const char *l[5];uint64_t b[5];bar_for(l,b);return b[i];}
 if(x>=36&&x<220&&y>=164&&y<164+SIDE_N*40){int i=(y-164)/40;if((y-164)%40<37){change_tab(side_tabs[i]);content_focus=1;}return 0;}
 if(x>=270&&x<1230){
  content_focus=1;dirty=1;
  if(tab==TRANSFER_TAB){
   if(y>=176&&y<212){
    if(x>=274&&x<434){xfer_mode=xfer_row=0;dirty=1;return 0;}
    if(x>=444&&x<604){xfer_mode=1;xfer_row=0;mtp_refresh();dirty=1;return 0;}
   }
   if((!xfer_mode||mtp_have)&&y>=336&&y<378&&x>=290&&x<510){
    xfer_row=1;
    return HidNpadButton_A;
   }
   if(xfer_mode==1&&mtp_line()==3&&y>=336&&y<378&&x>=530&&x<780)return HidNpadButton_Y;
  }
  if(game_tab_index(tab)>=0&&!detail){
   if(x>=1024&&y>=124&&y<182)return HidNpadButton_Minus;
   if(y>=224&&y<258){int i=(x-266)/152;if(i>=0&&i<5&&(x-266)%152<144)change_tab(game_tabs[i]);content_focus=1;return 0;}
  }
  if(tab==7&&y>=274&&y<636)return HidNpadButton_X;
  if(tab==EMU_TAB&&y>=164&&y<240&&x>=268){int k=(x-268)/EMU_STEP;if(k<EMU_SYSTEMS){if(k!=emu_sys)emu_system(k-emu_sys);emu_top=1;}return 0;}
  if(tab==EMU_TAB&&y>=284&&y<284+164*EMU_ROWS&&x>=270&&x<270+160*EMU_COLS){int i=emu_pos/EMU_PAGE*EMU_PAGE+(y-284)/164*EMU_COLS+(x-270)/160;if(i<emu_list.n){content_focus=1;emu_top=0;if(i==emu_pos)return HidNpadButton_A;emu_pos=i;dirty=1;}return 0;}
  if(tab==5&&y>=SET_Y&&y<SET_Y+SET_N*SET_STEP&&(y-SET_Y)%SET_STEP<SET_H){set_pos=(y-SET_Y)/SET_STEP;return HidNpadButton_A;}
  if(tab==0&&grid&&y>=207&&y<617){int col=(x-270)/240,row=(y-207)/210;if(col<4&&row<2&&(x-270)%240<230&&(y-207)%210<199){int i=(selected<0?0:selected/8*8)+row*4+col;if(i<narch){select_archive(i);return HidNpadButton_A;}}}
  if(tab==0&&!grid&&y>=211&&y<595){int i=(selected<0?0:selected/8*8)+(y-211)/48;if((y-211)%48<44&&i<narch){select_archive(i);return HidNpadButton_A;}}
  if((tab==2||tab==3)&&detail){return (y>=535&&can_play)?HidNpadButton_A:0;}
  if((tab==2||tab==3)&&y>=294&&y<294+56*LIST_ROWS){int i=listpos/LIST_ROWS*LIST_ROWS+(y-294)/56;if((y-294)%56<50&&i<count_visible()){listpos=i;dirty=1;return HidNpadButton_A;}}
 }
 return 0;
}
static int present(void){
#ifdef NX2_GPU
 if(using_gpu){float f=motion&&!busy?(float)fmin(1.,0.78+0.23*(now()-transition)/0.18):1.;return gpu_present(1,f);}
#endif
 uint32_t stride=0;unsigned char *p=framebufferBegin(&fb,&stride);if(!p)return 0;if(stride<(unsigned)fb_width*4){framebufferEnd(&fb);return 0;}for(int y=0;y<fb_height;y++){if(fb_width==W)memcpy(p+(size_t)y*stride,screen+(size_t)y*W,W*4);else{uint32_t *dst=(uint32_t*)(p+(size_t)y*stride);float sy=(y+.5f)*H/fb_height-.5f;int iy=(int)sy,ny=iy+1<H?iy+1:iy;unsigned v=(unsigned)((sy-iy)*255);for(int x=0;x<fb_width;x++){float sx=(x+.5f)*W/fb_width-.5f;int ix=(int)sx,nx=ix+1<W?ix+1:ix;unsigned u=(unsigned)((sx-ix)*255);dst[x]=mix(mix(screen[iy*W+ix],screen[iy*W+nx],u),mix(screen[ny*W+ix],screen[ny*W+nx],u),v);}}}framebufferEnd(&fb);return 1;}
static void ui_tick(void){
 {static double at;if(xfer.on&&now()-at>.05){ftp_poll(&xfer,.02);at=now();}}  /* (the server, during a long check) */
 if(busy&&now()-last_draw>.30){last_draw=now();draw();if(!present())cancelled=1;}}
#include "player.h"
static void open_detail(void){
 Row *r=row_at(listpos);can_play=0;memset(&selected_info,0,sizeof(selected_info));if(!r)return;
 if(r->dir)strcpy(selected_info.line[0],T("Directory entry"));
 else if(!index_ok)strcpy(selected_info.line[0],T("Open archive index first"));
 else if(selected>=0&&selected<narch){char p[600];int n=snprintf(p,sizeof(p),"%s/%s",ARCHIVES,files[selected]);if(n>0&&(size_t)n<sizeof(p))file_details(p,r->ordinal,&selected_info);}
 if(tab==3&&!r->dir&&strstr(selected_info.line[0],"webm")){
#ifdef NX2_MEDIA
 if(!r->codec&&((strstr(selected_info.line[1],"V_VP9")&&avcodec_find_decoder(AV_CODEC_ID_VP9))||(strstr(selected_info.line[1],"V_VP8")&&avcodec_find_decoder(AV_CODEC_ID_VP8)))&&av_find_input_format("matroska")){can_play=1;strcpy(selected_info.line[4],T("A: play video / B: close"));}else strcpy(selected_info.line[4],T("Playback unavailable: codec or storage unsupported"));
#else
 strcpy(selected_info.line[4],T("Playback unavailable: FFmpeg missing in build"));
#endif
 }
 input_log(can_play?"media playable":"details only",0,tab,listpos);
 detail=1;dirty=1;
}
static void operation(int deep){if(selected<0||selected>=narch)return;char path[600];int n=snprintf(path,sizeof(path),"%s/%s",ARCHIVES,files[selected]);if(n<0||(size_t)n>=sizeof(path))return;nr=0;package_base=package_update=package_dlc=package_other=0;archive_size=packages=dir_count=file_count=cur_file=cur_total=cur_done=total_files=0;index_ok=verified=detail=0;busy=1;tab=deep?4:game_tab_index(tab)>=0?tab:1;listpos=0;started=now();last_draw=0;strcpy(state,deep==2?T("Module audit in progress - B cancel"):deep==1?T("Verification in progress"):T("Reading archive index"));cover_load();logfile=fopen(deep==2?ROOT "/modules.log":ROOT "/loader.log","w");if(!logfile&&deep==2){busy=0;strcpy(state,"Cannot write modules.log");dirty=1;return;}report(AURORA_NAME " v" AURORA_VERSION "; %s\n",path);draw();present();int rc=inspect(path,deep);busy=0;index_ok=rc==1;verified=deep==1&&rc==1;if(rc==1&&deep==2&&!audit.dirs)strcpy(state,"No ExeFS directory found - see modules.log");else if(rc==1&&deep==2)snprintf(state,sizeof(state),T("NSO %u | PASS %u | FAIL %u | UNCHECKED %u | modules.log"),audit.modules,audit.passed,audit.failed,audit.partial);else if(rc==1)snprintf(state,sizeof(state),"%s  /  %.2f s",deep==1?T("All file hashes passed"):T("Index and file bounds passed"),now()-started);else{snprintf(state,sizeof(state),"%s",rc==-2?T("Cancelled"):deep==2?T("Archive check failed - see modules.log"):T("Archive check failed - see loader.log"));nr=0;}report("Result: %s\n",state);if(logfile){fclose(logfile);logfile=NULL;}dirty=1;}
int main(void){
 games_conf=ROOT "/gameconf.txt";
 nuplay_ensure_dir(SD_PREFIX "/switch");
 nuplay_ensure_dir(ROOT);
 nuplay_ensure_dir(GAMES_DIR);
 nuplay_ensure_dir(EMU_ROOT);
 nuplay_ensure_dir(ROOT "/emulators");
mkdir(ROOT,0777);mkdir(SD_PREFIX "/switch",0777);mkdir(ARCHIVES,0777);mkdir(ROOT "/homebrew",0777);mkdir(ROOT "/emulators",0777);for(int i=0;i<EMU_SYSTEMS;i++)emu_dirs(&emu_systems[i]);prefs_load();
 {char m[200];if(ns1_put_back_due()&&ns1_handoff(NULL,m,sizeof(m)))return 0;}  /* (what the last Switch game's start moved: put back first) */
 closing_watch();
 logfile=fopen(ROOT "/loader.log","w");inputfile=fopen(ROOT "/input.log","w");report(AURORA_NAME " v" AURORA_VERSION "\n");
#ifdef NX2_MEDIA
 input_log("FFmpeg compiled",0,0,0);
#else
 input_log("FFmpeg absent - metadata only",0,0,0);
#endif
 if(!graphics_init()){report("UI allocation failed\n");goto end;}
 padConfigureInput(8,HidNpadStyleSet_NpadStandard);padInitializeAny(&app_pad);hidInitializeTouchScreen();
 NWindow *win=nwindowGetDefault();if(!win){report("Window unavailable\n");goto end;}
 
#ifdef NX2_GPU
 if(want_gpu){Result dim=nwindowSetDimensions(win,W,H);report("Requested output %dx%d: %08X\n",W,H,(unsigned)dim);using_gpu=gpu_init(win);}
#endif
 if(!using_gpu){nwindowSetDimensions(win,W,H);Result rc=framebufferCreate(&fb,win,W,H,PIXEL_FORMAT_RGBA_8888,2);report("Framebuffer HD create: %08X\n",(unsigned)rc);if(R_FAILED(rc)){fb_width=LOG_W;fb_height=LOG_H;nwindowSetDimensions(win,fb_width,fb_height);rc=framebufferCreate(&fb,win,fb_width,fb_height,PIXEL_FORMAT_RGBA_8888,2);report("Framebuffer fallback: %08X\n",(unsigned)rc);if(R_FAILED(rc))goto end;}report("Framebuffer output: %dx%d\n",fb_width,fb_height);
 rc=framebufferMakeLinear(&fb);report("Framebuffer linear: %08X\n",(unsigned)rc);if(R_FAILED(rc)){framebufferClose(&fb);goto end;}}
 if(logfile){fclose(logfile);logfile=NULL;}
 refresh_archives();boot_note();
 int came_back=0;
 {FILE *b=fopen(ROOT "/back-to.txt","r");int sy=0,pos=0;  /* back from an emulator: its list again, on its game */
  if(b){came_back=1;char line[64]="";if(fgets(line,sizeof(line),b)){if(sscanf(line,"emulators %d %d",&sy,&pos)==2&&sy>=0&&sy<EMU_SYSTEMS){emu_sys=sy;emu_pos=pos;change_tab(EMU_TAB);content_focus=1;}
   else if(sscanf(line,"switch1 %d",&pos)==1){change_tab(SWITCH1_TAB);if(pos>=0&&pos<ns1_count)ns1_pos=pos;content_focus=1;}}fclose(b);remove(ROOT "/back-to.txt");}}  /* (and from a Switch game) */
 input_log("ready",0,0,0);
 if(!motion||came_back)input_log(came_back?"no intro: back from a game":"no intro: animations off",0,0,0);
 uint64_t previous=motion&&!came_back?intro_run():0,previous_dirs=0;  /* (no opening on the way back from a game) */
 double repeat_at=0;
 const uint64_t left=HidNpadButton_Left|HidNpadButton_StickLLeft|HidNpadButton_StickRLeft;
 const uint64_t right=HidNpadButton_Right|HidNpadButton_StickLRight|HidNpadButton_StickRRight;
 const uint64_t up=HidNpadButton_Up|HidNpadButton_StickLUp|HidNpadButton_StickRUp;
 const uint64_t down=HidNpadButton_Down|HidNpadButton_StickLDown|HidNpadButton_StickRDown;
 const uint64_t directions=left|right|up|down;
 while(app_running()){
  padUpdate(&app_pad);uint64_t held=padGetButtons(&app_pad),k=held&~previous;previous=held;
  if(k)input_log("pad",k,0,0);
  uint64_t dirs=held&directions;
  double t=now();
  if(dirs!=previous_dirs){repeat_at=t+0.35;previous_dirs=dirs;}
  else if(dirs&&t>=repeat_at){k|=dirs;repeat_at=t+0.12;}
  int x,y;if(touch_press(&x,&y)){input_log("touch",0,x,y);k|=touch_action(x,y);}
  if(k&HidNpadButton_Plus)break;
  int gt=game_tab_index(tab)>=0;
  /* - : play the selected game, from the library or its page (its page shows the progress the first time) */
  if((k&HidNpadButton_Minus)&&tab==EMU_TAB){if(emu_launch())break;dirty=1;previous=padGetButtons(&app_pad);continue;}
  if((k&HidNpadButton_Minus)&&tab!=SWITCH1_TAB&&selected>=0&&selected<narch&&!busy&&!detail){if(!gt){open_game();draw();present();}if(run_launch())break;dirty=1;previous=padGetButtons(&app_pad);continue;}
  if(k&HidNpadButton_B){if(detail){detail=0;can_play=0;}else if(gt||tab==5||tab==TRANSFER_TAB||tab==EMU_TAB||tab==SWITCH1_TAB){change_tab(0);content_focus=1;}else content_focus=0;dirty=1;k&=~HidNpadButton_A;}
  if(k&(HidNpadButton_L|HidNpadButton_R)){int d=(k&HidNpadButton_R)?1:-1;if(tab==EMU_TAB){emu_system(d);content_focus=1;}else if(gt&&!detail){change_tab(game_tabs[(game_tab_index(tab)+5+d)%5]);content_focus=1;}else if(!gt){change_tab(side_tabs[(side_index(tab)+SIDE_N+d)%SIDE_N]);content_focus=1;}}
  if(k&HidNpadButton_Y){if(tab==SWITCH1_TAB){ns1_refresh_ui();dirty=1;}else if(tab==EMU_TAB)emu_refresh();else if(tab==TRANSFER_TAB){if(xfer_mode==1)mtp_cancel_copy();}else if(tab==7)run_refresh();else if(tab==5){setting_change(SET_GPU);}else if(gt){operation(0);previous=padGetButtons(&app_pad);}else{int focus=content_focus;refresh_archives();content_focus=focus;}}
  if((k&(up|down))&&(k&(left|right)))k&=~(left|right);  /* a stick held diagonally moves one way */
  if(!detail&&(k&directions)){
   if(!content_focus){if(k&(up|down)){int d=(k&down)?1:-1;change_tab(side_tabs[(side_index(tab)+SIDE_N+d)%SIDE_N]);}else if(k&right)content_focus=1;}
   else if(tab==0&&narch>0&&selected>=0){int cols=grid?4:1;
    if(k&left){if(!grid||selected%4==0)content_focus=0;else select_archive(selected-1);}
    else if(k&right){if(grid)select_archive(clampi(selected+1,0,narch-1));}
    else select_archive(grid_step(selected,narch,cols,(k&down)?1:-1));}
   else if(tab==0&&(k&left))content_focus=0;
   else if(gt){if(k&(left|right)){int i=game_tab_index(tab)+((k&right)?1:-1);if(i<0)content_focus=0;else if(i<5){change_tab(game_tabs[i]);content_focus=1;}}
    else{int delta=(k&down)?1:-1;if(tab==7)run_scroll(delta);else if(tab==2||tab==3){int count=count_visible();if(count>0)listpos=clampi(listpos+delta,0,count-1);}}}
   else if(tab==EMU_TAB){
    if(emu_top||!emu_list.n){  /* the systems */
     if(k&(left|right)){int i=emu_sys+((k&right)?1:-1);if(i<0)content_focus=0;else if(i<EMU_SYSTEMS){emu_system(i-emu_sys);emu_top=1;}}
     else if((k&down)&&emu_list.n)emu_top=0;}
    else if(k&(left|right)){if((k&left)&&emu_pos%EMU_COLS==0)content_focus=0;else emu_pos=clampi(emu_pos+((k&right)?1:-1),0,emu_list.n-1);}
    else if((k&up)&&emu_pos<EMU_COLS)emu_top=1;
    else emu_pos=grid_step(emu_pos,emu_list.n,EMU_COLS,(k&down)?1:-1);}
   else if(tab==SWITCH1_TAB){if((k&left)&&ns1_pos%4==0)content_focus=0;
    else if(ns1_count){ns1_pos=(k&(left|right))?clampi(ns1_pos+((k&right)?1:-1),0,ns1_count-1):grid_step(ns1_pos,ns1_count,4,(k&down)?1:-1);ns1_status[0]=0;}}
   else if(tab==5){if(k&left)content_focus=0;else if(k&(up|down))set_pos=clampi(set_pos+((k&down)?1:-1),0,SET_N-1);}
   else if(tab==TRANSFER_TAB){
    if(xfer_row){if(k&up)xfer_row=0;else if(k&left){if(xfer_row==2)xfer_row=1;else content_focus=0;}else if((k&right)&&xfer_mode&&mtp_line()==3)xfer_row=2;}
    else if(k&left){if(xfer_mode)xfer_mode=0;else content_focus=0;}
    else if((k&right)&&!xfer_mode){xfer_mode=1;mtp_refresh();}
    else if(k&down)xfer_row=1;}
   dirty=1;input_log(content_focus?"nav content":"nav sidebar",k&directions,tab,listpos);
  }
  if((k&HidNpadButton_ZR)&&gt&&!busy){operation(2);previous=padGetButtons(&app_pad);}
  else if(k&HidNpadButton_X){if(tab==TRANSFER_TAB){
 xfer_mode=!xfer_mode;xfer_row=0;
 if(xfer_mode==1)mtp_refresh();
 dirty=1;
 }else if(tab==SWITCH1_TAB){if(ns1_wait&&ns1_launch(1))break;dirty=1;}else if(tab==7){run_view=(run_view+1)%3;run_load_view();dirty=1;}else if(tab==4){operation(1);previous=padGetButtons(&app_pad);}else if(tab==5){setting_change(SET_MOTION);}
   else if(tab==1&&run_game_ok){char lang[16];game_lang_get(&run_cfg,lang,sizeof(lang));const char *next=game_lang_next(lang,current_art?current_art->langs:0);
    mkdir(LOADER_DIR,0777);mkdir(run_home,0777);
    if(game_cfg_put(run_home,"language",next)){int li=game_lang_index(next);snprintf(state,sizeof(state),T("Language: %s (from the next start)"),next[0]?T(game_langs[li].name):T("the console's"));}
    else snprintf(state,sizeof(state),"The language could not be written to the game's game.cfg");
    run_refresh();dirty=1;}}
  else if(k&HidNpadButton_A){if(!content_focus){content_focus=1;dirty=1;}else if(tab==TRANSFER_TAB){if(xfer_mode==1){if(xfer_row==2)mtp_cancel_copy();else if(mtp_running)mtp_stop_integrated();else mtp_launch();}else if(xfer.on)xfer_stop();else xfer_start();dirty=1;}else if(tab==0)open_game();else if(tab==SWITCH1_TAB){if(ns1_launch(0))break;dirty=1;}else if(tab==EMU_TAB){if(emu_top){emu_top=0;dirty=1;}else{if(emu_launch())break;dirty=1;}}else if(tab==5){setting_change(set_pos);}else if(tab==2||tab==3){if(detail){
#ifdef NX2_MEDIA
 if(tab==3&&can_play){video_player();previous=padGetButtons(&app_pad);}else
#endif
 {dirty=1;}}else if(index_ok)open_detail();}else if(gt){if(run_launch())break;dirty=1;}}
  /* Files and Media need the game's contents: read once when one of them is opened */
  if((tab==2||tab==3)&&!index_ok&&!busy&&index_try!=selected){index_try=selected;operation(0);previous=padGetButtons(&app_pad);}
  if(xfer.on){  /* on the other screens it is drawn again only when its line in the sidebar changes */
   static int drawn;ftp_poll(&xfer,xfer.busy?0.04:0.004);int line=xfer.busy?2:xfer.cfd>=0;
   if(line!=drawn||(tab==TRANSFER_TAB&&now()-xfer_drawn>0.25)){drawn=line;dirty=1;xfer_drawn=now();}}
  mtp_poll();
  if(tab==TRANSFER_TAB&&xfer_mode==1&&(mtp_state!=mtp_drawn||mtp_link!=mtp_link_drawn))dirty=1;
  if(dirty){draw();dirty=0;if(!present()){input_log("present failed",0,0,0);break;}}

#ifdef NX2_GPU
  else if(using_gpu&&motion&&now()-transition<0.23){float f=(float)fmin(1.,0.78+0.23*(now()-transition)/0.18);if(!gpu_present(0,f))break;}
#endif
  if(!(xfer.on&&xfer.busy))svcSleepThread(8000000LL);
 }
 xfer_stop();
 mtp_stop_integrated();
#ifdef NX2_GPU
 if(using_gpu)gpu_close();else
#endif
 framebufferClose(&fb);
 end:if(logfile)fclose(logfile);if(inputfile)fclose(inputfile);graphics_free();closing_end();return 0;
}
#else
int main(void){if(!graphics_init())return 1;
 const char *a="\xc3\xa9",*b="e\xcc\x81",*c="\xc3\xb1",*d="n\xcc\x83",*e="\xf0\x9f\x98\x80",*bad="\xc3";
 unsigned ai=glyph_index(&a),bi=glyph_index(&b),ci=glyph_index(&c),di=glyph_index(&d),ei=glyph_index(&e),fi=glyph_index(&bad);
 if(ai!=bi||ci!=di||glyph_codes[ai]!=0xe9||glyph_codes[ci]!=0xf1||*a||*b||*c||*d||*e||*bad||ei!=GLYPH_COUNT-1||fi!=GLYPH_COUNT-1)return 2;
 {const char *g="\xea\x9e\x89",*h="\xef\xbc\x9a",*q="\xe2\x80\x99",*colon=":",*ap="'";unsigned gi=glyph_index(&g),hi=glyph_index(&h),qi=glyph_index(&q),ci2=glyph_index(&colon),ai2=glyph_index(&ap);
  if(gi!=ci2||hi!=ci2||qi==GLYPH_COUNT-1||*g||*h||*q)return 3;(void)ai2;}  /* (a name's look-alike colons and quotes drawn as the font's own) */
 printf("UTF-8 composition and fallback: PASS (and look-alike colons and quotes)\n");
 strcpy(files[0],"Pokémon — edición española");selected=0;narch=1;tab=1;ui_summary(1048576ULL,1,2,2);ui_row(1,1,"exefs",5,0,0,UINT64_MAX);ui_row(2,0,"main",4,29,1,0);ui_row(1,1,"romfs",5,0,0,UINT64_MAX);ui_row(2,0,"MV01.webm",9,1234,0,1);index_ok=1;strcpy(state,"Index and file bounds passed");tab=1;detail=0;strcpy(selected_info.line[0],"EBML container: webm");strcpy(selected_info.line[1],"Video: V_VP9 | Audio: A_OPUS");strcpy(selected_info.line[2],"Video dimensions: 1280 x 720");strcpy(selected_info.line[3],"Declared duration: 2.00 s");strcpy(selected_info.line[4],"Metadata only; playback is not available.");draw();FILE*f=fopen("preview.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);
 strcpy(files[0],"Demo Game.nup");tab=7;content_focus=1;strcpy(run_msg,"Port ready: A to hand off to hbmenu");rp_short[0]=0;strcpy(rp_short,"whole=[main,subsdk0,sdk] linked=[subsdk1]");run_refresh();draw();f=fopen("preview-run.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);run_loader=1;run_game_ok=1;memset(&run_game,0,sizeof(run_game));strcpy(run_game.title_hex,"0400aa0000001000");strcpy(run_game.home_hex,"0400aa0000001000");run_game.version=131072;run_game.kind=1;run_game.modules=3;run_game.modmb=262;run_saved=1;run_old=0;memset(&run_cfg,0,sizeof(run_cfg));strcpy(run_cfg.known,"memory=7800");run_cfg.from=2;tab=1;run_msg[0]=0;memset(&run_tail,0,sizeof(run_tail));draw();f=fopen("preview-run-loader.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);tab=TRANSFER_TAB;content_focus=1;memset(&xfer,0,sizeof(xfer));xfer.on=1;xfer.port=FTP_PORT;xfer.cfd=3;xfer.busy=1;xfer.want=3;strcpy(xfer_ip,"192.168.1.50");strcpy(xfer.status,"A computer is connected");strcpy(xfer.name,"Demo Game.nup");xfer.done=4312ull<<20;xfer.speed=11.8e6;xfer.received=1;strcpy(xfer.log[0],"Other Game.nup: 6910 MB in 588 s (11.8 MB/s) - ready");strcpy(xfer.log[1],"Demo Game.nup: receiving");xfer.nlog=2;draw();f=fopen("preview-transfer.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);xfer.cfd=-1;
 {static const char *names[]={"Crash Bandicoot","Final Fantasy VII","Gran Turismo 2","Metal Gear Solid","Spyro the Dragon"},*exts[]={"CUE","M3U","CHD","M3U","PBP"};
  memset(&emu_list,0,sizeof(emu_list));emu_list.g=calloc(EMU_MAX,sizeof(EmuGame));if(!emu_list.g)return 1;emu_list.n=5;
  for(int i=0;i<5;i++){snprintf(emu_list.g[i].name,sizeof(emu_list.g[i].name),"%s",names[i]);snprintf(emu_list.g[i].ext,sizeof(emu_list.g[i].ext),"%s",exts[i]);}
  /* two covers of NUPlay's own making (a portrait one and a square one: gradients), the others without */
  for(int k=0;k<2;k++){int w=k?200:144,h=200;EmuCover *c=&emu_covers[k?3:1];c->px=malloc((size_t)w*h*4);c->w=w;c->h=h;c->tried=1;if(!c->px)return 1;
   for(int y=0;y<h;y++)for(int x=0;x<w;x++)c->px[y*w+x]=(uint32_t)(k?40+x/2:200-y/2)|((uint32_t)(k?60+y/2:40+x/3)<<8)|((uint32_t)(k?200-y/3:90)<<16)|0xff000000u;}
  for(int k=0;k<5;k++)if(k!=1&&k!=3)emu_covers[k].tried=1;
  emu_sys=0;tab=EMU_TAB;content_focus=1;emu_pos=1;emu_have=1;emu_msg[0]=0;draw();f=fopen("preview-emus.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);
  ns1_count=3;strcpy(ns1_files[0],"Switch1/Super Demo World [0100AAAA00000000].nsz");strcpy(ns1_names[0],"Super Demo World");ns1_ready[0]=1;
  strcpy(ns1_files[1],"Switch1/Collection.xci");strcpy(ns1_names[1],"Collection");ns1_ready[1]=0;strcpy(ns1_files[2],"Big Game.nsp.001");strcpy(ns1_names[2],"Big Game");ns1_ready[2]=0;
  ns1_have=1;ns1_wait=1;ns1_pos=0;ns1_status[0]=0;ns1_reset_art();ns1_page=0;memset(ns1_tried,1,sizeof(ns1_tried));tab=SWITCH1_TAB;content_focus=1;draw();
  f=fopen("preview-switch1.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);
  emu_list.n=0;emu_have=0;emu_sys=3;draw();f=fopen("preview-emus-empty.ppm","wb");if(!f)return 1;fprintf(f,"P6\n%d %d\n255\n",W,H);for(int i=0;i<W*H;i++){unsigned char rgb[]={screen[i]&255,(screen[i]>>8)&255,(screen[i]>>16)&255};fwrite(rgb,1,3,f);}fclose(f);free(emu_list.g);}
 graphics_free();return 0;}
#endif
#endif


