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
static uint64_t bar_hit(int x,int y);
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
    (tapped&&(bar_hit(x,y)&(HidNpadButton_B|HidNpadButton_Plus)))){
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
#include "homebrew_library.h"
#include "homebrew_metadata.h"
#include "port.h"
#include "games.h"
#include "nup_cover.h"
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
int main(int argc,char **argv){if(argc==3&&!strcmp(argv[1],"--game-info")){GameInfo g;int ok=game_info(argv[2],&g);printf("game=%d program=%d kind=%u version=%u title=%s home=%s modules=%u modmb=%" PRIu64 " why=%s\n",ok,g.program,g.kind,g.version,g.title_hex,g.home_hex,g.modules,g.modmb,g.why);return !ok;}if(argc==6&&!strcmp(argv[1],"--game-launch")){games_conf=getenv("NUPLAY_CONF");GameInfo g;int ok=game_info(argv[2],&g);char home[700],a[1200];snprintf(home,sizeof(home),"%s/%s",argv[3],g.home_hex);mkdir(home,0777);GameCfg c;int w=game_cfg(home,g.home_hex,&c,1);uint64_t old=game_old_files(home,1);int fits=game_args(a,sizeof(a),argv[4],argv[2],argv[5],c.room);printf("game=%d home=%s cfg=%d mine=%s known=%s old=%" PRIu64 "\nargs=%s\n",ok,g.home_hex,w,c.mine,c.known,old,a);return ok&&w&&fits?0:1;}if(argc==3&&!strcmp(argv[1],"--port-slug")){char o[PORT_NAME_CAP];port_slug(argv[2],o,sizeof(o));puts(o);return 0;}if(argc==4&&!strcmp(argv[1],"--port-status")){PortStatus p;port_status(argv[3],argv[2],&p);printf("slug=%s nro=%d romfs=%d parts=%u bytes=%" PRIu64 " crash=%d log=%d\n",p.slug,p.nro_ok,p.romfs_ok,p.romfs_parts,p.romfs_bytes,p.crash,p.log);return 0;}if(argc==3&&!strcmp(argv[1],"--port-tail")){PortTail t;if(!port_tail(argv[2],&t))return 1;printf("size=%" PRIu64 " lines=%d\n",t.size,t.count);for(int i=0;i<t.count;i++)printf("|%s\n",t.line[i]);return 0;}if(argc==4&&!strcmp(argv[1],"--details")){DetailInfo d;char *end;errno=0;uint64_t i=strtoull(argv[3],&end,10);if(errno||*end||end==argv[3]||argv[3][0]=='-')return 1;int ok=file_details(argv[2],i,&d);for(int j=0;j<5;j++)puts(d.line[j]);return !ok;}if(argc==3&&!strcmp(argv[1],"--artwork")){Artwork *a=calloc(1,sizeof(*a));if(!a)return 1;int ok=cover_find(argv[2],NULL,a);printf("Metadata: %s; artwork: %s; title=%s; display=%s; publisher=%s; id=%016" PRIx64 "; languages=%x\n",ok?"PASS":"FAIL",a->art?"PASS":"NONE",a->title,a->display,a->publisher,a->id,a->langs);int art=a->art;free(a);return ok&&art?0:1;}if(argc==3){int mode=!strcmp(argv[1],"--modules")?2:!strcmp(argv[1],"--verify")?1:0;int r=inspect(argv[2],mode);return r==1&&(! (mode==2) || (audit.dirs && !audit.failed && !audit.partial))?0:1;}return run();}

#else

/* where the games are: GAMES, or the folders that the user chose (folders.h) */
#define FOLDER_CAP 230
static char folder_sw2[FOLDER_CAP]=GAMES_DIR,folder_sw1[FOLDER_CAP]=GAMES_DIR;
#define ARCHIVES folder_sw2
#define NS1_DIR folder_sw1
static const char *sd_less(const char *p){size_t n=strlen(SD_PREFIX);return strncmp(p,SD_PREFIX,n)?p:p+n;}
#define MAX_ARCHIVES 128
static char files[MAX_ARCHIVES][256];
#include <strings.h>
static int archive_cmp(const void *a,const void *b){int r=strcasecmp((const char*)a,(const char*)b);return r?r:strcmp((const char*)a,(const char*)b);}
static int scan(void){
 int n=0;DIR *d=dir_open(ARCHIVES);if(!d)return -1;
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
#include "font_ui.h"
#include "font_ja.h"
#include <strings.h>
#include <math.h>
#define W 1920
#define H 1080
#define UI_SCALE 1.5f
#define LOG_W 1280
#define LOG_H 720
#define ROW_CAP 4096
#define C(r,g,b) ((uint32_t)(r)|((uint32_t)(g)<<8)|((uint32_t)(b)<<16)|0xff000000u)
/* Aurora palette */
#define WHITE       C(246,248,251)
#define MUTED       C(179,191,208)
#define QUIET       C(134,150,174)
#define CYAN        C(104,226,255)
#define ACCENT      C(104,226,255)
#define GREEN       C(106,232,186)
#define RED         C(255,146,160)
static uint32_t *screen,*bg;
static unsigned char *glyphs[FONTS],*ja_glyphs[FONTS],*icons[2],*wordmark_px;
typedef struct {char name[256];uint64_t bytes,ordinal;unsigned depth,dir,codec,group;} Row;
static DetailInfo selected_info;
static Row rows[ROW_CAP];static unsigned nr,group_stack[34];
static int narch,selected,tab,listpos,busy,dirty=1,index_ok,verified,detail;
static int grid=1,motion=1,want_gpu=1,using_gpu=0;
static int content_focus=0,can_play=0;
static double transition=0;
static Artwork *artwork[MAX_ARCHIVES];
static Artwork *current_art;
static void art_clear(void){for(int i=0;i<MAX_ARCHIVES;i++){free(artwork[i]);artwork[i]=NULL;}current_art=NULL;}
static Artwork *art_get(int i){if(i<0||i>=narch)return NULL;if(artwork[i])return artwork[i];Artwork *a=calloc(1,sizeof(*a));if(!a)return NULL;char path[600];int n=snprintf(path,sizeof(path),"%s/%s",ARCHIVES,files[i]);if(n>0&&(size_t)n<sizeof(path)){char mine[600];pick_path(mine,sizeof(mine),"NX2",files[i]);cover_find(path,mine,a);}artwork[i]=a;return a;}
static uint64_t archive_size,dir_count,file_count,packages,cur_file,total_files,cur_done,cur_total;
static double started,last_draw;
static char state[200]="";
static int lang_asked,lg_open;  /* (lang_pick.h; the first is settings.cfg's last figure) */
static int index_try=-1;
/* v0.31 Transfer (tab 8): games received from a computer by FTP while the screen is open (ftp.h), FTP only */
#define TRANSFER_TAB 8
static Ftp xfer;static int xfer_net,xfer_rescan;static double xfer_drawn;static char xfer_ip[40]="";
static int xfer_mode=0; /* 0 = FTP, 1 = MTP-USB */
static int xfer_row;    /* what has the focus: the FTP / USB choice (0), or the buttons under it (1: start or stop, 2: cancel the copy) */
/* Settings: its rows, top to bottom */
enum {SET_LANG,SET_SKY,SET_LAYOUT,SET_MOTION,SET_GPU,SET_HOME,SET_NAND,SET_N};
#define SET_Y 140
#define SET_STEP 61
#define SET_H 57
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
#define EMU_COVER 240
typedef struct {uint32_t *px;int w,h,tried;} EmuCover;
static EmuCover emu_covers[EMU_MAX];
static uint32_t *emu_icon_px[16];
static void emu_covers_free(void){for(int i=0;i<EMU_MAX;i++){free(emu_covers[i].px);emu_covers[i]=(EmuCover){0};}}
static void cover_decode(EmuCover *c,const unsigned char *b,size_t n);
static void cover_read(EmuCover *c,const char *path){
 FILE *f=fopen(path,"rb");if(!f)return;
 unsigned char *b=NULL;long n=0;
 if(!fseek(f,0,SEEK_END)&&(n=ftell(f))>0&&n<16*1024*1024&&!fseek(f,0,SEEK_SET)&&(b=malloc((size_t)n))&&fread(b,1,(size_t)n,f)!=(size_t)n){free(b);b=NULL;}
 fclose(f);if(!b)return;
 cover_decode(c,b,(size_t)n);free(b);
}
static void cover_decode(EmuCover *c,const unsigned char *b,size_t n){
 int w=0,h=0;unsigned char *v=image_decode(b,n,&w,&h);if(!v)return;
 int ow=EMU_COVER,oh=EMU_COVER;if(w>h)oh=(int)((long)EMU_COVER*h/w);else ow=(int)((long)EMU_COVER*w/h);if(ow<1)ow=1;if(oh<1)oh=1;
 c->px=malloc((size_t)ow*oh*4);
 if(c->px){for(int y=0;y<oh;y++)for(int x=0;x<ow;x++){  /* (the average of the source pixels each one covers) */
  int x0=x*w/ow,x1=(x+1)*w/ow,y0=y*h/oh,y1=(y+1)*h/oh;if(x1<=x0)x1=x0+1;if(y1<=y0)y1=y0+1;unsigned acc[4]={0},k=0;
  for(int yy=y0;yy<y1;yy+=1+(y1-y0)/4)for(int xx=x0;xx<x1;xx+=1+(x1-x0)/4){const unsigned char *q=v+((size_t)yy*w+xx)*4;for(int j=0;j<4;j++)acc[j]+=q[j];k++;}
  c->px[y*ow+x]=(acc[0]/k)|((acc[1]/k)<<8)|((acc[2]/k)<<16)|((acc[3]/k)<<24);}
  c->w=ow;c->h=oh;}
 image_free(v);
}
static void emu_cover_load(int i){emu_covers[i].tried=1;if(i<emu_list.n&&emu_list.g[i].cover[0])cover_read(&emu_covers[i],emu_list.g[i].cover);}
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
 /* (the one the user chose, pick.h, and those in covers/ go first, as on the first screen) */
 pick_path(path,sizeof(path),"NX1",ns1_files[i]);nc_file(a,path);
 for(int k=0;k<6&&!a->art;k++)if(covers_path(path,sizeof(path),k<3?NS1_DIR:GAMES_DIR,ns1_files[i],k%3))nc_file(a,path);
 for(int k=-1;k<6&&!a->art;k++){
  int n=k<0?(unpacked?snprintf(path,sizeof(path),"%s/%s/icon.jpg",NS1_DIR,folder):-1):snprintf(path,sizeof(path),"%s/%s%s",NS1_DIR,k<3?stem:ns1_files[i],ext[k%3]);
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
static void ns1_refresh_ui(void){ns1_refresh(NS1_DIR);ns1_reset_art();ns1_status[0]=0;struct stat st;ns1_have=!stat(NS1_NRO,&st)&&S_ISREG(st.st_mode);ns1_wait=!stat(NS1_LEFT,&st);}
#include "direct.h"

#define SWITCH1_TAB 10
#define HOME_TAB 11
#define MEDIA_TAB 12
#define DUMP_TAB 13
#define CLOUD_TAB 14
#define SIDE_N 10
static int media_tab(int t){return t==MEDIA_TAB||t==CLOUD_TAB;}
static const int side_tabs[SIDE_N]={HOME_TAB,0,SWITCH1_TAB,EMU_TAB,MEDIA_TAB,CLOUD_TAB,DUMP_TAB,TRANSFER_TAB,5,6};static int side_index(int t){return t==6?9:t==5?8:t==TRANSFER_TAB?7:t==DUMP_TAB?6:t==CLOUD_TAB?5:t==MEDIA_TAB?4:t==EMU_TAB?3:t==SWITCH1_TAB?2:t==HOME_TAB?0:1;}
#ifdef UI_PREVIEW
enum {HidNpadButton_A=1,HidNpadButton_B=2,HidNpadButton_X=4,HidNpadButton_Y=8,HidNpadButton_L=64,HidNpadButton_R=128,HidNpadButton_ZL=256,HidNpadButton_ZR=512,HidNpadButton_Plus=1024,HidNpadButton_Minus=2048,HidNpadButton_StickR=4096};
#endif
/* v0.29 NUPlay: two places on the left (Games, Settings); a game's own page has its tabs and the PLAY button. */
static const int game_tabs[5]={1,2,3,4,7};static const char *game_tab_names[5]={"Overview","Files","Media","Integrity","Log"};
static int game_tab_index(int t){for(int i=0;i<5;i++)if(game_tabs[i]==t)return i;return -1;}
#define LIST_ROWS 8
#define LOG_ROWS 12
static HbLibrary hb;
static int hbpos=0;
static int hb_catalog_mode=0,hb_catalog_pos=0,hb_catalog_check=0,hb_catalog_install=0;
static int hb_candidate_mode=0,hb_candidate_pos=0,hb_update_prompt=0,hb_remove_prompt=0,hb_asset_mode=0,hb_asset_pos=0;
static void hb_draw_candidates(void);
static char hbstate[180]="Select an NRO you built or are authorized to run.";
static int clampi(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
/* `screen` is what covers the northern lights: with the GPU its pixels are premultiplied and may be transparent (gpu.h puts the
 * sky behind); without it, it starts as an opaque copy of `bg`. The same sum serves both. */
static uint32_t mix(uint32_t a,uint32_t b,unsigned t){unsigned q=255-t;
 return (((a&255)*q+(b&255)*t)/255)|((((a>>8)&255)*q+((b>>8)&255)*t)/255)<<8|((((a>>16)&255)*q+((b>>16)&255)*t)/255)<<16|(((a>>24)*q+(b>>24)*t)/255)<<24;}
static int sp(float x){return (int)floorf(x*UI_SCALE+0.5f);}
static unsigned coverage(float v){return (unsigned)(255.f*fminf(1.f,fmaxf(0.f,v))+0.5f);}
static void pixel_hd(int x,int y,uint32_t color,unsigned alpha){if(alpha&&(unsigned)x<W&&(unsigned)y<H){uint32_t *p=screen+y*W+x;color|=0xff000000u;*p=alpha>=255?color:mix(*p,color,alpha);}}
static void rect(int x,int y,int w,int h,uint32_t color,unsigned alpha){for(int j=sp(y);j<sp(y+h);j++)for(int i=sp(x);i<sp(x+w);i++)pixel_hd(i,j,color,alpha);}
/* how far a pixel is outside (> 0) a box with round corners; every measure in screen pixels */
static float box_far(float px,float py,float x,float y,float w,float h,float r){
 float dx=fabsf(px-x-w/2)-w/2+r,dy=fabsf(py-y-h/2)-h/2+r;
 if(dx>0&&dy>0)return sqrtf(dx*dx+dy*dy)-r;
 return fmaxf(dx,dy)-r;}
enum {BOX_FILL,BOX_LINE,BOX_GLOW};
/* `size`: how thick the line is (inwards), or how far the glow reaches (outwards) */
static void box(int kind,float x,float y,float w,float h,float r,float size,uint32_t color,unsigned alpha){
 x*=UI_SCALE;y*=UI_SCALE;w*=UI_SCALE;h*=UI_SCALE;r*=UI_SCALE;size*=UI_SCALE;
 float out=kind==BOX_GLOW?size:1;
 for(int j=(int)floorf(y-out);j<y+h+out;j++)for(int i=(int)floorf(x-out);i<x+w+out;i++){
  float d=box_far(i+.5f,j+.5f,x,y,w,h,r);unsigned a;
  if(kind==BOX_GLOW){if(d<=0||d>=size)continue;float g=1-d/size;a=(unsigned)(alpha*g*g*g);}
  else{a=coverage(.5f-d);if(kind==BOX_LINE)a-=coverage(.5f-d-size);a=a*alpha/255;}
  pixel_hd(i,j,color,a);}}
/* the soft fill of what is chosen, and of plain areas */
static void soft(float x,float y,float w,float h,float r,int on){box(BOX_FILL,x,y,w,h,r,0,C(170,215,255),on?34:15);}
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
 for(int pass=0;pass<2;pass++){unsigned lo=0,hi=GLYPH_COUNT;while(lo<hi){unsigned mid=lo+(hi-lo)/2;if(glyph_codes[mid]<c)lo=mid+1;else hi=mid;}if(lo<GLYPH_COUNT&&glyph_codes[lo]==c)return lo;
  for(lo=0,hi=JA_COUNT;lo<hi;){unsigned mid=lo+(hi-lo)/2;if(ja_codes[mid]<c)lo=mid+1;else hi=mid;}if(lo<JA_COUNT&&ja_codes[lo]==c)return GLYPH_COUNT+lo;
  uint32_t d=glyph_near(c);if(d==c)break;c=d?d:' ';}
 return GLYPH_COUNT-1;}
/* (a number past the font's own letters is a Japanese one: font_ja.h) */
static int glyph_adv(int f,unsigned idx){return idx<GLYPH_COUNT?ui_font[f].adv[idx]:ja_font[f].adv[idx-GLYPH_COUNT];}
static int textwidth(const char *s,int f){int n=0;while(*s)n+=glyph_adv(f,glyph_index(&s));return (n*2+2)/3;}
/* where a line may be broken after s[k]: at a space, or between Japanese letters, which have none; not before a mark that closes
 * (or a small kana) nor after one that opens */
static size_t wrap_next(const char *s,size_t k){
 for(;;){
  const char *p=s+k;uint32_t c=utf8_next(&p);
  if(c<0x2E80)while(*p&&*p!=' '&&(unsigned char)*p<0xE3)p++;
  for(;*p&&*p!=' ';){const char *q=p;uint32_t m=utf8_next(&q);static const char no[]="、。」』】・ーっゃゅょッャュョァィゥェォ〜";char one[5]="";memcpy(one,p,(size_t)(q-p)<5?(size_t)(q-p):4);
   if(m<0x2E80?!strchr(",.:;!?)%",(int)m):!strstr(no,one))break;p=q;}
  k=(size_t)(p-s);if(!*p||(c!=0x300C&&c!=0x300E&&c!=0x3010))return k;}}
/* the next line of a text, at most w wide; `s` goes on to the one after */
static void wrap_line(const char **s,int w,int f,char *line,size_t cap){
 size_t n=0,cut=0;
 for(;;){size_t k=wrap_next(*s,n);if(k>=cap)k=cap-1;
  memcpy(line,*s,k);line[k]=0;if(textwidth(line,f)>w&&cut)break;cut=k;if(!(*s)[k]||k==cap-1)break;n=k+((*s)[k]==' ');if(!(*s)[n])break;}
 memcpy(line,*s,cut);line[cut]=0;*s+=cut;while(**s==' ')(*s)++;}
static unsigned text_alpha=255; /* (the opening fades its texts) */
static void glyph_draw(int f,unsigned idx,int px,int py,int limit,uint32_t color){int ja=idx>=GLYPH_COUNT;const UiFont *u=ja?&ja_font[f]:&ui_font[f];if(ja)idx-=GLYPH_COUNT;
 const unsigned char *g=(ja?ja_glyphs:glyphs)[f]+(size_t)idx*u->w*u->h;px-=u->left;
 for(int j=0;j<u->h;j++)for(int i=0;i<u->w&&px+i<limit;i++)if(g[j*u->w+i])pixel_hd(px+i,py+j,color,g[j*u->w+i]*text_alpha/255);}
/* `y` is the middle of the capitals. A text that does not fit ends in "..." */
static void text(int x,int y,int maxw,const char *s,int f,uint32_t color){int px=sp(x),py=(int)(sp(y)-ui_font[f].middle+.5f),limit=sp(x+maxw),cut=0;
 if(textwidth(s,f)>maxw){const char *dot=".";cut=limit-3*glyph_adv(f,glyph_index(&dot));if(cut<=px)cut=0;}
 while(*s){if(cut){const char *next=s;if(px+glyph_adv(f,glyph_index(&next))>cut){s="...";cut=0;}}unsigned idx=glyph_index(&s);int step=glyph_adv(f,idx);if(px+step>limit+1)break;glyph_draw(f,idx,px,py,limit+step,color);px+=step;}}
static void text_right(int x,int y,int maxw,const char *s,int f,uint32_t color){int w=textwidth(s,f);if(w>maxw)w=maxw;text(x-w,y,w,s,f,color);}
static void text_mid(int x,int y,int w,const char *s,int f,uint32_t color){int n=textwidth(s,f);if(n>w)n=w;text(x+(w-n)/2,y,n,s,f,color);}
/* a small line icon (24 x 24), or a big one (64 x 64) */
static void icon(int n,int big,int x,int y,uint32_t color,unsigned alpha){int side=big?ICON_BIG:ICON;const unsigned char *g=icons[big]+(size_t)n*side*side;
 for(int j=0;j<side;j++)for(int i=0;i<side;i++)if(g[j*side+i])pixel_hd(sp(x)+i,sp(y)+j,color,g[j*side+i]*alpha/255);}
/* AURORA, in the colours of the lights */
static void wordmark(int x,int y){static const uint32_t c[3]={C(79,227,193),C(104,226,255),C(169,139,255)};
 for(int i=0;i<WORDMARK_W;i++){int t=i*510/(WORDMARK_W-1);uint32_t color=t<=255?mix(c[0],c[1],(unsigned)t):mix(c[1],c[2],(unsigned)(t-255));
  for(int j=0;j<WORDMARK_H;j++){unsigned a=wordmark_px[j*WORDMARK_W+i];if(a)pixel_hd(sp(x)+i,sp(y)+j,color,a*text_alpha/255);}}}
static float ease(double t,double from,double to){float v=(float)fmin(fmax((t-from)/(to-from),0),1);return v*v*(3-2*v);}
static float line_far(float px,float py,float ax,float ay,float bx,float by){
 float dx=bx-ax,dy=by-ay,n=dx*dx+dy*dy,u=n>0?fminf(fmaxf(((px-ax)*dx+(py-ay)*dy)/n,0),1):0;dx=px-ax-u*dx;dy=py-ay-u*dy;return sqrtf(dx*dx+dy*dy);}
/* Original cloud outline, using the same tint and raster scale as Aurora's line icons. */
static void cloud_icon(int big,int x,int y,uint32_t color,unsigned alpha){
 static const float outline[][2]={{7,19},{4,18},{2,15},{2,12},{4,9},{7,8},{8,5},{11,3},{14,3},{17,5},{18,8},{21,9},{23,12},{23,15},{21,18},{18,19},{7,19}};
 int side=big?ICON_BIG:ICON;
 for(int j=0;j<side;j++)for(int i=0;i<side;i++){
  float px=(i+.5f)*24/side,py=(j+.5f)*24/side,d=100;
  for(unsigned k=1;k<sizeof(outline)/sizeof(*outline);k++)d=fminf(d,line_far(px,py,outline[k-1][0],outline[k-1][1],outline[k][0],outline[k][1]));
  float a=fminf(1,fmaxf(0,(1.2f-d)*side/24));if(a>0)pixel_hd(sp(x)+i,sp(y)+j,color,(unsigned)(a*alpha));
 }
}
/* the N of the logo, with its glow: its box's corner, its size (1: 128 x 144) and how much of it is drawn, up to 1 */
static void mark(float x0,float y0,float size,float part){
 static const float at[4][2]={{10,134},{10,10},{118,134},{118,10}};float pt[4][2];
 for(int i=0;i<4;i++){pt[i][0]=x0+at[i][0]*size;pt[i][1]=y0+at[i][1]*size;}
 float len[3],total=0;for(int i=0;i<3;i++){len[i]=hypotf(pt[i+1][0]-pt[i][0],pt[i+1][1]-pt[i][1]);total+=len[i];}
 float left=total*part,end[3][2],glow=fmaxf(46*size,13),half=fmaxf(7*size,1.5f),spark=26*size;int n=0;
 for(;n<3&&left>0;n++){float u=fminf(left/len[n],1);for(int c=0;c<2;c++)end[n][c]=pt[n][c]+(pt[n+1][c]-pt[n][c])*u;left-=len[n];}
 if(!n)return;
 float hx=end[n-1][0],hy=end[n-1][1];int head=part<1;
 for(int j=sp(y0-glow);j<sp(y0+144*size+glow);j++)for(int i=sp(x0-glow);i<sp(x0+128*size+glow);i++){
  float x=(i+.5f)/UI_SCALE,y=(j+.5f)/UI_SCALE,d=1e9f;
  for(int k=0;k<n;k++)d=fminf(d,line_far(x,y,pt[k][0],pt[k][1],end[k][0],end[k][1]));
  float r=head?hypotf(x-hx,y-hy):99;if(d>=glow&&r>=spark)continue;
  float g=fmaxf(0,1-d/glow);if(d>half)pixel_hd(i,j,ACCENT,(unsigned)(g*g*g*105));
  unsigned core=coverage((half-d)*UI_SCALE+.5f);if(core)pixel_hd(i,j,mix(ACCENT,WHITE,(unsigned)(fmaxf(0,1-d/half)*190)),core);
  if(r<spark){float s=1-r/spark;pixel_hd(i,j,WHITE,(unsigned)(s*s*255));}
 }
}
/* ---- the northern lights ---- */
#define SKY_W 160
#define SKY_H 90
#define SKY_REST 5.6   /* the moment of the still sky, and where the moving one starts without the opening */
enum {TINT_GAMES,TINT_EMUS,TINT_MOVE,TINT_SET,TINT_MEDIA};
static int sky_move=1,sky_hidden;        /* Settings: they move behind the screens (with the GPU); a video is over them */
static double sky_base=SKY_REST,sky_from,tint_at=-9;static int tint_to;
static float tint_was[3][3]={{40,214,190},{104,226,255},{150,112,255}};
/* each section has its own colours, and they change slowly */
static void sky_tint(float out[3][3]){
 static const float tint[5][3][3]={{{40,214,190},{104,226,255},{150,112,255}},{{150,112,255},{196,120,255},{86,150,255}},{{60,232,150},{40,214,190},{104,226,255}},{{86,150,255},{104,170,255},{150,112,255}},{{255,96,150},{214,104,255},{104,170,255}}};
 float v=ease(now()-tint_at,0,.9);for(int k=0;k<3;k++)for(int c=0;c<3;c++)out[k][c]=tint_was[k][c]*(1-v)+tint[tint_to][k][c]*v;}
static double sky_time(void){return using_gpu&&sky_move?sky_base+(now()-sky_from)*.45:sky_base;}
/* worked out small; it is drawn smoothly over the whole screen */
static float sky_px[SKY_H][SKY_W+1][3];
static void sky_draw(double t,float light){
 float tint[3][3];sky_tint(tint);
 for(int y=0;y<SKY_H;y++)for(int x=0;x<=SKY_W;x++){float v=(float)y/SKY_H;sky_px[y][x][0]=6+8*v;sky_px[y][x][1]=11+11*v;sky_px[y][x][2]=22+16*v;}
 for(int k=0;k<3;k++)for(int x=0;x<=SKY_W;x++){
  float u=(float)x/SKY_W,p=(float)t*(.55f+.17f*k)+k*2.1f;
  float low=SKY_H*(.50f-.09f*k+.085f*sinf(u*5.2f+p)+.045f*sinf(u*11.f-p*1.4f));  /* the curtain's lower edge */
  float ray=.62f+.38f*sinf(u*(34+9*k)+p*2.2f+3*sinf(u*7+p));
  float power=light*ray*(.55f+.45f*sinf(u*3.1f-p*.7f+k))*.62f;if(power<=0)continue;
  float tall=SKY_H*(.26f+.07f*sinf(u*4+p));
  /* from its edge up it fades slowly, and down at once: each step is a product, with no exponential of its own */
  int edge=(int)fminf(fmaxf(ceilf(low),0),SKY_H);float up=expf(-1.9f/tall),down=expf(-1/2.6f);
  float a=power*expf(-(low-(edge-1))/tall*1.9f);for(int y=edge-1;y>=0;y--,a*=up)for(int c=0;c<3;c++)sky_px[y][x][c]+=tint[k][c]*a;
  a=power*expf((low-edge)/2.6f);for(int y=edge;y<SKY_H&&a>.002f;y++,a*=down)for(int c=0;c<3;c++)sky_px[y][x][c]+=tint[k][c]*a;
 }
}
/* the same sky over `out`, for a console without the GPU; `veil` (0 to 1) darkens it so that the letters read well */
static void sky_paint(uint32_t *out,float veil){
 for(int j=0;j+1<H;j+=2){  /* two rows at once: nothing in the sky is that sharp */
  float fy=(float)j*(SKY_H-1)/H;int iy=(int)fy;float v=fy-iy;int row[SKY_W+1][3];static const float dark[3]={6,11,22};
  for(int x=0;x<=SKY_W;x++){float d=veil*(.12f+.38f*fmaxf(0,1-x/(.3f*SKY_W)));
   for(int c=0;c<3;c++)row[x][c]=(int)((fminf(sky_px[iy][x][c]*(1-v)+sky_px[iy+1][x][c]*v,247)*(1-d)+dark[c]*d)*256);}
  uint32_t *start=out+(size_t)j*W,*to=start;enum {CELL=W/SKY_W};
  for(int x=0;x<SKY_W;x++){
   int r=row[x][0],g=row[x][1],b=row[x][2],dr=(row[x+1][0]-r)/CELL,dg=(row[x+1][1]-g)/CELL,db=(row[x+1][2]-b)/CELL;
   for(int i=0;i<CELL;i++,r+=dr,g+=dg,b+=db){int grain=((i*5+j*3)&7)*32;  /* (hides the steps of a dark gradient) */
    *to++=C((r+grain)>>8,(g+grain)>>8,(b+grain)>>8);}
  }
  memcpy(start+W,start,(size_t)W*4);
 }
}
/* ---- the frame around what is chosen in a grid: with the GPU it glides to its next place, over what is already drawn ---- */
typedef struct {float x,y,w,h;} Place;
static Place ring_was,ring_to;static double ring_at=-9;static int ring_on,ring_before;
static Place ring_place(void){float v=motion?ease(now()-ring_at,0,.18):1;return (Place){ring_was.x+(ring_to.x-ring_was.x)*v,ring_was.y+(ring_to.y-ring_was.y)*v,ring_was.w+(ring_to.w-ring_was.w)*v,ring_was.h+(ring_to.h-ring_was.h)*v};}
static void ring(int x,int y,int size){
 Place p={x-9,y-9,size+18,size+18};
 if(!ring_before)ring_was=ring_to=p;
 else if(p.x!=ring_to.x||p.y!=ring_to.y||p.w!=ring_to.w){ring_was=ring_place();ring_to=p;ring_at=now();}
 ring_on=1;
 if(!using_gpu){box(BOX_GLOW,p.x,p.y,p.w,p.h,21,24,ACCENT,150);box(BOX_LINE,p.x,p.y,p.w,p.h,21,4,WHITE,255);}
}
/* ---- pieces of the screens ---- */
#define LEFT 304
#define RIGHT 1224
#define WIDE (RIGHT-LEFT)
static void heading(const char *title,const char *sub){text(LEFT,65,WIDE,title,F_TITLE,WHITE);text(LEFT,103,WIDE,sub,F_BODY,MUTED);}
/* a row of names, the chosen one underlined; kept, so that a touch finds what was drawn */
#define TABS_MAX 16
static int tab_n,tab_y,tab_x[TABS_MAX],tab_w[TABS_MAX];
static void tabs(int y,const char *const *name,int n,int on,int focus){
 int f=F_BODY,fb=F_BOLD,gap=30,total=0;if(n>TABS_MAX)n=TABS_MAX;
 for(int pass=0;pass<2;pass++){total=0;for(int i=0;i<n;i++)total+=textwidth(name[i],i==on?fb:f);if(n>1&&total+gap*(n-1)>WIDE)gap=(WIDE-total)/(n-1);if(gap>=20)break;f=F_SMALL;fb=F_SMALLBOLD;if(!pass)gap=30;}
 tab_n=n;tab_y=y;int x=LEFT;
 for(int i=0;i<n;i++){int w=textwidth(name[i],i==on?fb:f);tab_x[i]=x;tab_w[i]=w;
  if(i==on&&focus)soft(x-11,y-18,w+22,36,12,1);
  text(x,y,w+2,name[i],i==on?fb:f,i==on?WHITE:MUTED);
  if(i==on)box(BOX_FILL,x,y+(focus?21:16),w,3,1.5f,0,ACCENT,255);
  x+=w+gap;}}
static __attribute__((unused)) int tab_hit(int x,int y){if(y>=tab_y-24&&y<tab_y+26)for(int i=0;i<tab_n;i++)if(x>=tab_x[i]-13&&x<tab_x[i]+tab_w[i]+13)return i;return -1;}
/* what the buttons do, at the bottom: "A Open" is the button and its action, drawn, touched and clicked as kept here */
#define BAR_MAX 8
static struct {const char *label;uint64_t button;int x,w;} bar[BAR_MAX];static int bar_n;
static void bar_add(const char *label,uint64_t button){if(label&&*label&&bar_n<BAR_MAX){bar[bar_n].label=label;bar[bar_n++].button=button;}}
static int key_draw(int x,int y,const char *s,int n,uint32_t line,uint32_t color,int show){  /* one button's circle; its width */
 char k[8];snprintf(k,sizeof(k),"%.*s",n,s);if(!strcmp(k,"-"))strcpy(k,"\xe2\x80\x93");int t=textwidth(k,F_SMALLBOLD),w=t+14>27?t+14:27;
 if(show){box(BOX_LINE,x,y-13.5f,w,27,13.5f,1.6f,line,255);text(x+(w-t+1)/2,y,t+2,k,F_SMALLBOLD,color);}
 return w;}
static int bar_item(int i,int x,int show){int from=x;const char *s=bar[i].label,*end=strchr(s,' ');if(!end)end=s+strlen(s);
 while(s<end){const char *e=s;while(e<end&&(*e!='/'||e==s))e++;x+=key_draw(x,673,s,(int)(e-s),MUTED,WHITE,show)+(e<end?5:9);s=e<end?e+1:e;}
 while(*end==' ')end++;int w=textwidth(end,F_TEXT);if(show)text(x,673,w+2,end,F_TEXT,MUTED);return x+w-from;}
static void bar_draw(void){
 int total=0,gap=30;for(int i=0;i<bar_n;i++)total+=bar[i].w=bar_item(i,0,0);
 if(bar_n>1&&total+gap*(bar_n-1)>WIDE+10)gap=(WIDE+10-total)/(bar_n-1);
 int x=RIGHT-total-gap*(bar_n-1);for(int i=0;i<bar_n;i++){bar[i].x=x;bar_item(i,x,1);x+=bar[i].w+gap;}}
static __attribute__((unused)) uint64_t bar_hit(int x,int y){if(y>=650&&y<700)for(int i=0;i<bar_n;i++)if(x>=bar[i].x-9&&x<bar[i].x+bar[i].w+9)return bar[i].button;return 0;}
/* a round button inside a screen: "A  Stop FTP" */
static int pill(int x,int y,const char *label,int on,int strong){
 const char *end=strchr(label,' ');int n=end?(int)(end-label):0;while(end&&*end==' ')end++;if(!end)end=label;
 int f=strong?F_BOLD:F_BODY,k=n?key_draw(0,0,label,n,0,0,0)+11:0,w=20+k+textwidth(end,f)+28,h=strong?56:48;uint32_t ink=on?C(7,19,28):strong?QUIET:WHITE;
 if(on){box(BOX_GLOW,x,y,w,h,h/2.f,28,ACCENT,strong?90:60);box(BOX_FILL,x,y,w,h,h/2.f,0,ACCENT,255);}
 else{soft(x,y,w,h,h/2.f,0);box(BOX_LINE,x,y,w,h,h/2.f,1.4f,MUTED,120);}
 if(n)key_draw(x+20,y+h/2,label,n,ink,ink,1);
 text(x+20+k,y+h/2,textwidth(end,f)+2,end,f,ink);return w;}
static void badge(int x,int y,const char *s,uint32_t color){int w=textwidth(s,F_SMALLBOLD);box(BOX_FILL,x,y,w+18,25,12.5f,0,C(4,9,20),215);text(x+9,y+12,w+2,s,F_SMALLBOLD,color);}
static void draw_bar(int x,int y,int w,int h,double part,uint32_t color){
 float f=(float)(w*fmin(fmax(part,0),1));box(BOX_FILL,x,y,w,h,h/2.f,0,WHITE,42);
 if(f>=1){if(f<h)f=h;box(BOX_GLOW,x,y,f,h,h/2.f,14,color,110);box(BOX_FILL,x,y,f,h,h/2.f,0,color,255);}}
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
static void cover_load(void){current_art=art_get(selected);}
#endif
/* a picture's colour at a point (in its own pixels), smoothly */
static uint32_t art_at(const uint32_t *img,int w,int h,float fx,float fy){
 fx=fmaxf(0,fminf(w-1,fx));fy=fmaxf(0,fminf(h-1,fy));int ix=(int)fx,iy=(int)fy,nx=ix+1<w?ix+1:ix,ny=iy+1<h?iy+1:iy;unsigned u=(unsigned)((fx-ix)*255),v=(unsigned)((fy-iy)*255);
 return mix(mix(img[iy*w+ix],img[iy*w+nx],u),mix(img[ny*w+ix],img[ny*w+nx],u),v);}
/* the same on both colours at once, quickly: a cover is some 76000 pixels. `t`: 0 to 256 */
static inline uint32_t blend2(uint32_t a,uint32_t b,unsigned t){const uint32_t m=0xff00ff;return (((a&m)*(256-t)+(b&m)*t)>>8&m)|((((a>>8)&m)*(256-t)+((b>>8)&m)*t)&~m);}
/* a square cover with round corners. A picture that is not square is shown whole, over itself out of focus */
static void tile(const uint32_t *img,int iw,int ih,int x,int y,int size,float radius){
 int xx=sp(x),yy=sp(y),n=sp(x+size)-xx,whole=iw*10<ih*9||ih*10<iw*9;float rr=radius*UI_SCALE;
 enum {SOFT=10};uint32_t blur[SOFT*SOFT];int edge=iw<ih?iw:ih,ox=(iw-edge)/2,oy=(ih-edge)/2;
 if(whole)for(int j=0;j<SOFT;j++)for(int i=0;i<SOFT;i++){unsigned acc[3]={0},k=0;
  for(int b=oy+j*edge/SOFT;b<oy+(j+1)*edge/SOFT;b+=2)for(int a=ox+i*edge/SOFT;a<ox+(i+1)*edge/SOFT;a+=2){uint32_t c=img[b*iw+a];acc[0]+=c&255;acc[1]+=(c>>8)&255;acc[2]+=(c>>16)&255;k++;}
  if(!k)k=1;blur[j*SOFT+i]=C(acc[0]*2/(k*5),acc[1]*2/(k*5),acc[2]*2/(k*5));}
 float scale=whole?(float)n/(iw>ih?iw:ih):(float)n/edge,sx=(iw-n/scale)/2,sy=(ih-n/scale)/2;
 int cw=whole&&iw<ih?(int)(iw*scale):n,ch=whole&&ih<iw?(int)(ih*scale):n,cx=(n-cw)/2,cy=(n-ch)/2;
 if(n>W||iw<1||ih<1)return;
 static int col[W];static unsigned part[W];
 for(int i=0;i<n;i++){float f=fmaxf(0,fminf(iw-1.001f,sx+(i+.5f)/scale-.5f));col[i]=(int)f;part[i]=(unsigned)((f-col[i])*256);}
 for(int j=0;j<n;j++){
  float f=fmaxf(0,fminf(ih-1.001f,sy+(j+.5f)/scale-.5f));int iy=(int)f;unsigned v=(unsigned)((f-iy)*256);const uint32_t *r0=img+(size_t)iy*iw,*r1=iy+1<ih?r0+iw:r0;
  for(int i=0;i<n;i++){
  float dx=fmaxf(rr-i-.5f,i+.5f-(n-rr)),dy=fmaxf(rr-j-.5f,j+.5f-(n-rr));unsigned m=dx>0&&dy>0?coverage(.5f+rr-sqrtf(dx*dx+dy*dy)):255;if(!m)continue;
  if(whole&&(i<cx||i>=cx+cw||j<cy||j>=cy+ch)){pixel_hd(xx+i,yy+j,art_at(blur,SOFT,SOFT,(i+.5f)*SOFT/n-.5f,(j+.5f)*SOFT/n-.5f),m);continue;}
  int x0=col[i],x1=x0+1<iw?x0+1:x0;uint32_t c=blend2(blend2(r0[x0],r0[x1],part[i]),blend2(r1[x0],r1[x1],part[i]),v);
  if((c>>24)>=254)c|=0xff000000u;
  pixel_hd(xx+i,yy+j,c,m*(c>>24)/255);}}}
static void tile_empty(int x,int y,int size,float radius){box(BOX_FILL,x,y,size,size,radius,0,C(170,215,255),30);box(BOX_LINE,x,y,size,size,radius,1,WHITE,26);}
static void tile_art(const Artwork *a,int x,int y,int size,int ic){
 float r=size<70?9:14;if(a&&a->art){tile(a->pixels,THUMB,THUMB,x,y,size,r);return;}
 tile_empty(x,y,size,r);if(size<70)icon(ic,0,x+size/2-12,y+size/2-12,MUTED,255);else icon(ic,1,x+size/2-32,y+size/2-32,MUTED,200);
}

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
 run_loader=1;  /* (it is inside NUPlay: direct.h) */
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
static int play_ready(void){return selected>=0&&selected<narch&&run_loader&&run_game_ok&&!busy;}
static int play_w;  /* the round Play button of a game's page, as drawn */
static void draw_game_header(void){
 char v[400],why[260];int have=selected>=0&&selected<narch,full=tab==1;
 const char *name[5];for(int i=0;i<5;i++)name[i]=T(game_tab_names[i]);
 tabs(65,name,5,game_tab_index(tab),0);
 const char *title=current_art&&current_art->title[0]?current_art->title:have?files[selected]:T("No game");
 char sz[40]="-",ver[40]="";if(current_art&&current_art->ok)fmt_size(sz,sizeof(sz),current_art->size);if(run_game_ok&&run_game.version)snprintf(ver,sizeof(ver),T("  ·  update %u"),run_game.version>>16);
 snprintf(v,sizeof(v),"%s  ·  %s%s",current_art&&current_art->display[0]?current_art->display:T("Version not supplied"),sz,ver);
 const char *st="";uint32_t col=MUTED;
 if(run_msg[0]){st=T(run_msg);col=CYAN;}
 else if(!have)st="";
 else if(!run_loader){st=T("NUP loader missing: extract the NUPlay SD ZIP to the card again");col=RED;}
 else if(!run_game_ok){snprintf(why,sizeof(why),T("Can't be played: %s"),run_game.why[0]?T(run_game.why):T("not read"));st=why;col=RED;}
 else{st=T("Ready to play");col=GREEN;}
 play_w=0;
 if(!full){tile_art(current_art,LEFT,104,60,I_SW2);text(LEFT+78,121,WIDE-78,title,F_HEAD,WHITE);text(LEFT+78,150,440,v,F_TEXT,MUTED);int room=WIDE-78-textwidth(v,F_TEXT)-24;text_right(RIGHT,150,room>390?room:390,st,F_TEXT,col);return;}
 tile_art(current_art,LEFT,112,288,I_SW2);
 text(640,136,RIGHT-640,title,F_TITLE,WHITE);text(640,176,RIGHT-640,v,F_BODY,MUTED);text(640,204,RIGHT-640,st,textwidth(st,F_TEXT)>RIGHT-640?F_SMALL:F_TEXT,col);
 play_w=pill(640,228,T("A  Play"),play_ready(),1);
}
static void fact(int row,const char *what,const char *value,uint32_t color){int y=310+row*28;text(640,y,140,what,F_BODY,MUTED);text(782,y,RIGHT-782,value,F_BODY,color);}
static void draw_overview(void){
 char v[256],s[600];
 fact(0,T("Saved games"),run_saved?T("On the card"):T("None yet"),run_saved?WHITE:QUIET);
 {char lang[16];game_lang_get(&run_cfg,lang,sizeof(lang));int li=game_lang_index(lang);fact(1,T("Language"),lang[0]?(li>=0?T(game_langs[li].name):lang):T("The console's"),WHITE);}
 if(run_cfg.from)snprintf(s,sizeof(s),"%s%s%s%s%s",run_cfg.mine[0]?T("yours: "):"",run_cfg.mine,run_cfg.mine[0]&&run_cfg.known[0]?"  ·  ":"",run_cfg.known[0]?T("known: "):"",run_cfg.known);
 else snprintf(s,sizeof(s),"%s",T("None (the loader decides)"));
 fact(2,T("Settings"),s,run_cfg.from?WHITE:QUIET);
 fact(3,T("Archive"),index_ok?(verified?T("Full SHA-256 verified"):T("Index verified")):T("Not verified"),verified?GREEN:index_ok?ACCENT:QUIET);
 if(index_ok){char f[80],d[80];snprintf(f,sizeof(f),T("%" PRIu64 " file%s"),file_count,file_count==1?"":"s");snprintf(d,sizeof(d),T("%" PRIu64 " folder%s"),dir_count,dir_count==1?"":"s");snprintf(v,sizeof(v),"%s, %s",f,d);}
 else snprintf(v,sizeof(v),"%s",busy?T("Reading contents..."):T("Y  Read contents"));
 fact(4,T("Contents"),v,index_ok?WHITE:QUIET);
 /* the rest, small: for whoever looks for it */
 box(BOX_FILL,LEFT,458,WIDE,1,0,0,WHITE,36);
 int y=482;
#define NOTE(color) do{text(LEFT,y,WIDE,s,F_SMALL,color);y+=25;}while(0)
 snprintf(s,sizeof(s),"%s",T(state));if(*s)NOTE(index_ok?(audit.failed?RED:verified?GREEN:(audit.modules&&audit.passed==audit.modules&&!audit.partial?GREEN:CYAN)):MUTED);
 if(run_game_ok){char ver[40];snprintf(ver,sizeof(ver),"%s",T("the game"));if(run_game.version)snprintf(ver,sizeof(ver),T("update %u"),run_game.version>>16);snprintf(s,sizeof(s),T("Program  %s, %u module%s (about %" PRIu64 " MB)"),ver,run_game.modules,run_game.modules==1?"":"s",run_game.modmb);}
 else snprintf(s,sizeof(s),T("Program  %s"),run_game.why[0]?T(run_game.why):T("not read"));
 NOTE(run_game_ok?MUTED:RED);
 if(run_old)snprintf(s,sizeof(s),T("Folder  .nx2/%s: %" PRIu64 " MB of NUPlay 0.31's files, removed on play"),run_game.home_hex,(run_old+0xFFFFF)>>20);
 else snprintf(s,sizeof(s),T("Folder  .nx2/%s%s"),run_game_ok?run_game.home_hex:"-",run_saved?T(": saved data, log"):"");
 NOTE(MUTED);
 if(index_ok){unsigned a=0,b=0,m=0;for(unsigned i=0;i<nr;i++)if(!rows[i].dir){a+=rows[i].group==1;b+=rows[i].group==2;m+=media(rows[i].name);}
  char e[90],r[120];snprintf(e,sizeof(e),T("%u file%s listed"),a,a==1?"":"s");snprintf(r,sizeof(r),T("%u file%s listed  |  %u media"),b,b==1?"":"s",m);
  snprintf(s,sizeof(s),"ExeFS  %s     RomFS  %s",e,r);NOTE(MUTED);
  snprintf(s,sizeof(s),T("Base %u | Updates %u | DLC %u | Other %u"),package_base,package_update,package_dlc,package_other);NOTE(MUTED);}
 if(current_art&&current_art->ok){snprintf(s,sizeof(s),T("Title ID %016" PRIX64 "  |  Content version %u  |  %u package(s)"),current_art->id,current_art->version,current_art->packages);NOTE(MUTED);}
#undef NOTE
}
static void draw_run(void){  /* the Log tab: the loader's last run */
 char v[200];soft(LEFT-16,184,WIDE+32,446,16,0);
 const PortStatus *p=&run_port;char when[40]="";time_t t=p->crash?p->crash_time:p->log_time;if(p->crash||p->log){struct tm *tm=localtime(&t);if(tm)strftime(when,sizeof(when),"%Y-%m-%d %H:%M",tm);}
 text(LEFT,210,300,run_files[run_view],F_BOLD,WHITE);
 snprintf(v,sizeof(v),"%s  %s",run_tail.size?"":T("empty or missing"),when);text_right(RIGHT,210,560,v,F_TEXT,MUTED);
 for(int i=0;i<LOG_ROWS&&run_off+i<run_tail.count;i++)text(LEFT,246+i*31,WIDE,run_tail.line[run_off+i],F_SMALL,run_view==0?RED:MUTED);
 if(!run_tail.count)text(LEFT,250,WIDE,T("Nothing recorded yet. After a game runs, the loader writes log.txt, and crash.txt if it ended badly."),F_SMALL,MUTED);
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
/* the partial file is removed from the card (mtp.c) */
static void mtp_cancel_copy(void){if(mtp_op){mtp_cancel=1;dirty=1;}}
/* above the names in the sidebar, while a computer can reach the card */
static void side_line(int y,const char *s,uint32_t dot,uint32_t color){box(BOX_FILL,48,y-4.5f,9,9,4.5f,0,dot,255);text(67,y,210,s,F_TEXT,color);}
static void draw_mtp_line(void){
 int s=mtp_line();mtp_line_drawn=s;
 if(xfer.on)side_line(s?512:541,xfer.busy?(xfer.want==4?T("Wi-Fi sending"):T("Wi-Fi receiving")):xfer.cfd>=0?T("Wi-Fi connected"):T("Wi-Fi waiting"),xfer.cfd>=0?ACCENT:QUIET,xfer.busy?WHITE:MUTED);
 if(!s)return;
 MtpProgress p;mtpGetProgress(&p);
 if(s==2&&p.refused[0]){side_line(541,T("USB: no room"),RED,WHITE);return;}
 if(s<3){side_line(541,s==2?T("USB connected"):T("USB waiting"),s==2?ACCENT:QUIET,MUTED);return;}
 int part=mtp_percent(&p);char v[64];
 if(part>=0)snprintf(v,sizeof(v),T("USB copying, %d%%"),part);else snprintf(v,sizeof(v),"%s",T("USB copying..."));
 side_line(541,v,ACCENT,WHITE);
}
static uint64_t space_free,space_total;static void space_read(double age);static void fmt_space(char *o,size_t n,uint64_t v);
/* a file that does not fit on the card. A size of 0 is one the computer did not say: the card filled up */
static void draw_no_room(const char *name,uint64_t size,uint64_t left){
 char v[300],a[40],b[40],c[40];box(BOX_FILL,LEFT,412,WIDE,102,16,0,C(48,20,34),225);box(BOX_LINE,LEFT,412,WIDE,102,16,1.2f,RED,255);
 snprintf(v,sizeof(v),T("Does not fit: %s"),name);text(LEFT+25,446,WIDE-50,v,F_BOLD,RED);
 fmt_space(a,sizeof(a),size);fmt_space(b,sizeof(b),left);fmt_space(c,sizeof(c),size>left?size-left:0);
 if(size)snprintf(v,sizeof(v),T("It takes %s and %s are left. Free %s and copy it again."),a,b,c);
 else snprintf(v,sizeof(v),"%s",T("The card filled up. Free some space and copy it again."));
 text(LEFT+25,480,WIDE-50,v,F_BODY,WHITE);}
#define SPACE_LOW 1000000000ULL   /* less than this is said in red */
static void draw_space(int red){
 char v[100],a[40],b[40];if(!space_total)return;
 red|=space_free<SPACE_LOW;fmt_space(a,sizeof(a),space_free);fmt_space(b,sizeof(b),space_total);snprintf(v,sizeof(v),T("%s free of %s"),a,b);
 text(LEFT,584,300,T("SD card"),F_TEXT,MUTED);text_right(RIGHT,584,500,v,red?F_BOLD:F_TEXT,red?RED:WHITE);
 double left=(double)space_free/space_total;float used=(float)(WIDE*(1-left));
 box(BOX_FILL,LEFT,605,WIDE,8,4,0,red?RED:ACCENT,255);if(used>=8)box(BOX_FILL,LEFT,605,used,8,4,0,C(140,156,182),255);}
/* the file going over USB, or the last one: its name, a bar, and how much, how fast and how long */
static void draw_mtp_copy(void){
 MtpProgress p;mtpGetProgress(&p);
 if(p.refused[0]){draw_no_room(p.refused,p.refusedSize,p.refusedFree);return;}
 if(!p.name[0])return;
 int part=mtp_percent(&p);char v[120],done[40],total[40];uint32_t color=p.failed?RED:p.active?ACCENT:GREEN;
 text(LEFT,430,600,p.failed?T(mtp_dropped?"The copy was cancelled":"The copy was interrupted"):p.toDevice?(p.active?T("Copying to the console"):T("Copied to the console")):p.active?T("Copying to the computer"):T("Copied to the computer"),F_BODY,color);
 if(p.received){snprintf(v,sizeof(v),T("%u file%s received"),p.received,p.received==1?"":"s");text_right(RIGHT,430,300,v,F_TEXT,MUTED);}
 text(LEFT,466,WIDE,p.name,F_HEAD,WHITE);
 draw_bar(LEFT,502,WIDE,8,part>=0?part/100.:p.active?0:1,color);
 fmt_size(done,sizeof(done),p.done);fmt_size(total,sizeof(total),p.total);
 const char *cell[4];char a[24],b[100],c[40],d[60]="";int n=0;
 if(p.active&&part>=0){snprintf(a,sizeof(a),"%d %%",part);cell[n++]=a;snprintf(b,sizeof(b),T("%s of %s"),done,total);}else snprintf(b,sizeof(b),"%s",done);
 cell[n++]=b;snprintf(c,sizeof(c),"%.1f MB/s",p.speed/1e6);cell[n++]=c;
 if(p.active&&part>=0){double secs=p.speed>0?(p.total-p.done)/p.speed:0;
  if(secs>=90)snprintf(d,sizeof(d),T("%d min left"),(int)(secs/60+.5));else if(secs>=1)snprintf(d,sizeof(d),T("%d s left"),(int)(secs+.5));
  if(d[0])cell[n++]=d;}
 int used=0,x=LEFT;for(int i=0;i<n;i++)used+=textwidth(cell[i],F_BODY);
 for(int i=0;i<n;i++){text(x,536,WIDE,cell[i],F_BODY,MUTED);x+=textwidth(cell[i],F_BODY)+(n>3?(WIDE-used)/(n-1):56);}
}
#define XFER_Y 336   /* the round buttons of Transfer */
static int xfer_w,xfer_cancel_x,xfer_cancel_w;
static void draw_transfer(void){
 char v[320];static const char *const way[2]={"Wi-Fi","USB"};
 heading(T("Transfer"),T("Copy games from the computer"));
 tabs(154,way,2,xfer_mode,content_focus&&!xfer_row);
 xfer_cancel_w=0;space_read(mtp_op||xfer.busy?2:10);
 if(xfer_mode==0){
  if(xfer.on){if(xfer.port==FTP_USUAL_PORT)snprintf(v,sizeof(v),"ftp://%s",xfer_ip);else snprintf(v,sizeof(v),"ftp://%s:%d",xfer_ip,xfer.port);
   text(LEFT,208,WIDE,T(xfer.status),F_BODY,xfer.cfd>=0?GREEN:ACCENT);text(LEFT,246,WIDE,v,F_HEAD,WHITE);
   const char *how=T("In FileZilla, WinSCP or Windows Explorer: that address, any user and password, passive mode.");int two=textwidth(how,F_SMALL)>WIDE;  /* (the Japanese one takes two lines) */
   for(int i=0;*how&&i<2;i++){char line[300];wrap_line(&how,WIDE,F_SMALL,line,sizeof(line));text(LEFT,two?275+i*18:284,WIDE,line,F_SMALL,MUTED);}
   snprintf(v,sizeof(v),T("The whole SD card is there. Games go in %s/ (send a broken one again to finish it)."),sd_less(ARCHIVES));
   text(LEFT,two?311:308,WIDE,v,F_SMALL,MUTED);}
  else{
   text(LEFT,208,WIDE,xfer.status[0]?T(xfer.status):T("Not running"),F_BODY,xfer.status[0]?RED:MUTED);
   text(LEFT,246,WIDE,T("Wi-Fi / FTP server"),F_HEAD,WHITE);
   text(LEFT,284,WIDE,T("Press A to open the SD card to the computers on the same network."),F_TEXT,MUTED);}
  xfer_w=pill(LEFT,XFER_Y,xfer.on?T("A  Stop FTP"):T("A  Start FTP"),content_focus&&xfer_row==1,0);
  if(xfer.busy){char more[40]="";if(xfer.more)snprintf(more,sizeof(more),T(" (and %d more)"),xfer.more);snprintf(v,sizeof(v),xfer.want==4?T("Sending %.140s%s   %.0f MB   %.1f MB/s"):T("Receiving %.140s%s   %.0f MB   %.1f MB/s"),xfer.name,more,(double)xfer.done/1e6,xfer.speed/1e6);text(LEFT,430,WIDE,v,F_BOLD,WHITE);}
  else if(xfer.received&&!xfer.refused[0]){snprintf(v,sizeof(v),T("%d game%s received: they are in Games when you leave this screen"),xfer.received,xfer.received==1?"":"s");text(LEFT,430,WIDE,v,F_BOLD,GREEN);}
  int no_room=!xfer.busy&&xfer.refused[0],low=xfer.busy&&xfer.want==3&&space_total&&space_free<SPACE_LOW;
  if(no_room)draw_no_room(xfer.refused,xfer.refused_size,xfer.refused_left);
  else if(low)text(LEFT,468,WIDE,T("The card is almost full: this copy may not fit."),F_BODY,RED);
  else{int first=xfer.nlog>4?xfer.nlog-4:0;for(int i=first;i<xfer.nlog;i++)text(LEFT,464+(i-first)*26,WIDE,xfer.log[i],F_SMALL,MUTED);}
  draw_space(no_room);
 } else {
  mtp_refresh();
  int st=mtp_state,on=st==MTP_WAITING||st==MTP_CONNECTED,link=mtp_link;mtp_drawn=st;mtp_link_drawn=link;
  const char *what,*help;uint32_t color=MUTED;
  if(st==MTP_CONNECTED){what=T("Connected to the computer");color=GREEN;help=T("Open \"Nintendo Switch 2\" on the computer. USB stays on in the rest of NUPlay until you exit.");}
  else if(on){what=T("Waiting for the computer");color=ACCENT;help=T("Use the USB-C port on the bottom of the console and a USB data cable.");}
  else if(st==MTP_FAILED){snprintf(v,sizeof(v),T("USB could not start (%08X)"),(unsigned)mtp_error);what=v;color=RED;help=T("Press A to try again.");}
  else{what=T("Not running");help=T("Press A to show the SD card on a computer.");}
  text(LEFT,208,WIDE,what,F_BODY,color);text(LEFT,246,WIDE,T("USB / MTP connection"),F_HEAD,WHITE);text(LEFT,284,WIDE,help,F_TEXT,MUTED);
  if(st==MTP_CONNECTED)draw_mtp_copy();
  else if(on){
   /* the raw usb:ds state (UsbState) tells a cable or port without data from a computer that does not set the device up */
   if(mtp_error)snprintf(v,sizeof(v),T("USB error %08X, trying again"),(unsigned)mtp_error);
   else snprintf(v,sizeof(v),T("USB state %d (highest %d): %s"),link,mtp_top,link<=UsbState_Detached?T("no connection seen"):link<=UsbState_Powered?T("power only, no data from the computer"):link==UsbState_Suspended?T("suspended by the computer"):T("the computer is setting it up"));
   text(LEFT,430,WIDE,v,F_TEXT,MUTED);}
  {MtpProgress p;mtpGetProgress(&p);draw_space(p.refused[0]!=0);}
  if(xfer_row==2&&mtp_line()!=3)xfer_row=1;
  xfer_w=pill(LEFT,XFER_Y,on?T("A  Stop MTP"):T("A  Start MTP"),content_focus&&xfer_row==1,0);
  if(mtp_line()==3){xfer_cancel_x=LEFT+xfer_w+18;xfer_cancel_w=pill(xfer_cancel_x,XFER_Y,T("Y  Cancel copy"),content_focus&&xfer_row==2,0);}
 }
}
/* Emulators: the systems (their names, L/R), the chosen one's games with their covers, and what it has (its emulator, a BIOS) */
#define EMU_COLS 5
#define EMU_ROWS 2
#define EMU_PAGE (EMU_COLS*EMU_ROWS)
#define EMU_BOX 144
#define EMU_X(c) (LEFT+(c)*194)
#define EMU_Y(r) (190+(r)*198)
static void emu_icon_draw(int k,int x,int y,int size){
 if(!emu_icon_px[k]){int w=0,h=0;unsigned char *v=image_decode(emu_systems[k].icon,emu_systems[k].icon_len,&w,&h);
  if(v&&w==128&&h==128&&(emu_icon_px[k]=malloc(128*128*4)))memcpy(emu_icon_px[k],v,128*128*4);if(v)image_free(v);}
 if(emu_icon_px[k])tile(emu_icon_px[k],128,128,x,y,size,size/5.f);else text_mid(x-20,y+size/2,size+40,emu_systems[k].tag,F_BOLD,WHITE);
}
#include "home.h"
#include "folders.h"
#include "covers.h"
#include "pick.h"
static void draw_emus(void){
 char v[400],games[60];const EmuSystem *s=&emu_systems[emu_sys];
 /* what it has (no emulator's name on the screen: ready, or Not Installed) */
 int bios_missing=emu_have&&s->kind==EMU_OWN&&s->bios>0&&!emu_list.bios;
 snprintf(games,sizeof(games),T("%d game%s"),emu_list.n,emu_list.n==1?"":"s");
 if(!emu_have)snprintf(v,sizeof(v),"%s",T("Not Installed"));
 else if(s->kind!=EMU_OWN||s->bios<0)snprintf(v,sizeof(v),"%s  ·  %s",games,T("Emulator ready"));
 else{char bios[260];
  if(emu_list.bios)snprintf(bios,sizeof(bios),"BIOS: %s",emu_list.bios_name);
  else if(bios_missing)snprintf(bios,sizeof(bios),T("BIOS missing (put yours in %s/bios/)"),sd_less(s->folder));
  else snprintf(bios,sizeof(bios),"%s",T("BIOS: the emulator's own"));
  snprintf(v,sizeof(v),"%s  ·  %s  ·  %s",games,T("Emulator ready"),bios);}
 text(LEFT,65,WIDE,s->name,F_TITLE,WHITE);text(LEFT,103,WIDE,v,F_BODY,emu_have&&!bios_missing?MUTED:RED);
 const char *name[TABS_MAX];int n=EMU_SYSTEMS<TABS_MAX?EMU_SYSTEMS:TABS_MAX;for(int k=0;k<n;k++)name[k]=emu_systems[k].tag;
 tabs(146,name,n,emu_sys,content_focus&&(emu_top||!emu_list.n));
 /* the games: covers, two a frame read */
 int base=emu_pos/EMU_PAGE*EMU_PAGE,loads=0;
 if(emu_list.n&&content_focus&&!emu_top)ring(EMU_X((emu_pos-base)%EMU_COLS),EMU_Y((emu_pos-base)/EMU_COLS),EMU_BOX);
 for(int i=base;i<emu_list.n&&i<base+EMU_PAGE;i++){int x=EMU_X((i-base)%EMU_COLS),y=EMU_Y((i-base)/EMU_COLS),on=i==emu_pos&&content_focus&&!emu_top;
  EmuGame *g=&emu_list.g[i];EmuCover *cv=&emu_covers[i];
  if(!cv->tried&&g->cover[0]&&loads<2){emu_cover_load(i);loads++;}
  if(!cv->tried&&g->cover[0])dirty=1;
  if(cv->px)tile(cv->px,cv->w,cv->h,x,y,EMU_BOX,14);
  else{tile_empty(x,y,EMU_BOX,14);emu_icon_draw(emu_sys,x+(EMU_BOX-60)/2,y+38,60);text_mid(x,y+121,EMU_BOX,g->ext,F_SMALL,MUTED);}
  if(g->crypt)badge(x+8,y+8,g->crypt==EMU_CRYPT?T("Encrypted"):T("Decrypted"),g->crypt==EMU_CRYPT?RED:GREEN);
  if(home_loved(emu_sys,g->rel))star_draw(x,y,EMU_BOX);
  text(x,y+EMU_BOX+24,176,g->name,on?F_BOLD:F_TEXT,on?WHITE:MUTED);}
 if(!emu_list.n){text(LEFT,220,WIDE,T("No games yet."),F_HEAD,WHITE);
  snprintf(v,sizeof(v),T("Copy them to %s/ (a game in a folder of its own works too)."),sd_less(emu_games(s)));text(LEFT,264,WIDE,v,F_TEXT,MUTED);
  text(LEFT,294,WIDE,T("Their covers: covers/<the game's name>.png or .jpg (the build script's --covers fetches them)."),F_TEXT,MUTED);
  if(s->kind==EMU_OWN&&s->bios>=0){text(LEFT,324,WIDE,T("A BIOS you have dumped from your console goes in its bios/ folder."),F_TEXT,MUTED);
  text(LEFT,354,WIDE,s->bios>0?T("This emulator needs it: it has none of its own."):T("Without one, the emulator uses its own (where it has one)."),F_TEXT,MUTED);}}
 if(emu_msg[0])text(LEFT,600,WIDE,T(emu_msg),F_TEXT,RED);
 else if(emu_list.n&&emu_list.g[emu_pos].crypt==EMU_CRYPT)text(LEFT,600,WIDE,T("This game is encrypted and can't be opened: only decrypted games work."),F_TEXT,RED);
 else if(emu_list.n){EmuGame *g=&emu_list.g[emu_pos];snprintf(v,sizeof(v),"%s   (%s, %d / %d)",g->name,g->ext,emu_pos+1,emu_list.n);text(LEFT,600,WIDE,v,F_SMALL,QUIET);}
}
static int media_chosen(void);static int media_managed(void);static int media_bar(void);
/* the buttons at the bottom of each screen */
#include "home_icon.h"
static void select_archive(int i);static void archives_read(void);static void change_tab(int t);
#include "dump.h"
#include "memory.h"
#include "nand.h"
static void bar_for(void){
 const uint64_t A=HidNpadButton_A,X=HidNpadButton_X,Y=HidNpadButton_Y,B=HidNpadButton_B,P=HidNpadButton_Plus,M=HidNpadButton_Minus,ZR=HidNpadButton_ZR,R3=HidNpadButton_StickR;
 bar_n=0;
 if(lg_open){bar_add(T("A Choose"),A);return;}
 if(media_bar())return;
 if(dm==DM_RUN){bar_add(T("B Cancel"),B);return;}
 if(cov){if(cov!=COV_WORK)bar_add(T("A Choose"),A);bar_add(cov==COV_WORK?T("B Cancel"):T("B Close"),B);return;}
 if(fold_on&&fold_hb){if(fold_n)bar_add(fold_names[fold_pos].dir?T("A Open"):T("A Choose"),A);bar_add(fold_dir[0]?T("B Up"):T("B Cancel"),B);return;}
 if(fold_on&&fold_pick){if(pk==PK_WAIT)return;if(pk!=PK_FAIL&&(pk||fold_n))bar_add(pk||!fold_names[fold_pos].dir?T("A Choose"):T("A Open"),A);bar_add(pk==PK_FAIL?T("B Close"):!pk&&fold_dir[0]?T("B Up"):T("B Cancel"),B);return;}
 if(fold_on&&fop){if(fop==FOP_RUN)bar_add(T("B Cancel"),B);else if(fop!=FOP_WAIT){bar_add(T("A Choose"),A);bar_add(fop==FOP_MENU?T("B Close"):T("B Cancel"),B);}return;}
 if(fold_on){if(fold_n)bar_add(fold_names[fold_pos].name[0]=='/'?T("A Choose"):T("A Open"),A);bar_add(T("X Use this path"),X);bar_add(T("- Options"),M);bar_add(T("Y Usual path"),Y);bar_add(fold_dir[0]?T("B Up"):T("B Cancel"),B);return;}
 if(mem){if(mem==MEM_DONE||mem==MEM_FAILED)bar_add(T("A Close"),A);else{bar_add(T("A Choose"),A);bar_add(T("B Cancel"),B);}return;}
 if(nb){if(nb==NB_ASK){bar_add(T("A Choose"),A);bar_add(T("B Cancel"),B);}else if(nb!=NB_RUN&&nb!=NB_LOOK)bar_add(T("A Close"),A);return;}
 if(hi){if(hi==HI_ASK||hi==HI_REMOVE){bar_add(T("A Choose"),A);bar_add(T("B Cancel"),B);}else if(hi!=HI_RUN)bar_add(T("A Close"),A);return;}
 if(pop){if(pop==POP_FAILED)bar_add(T("A Close"),A);else if(pop!=POP_BUSY){bar_add(T("A Choose"),A);bar_add(pop==POP_MENU?T("B Close"):T("B Cancel"),B);}return;}
 if(busy)bar_add(T("B Cancel"),B);
 else if(tab==6&&hb_catalog_mode){bar_add(T("A Details"),A);bar_add(T("B Back"),B);}
 else if(tab==6&&hb_asset_mode){bar_add(T("A Choose"),A);bar_add(T("B Cancel"),B);}
 else if(tab==6&&hb_remove_prompt){bar_add(T("A Remove"),A);bar_add(T("B Cancel"),B);}
 else if(tab==6&&hb_update_prompt){bar_add(T("A Update"),A);bar_add(T("B Cancel"),B);}
 else if(tab==6&&hb_candidate_mode){bar_add(T("A Choose"),A);bar_add(T("B Cancel"),B);}
 else if(tab==6&&content_focus){bar_add(T("A Open"),A);bar_add(T("X Find homebrews"),X);bar_add(T("Y Check updates / repository"),Y);bar_add(T("- Remove"),M);bar_add(T("+ Catalog"),P);bar_add(T("B Home"),B);}
 else if(!content_focus){bar_add(T("A Enter"),A);if(tab!=HOME_TAB)bar_add(T("B Home"),B);}
 else if(tab==HOME_TAB){if(home_n[home_row]){bar_add(T("A Play"),A);bar_add(T("X Options"),X);}else bar_add(T("A Games"),A);}
 else if(tab==0){if(narch>0){bar_add(T("A Open"),A);bar_add(T("- Play"),M);bar_add(T("X Options"),X);}bar_add(T("ZL Custom path"),HidNpadButton_ZL);bar_add(T("Y Refresh"),Y);bar_add(T("B Home"),B);}
 else if(tab==SWITCH1_TAB){if(ns1_count&&(ns1_have||nd_find(ns1_files[ns1_pos])>=0))bar_add(T("A Play"),A);if(ns1_count)bar_add(T("X Options"),X);if(ns1_wait)bar_add(T("- Put back"),M);bar_add(T("ZL Custom path"),HidNpadButton_ZL);bar_add(T("Y Refresh"),Y);bar_add(T("B Home"),B);}
 else if(tab==5){bar_add(T("A Change"),A);bar_add(T("X Animations"),X);bar_add(T("Y GPU"),Y);bar_add(T("B Home"),B);}
 else if(tab==TRANSFER_TAB){
  bar_add(!xfer_mode?(xfer.on?T("A Stop FTP"):T("A Start FTP")):xfer_row==2?T("A Cancel copy"):mtp_running?T("A Stop MTP"):T("A Start MTP"),A);
  if(xfer_mode==1&&mtp_line()==3&&xfer_row!=2)bar_add(T("Y Cancel copy"),Y);bar_add(xfer_mode?"X Wi-Fi":"X USB",X);bar_add(T("B Home"),B);}
 else if(tab==EMU_TAB){if(emu_list.n)bar_add(emu_top?T("A Games"):T("A Play"),A);if(emu_list.n&&!emu_top)bar_add(T("X Options"),X);bar_add(T("L/R System"),0);bar_add(T("ZL Custom path"),HidNpadButton_ZL);bar_add(T("Y Refresh"),Y);bar_add(T("B Home"),B);}
 else if(tab==DUMP_TAB){if(dm==DM_DONE)bar_add(T("A Open"),A);else if(dm==DM_ASK?dm_fits():dm==DM_FAILED)bar_add(T(dm==DM_ASK?"A Dump":"A Retry"),A);bar_add(T("Y Refresh"),Y);bar_add(T("B Home"),B);}
 else if(media_tab(tab)){if(media_chosen())bar_add(T("A Open"),A);else if(media_managed())bar_add(T("A Install"),A);if(media_managed())bar_add(T("X Manage"),X);bar_add(T("Y Check all"),Y);bar_add(T("B Home"),B);}
 else if(detail){if(can_play)bar_add(T("A Play video"),A);bar_add(T("B Close"),B);}
 else{  /* a game's page */
  if(tab==2||tab==3){bar_add(T("A Details"),A);bar_add(T("- Play"),M);bar_add(T("Y Read contents"),Y);}
  else{bar_add(T("A Play"),A);
   if(tab==4){bar_add(T("X Verify SHA-256"),X);bar_add(T("ZR Audit modules"),ZR);}
   else if(tab==7){bar_add(T("X Next file"),X);bar_add(T("Y Refresh"),Y);}
   else{bar_add(T("X Language"),X);bar_add(T("Y Read contents"),Y);}}
  bar_add(T("R3 Settings"),R3);bar_add(T("B Games"),B);}
 bar_add(T("+ Exit"),P);
}
/* the sky (or its place), the logo, the sections, and who makes NUPlay: around every screen */
#define SIDE_Y 132
#define SIDE_STEP 40
#define MARK_SIZE .2266f
static int logo_away;  /* the opening's logo is still on its way to its corner */
static void frame_draw(void){
 static int was=-1,painted=-1,moved_on=-1;int section=side_index(tab),t=section<3?TINT_GAMES:section==3?TINT_EMUS:section<=5?TINT_MEDIA:section==6?TINT_GAMES:section==7?TINT_MOVE:TINT_SET;
 ring_before=ring_on&&was==tab;ring_on=0;was=tab;
 if(t!=tint_to){sky_tint(tint_was);tint_to=t;tint_at=motion?now():-9;}
 if(using_gpu)memset(screen,0,(size_t)W*H*4);
 else{if(painted!=t||moved_on!=(int)(sky_base*10)){painted=t;moved_on=(int)(sky_base*10);tint_at=-9;sky_draw(sky_base,.88f);sky_paint(bg,1);}memcpy(screen,bg,(size_t)W*H*4);}
 if(!logo_away){mark(48,40,MARK_SIZE,1);text(90,57,180,"NUPlay",F_HEAD,WHITE);wordmark(48,83);}
 const char *side[SIDE_N]={T("Home"),"Switch 2","Switch 1",T("Emulators"),T("Multimedia"),T("Cloud Gaming"),T("Dump game"),T("Transfer"),T("Settings"),T("Homebrew")};
 for(int i=0;i<SIDE_N;i++){int y=SIDE_Y+i*SIDE_STEP,on=i==section;
  if(on&&!content_focus)soft(34,y+3,236,38,14,1);
  static const int side_icon[SIDE_N]={I_HOME,I_SW2,I_SW1,I_EMU,I_MEDIA,I_MOVE,I_CART,I_MOVE,I_SET,I_FILE};
  if(side_tabs[i]==CLOUD_TAB)cloud_icon(0,48,y+11,on?ACCENT:MUTED,255);else icon(side_icon[i],0,48,y+11,on?ACCENT:MUTED,255);text(86,y+23,176,side[i],on?F_BOLD:F_BODY,on?WHITE:MUTED);}
 draw_mtp_line();
 text(48,588,230,T("Developers"),F_SMALL,MUTED);text(48,610,230,"@amariscalc",F_SMALLBOLD,WHITE);text(48,632,230,"@Riky_Xerez",F_SMALLBOLD,WHITE);
 char v[60];snprintf(v,sizeof(v),T("Version %s"),AURORA_VERSION);text(48,674,230,v,F_SMALL,MUTED);
}
/* the library's places: covers in two rows of four, or a list of eight */
#define GRID_BOX 184
#define GRID_X(c) (LEFT+(c)*236)
#define GRID_Y(r) (137+(r)*242)
#define LINE_Y(i) (132+(i)*61)
#define ROW_Y(i) (182+(i)*56)
#define DETAIL_Y 192
static void draw_library(void){
 char v[256];snprintf(v,sizeof(v),T("%d game%s"),narch<0?0:narch,narch==1?"":"s");
 if(space_total){char a[40];size_t n=strlen(v);fmt_space(a,sizeof(a),space_free);snprintf(v+n,sizeof(v)-n,"  ·  ");n=strlen(v);snprintf(v+n,sizeof(v)-n,T("%s free"),a);}
 heading("Switch 2",v);
 int base=selected<0?0:(selected/8)*8;
 if(grid&&content_focus&&narch>0)ring(GRID_X((selected-base)%4),GRID_Y((selected-base)/4),GRID_BOX);
 for(int i=base;i<narch&&i<base+8;i++){
  Artwork *a=art_get(i);const char *name=a&&a->title[0]?a->title:files[i];int j=i-base,on=i==selected&&content_focus;
  if(grid){int x=GRID_X(j%4),y=GRID_Y(j/4);
   tile_art(a,x,y,GRID_BOX,I_SW2);
   if(home_loved(HOME_SW2,files[i]))star_draw(x,y,GRID_BOX);
   text(x,y+GRID_BOX+27,GRID_BOX+26,name,on?F_BOLD:F_BODY,on?WHITE:MUTED);
  }else{int y=LINE_Y(j);if(on)soft(LEFT-16,y,WIDE+32,57,14,1);
   tile_art(a,LEFT,y+6,45,I_SW2);text(LEFT+64,y+28,680,name,on?F_BOLD:F_BODY,on?WHITE:MUTED);
   if(home_loved(HOME_SW2,files[i]))icon(I_STARRED,0,RIGHT-156,y+16,C(255,212,106),255);
   if(a&&a->ok){fmt_size(v,sizeof(v),a->size);text_right(RIGHT,y+28,120,v,F_TEXT,MUTED);}}
 }
 if(narch<0){text(LEFT,170,WIDE,T("Cannot open archives directory"),F_BODY,RED);text(LEFT,204,WIDE,sd_less(ARCHIVES),F_SMALL,MUTED);}
 else if(!narch){text(LEFT,170,WIDE,T("No NUP archives found"),F_BODY,WHITE);snprintf(v,sizeof(v),T("Copy them to %s/, or press ZL to choose another folder."),sd_less(ARCHIVES));text(LEFT,204,WIDE,v,F_SMALL,MUTED);}
}
static void draw_switch1(void){
 char v[256],s[256];int ready=0,base=ns1_pos/8*8;for(int i=0;i<ns1_count;i++)ready+=ns1_ready[i];
 snprintf(v,sizeof(v),T("%d game%s, %d unpacked"),ns1_count,ns1_count==1?"":"s",ready);
 text(LEFT,65,WIDE,"Switch 1",F_TITLE,WHITE);text(LEFT,103,330,v,F_BODY,MUTED);
 if(ns1_status[0])text_right(RIGHT,103,570,T(ns1_status),F_TEXT,CYAN);else if(!ns1_have)text_right(RIGHT,103,570,T("Not Installed"),F_TEXT,RED);else if(ns1_wait)text_right(RIGHT,103,570,T("The last game was not put back: press -"),F_TEXT,RED);
 if(ns1_count&&content_focus)ring(GRID_X((ns1_pos-base)%4),GRID_Y((ns1_pos-base)/4),GRID_BOX);
 for(int i=base;i<ns1_count&&i<base+8;i++){int j=i-base,x=GRID_X(j%4),y=GRID_Y(j/4),on=i==ns1_pos&&content_focus;
  Artwork *a=ns1_cover(i,base);
  tile_art(a,x,y,GRID_BOX,I_SW1);
  if(home_loved(HOME_SW1,ns1_files[i]))star_draw(x,y,GRID_BOX);
  const char *kind=ns1_kind(ns1_files[i]);
  if(ns1_ready[i]&&!ns1_ends(ns1_files[i],".nuplay"))snprintf(s,sizeof(s),T("%s - Ready"),kind);
  else snprintf(s,sizeof(s),"%s",ns1_ready[i]?T("Ready"):kind);
  badge(x+9,y+GRID_BOX-34,nd_find(ns1_files[i])>=0?T("Direct"):s,nd_find(ns1_files[i])>=0?ACCENT:ns1_ready[i]?GREEN:WHITE);
  ns1_title(i,s,sizeof(s));text(x,y+GRID_BOX+27,GRID_BOX+26,s,on?F_BOLD:F_BODY,on?WHITE:MUTED);}
 if(!ns1_count){text(LEFT,170,WIDE,T("No NSP / NSZ / XCI files found"),F_BODY,WHITE);snprintf(v,sizeof(v),T("Copy them to %s/ (whole, or in parts: .001, .002...); your prod.keys to /switch/."),sd_less(fold_now(HOME_SW1)));text(LEFT,204,WIDE,v,F_SMALL,MUTED);}
}
static void draw_files(void){
 char v[256],s[256];int count=count_visible();
 if(!index_ok){text(LEFT,214,WIDE,busy?T("Reading the game's contents..."):T("Y  Read the game's contents"),F_BODY,MUTED);return;}
 int base=(listpos/LIST_ROWS)*LIST_ROWS;
 for(int i=base;!detail&&i<count&&i<base+LIST_ROWS;i++){Row *r=row_at(i);if(!r)break;int y=ROW_Y(i-base),on=i==listpos&&content_focus,indent=tab==2?clampi((int)r->depth*18,0,180):0;
  if(on)soft(LEFT-16,y,WIDE+32,52,14,1);
  text(LEFT+indent,y+26,680-indent,r->name,on?F_BOLD:F_BODY,on?WHITE:MUTED);
  if(r->dir)strcpy(v,T("Folder"));else{fmt_size(s,sizeof(s),r->bytes);snprintf(v,sizeof(v),"%s  ·  %.64s",r->codec?"ZSTD":"RAW",s);}
  text_right(RIGHT,y+26,230,v,F_TEXT,r->dir?ACCENT:MUTED);}
 if(!count)text(LEFT,214,WIDE,T("No matching files"),F_BODY,MUTED);
 snprintf(v,sizeof(v),T("%d item%s%s"),count,count==1?"":"s",nr==ROW_CAP?T("  /  display limit reached"):"");if(!detail)text(LEFT,640,WIDE,v,F_SMALL,QUIET);
 Row *r=detail?row_at(listpos):NULL;if(!r)return;
 soft(LEFT-16,DETAIL_Y,WIDE+32,370,20,0);box(BOX_LINE,LEFT-16,DETAIL_Y,WIDE+32,370,20,1,WHITE,36);
 text(LEFT+16,DETAIL_Y+46,WIDE-32,r->name,F_HEAD,WHITE);fmt_size(v,sizeof(v),r->bytes);snprintf(s,sizeof(s),"%s  ·  %s",r->dir?T("Directory"):r->codec?"Zstandard":"Raw",v);text(LEFT+16,DETAIL_Y+84,WIDE-32,s,F_BODY,MUTED);
 for(int j=0;j<5;j++)text(LEFT+16,DETAIL_Y+142+j*42,WIDE-32,selected_info.line[j],F_BODY,j==0?ACCENT:WHITE);
}
static void draw_integrity(void){
 char v[256];text(LEFT,214,WIDE,T(state),F_BODY,verified?GREEN:index_ok?CYAN:MUTED);
 text(LEFT,280,WIDE,busy?T("Checking SHA-256"):T("Full content verification"),F_HEAD,WHITE);
 double frac=total_files?((double)(cur_file?cur_file-1:0)+(cur_total?(double)cur_done/cur_total:0))/total_files:0;if(verified)frac=1;frac=fmin(fmax(frac,0),1);
 draw_bar(LEFT,316,WIDE,8,frac,ACCENT);
 snprintf(v,sizeof(v),T("%.0f%% by file count%s"),100*frac,"");text(LEFT,350,500,v,F_BODY,MUTED);
 snprintf(v,sizeof(v),T("File %" PRIu64 " / %" PRIu64),cur_file,total_files);text_right(RIGHT,350,400,v,F_BODY,MUTED);
 text(LEFT,420,WIDE,T("X  Verify every file (SHA-256)     ZR  Audit the modules (modules.log)"),F_TEXT,MUTED);
}
static void draw_settings(void){
 char v[256];heading(T("Settings"),T("Language, background and library"));
 const char *name[SET_N]={T("Language"),T("Background"),T("Library"),T("Animations"),T("Draw with the GPU"),T("NUPlay in the HOME menu"),T("Copy of the NAND")};
 const char *value[SET_N]={lang_name[ui_lang],sky_move?T("Moving aurora"):T("Still aurora"),grid?T("Covers"):T("List"),motion?T("Yes"):T("No"),want_gpu?T("Yes"):T("No"),hi_state==HI_ADDED?T("Added"):hi_state==HI_WAITING?T("Unfinished"):T("Not added"),""};
 const char *note[SET_N]={T("Press A to change the language"),T("The northern lights behind the screens. They move with the GPU."),T("Switch between layouts"),T("The opening, and screen changes with the GPU"),using_gpu?T("In use now: the GPU. A change applies on the next start."):T("Not in use now. A change applies on the next start."),hi_state==HI_ADDED?T("Press A to remove its icon"):hi_state==HI_WAITING?T("Press A to finish, once the console was restarted"):T("Press A to add its icon and open it without hbmenu"),T("The console's memory, kept on the SD card. It is only read.")};
 for(int i=0;i<SET_N;i++){int y=SET_Y+i*SET_STEP,on=content_focus&&i==set_pos;
  if(on)soft(LEFT-20,y,880,SET_H,14,1);
  text(LEFT,y+SET_H/2,480,name[i],on?F_BOLD:F_BODY,WHITE);text_right(LEFT+840,y+SET_H/2,340,value[i],on?F_BOLD:F_BODY,on?ACCENT:MUTED);}
 text(LEFT,SET_Y+SET_N*SET_STEP+22,WIDE,note[set_pos],F_TEXT,MUTED);
 snprintf(v,sizeof(v),"%s",T("Third-party licenses: /switch/NUPlay/THIRD_PARTY_NOTICES.txt"));text(LEFT,620,WIDE,v,F_SMALL,QUIET);
}
#include "media.h"
#include "homebrew_worker.h"
#include "homebrew_catalog.h"
static Artwork hb_art[7];
static char hb_art_path[7][600];
static time_t hb_art_time[7];
static off_t hb_art_size[7];
static Artwork *hb_cover(int i,int base){
 int j=i-base;if(j<0||j>=7)return NULL;
 const char *p=hb.paths[i];struct stat st;
 if(stat(p,&st)){hb_art_path[j][0]=0;return NULL;}
 if(strcmp(hb_art_path[j],p)||hb_art_time[j]!=st.st_mtime||hb_art_size[j]!=st.st_size){
  snprintf(hb_art_path[j],sizeof(hb_art_path[j]),"%s",p);hb_art_time[j]=st.st_mtime;hb_art_size[j]=st.st_size;
  memset(&hb_art[j],0,sizeof(hb_art[j]));size_t n=0;unsigned char *b=hb_icon_read(p,&n);
  if(b){meta_image(&hb_art[j],b,n);free(b);}
 }
 return &hb_art[j];
}
static void draw_homebrew(void){
 if(hb_catalog_mode){heading(T("Recommended homebrew"),T("Optional applications"));for(unsigned i=0;i<HB_RECOMMENDED_COUNT;i++){int y=LINE_Y(i);if((int)i==hb_catalog_pos)soft(LEFT-16,y,WIDE+32,57,14,1);text(LEFT,y+18,WIDE,hb_recommended[i].title,F_BODY,WHITE);text(LEFT,y+39,WIDE,T(hb_recommended[i].description),F_TEXT,MUTED);}return;}
 if(hb_asset_mode){heading(T("Choose distribution"),T("Select the Switch release asset"));int base=hb_asset_pos/7*7;for(int i=base;i<hb_job.asset_count&&i<base+7;i++){int y=LINE_Y(i-base);if(i==hb_asset_pos)soft(LEFT-16,y,WIDE+32,57,14,1);text(LEFT,y+28,WIDE,hb_job.assets[i].name,F_BODY,WHITE);}return;}
 if(hb_candidate_mode){hb_draw_candidates();return;}
 heading(T("Homebrew applications"),T("Separate from archives / standard hbmenu launch"));int base=hbpos/7*7;
 for(int i=base;i<hb.count&&i<base+7;i++){int y=LINE_Y(i-base);if(i==hbpos)soft(LEFT-16,y,WIDE+32,57,14,1);HbMetadata m;const char *name=strrchr(hb.paths[i],'/');name=name?name+1:hb.paths[i];int valid=hb_metadata(hb.paths[i],0,&m);tile_art(hb_cover(i,base),LEFT,y+4,48,I_FILE);text(LEFT+60,y+28,640,valid&&m.title[0]?m.title:name,F_BODY,WHITE);if(valid)text_right(RIGHT,y+28,180,m.version,F_TEXT,MUTED);}
 text(LEFT,600,WIDE,T(hbstate),F_TEXT,MUTED);
}

#include "lang_pick.h"
static void draw(void){
 frame_draw();
 if(fold_on)draw_folders();
 else if(tab==HOME_TAB)draw_home();
 else if(tab==0)draw_library();
 else if(game_tab_index(tab)>=0){draw_game_header();
  if(tab==1)draw_overview();else if(tab==7)draw_run();else if(tab==2||tab==3)draw_files();else draw_integrity();}
 else if(tab==SWITCH1_TAB)draw_switch1();
 else if(tab==TRANSFER_TAB)draw_transfer();
 else if(tab==EMU_TAB)draw_emus();
 else if(media_tab(tab))draw_media();
 else if(tab==DUMP_TAB)draw_dump();
 else if(tab==6)draw_homebrew();
 else draw_settings();
 clock_draw();if(pop)pop_draw();
 if(cov)cov_draw();
 if(hi)hi_draw();
 if(nb)nb_draw();
 if(mem)mem_draw();
 if(media_modal())media_dialog();
 if(lg_open)lg_draw();
 bar_for();bar_draw();
}
#ifdef UI_PREVIEW
#include "intro.h"
#endif
static unsigned char *unpack(const unsigned char *runs,size_t len,size_t size){
 unsigned char *p=malloc(size);size_t n=0;if(!p)return NULL;
 for(size_t i=0;i+1<len;i+=2){if(runs[i]>size-n){free(p);return NULL;}memset(p+n,runs[i+1],runs[i]);n+=runs[i];}
 if(n!=size){free(p);return NULL;}
 return p;}
static int graphics_init(void){
 screen=malloc((size_t)W*H*4);bg=malloc((size_t)W*H*4);if(!screen||!bg)return 0;
 for(int f=0;f<FONTS;f++)if(!(glyphs[f]=unpack(ui_font[f].rle,ui_font[f].len,(size_t)GLYPH_COUNT*ui_font[f].w*ui_font[f].h))||!(ja_glyphs[f]=unpack(ja_font[f].rle,ja_font[f].len,(size_t)JA_COUNT*ja_font[f].w*ja_font[f].h)))return 0;
 icons[0]=unpack(ui_icons_rle,sizeof(ui_icons_rle),ICONS*ICON*ICON);icons[1]=unpack(ui_icons_big_rle,sizeof(ui_icons_big_rle),ICONS*ICON_BIG*ICON_BIG);
 wordmark_px=unpack(ui_wordmark_rle,sizeof(ui_wordmark_rle),WORDMARK_W*WORDMARK_H);
 sky_from=now();
 return icons[0]&&icons[1]&&wordmark_px;}
static void graphics_free(void){art_clear();free(screen);free(bg);for(int i=0;i<FONTS;i++){free(glyphs[i]);free(ja_glyphs[i]);}free(icons[0]);free(icons[1]);free(wordmark_px);}
#ifndef UI_PREVIEW
static Framebuffer fb;
static int fb_width=W,fb_height=H;
/* rename() does not replace a file on the console: the old one is removed first. A save cut in between leaves settings.tmp whole,
 * and it is read instead. */
static void input_log(const char *kind,uint64_t k,int x,int y);
static int lang_known;  /* (the settings say a language: else the one marked first is the console's) */
static void prefs_load(void){
 FILE *f=fopen(ROOT "/settings.cfg","r");if(!f)f=fopen(ROOT "/settings.tmp","r");if(!f)return;
 int a,b,c,d,e,g=1,h=0,n=fscanf(f,"%d %d %d %d %d %d %d",&a,&b,&c,&d,&e,&g,&h);
 if(n>=3){grid=!!a;want_gpu=!!c;}
 if(n>=5)motion=!!b;  /* (older files: from before the opening, and changes to them were lost; animations start on) */
 if(n>=4&&d>=0&&d<lang_count()){ui_lang=d;lang_known=1;}
 if(n>=7)lang_asked=!!h;
 if(n>=6)sky_move=!!g;
 fclose(f);
}
static void prefs_save(void){
 FILE *f=fopen(ROOT "/settings.tmp","w");int ok=0;
 if(f){ok=fprintf(f,"%d %d %d %d 1 %d %d\n",grid,motion,want_gpu,ui_lang,sky_move,lang_asked)>0;if(fclose(f))ok=0;}
 if(ok){remove(ROOT "/settings.cfg");ok=!rename(ROOT "/settings.tmp",ROOT "/settings.cfg");}
 input_log(ok?"settings saved":"settings NOT saved",0,motion,ui_lang);
}
/* the first time: the language is asked, with the console's own marked unless the settings had one */
static __attribute__((unused)) void lg_first(void){
 lg_open=!lang_asked;if(lang_known||lang_asked)return;
#ifndef HOST_TEST
 u64 code=0;if(R_FAILED(setInitialize()))return;
 if(R_SUCCEEDED(setGetSystemLanguage(&code))){char name[9]="";memcpy(name,&code,8);ui_lang=lang_of(name);}
 setExit();
#endif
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
#include "gpu.h"
static void input_log(const char *kind,uint64_t k,int x,int y){if(inputfile){fprintf(inputfile,"%s mask=%016" PRIx64 " x=%d y=%d\n",kind,k,x,y);fflush(inputfile);}}
static char hb_query_path[600];
static HbSources hb_sources;
static int hb_auto_started,hb_auto_active,hb_auto_index,hb_auto_updates,hb_auto_job;
static HbLibrary hb_auto_library;
static void hb_auto_tick(void){
 if(!hb_auto_started){hb_auto_started=1;hb_library_load(&hb_auto_library,ROOT "/homebrew-library.txt");hb_sources_load(&hb_sources,ROOT "/homebrew-sources.txt");hb_auto_active=1;}
 if(!hb_auto_active||hb_job.mode!=HB_JOB_IDLE||mm_job.mode!=MM_IDLE||hb_candidate_mode||hb_update_prompt||hb_remove_prompt||hb_asset_mode||hb_catalog_mode)return;
 while(hb_auto_index<hb_auto_library.count){const char *p=hb_auto_library.paths[hb_auto_index++];int i=hb_source_find(&hb_sources,p);if(i<0||!hb_valid(p))continue;
 if(hb_job_start(HB_JOB_CHECK,NULL,&hb_sources.entries[i].upstream)){snprintf(hb_query_path,sizeof(hb_query_path),"%s",p);hb_auto_job=1;return;}}
 hb_auto_active=0;if(hb_auto_updates){snprintf(hbstate,sizeof(hbstate),"%s: %d",T("Homebrew updates available"),hb_auto_updates);dirty=1;}
}
static void hb_draw_candidates(void){
 heading(T("Choose repository"),T("Confirm the original project"));int base=hb_candidate_pos/7*7;
 for(int i=base;i<hb_job.count&&i<base+7;i++){int y=LINE_Y(i-base);if(i==hb_candidate_pos)soft(LEFT-16,y,WIDE+32,57,14,1);text(LEFT,y+28,WIDE,hb_job.candidates[i].repo,F_BODY,WHITE);}
}
static void hb_confirm_candidate(void){
 if(hb_candidate_pos<0||hb_candidate_pos>=hb_job.count)return;
 HbUpstream u=hb_job.candidates[hb_candidate_pos];const char *name=strrchr(hb_query_path,'/');name=name?name+1:hb_query_path;
 if(strlen(name)>=sizeof(u.asset)){hb_candidate_mode=0;return;}strcpy(u.asset,name);
 hb_sources_load(&hb_sources,ROOT "/homebrew-sources.txt");
 int ok=hb_source_set(&hb_sources,hb_query_path,&u)&&hb_sources_stage(&hb_sources,ROOT "/homebrew-sources.tmp")&&fop_replace(ROOT "/homebrew-sources.tmp",ROOT "/homebrew-sources.txt");
 snprintf(hbstate,sizeof(hbstate),"%s",ok?T("Repository saved"):T("Could not save repository"));hb_candidate_mode=0;dirty=1;
}
static void hb_search_selected(void){
 if(hb_job.mode!=HB_JOB_IDLE||hbpos<0||hbpos>=hb.count)return;
 hb_sources_load(&hb_sources,ROOT "/homebrew-sources.txt");int source=hb_source_find(&hb_sources,hb.paths[hbpos]);
 if(source>=0){if(hb_job_start(HB_JOB_CHECK,NULL,&hb_sources.entries[source].upstream)){snprintf(hb_query_path,sizeof(hb_query_path),"%s",hb.paths[hbpos]);snprintf(hbstate,sizeof(hbstate),"%s",T("Checking updates..."));dirty=1;}return;}
 HbMetadata m;if(!hb_metadata(hb.paths[hbpos],0,&m)||!m.title[0]){snprintf(hbstate,sizeof(hbstate),"%s",T("No application metadata"));dirty=1;return;}
 if(hb_job_start(HB_JOB_SEARCH,&m,NULL)){snprintf(hb_query_path,sizeof(hb_query_path),"%s",hb.paths[hbpos]);snprintf(hbstate,sizeof(hbstate),"%s",T("Searching repositories..."));}else snprintf(hbstate,sizeof(hbstate),"%s",T("Cannot start search"));dirty=1;
}
static void hb_confirm_asset(void){
 if(hb_asset_pos<0||hb_asset_pos>=hb_job.asset_count)return;
 HbUpstream u=hb_job.source;MMRelease r=hb_job.assets[hb_asset_pos];strcpy(u.asset,r.name);
 hb_sources_load(&hb_sources,ROOT "/homebrew-sources.txt");
 int ok=hb_source_set(&hb_sources,hb_query_path,&u)&&hb_sources_stage(&hb_sources,ROOT "/homebrew-sources.tmp")&&fop_replace(ROOT "/homebrew-sources.tmp",ROOT "/homebrew-sources.txt");
 hb_asset_mode=0;snprintf(hbstate,sizeof(hbstate),"%s",ok?T("Distribution saved; check updates again"):T("Could not save distribution"));dirty=1;
}
static void hb_catalog_select(void){
 HbUpstream u;if(hb_job.mode!=HB_JOB_IDLE||!hb_recommended_source(hb_catalog_pos,&u))return;
 const HbRecommendation *r=&hb_recommended[hb_catalog_pos];
 snprintf(hb_query_path,sizeof(hb_query_path),"%s/switch/%s",SD_PREFIX,r->nro);
 if(hb_valid(hb_query_path)){snprintf(hbstate,sizeof(hbstate),"%s",T("Already installed; add existing file"));hb_catalog_mode=0;dirty=1;return;}
 if(hb_job_start(HB_JOB_CHECK,NULL,&u)){hb_catalog_check=1;hb_catalog_mode=0;snprintf(hbstate,sizeof(hbstate),"%s",T("Checking release..."));dirty=1;}
}
static void hb_poll(void){if(!hb_job_ready())return;
 int mode=hb_job.mode;hb_job_finish();
 if(hb_auto_job){hb_auto_job=0;char v[MM_VERSION]={0};mm_local_version(hb_query_path,v);if(hb_job.success&&hb_job.release.state==MM_OK&&mm_compare(v,hb_job.release.tag)==-1)hb_auto_updates++;return;}
 if(hb_catalog_check&&mode==HB_JOB_CHECK){hb_catalog_check=0;if(hb_job.success&&hb_job.release.state==MM_OK&&tab==6){hb_catalog_install=1;hb_update_prompt=1;snprintf(hbstate,sizeof(hbstate),"%s: %.60s",T("Install homebrew?"),hb_job.release.tag);}else snprintf(hbstate,sizeof(hbstate),"%s",T("No compatible release found"));dirty=1;return;}
 if(mode==HB_JOB_INSTALL){
 if(hb_job.success&&!hb_job.transport.had){
 const char *p=hb_job.transport.target;
 hb_library_load(&hb,ROOT "/homebrew-library.txt");
 int ok=hb_valid(p)&&hb_library_add(&hb,p)&&hb_library_stage(&hb,ROOT "/homebrew-library.tmp")&&fop_replace(ROOT "/homebrew-library.tmp",ROOT "/homebrew-library.txt");
 if(ok){
 hbpos=hb.count-1;
 HbUpstream u=hb_job.source;
 snprintf(u.asset,sizeof(u.asset),"%s",hb_job.transport.release.name);
 hb_sources_load(&hb_sources,ROOT "/homebrew-sources.txt");
 int linked=hb_repo_valid(u.repo)&&hb_source_set(&hb_sources,p,&u)&&hb_sources_stage(&hb_sources,ROOT "/homebrew-sources.tmp")&&fop_replace(ROOT "/homebrew-sources.tmp",ROOT "/homebrew-sources.txt");
 snprintf(hbstate,sizeof(hbstate),"%s",linked?T("Homebrew installed and registered"):T("Installed; repository not saved"));
 }
 else{hb_library_load(&hb,ROOT "/homebrew-library.txt");snprintf(hbstate,sizeof(hbstate),"%s",T("Installed; add file manually"));}
 }else snprintf(hbstate,sizeof(hbstate),"%s",hb_job.success?T("Homebrew updated"):T("Installation failed"));
 dirty=1;return;}
 if(mode==HB_JOB_CHECK&&hb_job.success&&hb_job.asset_count>0&&tab==6){hb_asset_mode=1;hb_asset_pos=0;dirty=1;return;}
 if(mode==HB_JOB_CHECK){char v[MM_VERSION]={0};mm_local_version(hb_query_path,v);int cmp=mm_compare(v,hb_job.release.tag);
 if(!hb_job.success||hb_job.release.state!=MM_OK)snprintf(hbstate,sizeof(hbstate),"%s",T("No compatible release found"));
 else if(cmp==-1&&tab==6){hb_update_prompt=1;snprintf(hbstate,sizeof(hbstate),"%s: %.40s > %.40s",T("Update available"),v,hb_job.release.tag);}
 else snprintf(hbstate,sizeof(hbstate),"%s",cmp==2?T("Unknown version"):cmp==-1?T("Update available"):T("Up to date"));dirty=1;return;}
 if(!hb_job.success)snprintf(hbstate,sizeof(hbstate),"%s",T("Repository search failed"));
 else if(!hb_job.count)snprintf(hbstate,sizeof(hbstate),"%s",T("No repository found"));
 else if(tab==6){hb_candidate_mode=1;hb_candidate_pos=0;}else snprintf(hbstate,sizeof(hbstate),"%d: %.145s",hb_job.count,hb_job.candidates[0].repo);dirty=1;
}
static void hb_refresh(void){hb_library_load(&hb,ROOT "/homebrew-library.txt");hbpos=0;snprintf(hbstate,sizeof(hbstate),T("%d registered application(s)"),hb.count);dirty=1;}
static void hb_choose_file(const char *path){
 if(!hb_library_add(&hb,path)){snprintf(hbstate,sizeof(hbstate),"%s",T("Invalid NRO, duplicate or library full"));fold_on=fold_hb=0;dirty=1;return;}
 if(!hb_library_stage(&hb,ROOT "/homebrew-library.tmp")||!fop_replace(ROOT "/homebrew-library.tmp",ROOT "/homebrew-library.txt")){
  hb_library_remove(&hb,hb.count-1);snprintf(hbstate,sizeof(hbstate),"%s",T("Could not save library"));
 }else{hbpos=hb.count-1;snprintf(hbstate,sizeof(hbstate),"%s",T("Homebrew added"));}
 fold_on=fold_hb=0;dirty=1;
}
static void hb_remove_selected(void){
 if(hbpos<0||hbpos>=hb.count||hb_job.mode!=HB_JOB_IDLE)return;
 hb_library_remove(&hb,hbpos);
 int ok=hb_library_stage(&hb,ROOT "/homebrew-library.tmp")&&fop_replace(ROOT "/homebrew-library.tmp",ROOT "/homebrew-library.txt");
 if(!ok)hb_library_load(&hb,ROOT "/homebrew-library.txt");
 if(hbpos>=hb.count)hbpos=hb.count?hb.count-1:0;
 snprintf(hbstate,sizeof(hbstate),"%s",ok?T("Removed from library; file kept"):T("Could not save library"));dirty=1;
}
static void hb_browse(void){fold_open(HOME_SW2);fold_hb=1;fold_read(NULL);}
static __attribute__((unused)) int hb_launch(void){char path[600];if(hbpos<0||hbpos>=hb.count)return 0;snprintf(path,sizeof(path),"%s",hb.paths[hbpos]);if(!hb_valid(path)){snprintf(hbstate,sizeof(hbstate),"%s",T("Invalid or missing NRO"));dirty=1;return 0;}if(!envHasNextLoad()){snprintf(hbstate,sizeof(hbstate),"%s",T("Current loader does not support next-load"));dirty=1;return 0;}Result rc=envSetNextLoad(path,path);if(R_FAILED(rc)){snprintf(hbstate,sizeof(hbstate),T("Next-load failed: %08X"),(unsigned)rc);dirty=1;return 0;}input_log("homebrew handoff requested",0,hbpos,0);return 1;}

/* A game of /switch/GAMES through the game loader: its folder's game.cfg brought up to date (gameconf.txt), what NUPlay 0.31 left
 * there removed, then the loader started with the NUP file, NUPlay to come back to, and the room its settings ask for. */
static int run_launch_loader(void){
 if(!run_game_ok){snprintf(run_msg,sizeof(run_msg),T("This NUP can't be run: %s"),T(run_game.why));dirty=1;return 0;}
 if(!envHasNextLoad()){snprintf(run_msg,sizeof(run_msg),"Current loader does not support next-load (start from hbmenu)");dirty=1;return 0;}
 mkdir(LOADER_DIR,0777);mkdir(run_home,0777);
 if(mem_check(run_nup,run_home,run_port.crash?run_port.crash_time:(time_t)-1))return 0;
 char argv[1200];GameCfg c;int cfg=game_cfg(run_home,run_game.home_hex,&c,1);uint64_t old=game_old_files(run_home,1);
 FILE *rl=fopen(ROOT "/run.log","a");
 if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] game archive=%s folder=%s game.cfg=%s mine=[%s] known=[%s]%s\n",(long long)t,files[selected],run_game.home_hex,cfg?"ok":"NOT WRITTEN",c.mine,c.known,old?" (0.31's map and cache removed)":"");}
 /* For this update the embedded loader has the verified startup memory correction. A saved
  * previous-loader preference must not route it back to an older, unpatched loader. The runtime
  * still validates the display version, main/SDK build IDs and instruction signatures. */
 const int mk8_fixed=run_game.title==UINT64_C(0x0400152000022000)&&run_game.version==UINT32_C(1507328);
 const char *loader=!mk8_fixed&&nd_old(files[selected])&&hb_valid(LOADER_NRO)?LOADER_NRO:ND_NRO;
 if(!strcmp(loader,ND_NRO)){mkdir(ND_DIR,0777);if(!nd_program()){if(rl)fclose(rl);snprintf(run_msg,sizeof(run_msg),"The SD card can't be written.");dirty=1;return 0;}}
 if(!game_args(argv,sizeof(argv),loader,run_nup,ROOT "/NUPlay.nro",c.room)){if(rl)fclose(rl);snprintf(run_msg,sizeof(run_msg),"The launch line is too long (a shorter file name?)");dirty=1;return 0;}
 Result r=envSetNextLoad(loader,argv);
 if(rl){fprintf(rl,"  %s\n  envSetNextLoad rc=%08X\n",argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(run_msg,sizeof(run_msg),T("Next-load failed: %08X"),(unsigned)r);dirty=1;return 0;}
 {HomeGame h;if(home_of_archive(selected,&h))home_played(&h);}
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
 {HomeGame h;if(home_of_archive(selected,&h))home_played(&h);}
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
#ifndef HOST_TEST
    appletLockExit();  /* (the emulator gave it back as it ended: closing.h) */
#endif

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
             emu_games(s),emu_list.g[emu_pos].rel);
    HomeGame h;if(home_of_emu(emu_pos,&h))home_played(&h);
    return integrated_gb_launch(s,game);
 }

 if(!emu_have){snprintf(emu_msg,sizeof(emu_msg),"Not Installed");dirty=1;return 0;}
 if(emu_list.g[emu_pos].crypt==EMU_CRYPT){emu_msg[0]=0;input_log("3DS game encrypted: not opened",0,emu_pos,0);dirty=1;return 0;}  /* (the line under the list says so) */
 if(!envHasNextLoad()){snprintf(emu_msg,sizeof(emu_msg),"Current loader does not support next-load (start from hbmenu)");dirty=1;return 0;}
 char game[900],argv[2000];snprintf(game,sizeof(game),"%s/%s",emu_games(s),emu_list.g[emu_pos].rel);
 int ok;
 if(s->kind==EMU_RETROARCH)ok=snprintf(argv,sizeof(argv),"\"%s\" \"%s\"",emu_nro,sd_less(game))<(int)sizeof(argv);
 else ok=emu_args(argv,sizeof(argv),emu_nro,game,s->folder,ROOT "/NUPlay.nro");
 if(!ok){snprintf(emu_msg,sizeof(emu_msg),"The launch line is too long (a shorter file name?)");dirty=1;return 0;}
 Result r=envSetNextLoad(emu_nro,argv);
 FILE *rl=fopen(ROOT "/run.log","a");if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] %s game=%s\n  %s\n  envSetNextLoad rc=%08X\n",(long long)t,s->name,emu_list.g[emu_pos].rel,argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(emu_msg,sizeof(emu_msg),T("Next-load failed: %08X"),(unsigned)r);dirty=1;return 0;}
 FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fprintf(b,"emulators %d %d\n",emu_sys,emu_pos);fclose(b);}  /* (NUPlay opens there again) */
 {HomeGame h;if(home_of_emu(emu_pos,&h))home_played(&h);}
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
static void xfer_start(void);static void xfer_stop(void);static void archives_read(void);
static void change_tab(int t){int was_game=game_tab_index(tab)>=0;if(tab!=t)transition=now();tab=t;detail=0;can_play=0;content_focus=0;listpos=0;dirty=1;if(xfer_rescan&&t!=TRANSFER_TAB&&game_tab_index(t)<0){xfer_rescan=0;archives_read();}if(t==6)hb_refresh();if(t==EMU_TAB){emu_top=0;emu_refresh();}if(media_tab(t))media_refresh();if(t==TRANSFER_TAB)xfer_row=0;if(t==SWITCH1_TAB)ns1_refresh_ui();if(t==HOME_TAB)home_refresh();if(t==HOME_TAB||t==0||t==TRANSFER_TAB)space_read(3);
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
 char argv[1400];int n=play?snprintf(argv,sizeof(argv),"\"%s\" \"play=%s/%s\" \"menu=%s\"",NS1_NRO,NS1_DIR,play,ROOT "/NUPlay.nro")
                           :snprintf(argv,sizeof(argv),"\"%s\" \"restore\" \"menu=%s\"",NS1_NRO,ROOT "/NUPlay.nro");
 if(n<0||(size_t)n>=sizeof(argv)){snprintf(msg,cap,"The launch line is too long (a shorter file name?)");return 0;}
 Result r=envSetNextLoad(NS1_NRO,argv);
 FILE *rl=fopen(ROOT "/run.log","a");if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] Switch 1 %s\n  %s\n  envSetNextLoad rc=%08X\n",(long long)t,play?play:"(put back)",argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(msg,cap,T("Next-load failed: %08X"),(unsigned)r);return 0;}
 return 1;
}
static int ns1_launch(int restore){
 if(!restore&&(ns1_pos<0||ns1_pos>=ns1_count)){snprintf(ns1_status,sizeof(ns1_status),"No game selected");return 0;}
 int direct=!restore&&nd_find(ns1_files[ns1_pos])>=0;
 if(!(direct?nd_handoff(ns1_files[ns1_pos],ns1_status,sizeof(ns1_status)):ns1_handoff(restore?NULL:ns1_files[ns1_pos],ns1_status,sizeof(ns1_status)))){dirty=1;return 0;}
 FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fprintf(b,"switch1 %d\n",ns1_pos);fclose(b);}  /* (NUPlay opens there again) */
 {HomeGame h;if(!restore&&home_of_switch1(ns1_pos,&h))home_played(&h);}
 input_log(restore?"switch 1 put-back handoff requested":"switch 1 handoff requested",0,ns1_pos,0);return 1;
}
/* When NUPlay opens: what a game started through LayeredFS moved (by NUPlay Switch 1, nx2-flow or nx2-layered) is put back first,
 * by NUPlay Switch 1, which then opens NUPlay again; unless its note says it couldn't be yet (NUPlay says so; X tries again). */
static int ns1_put_back_due(void){
 struct stat st;
 if(stat(NS1_NRO,&st)||!stat(NS1_LEFT,&st))return 0;
 return !stat(NS1_FLOW_STATE,&st)||!stat(NS1_NX2_STATE,&st)||!stat(NS1_OLD_STATE,&st);
}
/* its files are still where the last start left them */
static int ns1_put_back_waits(void){struct stat st;return !stat(NS1_LEFT,&st);}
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
 mkdir(GAMES_DIR,0777);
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
static void archives_read(void){rp_short[0]=rp_summary[0]=0;memset(&audit,0,sizeof(audit));char keep[sizeof(files[0])]={0};if(selected>=0&&selected<narch)memcpy(keep,files[selected],sizeof(keep));art_clear();home_covers_drop();narch=scan();selected=narch>0?0:-1;for(int i=0;keep[0]&&i<narch;i++){if(!strcmp(keep,files[i])){selected=i;break;}}package_base=package_update=package_dlc=package_other=0;nr=0;index_ok=verified=0;archive_size=dir_count=file_count=packages=cur_file=total_files=cur_done=cur_total=0;state[0]=0;cover_load();}
/* once the computer has been quiet for a moment, read again the list on screen; the others are read when they are opened */
static void mtp_poll(void){
 static int changed;if(xfer.changed!=changed){if(xfer.changed>changed){mtp_write_at=now();mtp_stale=xfer_rescan=1;}changed=xfer.changed;}
 if(mtp_copies!=mtp_copies_seen){mtp_copies_seen=mtp_copies;mtp_copy_at=now();}
 if(mtp_writes!=mtp_writes_seen){mtp_writes_seen=mtp_writes;mtp_write_at=now();mtp_stale=xfer_rescan=1;}
 {static double drawn;int line=mtp_line();if(line!=mtp_line_drawn||(line==3&&now()-drawn>(tab==TRANSFER_TAB?0.3:1.0))){drawn=now();dirty=1;}}
 if(!mtp_stale||mtp_op||busy||detail||now()-mtp_write_at<1.5)return;
 mtp_stale=0;int focus=content_focus;
 if(tab==0||tab==HOME_TAB){xfer_rescan=0;archives_read();if(tab)home_refresh();dirty=1;return;}
 if(tab==EMU_TAB)emu_refresh();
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
/* the clock's minute, and the battery every half a minute */
static void clock_poll(void){
 static double at=-99,power_at=-99;if(now()-at<1)return;
 at=now();if(clock_now()!=clock_shown)dirty=1;
#ifndef HOST_TEST
 if(now()-power_at>=30){u32 v=0;power_at=now();int b=R_SUCCEEDED(psmGetBatteryChargePercentage(&v))&&v<=100?(int)v:-1;if(b!=battery){battery=b;dirty=1;}}
#endif
}
/* a game started from the first screen or from its menu, by its own console's way of starting. 1: NUPlay ends for it. What stops
 * it is said on that console's screen, which is then the one shown */
static int home_play(const HomeGame *g){
 int from=tab,done=0;
 if(g->where==HOME_SW2){int i=0;while(i<narch&&strcmp(files[i],g->file))i++;if(i==narch)return 0;
  select_archive(i);open_game();draw();present();return run_launch();}
 if(g->where==HOME_SW1){change_tab(SWITCH1_TAB);content_focus=1;int i=0;while(i<ns1_count&&strcmp(ns1_files[i],g->file))i++;if(i==ns1_count)return 0;
  ns1_pos=i;done=ns1_launch(0);}
 else{if(tab!=EMU_TAB||emu_sys!=g->where){emu_sys=g->where;change_tab(EMU_TAB);}
  content_focus=1;emu_top=0;int i=0;while(i<emu_list.n&&strcmp(emu_list.g[i].rel,g->file))i++;if(i==emu_list.n)return 0;
  emu_pos=i;done=emu_launch();
  if(!done&&from==HOME_TAB&&integrated_gb_available(&emu_systems[g->where])){change_tab(HOME_TAB);content_focus=1;home_row=0;home_pos[0]=0;}}  /* (it ran in here, and has ended) */
 if(done&&from==HOME_TAB){FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fputs("home\n",b);fclose(b);}}
 return done;
}
/* the list of the screen, read again after a game was deleted, near where it was */
static void pop_deleted(void){
 int pos=tab==0?selected:tab==SWITCH1_TAB?ns1_pos:emu_pos;
 if(pop_game.where==HOME_SW2)archives_read();
 if(tab==0){if(narch>0)select_archive(clampi(pos,0,narch-1));}
 else if(tab==SWITCH1_TAB){ns1_refresh_ui();ns1_pos=clampi(pos,0,ns1_count>0?ns1_count-1:0);}
 else if(tab==EMU_TAB){emu_refresh();emu_pos=clampi(pos,0,emu_list.n?emu_list.n-1:0);}
 else home_refresh();
 space_read(0);dirty=1;
}
/* the buttons while a game's menu is open. 1: its game starts, and NUPlay ends for it */
static int pop_keys(uint64_t k,int dx,int dy){
 int row[POP_ROWS],rows=pop_rows(row);if(pop!=POP_MENU)rows=2;
 if(pop==POP_MENU?dy:dx){pop_pos=clampi(pop_pos+(pop==POP_MENU?dy:dx),0,rows-1);dirty=1;}
 if(k&HidNpadButton_B){pop=POP_NONE;dirty=1;return 0;}
 if(!(k&HidNpadButton_A))return 0;
 dirty=1;
 if(pop==POP_MENU){
  int what=row[pop_pos];
  if(what==POP_PLAY){pop=POP_NONE;return home_play(&pop_game);}
  if(what==POP_COVER){pop=POP_NONE;cov_begin(pop_game.where,pop_game.file,pop_game.name,home_dir(pop_game.where));return 0;}
  if(what==POP_PICK){pop=POP_NONE;pick_begin(&pop_game);return 0;}
  if(what==POP_ORIG){pick_restore(&pop_game,pop_other);pop_orig=pick_restorable(&pop_game,&pop_other);pop_pos--;return 0;}  /* (the menu stays, with the cover it has now; not on Delete) */
  if(what==POP_WAY&&pop_game.where==HOME_SW2){nd_old_set(pop_game.file,!nd_old(pop_game.file));return 0;}
  if(what==POP_WAY){if(nd_bits(pop_game.file)==32){nd_set(pop_game.file,0);pop=POP_FAILED;snprintf(pop_why,sizeof(pop_why),"It is a 32-bit game: only with a donor. The direct mode runs 64-bit games.");return 0;}nd_set(pop_game.file,nd_find(pop_game.file)<0);return 0;}
  if(what==POP_LOVE){home_love(&pop_game);pop=POP_NONE;if(tab==HOME_TAB)home_refresh();return 0;}
  if(pop_game.where==HOME_SW1&&ns1_put_back_waits()){pop=POP_FAILED;snprintf(pop_why,sizeof(pop_why),"First press - in Switch 1 to put the last game back.");return 0;}
  pop=POP_DELETE;pop_pos=0;return 0;}
 if(pop!=POP_DELETE||!pop_pos){pop=POP_NONE;return 0;}
 pop=POP_BUSY;draw();present();int ok=home_delete(&pop_game);
 input_log(ok?"game deleted":"game NOT deleted",0,pop_game.where,0);
 pop=ok?POP_NONE:POP_FAILED;if(!ok)snprintf(pop_why,sizeof(pop_why),"One of its files is in use or could not be deleted.");
 pop_deleted();return 0;
}
static void setting_change(int row){
 if(row==SET_HOME){hi_open();return;}
 if(row==SET_NAND){nb_open_ui();return;}
 if(row==SET_LANG)ui_lang=(ui_lang+1)%lang_count();
 else if(row==SET_SKY){sky_base=sky_time();sky_from=now();sky_move=!sky_move;}  /* (it stops, or goes on, where it is) */
 else if(row==SET_LAYOUT)grid=!grid;
 else if(row==SET_MOTION)motion=!motion;
 else if(row==SET_GPU)want_gpu=!want_gpu;
 prefs_save();dirty=1;
}
static int touch_in(int x,int y,int left,int top,int w,int h){return x>=left&&x<left+w&&y>=top&&y<top+h;}
/* the cover of a grid at a point, or -1 */
static int touch_grid(int x,int y,int cols,int step_x,int top,int step_y,int side){
 x-=LEFT;y-=top;int c=(x+10)/step_x,r=(y+10)/step_y;return x>=-10&&y>=-10&&c<cols&&r<2&&x-c*step_x<side+10&&y-r*step_y<side+42?r*cols+c:-1;}
static uint64_t touch_action(int x,int y){
 if(lg_open)return lg_touch(x,y);
 if(media_modal())return media_touch(x,y);
 if(cov)return cov_touch(x,y);
 if(hi)return hi_touch(x,y);
 if(nb)return nb_touch(x,y);
 if(mem)return mem_touch(x,y);
 if(dm==DM_RUN){uint64_t b=bar_hit(x,y);return b?b:dm_touch(x,y);}
 if(fold_on)return fold_touch(x,y);
 if(pop)return pop_touch(x,y);
 uint64_t button=bar_hit(x,y);if(button)return button;
 if(tab==6&&(hb_remove_prompt||hb_update_prompt))return 0;
 if(tab==6&&(hb_catalog_mode||hb_asset_mode||hb_candidate_mode)&&x<LEFT-24)return 0;
 if(touch_in(x,y,34,SIDE_Y,240,SIDE_N*SIDE_STEP)){change_tab(side_tabs[(y-SIDE_Y)/SIDE_STEP]);content_focus=1;return 0;}
 if(x<LEFT-24||y>=650)return 0;
 content_focus=1;dirty=1;int i,row=tab_hit(x,y),game=game_tab_index(tab)>=0;
 if(detail)return !touch_in(x,y,LEFT-16,DETAIL_Y,WIDE+32,370)?HidNpadButton_B:can_play?HidNpadButton_A:0;
 if(row>=0&&(game||tab==TRANSFER_TAB||tab==EMU_TAB)){
  if(game){change_tab(game_tabs[row]);content_focus=1;}
  else if(tab==TRANSFER_TAB){xfer_mode=row;xfer_row=0;if(row)mtp_refresh();}
  else{if(row!=emu_sys)emu_system(row-emu_sys);emu_top=1;}
  return 0;}
 if(tab==HOME_TAB){int r=y>=HOME_Y(1)-10,at=home_pos[r]/HOME_ROW*HOME_ROW+(x-LEFT+10)/192;
  if((x-LEFT+10)%192<HOME_BOX+20&&y>=HOME_Y(r)-10&&y<HOME_Y(r)+HOME_BOX+62&&at<home_n[r]){int same=home_row==r&&home_pos[r]==at;home_row=r;home_pos[r]=at;return same?HidNpadButton_A:0;}
  return 0;}
 if(tab==TRANSFER_TAB){
  if(touch_in(x,y,LEFT,XFER_Y,xfer_w,48)){xfer_row=1;return HidNpadButton_A;}
  if(xfer_cancel_w&&touch_in(x,y,xfer_cancel_x,XFER_Y,xfer_cancel_w,48))return HidNpadButton_Y;}
 else if(tab==1)return play_w&&touch_in(x,y,640,228,play_w,56)?HidNpadButton_Minus:0;
 else if(tab==7)return y>=184?HidNpadButton_X:0;
 else if(tab==EMU_TAB){i=touch_grid(x,y,EMU_COLS,194,EMU_Y(0),198,EMU_BOX);if(i>=0&&(i+=emu_pos/EMU_PAGE*EMU_PAGE)<emu_list.n){emu_top=0;if(i==emu_pos)return HidNpadButton_A;emu_pos=i;}}
 else if(tab==SWITCH1_TAB){i=touch_grid(x,y,4,236,GRID_Y(0),242,GRID_BOX);if(i>=0&&(i+=ns1_pos/8*8)<ns1_count){if(i==ns1_pos)return HidNpadButton_A;ns1_pos=i;ns1_status[0]=0;}}
 else if(tab==6){
 int *pos=hb_catalog_mode?&hb_catalog_pos:hb_asset_mode?&hb_asset_pos:hb_candidate_mode?&hb_candidate_pos:&hbpos;
 int count=hb_catalog_mode?(int)HB_RECOMMENDED_COUNT:hb_asset_mode?hb_job.asset_count:hb_candidate_mode?hb_job.count:hb.count;
 if(x>=LEFT-16&&x<LEFT+WIDE+16&&y>=LINE_Y(0)&&y<LINE_Y(7)){
  int row=(y-LINE_Y(0))/(LINE_Y(1)-LINE_Y(0));int at=*pos/7*7+row;
  if(at<count){if(at==*pos)return HidNpadButton_A;*pos=at;}
 }
 return 0;
 }
 else if(tab==DUMP_TAB)return dm_touch(x,y);
 else if(media_tab(tab)){i=touch_grid(x,y,4,236,GRID_Y(0),242,GRID_BOX);if(i>=0&&(i+=media_pos/8*8)<media_n){media_msg[0]=0;if(i==media_pos)return HidNpadButton_A;media_pos=i;}}
 else if(tab==5){if(y>=SET_Y&&y<SET_Y+SET_N*SET_STEP){set_pos=(y-SET_Y)/SET_STEP;return HidNpadButton_A;}}
 else if(tab==0){i=grid?touch_grid(x,y,4,236,GRID_Y(0),242,GRID_BOX):y>=LINE_Y(0)&&y<LINE_Y(8)?(y-LINE_Y(0))/61:-1;
  if(i>=0&&(i+=selected<0?0:selected/8*8)<narch){select_archive(i);return HidNpadButton_A;}}
 else if((tab==2||tab==3)&&y>=ROW_Y(0)&&y<ROW_Y(LIST_ROWS)){i=listpos/LIST_ROWS*LIST_ROWS+(y-ROW_Y(0))/56;if(i<count_visible()){listpos=i;return HidNpadButton_A;}}
 return 0;
}
static int present(void){
#ifdef NX2_GPU
 if(using_gpu)return gpu_present(1);
#endif
 uint32_t stride=0;unsigned char *p=framebufferBegin(&fb,&stride);if(!p)return 0;if(stride<(unsigned)fb_width*4){framebufferEnd(&fb);return 0;}for(int y=0;y<fb_height;y++){if(fb_width==W)memcpy(p+(size_t)y*stride,screen+(size_t)y*W,W*4);else{uint32_t *dst=(uint32_t*)(p+(size_t)y*stride);float sy=(y+.5f)*H/fb_height-.5f;int iy=(int)sy,ny=iy+1<H?iy+1:iy;unsigned v=(unsigned)((sy-iy)*255);for(int x=0;x<fb_width;x++){float sx=(x+.5f)*W/fb_width-.5f;int ix=(int)sx,nx=ix+1<W?ix+1:ix;unsigned u=(unsigned)((sx-ix)*255);dst[x]=mix(mix(screen[iy*W+ix],screen[iy*W+nx],u),mix(screen[ny*W+ix],screen[ny*W+nx],u),v);}}}framebufferEnd(&fb);return 1;}
static void ui_tick(void){
 {static double at;if(xfer.on&&now()-at>.05){ftp_poll(&xfer,.02);at=now();}}  /* (the server, during a long check) */
 if(busy&&now()-last_draw>.30){last_draw=now();draw();if(!present())cancelled=1;}
#ifdef NX2_GPU
 else if(busy&&gpu_moves(.1)&&!gpu_present(0))cancelled=1;
#endif
}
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
mkdir(ROOT,0777);mkdir(SD_PREFIX "/switch",0777);mkdir(GAMES_DIR,0777);mkdir(ROOT "/homebrew",0777);mkdir(ROOT "/emulators",0777);mkdir(MEDIA_DIR,0777);mkdir(CLOUD_DIR,0777);for(int i=0;i<EMU_SYSTEMS;i++)emu_dirs(&emu_systems[i]);prefs_load();fold_load();lg_first();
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
#ifndef HOST_TEST
 int power=R_SUCCEEDED(psmInitialize());
#endif
 home_load(&home_recent);home_load(&home_favs);nd_load();archives_read();hi_look();change_tab(HOME_TAB);content_focus=1;boot_note();clock_poll();
 int came_back=0;
 {FILE *b=fopen(ROOT "/back-to.txt","r");int sy=0,pos=0;  /* back from an emulator: its list again, on its game */
  if(b){came_back=1;char line[64]="";if(fgets(line,sizeof(line),b)){if(sscanf(line,"emulators %d %d",&sy,&pos)==2&&sy>=0&&sy<EMU_SYSTEMS){emu_sys=sy;emu_pos=pos;change_tab(EMU_TAB);content_focus=1;}
   else if(sscanf(line,"switch1 %d",&pos)==1){change_tab(SWITCH1_TAB);if(pos>=0&&pos<ns1_count)ns1_pos=pos;content_focus=1;}}fclose(b);remove(ROOT "/back-to.txt");
   if(!strncmp(line,"homeicon",8)){change_tab(5);content_focus=1;hi_back();}}  /* ("home": it is there already) */  /* (and from a Switch game) */
  int at=0;char why[200];ns1_refresh_ui();if(nd_back(&at,why,sizeof(why))){change_tab(SWITCH1_TAB);content_focus=1;ns1_pos=at;snprintf(ns1_status,sizeof(ns1_status),"%s",why);}}  /* (a game started directly that couldn't start) */
 input_log("ready",0,0,0);
 if(!motion||came_back)input_log(came_back?"no intro: back from a game":"no intro: animations off",0,0,0);
 uint64_t previous=motion&&!came_back?intro_run():0,previous_dirs=0;  /* (no opening on the way back from a game) */
 double repeat_at=0;
 media_boot_check();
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
  if(media_modal()){media_keys(k,(k&down)?1:(k&up)?-1:0);k=0;}
  if((k&HidNpadButton_Plus)&&fop!=FOP_RUN&&dm!=DM_RUN&&nb!=NB_RUN&&nb!=NB_LOOK){closing_self=hi_from_icon();input_log(closing_self?"exit: to HOME":"exit: to the loader",0,0,0);break;}
  if(lg_open){lg_keys(k,(k&down)?1:(k&up)?-1:0);if(!lg_open)input_log("language chosen",0,ui_lang,0);k=0;}
  if(mem){if(mem_keys(k,(k&right)?1:(k&left)?-1:0))break;k=0;}
  if(hi){if(hi_keys(k,(k&right)?1:(k&left)?-1:0))break;k=0;}
  if(nb){nb_keys(k,(k&down)?1:(k&up)?-1:0);nb_tick();k=0;}
  if(dm==DM_RUN){if(k&HidNpadButton_B)dm_cancel();k=0;}
  dm_watch();
  if(cov){cov_keys(k,(k&right)?1:(k&left)?-1:0);cov_tick();k=0;}
  else if(tab==6&&hb_catalog_mode){if(k&HidNpadButton_B)hb_catalog_mode=0;else if(k&(up|down))hb_catalog_pos=clampi(hb_catalog_pos+((k&down)?1:-1),0,(int)HB_RECOMMENDED_COUNT-1);else if(k&HidNpadButton_A)hb_catalog_select();dirty=1;k=0;}
  else if(tab==6&&hb_asset_mode){if(k&HidNpadButton_B)hb_asset_mode=0;else if(k&HidNpadButton_A)hb_confirm_asset();else if(k&(up|down))hb_asset_pos=clampi(hb_asset_pos+((k&down)?1:-1),0,hb_job.asset_count-1);dirty=1;k=0;}
  else if(tab==6&&hb_remove_prompt){if(k&HidNpadButton_B)hb_remove_prompt=0;else if(k&HidNpadButton_A){hb_remove_prompt=0;hb_remove_selected();}dirty=1;k=0;}
  else if(tab==6&&hb_update_prompt){if(k&HidNpadButton_B){hb_update_prompt=0;hb_catalog_install=0;}else if(k&HidNpadButton_A){hb_update_prompt=0;int started=hb_catalog_install?hb_new_install_start(hb_query_path,&hb_job.release):hb_install_start(hb_query_path,&hb_job.release);hb_catalog_install=0;if(started)snprintf(hbstate,sizeof(hbstate),"%s",T("Downloading update..."));else snprintf(hbstate,sizeof(hbstate),"%s",T("Cannot start installation"));}dirty=1;k=0;}
  else if(tab==6&&hb_candidate_mode){if(k&HidNpadButton_B)hb_candidate_mode=0;else if(k&HidNpadButton_A)hb_confirm_candidate();else if(k&(up|down))hb_candidate_pos=clampi(hb_candidate_pos+((k&down)?1:-1),0,hb_job.count-1);dirty=1;k=0;}
  else if(fold_on){fold_keys(k,(k&right)?1:(k&left)?-1:0,(k&down)?1:(k&up)?-1:0);fold_tick();fop_run();k=0;}
  else if((k&HidNpadButton_ZL)&&!pop&&!busy&&(tab==0||tab==SWITCH1_TAB||tab==EMU_TAB)){fold_open(tab==0?HOME_SW2:tab==SWITCH1_TAB?HOME_SW1:emu_sys);k=0;}
  if(pop){if(pop_keys(k,(k&right)?1:(k&left)?-1:0,(k&down)?1:(k&up)?-1:0))break;previous=padGetButtons(&app_pad);k=0;}
  int gt=game_tab_index(tab)>=0;
  /* - : play the selected game, from the library or its page (its page shows the progress the first time) */
  if((k&HidNpadButton_Plus)&&tab==6&&content_focus){hb_catalog_mode=1;hb_catalog_pos=0;dirty=1;k=0;}
  if((k&HidNpadButton_Minus)&&tab==6){if(content_focus&&hb.count&&hb_job.mode==HB_JOB_IDLE){hb_remove_prompt=1;snprintf(hbstate,sizeof(hbstate),"%s",T("Remove from library? File will be kept"));dirty=1;}k=0;}
  if((k&HidNpadButton_Minus)&&tab==EMU_TAB){if(emu_launch())break;dirty=1;previous=padGetButtons(&app_pad);continue;}
  if((k&HidNpadButton_Minus)&&tab==SWITCH1_TAB){if(ns1_wait&&ns1_launch(1))break;dirty=1;}
  if((k&HidNpadButton_Minus)&&tab==HOME_TAB)k|=HidNpadButton_A;
  else if((k&HidNpadButton_Minus)&&tab!=SWITCH1_TAB&&tab!=TRANSFER_TAB&&!media_tab(tab)&&tab!=DUMP_TAB&&tab!=5&&selected>=0&&selected<narch&&!busy&&!detail){if(!gt){open_game();draw();present();}if(run_launch())break;dirty=1;previous=padGetButtons(&app_pad);continue;}
  if(k&HidNpadButton_B){if(detail){detail=0;can_play=0;}else if(gt){change_tab(0);content_focus=1;}else if(tab!=HOME_TAB){change_tab(HOME_TAB);content_focus=1;}else content_focus=0;dirty=1;k&=~HidNpadButton_A;}
  if(k&(HidNpadButton_L|HidNpadButton_R)){int d=(k&HidNpadButton_R)?1:-1;if(tab==EMU_TAB){emu_system(d);content_focus=1;}else if(gt&&!detail){change_tab(game_tabs[(game_tab_index(tab)+5+d)%5]);content_focus=1;}else if(!gt){change_tab(side_tabs[(side_index(tab)+SIDE_N+d)%SIDE_N]);content_focus=1;}}
  if(k&HidNpadButton_Y){if(tab==6){hb_search_selected();}else if(tab==SWITCH1_TAB){ns1_refresh_ui();dirty=1;}else if(tab==EMU_TAB)emu_refresh();else if(media_tab(tab))media_check_all();else if(tab==DUMP_TAB){if(dm)dm_begin();}else if(tab==TRANSFER_TAB){if(xfer_mode==1)mtp_cancel_copy();}else if(tab==7)run_refresh();else if(tab==5){setting_change(SET_GPU);}else if(gt){operation(0);previous=padGetButtons(&app_pad);}else{int focus=content_focus;archives_read();if(tab==HOME_TAB)home_refresh();space_read(0);content_focus=focus;dirty=1;}}
  if((k&(up|down))&&(k&(left|right)))k&=~(left|right);  /* a stick held diagonally moves one way */
  if(!detail&&(k&directions)){
   if(!content_focus){if(k&(up|down)){int d=(k&down)?1:-1;change_tab(side_tabs[(side_index(tab)+SIDE_N+d)%SIDE_N]);}else if(k&right)content_focus=1;}
   else if(tab==HOME_TAB)content_focus=home_move((k&right)?1:(k&left)?-1:0,(k&down)?1:(k&up)?-1:0);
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
   else if(media_tab(tab)){media_msg[0]=0;if((k&left)&&media_pos%4==0)content_focus=0;
    else if(media_n)media_pos=(k&(left|right))?clampi(media_pos+((k&right)?1:-1),0,media_n-1):grid_step(media_pos,media_n,4,(k&down)?1:-1);}
   else if(tab==6){if(k&left)content_focus=0;else if(k&(up|down))hbpos=clampi(hbpos+((k&down)?1:-1),0,hb.count?hb.count-1:0);}
   else if(tab==DUMP_TAB){if(k&left)content_focus=0;}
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
 }else if(tab==6&&content_focus)hb_browse();else if(media_tab(tab)&&content_focus)media_manage();else if(tab==0||tab==HOME_TAB||tab==SWITCH1_TAB||tab==EMU_TAB)pop_open();else if(tab==7){run_view=(run_view+1)%3;run_load_view();dirty=1;}else if(tab==4){operation(1);previous=padGetButtons(&app_pad);}else if(tab==5){setting_change(SET_MOTION);}
   else if(tab==1&&run_game_ok){char lang[16];game_lang_get(&run_cfg,lang,sizeof(lang));const char *next=game_lang_next(lang,current_art?current_art->langs:0);
    mkdir(LOADER_DIR,0777);mkdir(run_home,0777);
    if(game_cfg_put(run_home,"language",next)){int li=game_lang_index(next);snprintf(state,sizeof(state),T("Language: %s (from the next start)"),next[0]?T(game_langs[li].name):T("the console's"));}
    else snprintf(state,sizeof(state),"The language could not be written to the game's game.cfg");
    run_refresh();dirty=1;}}
  else if(k&HidNpadButton_A){if(!content_focus){content_focus=1;dirty=1;}else if(tab==TRANSFER_TAB){if(xfer_mode==1){if(xfer_row==2)mtp_cancel_copy();else if(mtp_running)mtp_stop_integrated();else mtp_launch();}else if(xfer.on)xfer_stop();else xfer_start();dirty=1;}else if(tab==HOME_TAB){HomeGame g;if(!home_chosen(&g)){change_tab(0);content_focus=1;}else{if(home_play(&g))break;previous=padGetButtons(&app_pad);dirty=1;}}else if(tab==0)open_game();else if(tab==SWITCH1_TAB){if(ns1_launch(0))break;dirty=1;}else if(tab==EMU_TAB){if(emu_top){emu_top=0;dirty=1;}else{if(emu_launch())break;dirty=1;}}else if(media_tab(tab)){if(media_chosen()){if(media_launch())break;}else media_manage();dirty=1;}else if(tab==6){if(!hb.count)hb_browse();else if(hb_launch())break;}else if(tab==DUMP_TAB)dm_action();else if(tab==5){setting_change(set_pos);}else if(tab==2||tab==3){if(detail){
#ifdef NX2_MEDIA
 if(tab==3&&can_play){video_player();previous=padGetButtons(&app_pad);}else
#endif
 {dirty=1;}}else if(index_ok)open_detail();}else if(gt){if(run_launch())break;dirty=1;}}
  /* Files and Media need the game's contents: read once when one of them is opened */
  if(!media_modal()&&(tab==2||tab==3)&&!index_ok&&!busy&&index_try!=selected){index_try=selected;operation(0);previous=padGetButtons(&app_pad);}
  if(xfer.on){  /* on the other screens it is drawn again only when its line in the sidebar changes */
   static int drawn;ftp_poll(&xfer,xfer.busy?0.04:0.004);int line=xfer.busy?2:xfer.cfd>=0;
   if(line!=drawn||(tab==TRANSFER_TAB&&now()-xfer_drawn>0.25)){drawn=line;dirty=1;xfer_drawn=now();}}
  mtp_poll();clock_poll();media_tick();hb_poll();hb_auto_tick();
  if(tab==TRANSFER_TAB&&xfer_mode==1&&(mtp_state!=mtp_drawn||mtp_link!=mtp_link_drawn))dirty=1;
  if(dirty){draw();dirty=0;if(!present()){input_log("present failed",0,0,0);break;}}

#ifdef NX2_GPU
  else if(fop!=FOP_RUN&&dm!=DM_RUN&&gpu_moves(xfer.busy?.033:.012)){if(!gpu_present(0))break;if(!xfer.busy)continue;}  /* (it waits for the screen) */
#endif
  if(!(xfer.on&&xfer.busy)&&fop!=FOP_RUN&&dm!=DM_RUN)svcSleepThread(using_gpu&&sky_move?2000000LL:8000000LL);
 }
 atomic_store(&mm_job.stop,1);
 hb_job_shutdown();cov_close();mm_shutdown();
 if(dm)dm_stop(DM_OFF);
 if(fop==FOP_RUN)fop_stop();  /* (closed from HOME: no half copy is left) */
 xfer_stop();
 mtp_stop_integrated();
#ifndef HOST_TEST
 if(power)psmExit();
#endif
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


