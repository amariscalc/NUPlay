/* NUPlay: "Download cover". The front of a game's box, from the libretro-thumbnails project (what RetroArch shows), found by the
 * game's name. The names it has are in covers.bin (scripts/make_cover_index.py), so that only the picture is downloaded. The user
 * sees it before it is saved as covers/<the game's name>.png; until then nothing on the card changes.
 * A Switch 2 game's is its icon, asked for by the game's number (its NUP has it) at nlib (api.nlib.cc, github.com/ghost-land/nlib-api). */
static int cov_lines(int x,int y,int w,int most,const char *s,int f,uint32_t color){  /* broken between words; the last line has the rest */
 char line[300];int lines=0;
 while(*s&&lines<most){if(++lines==most){text(x,y+(lines-1)*25,w,s,f,color);break;}wrap_line(&s,w,f,line,sizeof(line));text(x,y+(lines-1)*25,w,line,f,color);}
 return lines;}
#ifdef NX2_NET
#define CURL_STATICLIB
#ifndef UI_PREVIEW
/* Serialize the two libcurl users; keep the existing cover UI unchanged. */
static Mutex media_net_mutex;
static void media_net_lock(void){mutexLock(&media_net_mutex);}
static void media_net_unlock(void){mutexUnlock(&media_net_mutex);}
#endif
#include <curl/curl.h>
#define COV_MAX 8
#define COV_WORDS 24
#define COV_BYTES (12u<<20)
#ifndef COV_FILES
#define COV_FILES "source/v29/"
#endif
#define COV_BLOB(sym,file) __asm__(".pushsection .rodata." #sym ",\"a\"\n.balign 16\n.global " #sym "\n" #sym ":\n.incbin \"" COV_FILES file "\"\n.global " #sym "_end\n" #sym "_end:\n.byte 0\n.popsection\n");extern const unsigned char sym[],sym##_end[];
COV_BLOB(cov_names,"covers.bin")
COV_BLOB(cov_roots,"roots.crt")

enum {COV_NONE,COV_WORK,COV_SHOW,COV_FAIL};
enum {COV_OK,COV_NO_MATCH,COV_NO_NET,COV_NO_SAVE,COV_NO_MEMORY};
typedef struct {const char *name,*base;float score;} CovHit;   /* both in cov_index */
static int cov,cov_pos,cov_why,cov_open_thread;
static int cov_sys;static char cov_name[200],cov_ext[8],cov_dir[FOLDER_CAP],cov_query[200];
static char *cov_index;static CovHit cov_hit[COV_MAX];static int cov_n,cov_at;
static unsigned char *cov_data;static size_t cov_len,cov_cap;static EmuCover cov_pic;
static volatile int cov_stop_it,cov_done;static volatile unsigned cov_got;static double cov_drawn;

/* ---- names: "The Legend of Zelda_ Ocarina of Time (Europe) [!]" -> legend of zelda ocarina of time ---- */
typedef struct {char s[COV_WORDS][24];int len[COV_WORDS],n;char key[200];int keyn;} CovWords;
static int cov_letter(const unsigned char **p){  /* the next letter, lower case and without its accent; ' ' for anything else; -1 to skip it */
 static const char latin[]="aaaaaaaceeeeiiiidnooooo ouuuuyts";
 unsigned c=*(*p)++;
 if(c>='A'&&c<='Z')return (int)c+32;
 if((c>='a'&&c<='z')||(c>='0'&&c<='9'))return (int)c;
 if(c=='\''||c=='!')return -1;
 if(c<0x80)return ' ';
 unsigned d=**p;while((**p&0xC0)==0x80)(*p)++;
 if(c==0xC3&&d>=0x80&&d<0xC0)return latin[d&31];
 if(c==0xCC||c==0xCD||(c==0xE2&&d==0x80))return -1;  /* (an accent of its own, a curly quote) */
 return ' ';}
static int cov_noise(const char *w){
 static const char *const no[]={"the","and","usa","europe","japan","spain","pal","ntsc","espanol","spanish","castellano","english","ingles","decrypted","descifrado","rom"};
 for(size_t i=0;i<sizeof(no)/sizeof(*no);i++)if(!strcmp(w,no[i]))return 1;
 return !strncmp(w,"multi",5)&&(!w[5]||isdigit((unsigned char)w[5]));}
