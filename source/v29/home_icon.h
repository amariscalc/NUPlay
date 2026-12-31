/* "NUPlay in the HOME menu" (Settings): an icon of NUPlay in the console's HOME menu, to open it without another game and hbmenu.
 * nuplay-home.nro (home-icon/, a program of its own, inside this one) does it: NUPlay asks first, draws the screens it will show,
 * starts it, and says how it went when it comes back. What is known of the icon is in HI_DIR: icon.ini when there is one, and
 * waiting.txt while the console has to be restarted for kaiHEN to start the plugin that lets the icon open. */
#define HI_DIR ROOT "/home"
#define HI_NRO HI_DIR "/nuplay-home.nro"
#define HI_KEYS SD_PREFIX "/switch/prod.keys"
static void draw(void);static int present(void);
enum {HI_OFF,HI_NEEDS,HI_ASK,HI_RUN,HI_RESTART,HI_DONE,HI_REMOVE,HI_GONE,HI_FAILED};
enum {HI_NOT,HI_ADDED,HI_WAITING};
#define HI_STEPS 5  /* (the last: all of them done) */
#define HI_BAR_X 410
#define HI_BAR_Y 428
#define HI_BAR_W 460
#define HI_BAR_H 10
static int hi,hi_pos,hi_step,hi_state,hi_taking,hi_no_keys,hi_no_game,hi_finish;static char hi_why[600];
static const char *hi_title;
/* a text in lines of the window's width: where the next one goes */
static int hi_text(int y,const char *s,int font,uint32_t color,int most){
 while(*s&&most--){char line[200];wrap_line(&s,464,font,line,sizeof(line));text(409,y,464,line,font,color);y+=25;}
 return y;}
static void hi_line(int y,int state,const char *name,const char *value){  /* state: 1 there, 0 missing, 2 still to do, 3 now */
 uint32_t c=state==1?GREEN:state==0?RED:state==3?ACCENT:C(92,106,128);
 box(state==2?BOX_LINE:BOX_FILL,410,y-6,12,12,6,state==2?1.5f:0,c,255);
 text(436,y,value?425-(textwidth(value,F_TEXT)<120?textwidth(value,F_TEXT):120):435,name,state==3?F_BOLD:F_BODY,state==2?MUTED:WHITE);if(value)text_right(871,y,130,value,F_TEXT,state==1?MUTED:c);}
