/* NUPlay v0.40.4 (amariscalc) - what NUPlay reads of a game of /switch/GAMES before it hands it to the game loader.
 *
 * The loader is nx2-flow's (Olmectron, MIT), built with NUPlay's folders: it reads the game straight from its NUP file as it starts
 * (its modules, and its files as one image made as they are read), so nothing is prepared on the card. What is here:
 *  - game_info: which package has the program, its modules, and the game's folder (/switch/GAMES/.nx2/<title id>, named as the
 *    loader names it, nup_title.h);
 *  - game_cfg: the folder's game.cfg, the loader's settings for that game: the player's own lines, kept as they are, and below them
 *    what NUPlay's gameconf.txt knows the game needs (only keys the player hasn't set);
 *  - game_args: the loader's launch line; game_old_files: what NUPlay 0.31 and before left in a game's folder (its map and cache).
 * test_games.py checks it on this computer.
 * Needs, from the includer: <zstd.h> (a module's header may be kept with Zstandard).
 */
#include <strings.h>
#define GAMES_NONE 0xFFFFFFFFu
#ifndef GAMES_CACHE_PART
#define GAMES_CACHE_PART (2ull << 30)
#endif
#ifndef GAMES_TOC_CAP
#define GAMES_TOC_CAP (256u << 20)
#endif
#ifndef MAX_WINDOW_LOG
#define MAX_WINDOW_LOG 27
#endif
typedef struct {
 FILE *f;uint8_t *toc,toc_sum[32];uint64_t toc_size,nfiles,pool_at,pool_size,files_at,children_at,size;uint32_t npk,ndirs;
} GNup;
static uint32_t g_le32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t g_le64(const uint8_t *p){return g_le32(p)|(uint64_t)g_le32(p+4)<<32;}
static void g_close(GNup *n){if(n->f)fclose(n->f);free(n->toc);memset(n,0,sizeof(*n));}
static int g_open(GNup *n,const char *path){
 memset(n,0,sizeof(*n));uint8_t head[0x80];n->f=fopen(path,"rb");
 if(!n->f||fread(head,1,sizeof(head),n->f)!=sizeof(head)||memcmp(head,"NUP\x01",4))return -1;
 if(fseeko(n->f,0,SEEK_END))return -1;
 n->size=(uint64_t)ftello(n->f);
 const uint64_t toc_at=g_le64(head+8);n->toc_size=g_le64(head+16);memcpy(n->toc_sum,head+0x18,32);
 if(n->toc_size<0x30||n->toc_size>GAMES_TOC_CAP||toc_at>n->size||n->toc_size>n->size-toc_at)return -1;
 n->toc=malloc(n->toc_size);
 if(!n->toc||fseeko(n->f,(off_t)toc_at,SEEK_SET)||fread(n->toc,1,n->toc_size,n->f)!=n->toc_size||memcmp(n->toc,"TOC\x01",4))return -1;
 n->npk=g_le32(n->toc+4);n->ndirs=(uint32_t)g_le64(n->toc+8);n->nfiles=g_le64(n->toc+16);n->pool_at=g_le64(n->toc+24);n->pool_size=g_le64(n->toc+32);
 if(n->npk>256||g_le64(n->toc+8)>(1u<<24)||n->nfiles>(1u<<24))return -1;
 n->files_at=0x30+0x40ull*n->npk+0x18ull*n->ndirs;n->children_at=n->files_at+0x50ull*n->nfiles;
 if(n->pool_at>n->toc_size||n->pool_size>n->toc_size-n->pool_at||n->children_at>n->toc_size)return -1;
 return 0;
}
static const uint8_t *g_pk(const GNup *n,uint32_t k){return n->toc+0x30+0x40ull*k;}
static const uint8_t *g_dir(const GNup *n,uint32_t d){return n->toc+0x30+0x40ull*n->npk+0x18ull*d;}
static const uint8_t *g_file(const GNup *n,uint64_t k){return n->toc+n->files_at+0x50ull*k;}
static const uint8_t *g_name(const GNup *n,uint32_t off,uint32_t len){return (uint64_t)off+len<=n->pool_size?n->toc+n->pool_at+off:NULL;}
static int g_children(const GNup *n,uint32_t d,uint32_t *first,uint32_t *count){
 if(d>=n->ndirs)return 0;
 const uint8_t *r=g_dir(n,d);*first=g_le32(r+8);*count=g_le32(r+12);
 return n->children_at+4ull*((uint64_t)*first+*count)<=n->toc_size;
}
static uint32_t g_child(const GNup *n,uint32_t first,uint32_t k){return g_le32(n->toc+n->children_at+4ull*(first+k));}
/* The file named so in a folder (not below it), or -1. */
static int64_t g_find(const GNup *n,uint32_t d,const char *name){
 uint32_t first,count;if(!g_children(n,d,&first,&count))return -1;size_t l=strlen(name);
 for(uint32_t k=0;k<count;k++){uint32_t node=g_child(n,first,k);if(node<n->ndirs||node-n->ndirs>=n->nfiles)continue;
  const uint8_t *f=g_file(n,node-n->ndirs);const uint8_t *s=g_name(n,g_le32(f),g_le32(f+4));
  if(s&&g_le32(f+4)==l&&!memcmp(s,name,l))return (int64_t)(node-n->ndirs);}
 return -1;
}
/* A Switch 2 Edition can have two programs, a Switch game's for it and the game itself: the Switch 2's (04...) goes first, and of two
 * the one with the higher number (04...001), as the game loader has it (game.c, title_rank). */