static void cov_words(const char *name,CovWords *o){
 static const char *const roman[]={"ii","iii","iv","v","vi","vii","viii","ix","x"};
 const unsigned char *p=(const unsigned char*)name;int deep=0,n=0;char w[24];o->n=o->keyn=0;
 for(;;){
  int c=' ',end=!*p;
  if(!end){if(*p=='('||*p=='['){deep++;p++;}else if(*p==')'||*p==']'){if(deep)deep--;p++;}else c=cov_letter(&p);
   if(deep)c=' ';
   if(c<0)continue;
   if(c!=' '){if(n<23)w[n++]=(char)c;continue;}}
  if(n){w[n]=0;
   if(!cov_noise(w)&&o->n<COV_WORDS){
    for(int i=0;i<9;i++)if(!strcmp(w,roman[i])){n=snprintf(w,sizeof(w),"%d",i+2);break;}
    memcpy(o->s[o->n],w,(size_t)n+1);o->len[o->n++]=n;if(o->keyn+n<(int)sizeof(o->key)){memcpy(o->key+o->keyn,w,(size_t)n);o->keyn+=n;}}
   n=0;}
  if(end)break;}
 o->key[o->keyn]=0;}
/* one letter more, less or changed */
static int cov_near(const char *a,int an,const char *b,int bn){
 if(an<5||bn<5||abs(an-bn)>1)return 0;
 for(int i=0;i<an;i++)if(isdigit((unsigned char)a[i]))return 0;
 for(int i=0;i<bn;i++)if(isdigit((unsigned char)b[i]))return 0;
 int i=0;while(i<an&&i<bn&&a[i]==b[i])i++;
 int x=an-1,y=bn-1;while(x>=i&&y>=i&&a[x]==b[y]){x--;y--;}
 return x-i<1&&y-i<1;}
static int cov_mark(const char *w,int n){return n==1||isdigit((unsigned char)w[0]);}  /* a number or a letter: what tells apart the games of a series */
static float cov_like(const CovWords *q,const CovWords *c){
 if(!q->keyn||!c->keyn)return 0;
 if(q->keyn==c->keyn&&!memcmp(q->key,c->key,(size_t)q->keyn))return 1;
 unsigned used=0;int both=0,qs=0,cs=0,left=0,other=0;
 for(int i=0;i<c->n;i++)cs+=c->len[i];
 for(int i=0;i<q->n;i++){int j=0;qs+=q->len[i];
  for(;j<c->n;j++)if(!(used>>j&1)&&((q->len[i]==c->len[j]&&!strcmp(q->s[i],c->s[j]))||cov_near(q->s[i],q->len[i],c->s[j],c->len[j])))break;
  if(j<c->n){used|=1u<<j;both+=q->len[i];}else{left++;other|=cov_mark(q->s[i],q->len[i]);}}
 for(int j=0;j<c->n;j++)if(!(used>>j&1))other|=cov_mark(c->s[j],c->len[j]);
 float s=2.f*(float)both/(float)(qs+cs),part=(float)(q->keyn<c->keyn?q->keyn:c->keyn)/(float)(q->keyn<c->keyn?c->keyn:q->keyn);
 int begins=q->keyn<c->keyn?q->keyn>3&&!memcmp(q->key,c->key,(size_t)q->keyn):c->keyn>4&&!memcmp(q->key,c->key,(size_t)c->keyn);
 if((begins||(!left&&q->keyn>3))&&s<.62f+.3f*part)s=.62f+.3f*part;
 return s>.95f?.95f-(other?.25f:0):s-(other?.25f:0);}
/* ---- the region: the file's own, else the language of NUPlay's ---- */
static unsigned cov_tags(const char *name,const char *const *word,int words){  /* which of these are between ( ) or [ ] */
 unsigned r=0;const char *p=name;int deep=0;
 while(*p){
  if(*p=='('||*p=='['){deep++;p++;continue;}
  if(*p==')'||*p==']'){if(deep)deep--;p++;continue;}
  if(!deep||!isalnum((unsigned char)*p)){p++;continue;}
  size_t n=0;while(isalnum((unsigned char)p[n]))n++;
  for(int i=0;i<words;i++)if(strlen(word[i])==n&&!strncasecmp(p,word[i],n))r|=1u<<i;
  p+=n;}
 return r;}
