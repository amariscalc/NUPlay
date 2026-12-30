/* Memory for the games NUPlay opens. Two amounts are fixed for a program when it starts, by its title's main.npdm: the memory for
 * graphics (0x10, a limit) and the system's for the program's own mappings (0x14). A game opened by NUPlay has those of the title
 * NUPlay is open over, and may end as it starts for lack of them (Ocarina of Time: 96 and 24 MB, Mario Kart World: 192 and
 * 64; over Bananza there are 48 and 0).
 * So it is looked at before a game is opened, and the title can be prepared: kaiHEN's LayeredFS takes a main.npdm from
 * /kaihen/contents/<title>/exefs when what Nintendo signed in it is the title's own, and these two numbers aren't in that part.
 * It counts from the title's next start. MEM_DIR has a note for each title prepared. NUPlay's icon asks for them by itself. */
#define MEM_DIR ROOT "/memory"
#define MEM_GRAPHICS (320u<<20)
#define MEM_SYSTEM (64u<<20)
#define MEM_MOST 0x1FE00000u  /* (the kernel's) */
enum {MEM_OFF,MEM_ASK,MEM_DONE,MEM_AGAIN,MEM_ICON,MEM_SWITCH1,MEM_FAILED};
static int mem,mem_pos,mem_go;static uint32_t mem_gfx,mem_sys,mem_has_gfx,mem_has_sys;static char mem_why[100];
static int run_launch(void);
static void mem_put(uint8_t *p,uint32_t v){for(int i=0;i<4;i++)p[i]=(uint8_t)(v>>(8*i));}
/* the two amounts in a main.npdm, made at least what is wanted. 0: not a main.npdm this knows */
static int mem_raise(uint8_t *m,size_t n,uint32_t gfx,uint32_t sys){
 if(n<0x80||memcmp(m,"META",4)||(m[0xC]&15)!=7)return 0;  /* (64-bit code in 39 bits of addresses, as Switch 2 games are) */
 if(g_le32(m+0x10)<gfx)mem_put(m+0x10,gfx);
 if(g_le32(m+0x14)<sys){mem_put(m+0x14,sys);m[0xC]|=0x30;}
 return 1;}
static uint32_t mem_even(uint32_t v){v=(v+0x1FFFFFu)&~0x1FFFFFu;return v>MEM_MOST?MEM_MOST:v;}
static int mem_needs(const char *nup){  /* what the game was made for */
 GNup n;uint8_t m[0x18];int ok=0;mem_gfx=mem_sys=0;
 if(!g_open(&n,nup)){int p=g_program(&n);int64_t f=p<0?-1:g_find(&n,g_le32(g_pk(&n,(uint32_t)p)+0xC),"main.npdm");
  if(f>=0&&g_prefix(&n,(uint64_t)f,m,sizeof(m))&&!memcmp(m,"META",4)){mem_gfx=g_le32(m+0x10);mem_sys=g_le32(m+0x14);ok=1;}}
 g_close(&n);return ok;}
static void mem_file(char *p,size_t n,uint64_t id){snprintf(p,n,SD_PREFIX "/kaihen/contents/%016" PRIx64 "/exefs/main.npdm",id&~0xfffull);}
static void mem_note(char *p,size_t n,uint64_t id){snprintf(p,n,MEM_DIR "/%016" PRIx64 ".txt",id&~0xfffull);}
static int mem_prepared(uint64_t id){char p[200],q[200];struct stat st;mem_file(p,sizeof(p),id);mem_note(q,sizeof(q),id);return !stat(p,&st)&&!stat(q,&st);}
/* the system memory a game does with: what it was made for, or MEM_SYSTEM (Xenoblade Chronicles, made for 96 MB, plays with 64) */
static uint32_t mem_sys_least(void){return mem_sys<MEM_SYSTEM?mem_sys:MEM_SYSTEM;}
/* prepared, and with enough for this game (0.6.0's first test versions gave 24 MB for the system) */
static int mem_prepared_well(uint64_t id){
 char p[200];uint8_t m[0x18];if(!mem_prepared(id))return 0;
 mem_file(p,sizeof(p),id);FILE *f=fopen(p,"rb");if(!f)return 0;int ok=fread(m,1,sizeof(m),f)==sizeof(m);fclose(f);
 return ok&&g_le32(m+0x10)>=(mem_gfx<MEM_MOST?mem_gfx:MEM_MOST)&&g_le32(m+0x14)>=mem_sys_least();}
/* a title's exefs folder with nothing in it but what NUPlay put (dump.h) */
static int mem_only(uint64_t id){
 char p[200];if(!mem_prepared(id))return 0;
 mem_file(p,sizeof(p),id);*strrchr(p,'/')=0;DIR *d=opendir(p);struct dirent *e;int only=1;if(!d)return 0;
 while((e=readdir(d)))if(strcmp(e->d_name,".")&&strcmp(e->d_name,"..")&&strcasecmp(e->d_name,"main.npdm"))only=0;
 closedir(d);return only;}