static uint32_t g_rank(uint64_t title){return (title>>56==4?0x10u:0u)|(uint32_t)(title&0xF);}
/* The package with the program a port takes (the loader's own rule, nupload.c): -1 if none. */
static int g_program(const GNup *n){
 int best=-1;uint32_t bk=0,bv=0,br=0;
 for(uint32_t k=0;k<n->npk;k++){const uint8_t *p=g_pk(n,k);uint32_t exefs=g_le32(p+0xC),version=g_le32(p+0x14),kind=p[0x18],rank=g_rank(g_le64(p));
  if(kind>1||exefs==GAMES_NONE||g_find(n,exefs,"main")<0)continue;
  if(best<0||rank>br||(rank==br&&((kind!=0)>(bk!=0)||((kind!=0)==(bk!=0)&&version>=bv)))){best=(int)k;bk=kind;bv=version;br=rank;}}
 return best;
}
/* The first `want` bytes of a file, unpacked (as it is kept, or one Zstandard frame). */
static int g_prefix(GNup *n,uint64_t k,uint8_t *out,size_t want){
 const uint8_t *f=g_file(n,k);uint64_t size=g_le64(f+8),at=g_le64(f+16),kept=g_le64(f+24);unsigned codec=f[0x40];
 if(size<want||at>n->size||kept>n->size-at)return 0;
 if(fseeko(n->f,(off_t)at,SEEK_SET))return 0;
 if(codec==0)return fread(out,1,want,n->f)==want;
 if(codec!=1)return 0;
 ZSTD_DCtx *d=ZSTD_createDCtx();uint8_t *in=malloc(1<<16);int ok=0;
 if(d&&in&&!ZSTD_isError(ZSTD_DCtx_setParameter(d,ZSTD_d_windowLogMax,MAX_WINDOW_LOG))){
  ZSTD_outBuffer ob={out,want,0};
  while(kept&&ob.pos<want){size_t c=kept<(1<<16)?(size_t)kept:(1<<16);if(fread(in,1,c,n->f)!=c)break;kept-=c;ZSTD_inBuffer ib={in,c,0};
   while(ib.pos<ib.size&&ob.pos<want){size_t z=ZSTD_decompressStream(d,&ob,&ib);if(ZSTD_isError(z))goto end;if(!z)break;}}
  ok=ob.pos==want;}
 end:ZSTD_freeDCtx(d);free(in);return ok;
}
typedef struct {
 int program;uint32_t kind,version;uint64_t title;char title_hex[17],home_hex[17];
 unsigned modules;uint64_t modmb;uint64_t romfs_files;char why[160];
} GameInfo;
/* What NUPlay shows of a game and needs to start it: its program's package, its number, its modules and about how much memory they
 * take (MB: each module's end, from its NSO header, rounded to 2 MB, and the largest one's file as it is read), and its folder. 1,
 * or 0 (why says). */