static float cov_region(const char *query,const char *name){
 static const char *const word[]={"spain","europe","world","usa","japan","france","germany","italy","es","eu","us","jp","eur","esp","uk"};
 static const unsigned char as[]={0,1,2,3,4,5,6,7,0,1,3,4,1,0,1};
 static const char *const odd[]={"beta","demo","proto","prototype","sample","kiosk","promo","unl","pirate","hack","alt","aftermarket","taikenban"};
 unsigned q=cov_tags(query,word,15),c=cov_tags(name,word,8),want=0;float s=0;
 for(int i=0;i<15;i++)if(q>>i&1)want|=1u<<as[i];
 if(want&c)s=.06f;
 static const float es[8]={.04f,.03f,.02f,.01f,0,0,0,0},en[8]={0,.03f,.03f,.04f,0,0,0,0},fr[8]={0,.03f,.02f,.01f,0,.04f,0,0};float best=0;
 for(int i=0;i<8;i++)if(c>>i&1){float v=ui_lang==LANG_ES?es[i]:ui_lang==LANG_FR?fr[i]:en[i];if(v>best)best=v;}
 if(cov_tags(name,odd,13)&~cov_tags(query,odd,13))s-=.08f;
 return s+best-(float)strlen(name)*.00002f;}
/* the collections that have a system's games; a folder may have more than one console's */
static int cov_has(const char *base){
 static const char *const of[][4]={
  {"PSX","*","Sony - PlayStation",""},{"PS2","*","Sony - PlayStation 2",""},{"PSP","*","Sony - PlayStation Portable",""},
  {"GB","*","Nintendo - Game Boy","Nintendo - Game Boy Color"},{"GBC","*","Nintendo - Game Boy Color","Nintendo - Game Boy"},{"GBA","*","Nintendo - Game Boy Advance",""},
  {"NES","fds","Nintendo - Family Computer Disk System",""},{"NES","*","Nintendo - Nintendo Entertainment System",""},
  {"SNES","*","Nintendo - Super Nintendo Entertainment System",""},{"3DS","*","Nintendo - Nintendo 3DS",""},
  {"MD","sms","Sega - Master System - Mark III",""},{"MD","gg","Sega - Game Gear",""},{"MD","sg","Sega - SG-1000",""},{"MD","*","Sega - Mega Drive - Genesis",""},
  {"SATURN","*","Sega - Saturn",""},{"DC","*","Sega - Dreamcast",""}};
 for(size_t i=0;i<sizeof(of)/sizeof(*of);i++)if(!strcmp(of[i][0],emu_systems[cov_sys].tag)&&(of[i][1][0]=='*'||!strcasecmp(of[i][1],cov_ext)))return !strcmp(base,of[i][2])||!strcmp(base,of[i][3]);
 return 0;}
static char cov_file[FOLDER_CAP+420];static char cov_id[8][17];static int cov_ids;  /* a Switch 2 game's NUP, and the numbers it can be known by */
static int cov_search_sw2(void){
 cov_n=cov_at=0;GNup n;uint64_t id[8];if(!g_open(&n,cov_file))cov_ids=nc_titles(&n,id,8);else cov_ids=0;
 g_close(&n);
 for(;cov_n<cov_ids;cov_n++){snprintf(cov_id[cov_n],sizeof(cov_id[0]),"%016llX",(unsigned long long)id[cov_n]);cov_hit[cov_n]=(CovHit){cov_id[cov_n],"nx",1};}
 return cov_n?COV_OK:COV_NO_MATCH;}