static void hi_draw(void){
 ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);pop_panel(380,186,520,346);
 if(hi==HI_NEEDS){
  text(409,232,464,T("Something is missing"),F_HEAD,WHITE);
  text(409,272,464,T("To add its icon, NUPlay needs these two things:"),F_TEXT,MUTED);
  hi_line(314,!hi_no_keys,T("Your prod.keys"),hi_no_keys?T("Missing"):T("Found"));
  hi_line(350,hi_no_game?0:hi_no_keys?2:1,T("A Switch 2 game installed"),hi_no_game?T("Missing"):hi_no_keys?"":T("Found"));
  if(hi_no_keys){text(409,390,464,T("Copy the file from your own console to:"),F_TEXT,MUTED);text(409,417,464,"/switch/prod.keys",F_BOLD,WHITE);}
  else{int y=hi_text(385,T("Install a Switch 2 game or demo and open it once."),F_TEXT,MUTED,2);if(hi_why[0])hi_text(y,hi_why,F_TEXT,MUTED,1);}
  pop_button(528,T("Close"),1,ACCENT);return;}
 if(hi==HI_ASK){
  text(409,232,464,hi_finish?T("Finish adding NUPlay?"):T("Add NUPlay to the HOME menu?"),F_HEAD,WHITE);
  text(409,276,464,T("Its icon is installed in the console's memory and"),F_TEXT,MUTED);
  text(409,301,464,T("only opens while kaiHEN is loaded."),F_TEXT,MUTED);
  box(BOX_FILL,409,326,462,104,12,0,C(58,28,38),255);
  text(427,textwidth(T("It could damage the console, and Nintendo may"),F_TEXT)>430?346:350,430,T("Risks"),F_BOLD,RED);
  const char *r1=T("It could damage the console, and Nintendo may"),*r2=T("ban it if it goes online. Keep it offline.");
  if(textwidth(r1,F_TEXT)<=430&&textwidth(r2,F_TEXT)<=430){text(427,378,430,r1,F_TEXT,WHITE);text(427,403,430,r2,F_TEXT,WHITE);}
  else{  /* never cut: as one text, in three lines */
   char all[400],line[200];snprintf(all,sizeof(all),"%s %s",r1,r2);const char *s=all;
   for(int i=0;*s&&i<3;i++){wrap_line(&s,430,F_TEXT,line,sizeof(line));text(427,371+i*22,430,line,F_TEXT,WHITE);}}
  pop_button(409,T("Cancel"),!hi_pos,ACCENT);pop_button(647,T("Add it"),hi_pos==1,RED);return;}
 if(hi==HI_RUN){
  int steps=hi_taking?1:HI_STEPS-1,back=hi_step>steps;  /* (the last one, while NUPlay opens again) */
  text(409,232,464,back?T("Going back to NUPlay..."):hi_taking?T("Removing NUPlay..."):T("Adding NUPlay..."),F_HEAD,WHITE);
  const char *s[HI_STEPS-1]={T("Look for the Switch 2 game"),T("Make the icon"),T("Install it in the console"),T("Check that it is right")};
  if(back)text(409,276,464,T("This takes a few seconds."),F_TEXT,MUTED);
  else if(hi_taking)hi_line(284,hi_step?1:3,T("Delete its icon from the console"),NULL);
  else for(int i=0;i<HI_STEPS-1;i++)hi_line(280+i*36,i<hi_step?1:i==hi_step?3:2,s[i],NULL);
  box(BOX_FILL,HI_BAR_X,HI_BAR_Y,HI_BAR_W,HI_BAR_H,HI_BAR_H/2.f,0,C(44,56,78),255);
  text(409,466,464,T("Don't touch the console or turn it off."),F_BOLD,ACCENT);
  text(409,494,464,T("It may take a while. It isn't hung."),F_TEXT,MUTED);return;}
 if(hi==HI_RESTART){
  text(409,232,464,T("Restart the console to go on"),F_HEAD,WHITE);
  text(409,276,464,T("The kaiHEN plugin is on the card. Only this time:"),F_TEXT,MUTED);
  text(409,314,464,T("1.  Restart the console."),F_BODY,WHITE);text(409,350,464,T("2.  Load kaiHEN as usual."),F_BODY,WHITE);text(409,386,464,T("3.  Open NUPlay from hbmenu to finish."),F_BODY,WHITE);
  pop_button(528,T("Understood"),1,ACCENT);return;}
 if(hi==HI_DONE){
  text(409,232,464,T("NUPlay is in the HOME menu"),F_HEAD,WHITE);
  text(409,276,464,T("To open it from there:"),F_TEXT,MUTED);
  text(409,314,464,T("1.  Close the game NUPlay is open over."),F_BODY,WHITE);text(409,350,464,T("2.  Press the NUPlay icon."),F_BODY,WHITE);
  text(409,396,464,T("After turning the console on, load kaiHEN first."),F_TEXT,MUTED);
  pop_button(528,T("Understood"),1,ACCENT);return;}
 if(hi==HI_GONE){
  text(409,232,464,T("NUPlay is no longer in HOME"),F_HEAD,WHITE);
  text(409,276,464,T("You can still open it from hbmenu."),F_TEXT,MUTED);
  pop_button(528,T("Close"),1,ACCENT);return;}
 if(hi==HI_FAILED){
  text(409,232,464,hi_title?hi_title:T("The icon could not be added"),F_HEAD,WHITE);
  hi_text(276,T(hi_why),F_TEXT,MUTED,6);
  pop_button(528,T("Close"),1,ACCENT);return;}
 text(409,232,464,T("Remove NUPlay from HOME?"),F_HEAD,WHITE);
 text(409,276,464,T("Its icon is deleted from the console's memory."),F_TEXT,MUTED);
 text(409,301,464,T("NUPlay and your games stay on the SD card, and you"),F_TEXT,MUTED);
 text(409,326,464,T("can still open it from hbmenu."),F_TEXT,MUTED);
 pop_button(409,T("Cancel"),!hi_pos,ACCENT);pop_button(647,T("Remove"),hi_pos==1,RED);}