static int game_info(const char *path,GameInfo *g){
 memset(g,0,sizeof(*g));GNup n;
 if(g_open(&n,path)){snprintf(g->why,sizeof(g->why),"not a NUP this reads");g_close(&n);return 0;}
 g->program=g_program(&n);
 if(g->program<0){snprintf(g->why,sizeof(g->why),"no package with a program (an exefs with main)");g_close(&n);return 0;}
 const uint8_t *p=g_pk(&n,(uint32_t)g->program);uint32_t exefs=g_le32(p+0xC);
 g->kind=p[0x18];g->version=g_le32(p+0x14);g->title=g_le64(p)&~0xFFFull;snprintf(g->title_hex,sizeof(g->title_hex),"%016llx",(unsigned long long)g->title);
 static const char *order[]={"main","subsdk0","subsdk1","subsdk2","subsdk3","subsdk4","subsdk5","subsdk6","subsdk7","subsdk8","subsdk9","sdk"};
 uint64_t need=0,passing=0;
 for(unsigned o=0;o<sizeof(order)/sizeof(*order);o++){int64_t f=g_find(&n,exefs,order[o]);if(f<0)continue;
  {const uint8_t *r=g_file(&n,(uint64_t)f);uint64_t t=g_le64(r+8)+(r[0x40]==1?g_le64(r+24):0);if(t>passing)passing=t;}
  uint8_t h[0x100];
  if(!g_prefix(&n,(uint64_t)f,h,sizeof(h))||memcmp(h,"NSO0",4)){snprintf(g->why,sizeof(g->why),T("%s: not a module this reads"),order[o]);g_close(&n);return 0;}
  uint64_t end=(uint64_t)g_le32(h+0x34)+g_le32(h+0x38)+g_le32(h+0x3C);end=(end+0xFFF)&~0xFFFull;
  need+=(end+0x2FFFFF)&~0x1FFFFFull;g->modules++;}
 if(!g->modules){snprintf(g->why,sizeof(g->why),"no modules");g_close(&n);return 0;}
 /* (and, while a module is read, its file from the NUP and, when it is kept with Zstandard, the bytes it is kept as: the largest
  * such pair, on top; log, 2026-11-26: "subsdk0: could not be read from the NUP" with the images alone counted) */
 g->modmb=(need>>20)+4+((passing+0xFFFFF)>>20);
 for(uint32_t k=0;k<n.npk;k++){const uint8_t *q=g_pk(&n,k);if(q[0x18]<=1&&g_le32(q+0x10)!=GAMES_NONE)g->romfs_files++;}
 /* (the game's folder, as nx2-flow's loader names it, nup_title.h: the title of the first package of the game itself that has one;
  * with none, the newest update's, its last three digits 000; with none, the title of the package the program is in, so) */
 {uint64_t base=0,upd=0;uint32_t uv=0;
  for(uint32_t k=0;k<n.npk;k++){const uint8_t *q=g_pk(&n,k);uint64_t t=g_le64(q);
   if(q[0x18]==0&&t&&(!base||g_rank(t)>g_rank(base)))base=t;
   else if(q[0x18]==1&&t&&(!upd||g_rank(t)>g_rank(upd)||(g_rank(t)==g_rank(upd)&&g_le32(q+0x14)>=uv)))upd=t,uv=g_le32(q+0x14);}
  uint64_t home=base?base:upd?(upd&~0xFFFull):(g->title&~0xFFFull);
  snprintf(g->home_hex,sizeof(g->home_hex),"%016llx",(unsigned long long)home);}
 g_close(&n);return 1;
}