static size_t cov_edition(const char *name){const char *p=strchr(name,')');return p?(size_t)(p-name)+1:strlen(name);}  /* "Title (Region)" */
static int cov_search(void){
 cov_n=cov_at=0;
 if(!cov_index){
  size_t in=(size_t)(cov_names_end-cov_names);unsigned long long n=ZSTD_getFrameContentSize(cov_names,in);
  if(n>(64u<<20)||!(cov_index=malloc((size_t)n+1)))return COV_NO_MEMORY;
  size_t got=ZSTD_decompress(cov_index,(size_t)n,cov_names,in);if(ZSTD_isError(got)){free(cov_index);cov_index=NULL;return COV_NO_MEMORY;}
  cov_index[got]=0;for(size_t i=0;i<got;i++)if(cov_index[i]=='\n')cov_index[i]=0;
  cov_index[got]=1;}  /* (its end) */
 static CovWords q,c;cov_words(cov_query,&q);const char *base=NULL;int here=0;
 for(const char *p=cov_index;*p!=1;p+=strlen(p)+1){
  if(*p=='='){base=p+1;here=cov_has(base);continue;}
  if(!here)continue;
  float s;if(!strcasecmp(p,cov_query))s=2;else{cov_words(p,&c);s=cov_like(&q,&c);if(s<.5f)continue;s+=cov_region(cov_query,p);}
  /* (its other discs and revisions have the same front: the best of them is enough) */
  int same=0;size_t to=cov_edition(p);for(;same<cov_n;same++)if(cov_hit[same].base==base&&cov_edition(cov_hit[same].name)==to&&!strncmp(cov_hit[same].name,p,to))break;
  if(same<cov_n){if(cov_hit[same].score>=s)continue;for(cov_n--;same<cov_n;same++)cov_hit[same]=cov_hit[same+1];}
  int i=COV_MAX-1;if(cov_n<COV_MAX)i=cov_n++;else if(cov_hit[i].score>=s)continue;
  while(i&&cov_hit[i-1].score<s){cov_hit[i]=cov_hit[i-1];i--;}
  cov_hit[i]=(CovHit){p,base,s};}
 return cov_n?COV_OK:COV_NO_MATCH;}

/* ---- the download, in a thread of its own ---- */
static size_t cov_take(char *b,size_t size,size_t n,void *u){
 (void)u;n*=size;if(cov_len+n>COV_BYTES)return 0;
 if(cov_len+n>cov_cap){size_t cap=(cov_len+n)*2;unsigned char *p=realloc(cov_data,cap);if(!p)return 0;cov_data=p;cov_cap=cap;}
 memcpy(cov_data+cov_len,b,n);cov_len+=n;cov_got=(unsigned)cov_len;return n;}
static int cov_wait(void *u,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){(void)u;(void)a;(void)b;(void)c;(void)d;return cov_stop_it;}
static void cov_url(char *o,size_t cap,const char *base,const char *name,int from){
 if(!strcmp(base,"nx")){snprintf(o,cap,"https://api.nlib.cc/nx/%s/icon/512/512",name);return;}
 char full[700],repo[100];size_t n;snprintf(repo,sizeof(repo),"%s",base);
 if(!from){for(char *s=repo;*s;s++)if(*s==' ')*s='_';n=(size_t)snprintf(o,cap,"https://raw.githubusercontent.com/libretro-thumbnails/%s/master/",repo);snprintf(full,sizeof(full),"Named_Boxarts/%s.png",name);}
 else{n=(size_t)snprintf(o,cap,"https://thumbnails.libretro.com/");snprintf(full,sizeof(full),"%s/Named_Boxarts/%s.png",base,name);}
 for(const unsigned char *s=(const unsigned char*)full;*s&&n+4<cap;s++)
  if(isalnum(*s)||strchr("-_.~/",*s))o[n++]=(char)*s;else n+=(size_t)snprintf(o+n,cap-n,"%%%02X",*s);
 o[n]=0;}
/* 1 downloaded, 0 it isn't there, -1 no connection */
static int cov_get(CURL *c,const char *base,const char *name){
 static char url[2300],roots[200];char at[500];int answered=0;
 for(int from=0;from<(cov_sys==HOME_SW2?1:2)&&!cov_stop_it;from++){
  snprintf(at,sizeof(at),"%s",name);
  for(int link=0;link<3&&!cov_stop_it;link++){
   cov_url(url,sizeof(url),base,at,from);long code=0;CURLcode r;int tried=0;
   again:cov_len=0;cov_got=0;
   curl_easy_setopt(c,CURLOPT_URL,url);r=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&code);
   input_log("cover: answer",(uint64_t)r,(int)code,(int)cov_len);
   if(!tried&&(r==CURLE_PEER_FAILED_VERIFICATION||r==CURLE_SSL_CONNECT_ERROR)&&!roots[0]&&!cov_stop_it){  /* (a console that doesn't know who signs the server: NUPlay's own list) */
    tried=1;FILE *f=fopen(ROOT "/roots.crt","wb");size_t n=(size_t)(cov_roots_end-cov_roots);
    if(f){int ok=fwrite(cov_roots,1,n,f)==n;if(!fclose(f)&&ok){snprintf(roots,sizeof(roots),"%s",ROOT "/roots.crt");curl_easy_setopt(c,CURLOPT_CAINFO,roots);goto again;}}}
   if(r!=CURLE_OK)break;
   answered=1;if(code!=200||!cov_len)break;
   if(cov_len<400&&cov_data[0]!=0x89&&cov_data[0]!=0xFF){  /* (a link to another name of the same picture) */
    char to[400];memcpy(to,cov_data,cov_len);to[cov_len]=0;to[strcspn(to,"\r\n")]=0;const char *b=strrchr(to,'/');b=b?b+1:to;
    size_t n=strlen(b);if(n<5||strcasecmp(b+n-4,".png"))break;
    snprintf(at,sizeof(at),"%.*s",(int)n-4,b);continue;}
   return 1;}}
 return answered?0:-1;}
