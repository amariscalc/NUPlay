/* A Switch 1 game started directly: from its own file or its unpacked folder, with nothing unpacked and no installed game in whose
 * place it runs. nx2-flow's game loader (third_party/nx2-flow-loader, a program of its own, inside this one) does it; the Switch 2's
 * modules for Switch games it needs are read from the console at each start. 64-bit games only, and experimental: each game keeps the
 * usual way (NUPlay Switch 1, LayeredFS) unless its menu says otherwise. DIRECT_LIST: the games that start so, one in each line. */
#define ND_DIR ROOT "/switch1"
#define ND_NRO ND_DIR "/nuplay-direct.nro"
#define ND_LIST ROOT "/switch1-direct.txt"
#define ND_BITS ROOT "/switch1-bits.txt"                /* "<32|64> <file>" per line: what each game's main.npdm said, kept between runs */
#define ND_LAST ND_DIR "/direct-last.txt"               /* the game that was started, until NUPlay opens again */
#define ND_SAID GAMES_DIR "/.nx2/last-start.txt"         /* the loader's word on it: ok, 32bit, modules or game */
#define ND_KEYS SD_PREFIX "/switch/prod.keys"
static char nd_games[NS1_MAX][256];static int nd_n;
static int nd_find(const char *file){for(int i=0;i<nd_n;i++)if(!strcmp(nd_games[i],file))return i;return -1;}
static void nd_load(void){
 nd_n=0;FILE *f=fopen(ND_LIST,"r");if(!f)return;char line[300];
 while(nd_n<NS1_MAX&&fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;size_t n=strlen(line);if(n&&n<sizeof(nd_games[0])&&nd_find(line)<0)memcpy(nd_games[nd_n++],line,n+1);}
 fclose(f);}
static int nd_set(const char *file,int on){
 int i=nd_find(file);if((i>=0)==!!on)return 1;
 if(on){if(nd_n==NS1_MAX)return 0;ns1_copy(nd_games[nd_n++],sizeof(nd_games[0]),file);}
 else{memmove(nd_games+i,nd_games+i+1,(size_t)(nd_n-i-1)*sizeof(nd_games[0]));nd_n--;}
 FILE *f=fopen(ND_LIST,"w");if(!f)return 0;int ok=1;for(int k=0;k<nd_n;k++)if(fprintf(f,"%s\n",nd_games[k])<0)ok=0;
 return !fclose(f)&&ok;}
/* Whether a Switch 1 game is 32-bit or 64-bit, from its main.npdm (META magic; byte 0x0C bit 0: 64-bit). The 32-bit ones can't start
 * directly (nx2-flow's loader runs 64-bit only), so NUPlay keeps them on the donor and says so. A game's verdict is kept between runs
 * in ND_BITS, so it is known once learnt. Read up front from an unpacked folder's exefs/main.npdm (a plain file, no keys); a raw NSP
 * or XCI (keys, crypto) is only known once it has been tried directly, when the loader's word (nd_back) records it. 0: not known yet. */
static char nd_bits_file[NS1_MAX][256];static signed char nd_bits_val[NS1_MAX];static int nd_bits_n,nd_bits_loaded;
static void nd_bits_load(void){
 nd_bits_n=0;nd_bits_loaded=1;FILE *f=fopen(ND_BITS,"r");if(!f)return;char line[300];
 while(nd_bits_n<NS1_MAX&&fgets(line,sizeof(line),f)){line[strcspn(line,"\r\n")]=0;int b=0;char *p=line;
  if(*p=='3'&&p[1]=='2')b=32;else if(*p=='6'&&p[1]=='4')b=64;else continue;p+=2;while(*p==' '||*p=='\t')p++;
  size_t n=strlen(p);if(!n||n>=sizeof(nd_bits_file[0]))continue;memcpy(nd_bits_file[nd_bits_n],p,n+1);nd_bits_val[nd_bits_n++]=(signed char)b;}
 fclose(f);}