/* ---- a game's settings: game.cfg in its folder, read by the loader ---- */
/* Lines of key=value (nx2-flow's docs/layout.md): memory (MB the game is told of, 2048 to 8992), room (MB the loader keeps for
 * itself while it opens the game, 128 to 2048, 1024 when absent, what the game doesn't need given back to it: given in the launch
 * line, since the loader needs it before it reads the file), modules (whole or merge), modset (a folder under modsets/), save (a
 * slot under saves/), dlc (off: the NUP's add-on content isn't given to the game). The player's lines come first and are never changed; below
 * GAMECFG_MARK, NUPlay writes what gameconf.txt knows of the game, for the keys the player hasn't set, and writes it again at each
 * start (so a newer gameconf.txt is used). args.txt (NUPlay 0.31) is read once: its told= becomes the player's memory=. */
#define GAMECFG_MARK "# NUPlay: from gameconf.txt"
static const char *games_conf;
typedef struct {char mine[200],known[200];unsigned room;int from;} GameCfg;  /* from: 1 the player's, 2 gameconf.txt's (bits) */
static int g_cfg_known(const char *k){static const char *const keys[]={"memory","room","modules","modset","save","dlc","language"};for(unsigned i=0;i<7;i++)if(!strcmp(k,keys[i]))return 1;return 0;}
/* one key=value: its key (told, NUPlay 0.31's, is memory) and its value; 0 for anything else */
static int g_cfg_pair(const char *s,size_t len,char *key,size_t kc,char *val,size_t vc){
 while(len&&(*s==' '||*s=='\t'))s++,len--;
 while(len&&(s[len-1]==' '||s[len-1]=='\t'||s[len-1]=='\r'||s[len-1]=='\n'))len--;
 const char *eq=memchr(s,'=',len);if(!eq||eq==s||*s=='#')return 0;
 size_t kl=(size_t)(eq-s),vl=len-kl-1;if(kl>=kc||vl>=vc)return 0;
 memcpy(key,s,kl);key[kl]=0;memcpy(val,eq+1,vl);val[vl]=0;
 for(char *c=val;*c;c++)if(*c=='"'||(unsigned char)*c<32)*c=' ';
 if(!strcmp(key,"told"))snprintf(key,kc,"memory");
 return g_cfg_known(key);
}
static int g_has_key(const char *list,const char *key){size_t l=strlen(key);for(const char *c=list;(c=strstr(c,key));c+=l)if((c==list||c[-1]==' '||c[-1]=='\n')&&c[l]=='=')return 1;return 0;}
static void g_add(char *list,size_t cap,const char *key,const char *val,const char *sep){size_t n=strlen(list);snprintf(list+n,cap-n,"%s%s=%s",n?sep:"",key,val);}
/* gameconf.txt's settings for a title ("<title id> key=value ... # name" a line), or "" */
static void g_conf_line(const char *title,char *out,size_t cap){
 out[0]=0;FILE *f=games_conf?fopen(games_conf,"r"):NULL;if(!f)return;char line[400];size_t tl=strlen(title);
 while(fgets(line,sizeof(line),f)){char *c=line;while(*c==' '||*c=='\t')c++;
  if(strncasecmp(c,title,tl)||(c[tl]!=' '&&c[tl]!='\t'))continue;
  c+=tl;c[strcspn(c,"\r\n#")]=0;snprintf(out,cap,"%s",c);break;}
 fclose(f);
}
/* What game.cfg should hold for this game, and (write) the file made so if it doesn't already. 1 when the folder's game.cfg is as
 * it should be (written now, or already so), 0 when it couldn't be written. */