#ifndef UI_PREVIEW
long gethostid(void);  /* (libnx: the console's address on its network) */
#endif
static int cov_fetch(void){
 int net=0,r=COV_NO_NET;
#ifndef UI_PREVIEW
 if(!xfer_net){net=R_SUCCEEDED(socketInitializeDefault());if(!net)return COV_NO_NET;}  /* (FTP has it open already) */
 {struct in_addr a;a.s_addr=(in_addr_t)gethostid();const char *ip=inet_ntoa(a);if(!strcmp(ip,"127.0.0.1")||!strcmp(ip,"0.0.0.0"))goto end;}
#endif
 if(!curl_global_init(CURL_GLOBAL_DEFAULT)){
  CURL *c=curl_easy_init();
  if(c){
   curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
   curl_easy_setopt(c,CURLOPT_USERAGENT,"covers/1");curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,12L);
   curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,200L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,15L);
   curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,cov_take);curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,cov_wait);
   r=COV_NO_MATCH;
   while(cov_at<cov_n&&!cov_stop_it){  /* (one that can't be had gives way to the next) */
    int g=cov_get(c,cov_hit[cov_at].base,cov_hit[cov_at].name);if(g<0){r=COV_NO_NET;break;}
    if(g){cover_decode(&cov_pic,cov_data,cov_len);if(cov_pic.px){r=COV_OK;break;}}
    cov_at++;}
   curl_easy_cleanup(c);}
  curl_global_cleanup();}
#ifndef UI_PREVIEW
 end:
#endif
 if(net){
#ifndef UI_PREVIEW
  socketExit();
#endif
 }
 return r;}
static void cov_thread(void *u){
 (void)u;int r=COV_OK;if(!cov_n)r=cov_sys==HOME_SW2?cov_search_sw2():cov_search();
 if(r==COV_OK&&!cov_stop_it){
#ifndef UI_PREVIEW
 media_net_lock();
#endif
 if(!cov_stop_it)r=cov_fetch();
#ifndef UI_PREVIEW
 media_net_unlock();
#endif
 }
 cov_why=r;__sync_synchronize();cov_done=1;}
#ifndef UI_PREVIEW
static Thread cov_thread_handle;
#endif
static void cov_go(void){  /* looks for cov_query (cov_n 0), or downloads cov_hit[cov_at] */
 free(cov_pic.px);cov_pic=(EmuCover){0};cov_stop_it=cov_done=0;cov_got=0;cov=COV_WORK;cov_drawn=now();dirty=1;
#ifdef UI_PREVIEW
 cov_thread(NULL);
#else
 if(R_SUCCEEDED(threadCreate(&cov_thread_handle,cov_thread,NULL,NULL,0x40000,0x2D,-2))){
  if(R_SUCCEEDED(threadStart(&cov_thread_handle))){cov_open_thread=1;return;}
  threadClose(&cov_thread_handle);}
 cov_why=COV_NO_MEMORY;cov_done=1;
#endif
}
static void cov_join(void){
 if(!cov_open_thread)return;
#ifndef UI_PREVIEW
 threadWaitForExit(&cov_thread_handle);threadClose(&cov_thread_handle);
#endif
 cov_open_thread=0;}
static void cov_close(void){  /* also when NUPlay ends: the thread is not left behind */
 cov_stop_it=1;cov_join();free(cov_pic.px);cov_pic=(EmuCover){0};free(cov_data);cov_data=NULL;cov_len=cov_cap=0;
 free(cov_index);cov_index=NULL;cov_n=cov_at=0;cov=COV_NONE;dirty=1;}