static void nd_bits_save(void){FILE *f=fopen(ND_BITS,"w");if(!f)return;for(int i=0;i<nd_bits_n;i++)fprintf(f,"%d %s\n",nd_bits_val[i],nd_bits_file[i]);fclose(f);}
static void nd_bits_set(const char *file,int bits){
 if(!nd_bits_loaded)nd_bits_load();
 for(int i=0;i<nd_bits_n;i++)if(!strcmp(nd_bits_file[i],file)){if(nd_bits_val[i]==bits)return;nd_bits_val[i]=(signed char)bits;nd_bits_save();return;}
 if(nd_bits_n>=NS1_MAX)return;ns1_copy(nd_bits_file[nd_bits_n],sizeof(nd_bits_file[0]),file);nd_bits_val[nd_bits_n++]=(signed char)bits;nd_bits_save();}
/* bits of an unpacked game's main.npdm, read from its folder; 0 if there is no folder or it can't be read */
static int nd_bits_from_folder(const char *file){
 char folder[300],npdm[400];const char *base=NULL;
 if(ns1_ends(file,".nuplay"))base=file;
 else if(ns1_folder_for(file,folder,sizeof(folder))&&ns1_info((snprintf(npdm,sizeof(npdm),"%s/%s",NS1_DIR,folder),npdm),NULL,0))base=folder;
 if(!base)return 0;
 int n=snprintf(npdm,sizeof(npdm),"%s/%s/exefs/main.npdm",NS1_DIR,base);if(n<0||(size_t)n>=sizeof(npdm))return 0;
 FILE *f=fopen(npdm,"rb");if(!f)return 0;unsigned char h[0x20];size_t g=fread(h,1,sizeof(h),f);fclose(f);
 if(g<sizeof(h)||memcmp(h,"META",4))return 0;
 return (h[0x0C]&1)?64:32;}
/* 32 or 64 (known), or 0 (not known yet). Reads an unpacked folder up front; otherwise what was learnt before, kept in ND_BITS. */
static int nd_bits(const char *file){
 if(!nd_bits_loaded)nd_bits_load();
 int b=nd_bits_from_folder(file);if(b){nd_bits_set(file,b);return b;}
 for(int i=0;i<nd_bits_n;i++)if(!strcmp(nd_bits_file[i],file))return nd_bits_val[i];
 return 0;}
/* The same loader starts the Switch 2 games. The one of 0.6.0 and before (.nx2/nx2-game.nro on the card) is kept for a game that went
 * better with it: those are in the same list, as "sw2:<file>". */
static int nd_old(const char *file){char k[300];snprintf(k,sizeof(k),"sw2:%s",file);k[255]=0;return nd_find(k)>=0;}
static int nd_old_set(const char *file,int on){char k[300];snprintf(k,sizeof(k),"sw2:%s",file);k[255]=0;return nd_set(k,on);}
/* what the loader is given: the file itself (NSP, XCI), or the folder it was unpacked into (the loader doesn't read NSZ and XCZ) */
static int nd_path(const char *file,char *out,size_t cap){
 const char *kind=ns1_kind(file);char folder[300];int n;if(!kind)return 0;
 if(ns1_ends(file,".nuplay")||!strcmp(kind,"NSP")||!strcmp(kind,"XCI"))n=snprintf(out,cap,"%s/%s",NS1_DIR,file);
 else{if(!ns1_folder_for(file,folder,sizeof(folder)))return 0;n=snprintf(out,cap,"%s/%s",NS1_DIR,folder);if(n<0||(size_t)n>=cap||!ns1_info(out,NULL,0))return 0;}
 return n>0&&(size_t)n<cap;}