/* taken away while a title's own files are opened to dump them, and put back */
static __attribute__((unused)) void mem_aside(uint64_t id,int away){
 char p[200];mem_file(p,sizeof(p),id);if(away?mem_prepared(id):1)rename(away?p:MEM_DIR "/aside.npdm",away?MEM_DIR "/aside.npdm":p);}
#ifdef HOST_TEST
static uint64_t mem_test_id=0x040074a01bf12000ull;static uint32_t mem_test_gfx=48u<<20,mem_test_sys;static int mem_test_from_icon;
static int mem_has(void){mem_has_gfx=mem_test_gfx;mem_has_sys=mem_test_sys;return 1;}
static uint64_t mem_title(void){return mem_test_id;}
static int mem_icon(void){return mem_test_from_icon;}
static uint8_t *mem_read(uint64_t id,size_t *n){(void)id;uint8_t *b=calloc(1,0x400);*n=0x400;memcpy(b,"META",4);b[0xC]=7;mem_put(b+0x10,48u<<20);for(int i=0x80;i<0x400;i++)b[i]=(uint8_t)i;return b;}
#else
static int mem_has(void){u64 g=0,s=0;if(R_FAILED(svcGetInfo(&g,31,CUR_PROCESS_HANDLE,0))||R_FAILED(svcGetInfo(&s,16,CUR_PROCESS_HANDLE,0)))return 0;mem_has_gfx=(uint32_t)g;mem_has_sys=(uint32_t)s;return 1;}
static uint64_t mem_title(void){u64 id=0;if(R_FAILED(svcGetInfo(&id,InfoType_ProgramId,CUR_PROCESS_HANDLE,0)))id=0;return id;}
static int mem_icon(void){return hi_from_icon();}
static uint8_t *mem_read(uint64_t id,size_t *n){  /* the title's main.npdm, as the console opens it */
 static const u8 places[]={NcmStorageId_SdCard,NcmStorageId_BuiltInUser,NcmStorageId_GameCard};uint8_t *b=NULL;
 if(!dm_loader())return NULL;
 for(int i=0;i<3&&!b;i++){DmContent c;memset(&c,0,sizeof(c));c.attr=1;c.program=id;
  if(R_SUCCEEDED(dm_exefs_try(&c,places[i]))){b=dm_whole(&dm_code_fs,"main.npdm",0x10000,n);fsFsClose(&dm_code_fs);}}
 serviceClose(&dm_ldr);memset(&dm_ldr,0,sizeof(dm_ldr));return b;}
#endif
static int mem_write(const char *path,const void *b,size_t n){FILE *f=fopen(path,"wb");if(!f)return 0;int ok=fwrite(b,1,n,f)==n;if(fclose(f))ok=0;if(!ok)remove(path);return ok;}
/* the title NUPlay is open over, from its next start */
static int mem_prepare(void){
 uint64_t id=mem_title();size_t n=0;uint8_t *m=mem_read(id,&n);char p[200],note[200],text[100];struct stat st;int ok=0;
 uint32_t gfx=mem_even(mem_gfx),sys=mem_even(mem_sys);if(gfx<MEM_GRAPHICS)gfx=MEM_GRAPHICS;if(sys<MEM_SYSTEM)sys=MEM_SYSTEM;
 if(!m||!mem_raise(m,n,gfx,sys)){free(m);snprintf(mem_why,sizeof(mem_why),"The game's settings could not be read.");return 0;}
 mkdir(MEM_DIR,0777);mem_file(p,sizeof(p),id);mem_note(note,sizeof(note),id);
 for(char *s=p+strlen(SD_PREFIX)+1;(s=strchr(s,'/'));s++){*s=0;mkdir(p,0777);*s='/';}
 if(!stat(p,&st)&&stat(note,&st)){char old[200];snprintf(old,sizeof(old),MEM_DIR "/%016" PRIx64 ".npdm",id&~0xfffull);remove(old);rename(p,old);}  /* (someone else's: kept) */
 snprintf(text,sizeof(text),"graphics=%u MB\nsystem=%u MB\n",g_le32(m+0x10)>>20,g_le32(m+0x14)>>20);
 if(mem_write(MEM_DIR "/new.npdm",m,n)&&mem_write(note,text,strlen(text))){remove(p);ok=!rename(MEM_DIR "/new.npdm",p);}
 free(m);if(!ok){remove(MEM_DIR "/new.npdm");snprintf(mem_why,sizeof(mem_why),"The SD card can't be written.");}
 input_log(ok?"memory: title prepared":"memory: title NOT prepared",id,(int)(gfx>>20),(int)(sys>>20));return ok;}