static __attribute__((unused)) uint64_t hi_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 dirty=1;if(hi==HI_RUN)return 0;
 if(x<380||x>=900||y<186||y>=532)return HidNpadButton_B;
 if(y<POP_BUTTON_Y-6||y>=POP_BUTTON_Y+54)return 0;
 if(hi!=HI_ASK&&hi!=HI_REMOVE)return x>=528&&x<752?HidNpadButton_A:0;
 if(x>=409&&x<633){hi_pos=0;return HidNpadButton_A;}
 if(x>=647&&x<871){hi_pos=1;return HidNpadButton_A;}
 return 0;}
/* a "name=" line of one of its files */
static int hi_read(const char *path,const char *name,char *out,size_t cap){
 FILE *f=fopen(path,"r");char line[1000];int ok=0;size_t n=strlen(name);out[0]=0;if(!f)return 0;
 while(!ok&&fgets(line,sizeof(line),f))if(!strncmp(line,name,n)&&line[n]=='='){line[strcspn(line,"\r\n")]=0;snprintf(out,cap,"%s",line+n+1);ok=1;}
 fclose(f);return ok;}
static uint64_t hi_app(void){char v[40];uint64_t id=hi_read(HI_DIR "/icon.ini","home",v,sizeof(v))?strtoull(v,NULL,16):0;return id>>56==4&&!(id&0xfff)?id:0;}
static uint64_t hi_running(void){uint64_t id=0;
#ifndef HOST_TEST
 if(R_FAILED(svcGetInfo((u64*)&id,InfoType_ProgramId,CUR_PROCESS_HANDLE,0)))id=0;
#endif
 return id&~0xfffull;}
static __attribute__((unused)) int hi_from_icon(void){uint64_t app=hi_app();return app&&hi_running()==app;}
/* 1 when the console has the title, 0 when it was deleted there, -1 when it doesn't say */
static int hi_installed(uint64_t app){int found=-1;(void)app;
#ifndef HOST_TEST
 if(R_FAILED(nsInitialize()))return -1;
 static NsApplicationRecord r[32];s32 at=0,n=0;
 for(;;){if(R_FAILED(nsListApplicationRecord(r,32,at,&n))||n<0||n>32)break;for(int i=0;i<n;i++)if(r[i].application_id==app)found=1;at+=n;if(found==1)break;if(n<32){if(at)found=0;break;}}
 nsExit();
#endif
 return found;}
/* deleted from the HOME menu itself: what it left on the card goes too */
static void hi_forget(uint64_t app){char p[400];
 static const char *const files[]={HI_DIR "/home/%016" PRIx64 ".ini",HI_DIR "/hosts/%016" PRIx64 "/host.ini",HI_DIR "/hosts/%016" PRIx64 "/main.npdm",HI_DIR "/hosts/%016" PRIx64 "/codeinfo.bin",SD_PREFIX "/kaihen/contents/%016" PRIx64 "/code_verification.bin"};
 static const char *const dirs[]={HI_DIR "/hosts/%016" PRIx64,SD_PREFIX "/kaihen/contents/%016" PRIx64};  /* (only if nothing else is in them) */
 for(unsigned i=0;i<sizeof(files)/sizeof(*files);i++){snprintf(p,sizeof(p),files[i],app);remove(p);}
 for(unsigned i=0;i<sizeof(dirs)/sizeof(*dirs);i++){snprintf(p,sizeof(p),dirs[i],app);rmdir(p);}
 remove(HI_DIR "/icon.ini");}