/* ---- starting it, and saving ---- */
static char cov_mine[600];  /* the cover chosen from the card (pick.h), which a downloaded one takes the place of */
static int cov_can(int sys){return sys>=0||sys==HOME_SW2;}
static void cov_begin(int sys,const char *file,const char *name,const char *dir){
 cov_close();cov_sys=sys;pick_path(cov_mine,sizeof(cov_mine),home_tag(sys),file);snprintf(cov_name,sizeof(cov_name),"%s",name);snprintf(cov_query,sizeof(cov_query),"%s",name);
 if(sys==HOME_SW2){  /* (its picture has its file's name) */
  const char *dot=strrchr(file,'.');snprintf(cov_name,sizeof(cov_name),"%.*s",(int)(dot?dot-file:(long)strlen(file)),file);
  snprintf(cov_file,sizeof(cov_file),"%s/%s",dir,file);snprintf(cov_dir,sizeof(cov_dir),"%s",dir);cov_go();return;}
 snprintf(cov_ext,sizeof(cov_ext),"%.7s",emu_ext(file));snprintf(cov_dir,sizeof(cov_dir),"%s",strcmp(dir,SD_PREFIX)?dir:emu_systems[sys].folder);cov_go();}
static void cov_place(char *out,size_t cap){snprintf(out,cap,"%.250s/covers/%.199s.%s",cov_dir,cov_name,cov_len>1&&cov_data[0]==0xFF?"jpg":"png");}
static int cov_old;static int cov_had(void){  /* it has one, which this one is seen instead of */
 if(cov_sys==HOME_SW2){static const char *const ext[]={"jpg","png","jpeg"};char p[700];struct stat st;
  for(int k=0;k<3;k++){snprintf(p,sizeof(p),"%.250s/covers/%.199s.%s",cov_dir,cov_name,ext[k]);if(!stat(p,&st))return 1;}
  return 0;}
 EmuGame g;memset(&g,0,sizeof(g));snprintf(g.name,sizeof(g.name),"%s",cov_name);snprintf(g.rel,sizeof(g.rel),"%s",cov_name);
 emu_cover_of(&emu_systems[cov_sys],&g);return g.cover[0]!=0;}
static void cov_tick(void){  /* called at each turn of the main loop */
 if(cov!=COV_WORK)return;
 if(!cov_done){if(now()-cov_drawn>.2){cov_drawn=now();dirty=1;}return;}
 cov_join();dirty=1;
 if(cov_stop_it){cov_close();return;}
 cov=cov_why==COV_OK?COV_SHOW:COV_FAIL;cov_pos=cov==COV_SHOW;if(cov_pos)cov_old=cov_had();}
static int cov_save(void){
 char dir[FOLDER_CAP+20],to[700],part[740];snprintf(dir,sizeof(dir),"%.250s/covers",cov_dir);mkdir(dir,0777);
 cov_place(to,sizeof(to));snprintf(part,sizeof(part),"%s.nuplay-part",to);
 FILE *f=fopen(part,"wb");if(!f)return 0;
 int ok=fwrite(cov_data,1,cov_len,f)==cov_len;if(fclose(f))ok=0;
 if(ok)ok=fop_replace(part,to);
 if(!ok)remove(part);
 else remove(cov_mine);
 return ok;}
static void cov_saved(void){  /* the screens show it */
 home_covers_drop();if(cov_sys==HOME_SW2){art_clear();cover_load();}
 if(tab==EMU_TAB&&!fold_on){int at=emu_pos;emu_refresh();emu_pos=clampi(at,0,emu_list.n?emu_list.n-1:0);}
 if(fold_on){fop_changed=1;fop_say(0,T("Cover saved: %s"),cov_name);}
 input_log("cover saved",0,cov_sys,(int)cov_len);}
static void cov_keys(uint64_t k,int dx){
 if(cov==COV_WORK){if((k&(HidNpadButton_B|HidNpadButton_A))&&!cov_stop_it){cov_stop_it=1;dirty=1;}return;}
 if(dx){cov_pos=dx>0;dirty=1;}
 if(k&HidNpadButton_B){cov_close();return;}
 if(!(k&HidNpadButton_A))return;
 dirty=1;
 if(cov==COV_SHOW){
  if(cov_pos){if(cov_save()){cov_saved();cov_close();}else{cov=COV_FAIL;cov_why=COV_NO_SAVE;cov_pos=0;}return;}
  if(++cov_at<cov_n)cov_go();else{cov=COV_FAIL;cov_why=COV_NO_MATCH;cov_pos=0;}
  return;}
 if(cov_pos||cov_why==COV_NO_MEMORY){cov_close();return;}
 if(cov_why==COV_NO_NET||(cov_why==COV_NO_MATCH&&cov_sys==HOME_SW2)){if(cov_why==COV_NO_MATCH)cov_n=cov_at=0;cov_go();return;}
 if(cov_why==COV_NO_SAVE){cov=COV_SHOW;cov_pos=1;return;}
 char typed[200];if(!ask_text(T("Name of the game"),T("Its name in English, as on the box"),cov_query,100,typed,sizeof(typed)))return;
 snprintf(cov_query,sizeof(cov_query),"%s",typed);cov_n=cov_at=0;cov_go();}