/* before a game is opened: 1 when the player is asked first. "Open anyway" is remembered until the game ends in a fault */
static int mem_check(const char *nup,const char *home,time_t crash){
 char p[300];struct stat st;
 if(mem_go||!mem_has()||!mem_needs(nup)||(mem_has_gfx>=mem_gfx&&mem_has_sys>=mem_sys_least()))return 0;
 snprintf(p,sizeof(p),"%s/open-anyway.txt",home);if(!stat(p,&st)&&(crash==(time_t)-1||st.st_mtime>crash))return 0;
 uint64_t id=mem_title();mem=mem_icon()?MEM_ICON:id>>56!=4?MEM_SWITCH1:mem_prepared_well(id)?MEM_AGAIN:MEM_ASK;mem_pos=1;dirty=1;return 1;}
static void mem_draw(void){
 char a[80],b[80];int y=364;ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);pop_panel(380,186,520,346);
 if(mem==MEM_DONE){
  text(409,232,464,T("Ready. Now open it again"),F_HEAD,WHITE);
  text(409,272,464,T("It counts from the next time that game starts:"),F_TEXT,MUTED);
  text(409,310,464,T("1.  Close it from the HOME menu."),F_BODY,WHITE);text(409,344,464,T("2.  Open hbmenu over it, as always."),F_BODY,WHITE);text(409,378,464,T("3.  Open NUPlay and your game."),F_BODY,WHITE);
  text(409,418,464,T("It is only needed once for each game."),F_TEXT,MUTED);
  pop_button(528,T("Understood"),1,ACCENT);return;}
 if(mem==MEM_FAILED){text(409,232,464,T("The memory could not be prepared"),F_HEAD,WHITE);hi_text(276,T(mem_why),F_TEXT,MUTED,4);pop_button(528,T("Close"),1,ACCENT);return;}
 text(409,232,464,T("This game may lack memory"),F_HEAD,WHITE);
 text(409,266,464,T("It may close as it starts."),F_TEXT,MUTED);
 snprintf(a,sizeof(a),T("%u of %u MB"),mem_has_gfx>>20,mem_gfx>>20);snprintf(b,sizeof(b),T("%u of %u MB"),mem_has_sys>>20,mem_sys>>20);
 hi_line(300,mem_has_gfx>=mem_gfx,T("Graphics"),a);hi_line(330,mem_has_sys>=mem_sys_least(),T("System"),b);
 if(mem==MEM_ASK)hi_text(y,T("The game NUPlay is open over gives it. NUPlay can prepare that game with a file in /kaihen/contents to give more. The game itself isn't changed."),F_TEXT,MUTED,4);
 else if(mem==MEM_AGAIN)hi_text(y,T("The game NUPlay is open over is already prepared. Close it and open it again. If you did, check that kaiHEN's LayeredFS is on."),F_TEXT,MUTED,4);
 else if(mem==MEM_ICON)hi_text(y,T("NUPlay's icon was made before it asked for more. Open NUPlay from hbmenu and, in Settings, remove the icon and add it again."),F_TEXT,MUTED,4);
 else hi_text(y,T("NUPlay is open over a Switch 1 game. Open hbmenu over a Switch 2 game."),F_TEXT,MUTED,4);
 pop_button(409,T("Open anyway"),!mem_pos,ACCENT);pop_button(647,mem==MEM_ASK?T("Prepare"):T("Understood"),mem_pos==1,ACCENT);}
static __attribute__((unused)) uint64_t mem_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 dirty=1;if(x<380||x>=900||y<186||y>=532)return HidNpadButton_B;
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 if(mem==MEM_DONE||mem==MEM_FAILED)return x>=528&&x<752?HidNpadButton_A:0;
 if(x>=409&&x<633){mem_pos=0;return HidNpadButton_A;}
 if(x>=647&&x<871){mem_pos=1;return HidNpadButton_A;}
 return 0;}
/* 1 when NUPlay has to end for the game to start */
static int mem_keys(uint64_t k,int dx){
 int two=mem!=MEM_DONE&&mem!=MEM_FAILED;
 if(dx&&two){mem_pos=dx>0;dirty=1;}
 if(k&HidNpadButton_B){mem=MEM_OFF;dirty=1;return 0;}
 if(!(k&HidNpadButton_A))return 0;
 dirty=1;
 if(two&&!mem_pos){char p[300];snprintf(p,sizeof(p),"%s/open-anyway.txt",run_home);mem_write(p,"1\n",2);mem=MEM_OFF;mem_go=1;int r=run_launch();mem_go=0;return r;}
 mem=mem==MEM_ASK?mem_prepare()?MEM_DONE:MEM_FAILED:MEM_OFF;return 0;}