static void hi_look(void){
 uint64_t app=hi_app();struct stat st;
 if(app&&hi_running()!=app&&!hi_installed(app)){input_log("HOME icon: deleted from the HOME menu",0,0,0);hi_forget(app);app=0;}
 hi_state=app?HI_ADDED:!stat(HI_DIR "/waiting.txt",&st)?HI_WAITING:HI_NOT;}
static void hi_fail(const char *why){hi=HI_FAILED;hi_title=NULL;snprintf(hi_why,sizeof(hi_why),"%s",why);}
/* on the way back from nuplay-home: how it went */
static void hi_back(void){
 char s[40],d[600];int known=hi_read(HI_DIR "/result.txt","status",s,sizeof(s));hi_read(HI_DIR "/result.txt","detail",d,sizeof(d));remove(HI_DIR "/result.txt");remove(HI_DIR "/frames.bin");
 hi_look();set_pos=SET_HOME;hi_pos=hi_no_keys=hi_no_game=0;hi_why[0]=0;hi_title=NULL;dirty=1;
 if(!known)hi_fail("The program that does it didn't finish. Try again; what it did is in /switch/NUPlay/home/log.txt.");
 else if(!strcmp(s,"added"))hi=HI_DONE;
 else if(!strcmp(s,"removed"))hi=HI_GONE;
 else if(!strcmp(s,"restart"))hi=HI_RESTART;
 else if(!strcmp(s,"nokeys")){hi=HI_NEEDS;hi_no_keys=1;}
 else if(!strcmp(s,"nodonor")){hi=HI_NEEDS;hi_no_game=1;snprintf(hi_why,sizeof(hi_why),"%s",d);}
 else if(!strcmp(s,"open"))hi_fail("NUPlay is open from its icon now. Close it and open it from hbmenu to change this.");
 else if(!strcmp(s,"kaihen"))hi_fail("kaiHEN 20261201.1 or newer is needed. Update it and restart the console.");
 else if(!strcmp(s,"layeredfs"))hi_fail("kaiHEN's LayeredFS is needed, and it is off now.");
 else if(!strcmp(s,"plugin"))hi_fail("The kaiHEN plugin that lets the icon open didn't start. Turn the console off, load kaiHEN and try again.");
 else{hi_fail(d);if(hi_state==HI_ADDED)hi_title=T("The icon could not be changed");}
 char m[700];snprintf(m,sizeof(m),"HOME icon: %.40s %.600s",s,d);input_log(m,0,0,0);}
/* what nuplay-home shows while it works (home-icon/source/show.h): this screen, its window at each step and on the way back, and where
 * the bar goes. Written in one piece: row by row it takes the card seconds. */
static int hi_frames(void){
 struct {char magic[8];uint32_t w,h,x,y,pw,ph,n,bx,by,bw,bh,color;} f={"",W,H,(uint32_t)sp(350),(uint32_t)sp(160),(uint32_t)sp(580),(uint32_t)sp(420),hi_taking?3:HI_STEPS+1,
  (uint32_t)sp(HI_BAR_X),(uint32_t)sp(HI_BAR_Y),(uint32_t)sp(HI_BAR_W),(uint32_t)sp(HI_BAR_H),ACCENT};memcpy(f.magic,"NUPHOME2",8);
 size_t all=sizeof(f)+((size_t)W*H+(size_t)f.pw*f.ph*f.n)*4;unsigned char *b=malloc(all),*p=b;if(!b)return 0;
 int gpu=using_gpu;using_gpu=0;hi=HI_RUN;memcpy(p,&f,sizeof(f));p+=sizeof(f);  /* (drawn whole here, without the GPU's sky) */
 for(hi_step=0;hi_step<(int)f.n;hi_step++){draw();if(!hi_step){memcpy(p,screen,(size_t)W*H*4);p+=(size_t)W*H*4;}
  for(uint32_t y=0;y<f.ph;y++){memcpy(p,screen+(size_t)(f.y+y)*W+f.x,(size_t)f.pw*4);p+=(size_t)f.pw*4;}}
 using_gpu=gpu;hi_step=0;
 FILE *o=fopen(HI_DIR "/frames.bin","wb");int ok=0;if(o){setvbuf(o,NULL,_IONBF,0);ok=fwrite(b,1,all,o)==all;if(fclose(o))ok=0;}
 free(b);if(!ok)remove(HI_DIR "/frames.bin");return ok;}