static int game_cfg(const char *home,const char *title,GameCfg *c,int write){
 memset(c,0,sizeof(*c));char p[700],key[32],val[100];
 static char was[8192],mine[8192],text[8192];was[0]=mine[0]=text[0]=0;
 snprintf(p,sizeof(p),"%.600s/game.cfg",home);FILE *f=fopen(p,"r");int had=f!=NULL;
 if(f){size_t n=fread(was,1,sizeof(was)-1,f);was[n]=0;fclose(f);}
 {char *mark=strstr(was,GAMECFG_MARK);size_t keep=mark?(size_t)(mark-was):strlen(was);memcpy(mine,was,keep);mine[keep]=0;}
 for(const char *s=mine;*s;){size_t l=strcspn(s,"\n");if(g_cfg_pair(s,l,key,sizeof(key),val,sizeof(val)))g_add(c->mine,sizeof(c->mine),key,val," ");s+=l;if(*s)s++;}
 /* (NUPlay 0.31's args.txt: what it says that the loader still knows, as the player's own lines) */
 char args[700];snprintf(args,sizeof(args),"%.600s/args.txt",home);int from_args=0;
 if((f=fopen(args,"r"))){char line[300]="";if(fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n#")]=0;
   for(char *s=line;*s;){while(*s==' ')s++;size_t l=strcspn(s," ");
    if(g_cfg_pair(s,l,key,sizeof(key),val,sizeof(val))&&!g_has_key(c->mine,key)){
     size_t n=strlen(mine);if(n&&mine[n-1]!='\n')snprintf(mine+n,sizeof(mine)-n,"\n");
     n=strlen(mine);snprintf(mine+n,sizeof(mine)-n,"%s=%s\n",key,val);g_add(c->mine,sizeof(c->mine),key,val," ");from_args=1;}
    s+=l;}}
  fclose(f);}
 char conf[300],*s;g_conf_line(title,conf,sizeof(conf));
 for(s=conf;*s;){while(*s==' '||*s=='\t')s++;size_t l=strcspn(s," \t");
  if(g_cfg_pair(s,l,key,sizeof(key),val,sizeof(val))&&!g_has_key(c->mine,key)&&!g_has_key(c->known,key))g_add(c->known,sizeof(c->known),key,val," ");
  s+=l;}
 c->from=(c->mine[0]?1:0)|(c->known[0]?2:0);
 {char all[420];snprintf(all,sizeof(all)," %s %s",c->mine,c->known);const char *r=strstr(all," room=");if(r){unsigned v=(unsigned)strtoul(r+6,NULL,10);if(v>=128&&v<=2048)c->room=v;}}
 if(!write)return 1;
 snprintf(text,sizeof(text),"%s",mine);
 if(c->known[0]){size_t n=strlen(text);if(n&&text[n-1]!='\n')snprintf(text+n,sizeof(text)-n,"\n");
  n=strlen(text);snprintf(text+n,sizeof(text)-n,"%s (written again each time the game starts; your own lines go above it)\n",GAMECFG_MARK);
  for(s=c->known;*s;){size_t l=strcspn(s," ");n=strlen(text);snprintf(text+n,sizeof(text)-n,"%.*s\n",(int)l,s);s+=l;if(*s)s++;}}
 int ok=1;
 if(strcmp(text,was)){
  if(!text[0]&&had)ok=!remove(p);
  else if(text[0]){f=fopen(p,"w");ok=f&&fputs(text,f)>=0;if(f&&fclose(f))ok=0;}}
 if(ok&&from_args){char old[720];snprintf(old,sizeof(old),"%s.old",args);remove(old);rename(args,old);}
 return ok;
}
/* The loader's launch line (nx2-flow's docs/layout.md): its own path, the NUP file, what to start again when the game is closed
 * (NUPlay), and room= when the game's settings say. 1, or 0 when it doesn't fit. */
static int game_args(char *out,size_t cap,const char *loader,const char *nup,const char *menu,unsigned room){
 char r[24]="";if(room)snprintf(r,sizeof(r)," room=%u",room);
 int k=snprintf(out,cap,"\"%s\" \"%s\" \"menu=%s\"%s",loader,nup,menu,r);
 return k>0&&(size_t)k<cap;
}
/* What NUPlay 0.31 and before left in a game's folder for its own loader (the files' map and the unpacked ones): not read by this
 * loader. Their size, and (remove) they are removed. */