/* ---- how it looks ---- */
static void cov_draw(void){
 char v[300];ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);pop_panel(380,206,520,326);
 if(cov==COV_WORK){
  fop_title(T("Cover of %s"),cov_name,252);text_mid(409,340,462,cov_stop_it?T("Stopping..."):cov_got?T("Downloading the cover..."):T("Looking for the cover..."),F_BOLD,ACCENT);
  if(cov_got){fmt_space(v,sizeof(v),cov_got);text_mid(409,374,462,v,F_TEXT,MUTED);}
  if(!cov_stop_it)pop_button(528,T("Cancel"),1,ACCENT);
  return;}
 if(cov==COV_SHOW){
  fop_title(T("Cover of %s"),cov_name,246);tile(cov_pic.px,cov_pic.w,cov_pic.h,409,274,160,12);
  text(589,288,282,T("Found:"),F_TEXT,MUTED);cov_lines(589,316,282,3,cov_sys==HOME_SW2?cov_query:cov_hit[cov_at].name,F_BOLD,WHITE);
  if(cov_old)text(589,394,282,T("Replaces the one it has"),F_TEXT,MUTED);
  snprintf(v,sizeof(v),T("%d of %d"),cov_at+1,cov_n);text(589,422,282,v,F_TEXT,MUTED);
  pop_button(409,T("Another one"),!cov_pos,ACCENT);pop_button(647,T("Save"),cov_pos==1,ACCENT);return;}
 const char *a=cov_why==COV_NO_NET?T("The cover could not be downloaded"):cov_why==COV_NO_SAVE?T("The cover could not be saved"):cov_why==COV_NO_MEMORY?T("There is not enough memory"):cov_n?T("There are no more similar covers"):T("Cover not found");
 const char *b=cov_why==COV_NO_NET?T("Check that the console is connected to the Internet and try again."):cov_why==COV_NO_SAVE?T("Check the space on the SD card."):cov_why==COV_NO_MEMORY?T("Close NUPlay, open it again and try once more."):cov_sys==HOME_SW2?T("You can also copy a picture to covers, in the games' folder, with the name of the game's file."):T("Type the name of the game as it is on its box, better in English, to look for it again.");
 text(409,252,464,a,F_HEAD,WHITE);snprintf(v,sizeof(v),"%s",cov_name);text(409,296,464,v,F_BOLD,ACCENT);cov_lines(409,334,464,3,b,F_BODY,MUTED);
 if(cov_why==COV_NO_MEMORY){pop_button(647,T("Close"),1,ACCENT);return;}
 pop_button(409,cov_why==COV_NO_MATCH&&cov_sys!=HOME_SW2?T("Type the name"):T("Try again"),!cov_pos,ACCENT);pop_button(647,T("Close"),cov_pos==1,ACCENT);}
static __attribute__((unused)) uint64_t cov_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 if(cov==COV_WORK)return x>=528&&x<752?HidNpadButton_B:0;
 if(x>=409&&x<633){cov_pos=0;return HidNpadButton_A;}
 if(x>=647&&x<871){cov_pos=1;return HidNpadButton_A;}
 return 0;}
#else
enum {COV_NONE,COV_WORK,COV_SHOW,COV_FAIL};
static int cov;
static int cov_can(int sys){(void)sys;return 0;}
static void cov_begin(int sys,const char *file,const char *name,const char *dir){(void)sys;(void)file;(void)name;(void)dir;}
static void cov_draw(void){}
static __attribute__((unused)) uint64_t cov_touch(int x,int y){(void)x;(void)y;return 0;}
static __attribute__((unused)) void cov_keys(uint64_t k,int dx){(void)k;(void)dx;}
static __attribute__((unused)) void cov_tick(void){}
static __attribute__((unused)) void cov_close(void){}
#endif