#ifdef HOST_TEST
static const unsigned char nd_nro[4]="NRO";
#define ND_NRO_SIZE ((size_t)4)
#else
__asm__(".pushsection .rodata.nd_nro,\"a\"\n.balign 16\n.global nd_nro\nnd_nro:\n.incbin \"nuplay-direct.nro\"\n.global nd_nro_end\nnd_nro_end:\n.byte 0\n.popsection\n");
extern const unsigned char nd_nro[],nd_nro_end[];
#define ND_NRO_SIZE ((size_t)(nd_nro_end-nd_nro))
#endif
static int nd_program(void){size_t n=ND_NRO_SIZE,got=0;
 FILE *f=fopen(ND_NRO,"rb");if(f){unsigned char *b=malloc(n+1);if(b)got=fread(b,1,n+1,f);int same=b&&got==n&&!memcmp(b,nd_nro,n);free(b);fclose(f);if(same)return 1;}
 remove(ND_NRO);f=fopen(ND_NRO,"wb");if(!f)return 0;int ok=fwrite(nd_nro,1,n,f)==n;if(fclose(f))ok=0;if(!ok)remove(ND_NRO);return ok;}
/* 1: the game starts, and NUPlay ends for it */
static int nd_handoff(const char *file,char *msg,size_t cap){
 char path[1100],argv[1600];struct stat st;const char *kind=ns1_kind(file);
 if(!nd_path(file,path,sizeof(path))){snprintf(msg,cap,"NSZ and XCZ: start it once with a donor first");return 0;}
 if(kind&&(!strcmp(kind,"NSP")||!strcmp(kind,"XCI"))&&stat(ND_KEYS,&st)){snprintf(msg,cap,"Your prod.keys are missing in /switch");return 0;}
 if(!envHasNextLoad()){snprintf(msg,cap,"Current loader does not support next-load (start from hbmenu)");return 0;}
 mkdir(ND_DIR,0777);if(!nd_program()){snprintf(msg,cap,"The SD card can't be written.");return 0;}
 int n=snprintf(argv,sizeof(argv),"\"%s\" \"%s\" \"menu=%s\" \"by=NUPlay\"",ND_NRO,path,ROOT "/NUPlay.nro");
 if(n<0||(size_t)n>=sizeof(argv)){snprintf(msg,cap,"The launch line is too long (a shorter file name?)");return 0;}
 remove(ND_SAID);
 Result r=envSetNextLoad(ND_NRO,argv);
 FILE *rl=fopen(ROOT "/run.log","a");if(rl){time_t t=time(NULL);fprintf(rl,"[%lld] Switch 1 directly %s\n  %s\n  envSetNextLoad rc=%08X\n",(long long)t,file,argv,(unsigned)r);fclose(rl);}
 if(R_FAILED(r)){snprintf(msg,cap,T("Next-load failed: %08X"),(unsigned)r);return 0;}
 FILE *f=fopen(ND_LAST,"w");if(f){fprintf(f,"%s\n",file);fclose(f);}
 return 1;}
/* when NUPlay opens: 1 when the last game couldn't be started, with its place in the list and why. A 32-bit one goes back to the
 * usual way, the only one it has */
static int nd_back(int *pos,char *msg,size_t cap){
 char file[300]="",said[32]="";FILE *f=fopen(ND_LAST,"r");if(!f)return 0;
 if(!fgets(file,sizeof(file),f))file[0]=0;
 fclose(f);remove(ND_LAST);file[strcspn(file,"\r\n")]=0;
 f=fopen(ND_SAID,"r");if(!f)return 0;
 if(!fgets(said,sizeof(said),f))said[0]=0;
 fclose(f);remove(ND_SAID);said[strcspn(said,"\r\n")]=0;
 if(!said[0]||!strcmp(said,"ok"))return 0;
 for(int i=0;i<ns1_count;i++)if(!strcmp(ns1_files[i],file))*pos=i;
 if(!strcmp(said,"32bit")){nd_set(file,0);nd_bits_set(file,32);snprintf(msg,cap,"It is a 32-bit game: it will use a donor");}
 else if(!strcmp(said,"modules"))snprintf(msg,cap,"The console's files could not be read: use a donor");
 else snprintf(msg,cap,"It can't start directly: use a donor");
 return 1;}