static uint64_t game_old_files(const char *home,int remove_them){
 static const char *const names[]={"romfs.stamp","romfs.map","romfs.meta"};char p[720];uint64_t bytes=0;struct stat st;
 for(int k=-3;k<64;k++){
  if(k<0)snprintf(p,sizeof(p),"%.600s/%s",home,names[k+3]);else snprintf(p,sizeof(p),"%.600s/romfs.cache.%02d",home,k&63);
  if(stat(p,&st)||!S_ISREG(st.st_mode))continue;
  bytes+=(uint64_t)st.st_size;if(remove_them)remove(p);}
 return bytes;
}

/* ---- the language a game is told to use: game.cfg's language= (NUPlay's loader patch answers nn::oe::GetDesiredLanguage with it) ----
 * The codes are nn::settings' LanguageCode, in the order of the control data's languages (bit n of its SupportedLanguageFlag). */
static const struct {const char *code,*name;} game_langs[18] __attribute__((unused))={
 {"en-US","English (US)"},{"en-GB","English (UK)"},{"ja","Japanese"},{"fr","French"},{"de","German"},{"es-419","Spanish (Latin America)"},
 {"es","Spanish (Spain)"},{"it","Italian"},{"nl","Dutch"},{"fr-CA","French (Canada)"},{"pt","Portuguese"},{"ru","Russian"},{"ko","Korean"},
 {"zh-Hant","Chinese (Traditional)"},{"zh-Hans","Chinese (Simplified)"},{"pt-BR","Portuguese (Brazil)"},{"pl","Polish"},{"th","Thai"}};
static __attribute__((unused)) int game_lang_index(const char *code){for(int i=0;i<18;i++)if(code&&!strcmp(code,game_langs[i].code))return i;return -1;}
/* The language the player chose for a game (its game.cfg's language=), "" for the console's own. */
static __attribute__((unused)) void game_lang_get(const GameCfg *c,char *out,size_t cap){
 out[0]=0;char all[420];snprintf(all,sizeof(all)," %s %s",c->mine,c->known);const char *r=strstr(all," language=");
 if(r){r+=10;size_t n=strcspn(r," ");if(n<cap){memcpy(out,r,n);out[n]=0;}}
}
/* The next language after `now` among those the game has (mask; 0: all), "" (the console's own) after the last. */
static __attribute__((unused)) const char *game_lang_next(const char *now,uint32_t mask){
 if(!mask)mask=0x3FFFF;
 int i=game_lang_index(now);
 for(int j=i+1;j<18;j++)if(mask>>j&1)return game_langs[j].code;
 return "";
}
/* One of the player's own lines of game.cfg set (value "": removed), the rest of the file as it was. 1, or 0 if not written. */
static __attribute__((unused)) int game_cfg_put(const char *home,const char *key,const char *value){
 char p[700],k[32],v[100];snprintf(p,sizeof(p),"%.600s/game.cfg",home);
 static char was[8192],out[8192];was[0]=out[0]=0;FILE *f=fopen(p,"r");
 if(f){size_t n=fread(was,1,sizeof(was)-1,f);was[n]=0;fclose(f);}
 char *mark=strstr(was,GAMECFG_MARK);size_t mine=mark?(size_t)(mark-was):strlen(was),o=0;
 for(size_t i=0;i<mine;){size_t l=strcspn(was+i,"\n");int nl=i+l<mine&&was[i+l]=='\n';
  int drop=g_cfg_pair(was+i,l,k,sizeof(k),v,sizeof(v))&&!strcmp(k,key);
  if(!drop&&o+l+2<sizeof(out)){memcpy(out+o,was+i,l);o+=l;if(nl)out[o++]='\n';}
  i+=l+nl;if(!nl&&i<mine)i++;}
 if(o&&out[o-1]!='\n'&&o+1<sizeof(out))out[o++]='\n';
 if(value&&value[0])o+=(size_t)snprintf(out+o,sizeof(out)-o,"%s=%s\n",key,value);
 if(mark)o+=(size_t)snprintf(out+o,sizeof(out)-o,"%s",mark);
 out[o<sizeof(out)?o:sizeof(out)-1]=0;
 if(!out[0]){remove(p);return 1;}
 f=fopen(p,"w");int ok=f&&fputs(out,f)>=0;if(f&&fclose(f))ok=0;return ok;
}