#ifdef HOST_TEST
static const unsigned char hi_nro[4]="NRO",hi_nro_end[1];
#define HI_NRO_SIZE ((size_t)4)
#else
__asm__(".pushsection .rodata.hi_nro,\"a\"\n.balign 16\n.global hi_nro\nhi_nro:\n.incbin \"nuplay-home.nro\"\n.global hi_nro_end\nhi_nro_end:\n.byte 0\n.popsection\n");
extern const unsigned char hi_nro[],hi_nro_end[];
#define HI_NRO_SIZE ((size_t)(hi_nro_end-hi_nro))
#endif
static int hi_program(void){size_t n=HI_NRO_SIZE,got=0;
 FILE *f=fopen(HI_NRO,"rb");if(f){unsigned char *b=malloc(n+1);if(b)got=fread(b,1,n+1,f);int same=b&&got==n&&!memcmp(b,hi_nro,n);free(b);fclose(f);if(same)return 1;}
 remove(HI_NRO);f=fopen(HI_NRO,"wb");if(!f)return 0;int ok=fwrite(hi_nro,1,n,f)==n;if(fclose(f))ok=0;if(!ok)remove(HI_NRO);return ok;}
/* 1 when NUPlay has to end for nuplay-home to start */
static int hi_start(int taking){
 char argv[600];hi_taking=taking;mkdir(HI_DIR,0777);remove(HI_DIR "/result.txt");dirty=1;
 if(!envHasNextLoad()){hi_fail("Open NUPlay from hbmenu to change this.");return 0;}
 hi=HI_RUN;hi_step=0;draw();present();  /* (seen at once: what follows takes a moment) */
 if(!hi_program()){hi_fail("The SD card can't be written.");return 0;}
 hi_frames();
 snprintf(argv,sizeof(argv),"\"%s\" \"do=%s\" \"menu=%s\"",HI_NRO,taking?"remove":"add",ROOT "/NUPlay.nro");
 Result r=envSetNextLoad(HI_NRO,argv);
 if(R_FAILED(r)){char m[100];snprintf(m,sizeof(m),T("Next-load failed: %08X"),(unsigned)r);hi_fail(m);return 0;}
 FILE *b=fopen(ROOT "/back-to.txt","w");if(b){fputs("homeicon\n",b);fclose(b);}
 input_log(taking?"HOME icon: remove":"HOME icon: add",0,0,0);
 return 1;}
static void hi_open(void){
 struct stat st;hi_look();hi_pos=hi_no_keys=hi_no_game=0;hi_why[0]=0;hi_title=NULL;hi_finish=hi_state==HI_WAITING;dirty=1;
 if(hi_state==HI_ADDED){if(hi_running()==hi_app()){hi_fail("NUPlay is open from its icon now. Close it and open it from hbmenu to change this.");hi_title=T("NUPlay is in the HOME menu");}else hi=HI_REMOVE;}
 else if(stat(HI_KEYS,&st)||S_ISDIR(st.st_mode)){hi=HI_NEEDS;hi_no_keys=1;}
 else hi=HI_ASK;}
static int hi_keys(uint64_t k,int dx){
 if(dx&&(hi==HI_ASK||hi==HI_REMOVE)){hi_pos=dx>0;dirty=1;}
 if(k&HidNpadButton_B){hi=HI_OFF;dirty=1;return 0;}
 if(!(k&HidNpadButton_A))return 0;
 dirty=1;if((hi==HI_ASK||hi==HI_REMOVE)&&hi_pos)return hi_start(hi==HI_REMOVE);
 hi=HI_OFF;return 0;}
