/* "Copy of the NAND" (Settings): the console's own memory, read and kept on the SD card. It is only read: of a partition's storage
 * nothing but its size and its bytes is asked, and there is no function here that writes to one. Which partitions a Switch 2 lets
 * be read, and as what, was learnt from cheeky-nands (https://github.com/s8n/cheeky-nands, MIT); no code of it is here.
 *
 * The essential part: both boot partitions, the calibration (as bytes and as files) and the device tree. The whole copy: that, and
 * UserDataRoot, all the rest, as it lies there: encrypted with keys that stay in the console.
 *
 * Each partition goes to standard .zst files. What is encrypted can't be made smaller, so nothing is compressed: a piece of zeros
 * (what was never used) is written as one, and the rest as it is. UserDataRoot goes in parts under 4 GB, for any card; each is a
 * .zst of its own, is read again and compared when written, and is noted in SHA256SUMS. A copy that was stopped goes on from its
 * last whole part (NB_STATE), and the parts that are done can be taken off the card meanwhile. */
#define NB_DIR SD_PREFIX "/NAND"
#define NB_STATE NB_DIR "/unfinished.txt"
#define NB_LOG NB_DIR "/log.txt"
#define NB_CHUNK (4u<<20)
#define NB_BLOCK (128u<<10)
#define NB_FRAME (9+NB_CHUNK+3*(NB_CHUNK/NB_BLOCK))
#ifndef NB_PART
#define NB_PART 4190000000ull
#endif
enum {NB_OFF,NB_ASK,NB_RUN,NB_LOOK,NB_RIGHT,NB_WRONG,NB_DONE,NB_FULL,NB_PAUSED,NB_FAILED};
static const struct {unsigned id;const char *name;int must;} nb_list[]={{0,"BOOT0",1},{10,"BOOT1",1},{27,"PRODINFO",0},{35,"DeviceTree",0},{20,"USERDATA",1}};
#define NB_SMALL 4
static int nb,nb_pos,nb_there,nb_files_n,nb_files_bad,nb_files_gone;static FILE *nb_sums;static int nb_whole,nb_resume,nb_at,nb_part,nb_checking,nb_missed,nb_part_open;static char nb_why[300],nb_to[300],nb_file[400];
static uint64_t nb_size,nb_off,nb_from,nb_wrote,nb_written,nb_checked,nb_guess,nb_total,nb_began;static double nb_since,nb_drawn;
static unsigned char *nb_in,*nb_out,nb_sum[32];static FILE *nb_f;static Hash nb_hash;

static __attribute__((format(printf,1,2))) void nb_log(const char *fmt,...){
 FILE *f=fopen(NB_LOG,"a");if(!f)return;va_list a;va_start(a,fmt);vfprintf(f,fmt,a);va_end(a);fputc('\n',f);fclose(f);}

/* ---- the console's part ---- */
#ifdef HOST_TEST
static FILE *nb_st;static int nb_bad=-1;static const char *nb_code(void){return "test";}
static int nb_open(unsigned id,uint64_t *size){char p[60];snprintf(p,sizeof(p),"nand/%u.bin",id);nb_st=fopen(p,"rb");if(!nb_st)return 0;fseeko(nb_st,0,SEEK_END);*size=(uint64_t)ftello(nb_st);return 1;}
static int nb_read(uint64_t at,void *b,size_t n){if(nb_bad>=0&&!nb_bad--)return 0;return !fseeko(nb_st,(off_t)at,SEEK_SET)&&fread(b,1,n,nb_st)==n;}
static void nb_shut(void){if(nb_st)fclose(nb_st);nb_st=NULL;}
static const char *nb_files_open(void){return "nand/28";}
static void nb_files_shut(void){}
#else
static FsStorage nb_st;static int nb_st_open;static Result nb_rc;
static const char *nb_code(void){static char s[24];snprintf(s,sizeof(s),"%04u-%04u",2000+(unsigned)R_MODULE(nb_rc),(unsigned)R_DESCRIPTION(nb_rc));return s;}
static void nb_shut(void){if(nb_st_open)fsStorageClose(&nb_st);nb_st_open=0;}
static int nb_open(unsigned id,uint64_t *size){
 s64 n=0;nb_shut();nb_rc=fsOpenBisStorage(&nb_st,(FsBisPartitionId)id);if(R_FAILED(nb_rc))return 0;
 nb_st_open=1;nb_rc=fsStorageGetSize(&nb_st,&n);if(R_FAILED(nb_rc)||n<=0){nb_shut();return 0;}
 *size=(uint64_t)n;return 1;}
static int nb_read(uint64_t at,void *b,size_t n){
 for(int i=0;i<3;i++){nb_rc=fsStorageRead(&nb_st,(s64)at,b,n);if(R_SUCCEEDED(nb_rc))return 1;svcSleepThread(20000000);}
 return 0;}
static const char *nb_files_open(void){
 FsFileSystem fs;nb_rc=fsOpenBisFileSystem(&fs,FsBisPartitionId_CalibrationFile,"");if(R_FAILED(nb_rc))return NULL;
 if(fsdevMountDevice("nbcal",fs)<0){fsFsClose(&fs);return NULL;}
 return "nbcal:";}
static void nb_files_shut(void){fsdevUnmountDevice("nbcal");}
#endif

/* ---- the files ---- */
/* some bytes as one Zstandard frame: blocks of 128 KB, each of zeros (type RLE) or as it is (raw) */
static size_t nb_frame(unsigned char *o,const unsigned char *b,size_t n){
 static const unsigned char magic[5]={0x28,0xB5,0x2F,0xFD,0xA0};size_t k=9;memcpy(o,magic,5);
 for(int i=0;i<4;i++)o[5+i]=(unsigned char)(n>>8*i);  /* (0xA0: its size in 4 bytes, and that is its window) */
 for(size_t at=0;at<n;at+=NB_BLOCK){
  size_t m=n-at<NB_BLOCK?n-at:NB_BLOCK;int zero=!b[at]&&!memcmp(b+at,b+at+1,m-1);
  uint32_t h=(uint32_t)(at+m==n)|(uint32_t)zero<<1|(uint32_t)m<<3;
  o[k]=(unsigned char)h;o[k+1]=(unsigned char)(h>>8);o[k+2]=(unsigned char)(h>>16);k+=3;
  if(zero)o[k++]=0;else{memcpy(o+k,b+at,m);k+=m;}}
 return k;}
static int nb_note(const unsigned char *sum,const char *name){
 char p[400];snprintf(p,sizeof(p),"%s/SHA256SUMS",nb_to);FILE *f=fopen(p,"a");if(!f)return 0;
 for(int i=0;i<32;i++)fprintf(f,"%02x",sum[i]);
 fprintf(f,"  %s\n",name);return !fclose(f);}
static int nb_state(void){  /* where to go on from: the start of the part that isn't done */
 FILE *f=fopen(NB_STATE ".new","w");if(!f)return 0;
 int ok=fprintf(f,"to=%s\npart=%d\nfrom=%" PRIu64 "\nsize=%" PRIu64 "\n",nb_to,nb_part,nb_from,nb_size)>0;if(fclose(f))ok=0;
 return ok&&fop_replace(NB_STATE ".new",NB_STATE);}
static int nb_state_read(char *to,size_t cap,int *part,uint64_t *from,uint64_t *size){
 char v[40];struct stat st;
 if(!hi_read(NB_STATE,"to",to,cap)||strncmp(to,NB_DIR "/",strlen(NB_DIR)+1)||stat(to,&st)||!S_ISDIR(st.st_mode))return 0;
 if(!hi_read(NB_STATE,"part",v,sizeof(v)))return 0;
 *part=atoi(v);if(!hi_read(NB_STATE,"from",v,sizeof(v)))return 0;
 *from=strtoull(v,NULL,10);if(!hi_read(NB_STATE,"size",v,sizeof(v)))return 0;
 *size=strtoull(v,NULL,10);return *part>=0&&*from<*size&&!(*from%NB_CHUNK);}
static void nb_readme(void){
 char p[400];snprintf(p,sizeof(p),"%s/LEEME-README.txt",nb_to);FILE *f=fopen(p,"w");if(!f)return;
 fputs("ES: Copia de la memoria interna de esta consola, hecha con NUPlay. Es solo de esta consola: no la compartas.\n"
  "Para comprobarla en un Mac, en esta carpeta:  shasum -a 256 -c SHA256SUMS\n"
  "Para tener UserDataRoot en un solo archivo (238 GB):  zstd -dc USERDATA.*.zst > USERDATA.bin\n"
  "NUPlay no puede devolverla a la consola.\n\n"
  "EN: A copy of this console's internal memory, made with NUPlay. It is this console's only: don't share it.\n"
  "To check it, in this folder:  shasum -a 256 -c SHA256SUMS\n"
  "To have UserDataRoot as one file (238 GB):  zstd -dc USERDATA.*.zst > USERDATA.bin\n"
  "NUPlay can't put it back in the console.\n",f);fclose(f);}
/* the calibration's files, one by one, each read again. The number of files that failed */
static int nb_tree(const char *from,const char *under){
 char a[700],b[700];DIR *d;struct dirent *e;int bad=0;
 snprintf(a,sizeof(a),"%s/%s",from,under);snprintf(b,sizeof(b),"%s/PRODINFOF/%s",nb_to,under);mkdir(b,0777);
 if(strlen(under)>200||!(d=opendir(a)))return 1;
 while((e=readdir(d))){char rel[520],s[1300],t[1300],name[540];struct stat st;if(!strcmp(e->d_name,".")||!strcmp(e->d_name,".."))continue;
  snprintf(rel,sizeof(rel),"%s%s%s",under,under[0]?"/":"",e->d_name);snprintf(s,sizeof(s),"%s/%s",from,rel);snprintf(t,sizeof(t),"%s/PRODINFOF/%s",nb_to,rel);
  if(stat(s,&st)){bad++;continue;}
  if(S_ISDIR(st.st_mode)){bad+=nb_tree(from,rel);continue;}
  size_t n=st.st_size>=0&&(uint64_t)st.st_size<NB_CHUNK?(size_t)st.st_size:NB_CHUNK+1;int ok=0;
  if(n<=NB_CHUNK){FILE *f=fopen(s,"rb");
   if(f){ok=fread(nb_in,1,n,f)==n;fclose(f);}
   if(ok){f=fopen(t,"wb");ok=f&&fwrite(nb_in,1,n,f)==n;if(f&&fclose(f))ok=0;}
   if(ok){f=fopen(t,"rb");ok=f&&fread(nb_out,1,n+1,f)==n&&!memcmp(nb_in,nb_out,n);if(f)fclose(f);}
   if(ok){Hash h;unsigned char sum[32];start(&h);update(&h,nb_in,n);finish(&h,sum);snprintf(name,sizeof(name),"PRODINFOF/%s",rel);ok=nb_note(sum,name);}}
  if(!ok){bad++;nb_log("%s: not copied",rel);}}
 closedir(d);return bad;}

/* ---- the work, a piece at a time ---- */
static void nb_stop(int next){
 if(nb_f)fclose(nb_f);
 nb_f=NULL;
 if(nb_part_open)remove(nb_file);  /* (a part that isn't whole, or wasn't found right) */
 nb_part_open=0;nb_shut();free(nb_in);free(nb_out);nb_in=nb_out=NULL;fop_sleep(0);space_at=-99;space_read(0);nb=next;nb_pos=0;dirty=1;}
static void nb_fail(const char *why){snprintf(nb_why,sizeof(nb_why),"%s",why);nb_log("FAILED: %s (%s)",nb_why,nb_code());nb_stop(NB_FAILED);}
static void nb_card(void){  /* the card took no more: full, or something else */
 space_at=-99;space_read(0);
 if(space_total&&space_free<2ull*NB_FRAME){nb_log("the card is full at part %d",nb_part);nb_stop(NB_FULL);}else nb_fail(T("The SD card can't be written."));}
static int nb_begin_part(void){
 const char *name=nb_list[nb_at].name;
 if(nb_at<NB_SMALL)snprintf(nb_file,sizeof(nb_file),"%s/%s.bin.zst",nb_to,name);else snprintf(nb_file,sizeof(nb_file),"%s/%s.%03d.bin.zst",nb_to,name,nb_part);
 nb_wrote=nb_checked=0;nb_checking=0;start(&nb_hash);nb_f=fopen(nb_file,"wb");if(!nb_f)return 0;
 setvbuf(nb_f,NULL,_IONBF,0);nb_part_open=1;return 1;}
/* the next partition: 1, or 0 when there are no more, -1 when one that has to be there can't be read */
static int nb_next(void){
 for(;nb_at<NB_SMALL+nb_whole;nb_at++){
  if(nb_open(nb_list[nb_at].id,&nb_size)){nb_log("%s: %" PRIu64 " bytes",nb_list[nb_at].name,nb_size);nb_off=nb_from=0;nb_part=0;return 1;}
  nb_log("%s: can't be opened (%s)",nb_list[nb_at].name,nb_code());
  if(nb_list[nb_at].must)return -1;
  nb_missed++;}
 return 0;}
static void nb_finished(void){
 remove(NB_STATE);nb_log("done in %d s, %d not read",(int)(now()-nb_since),nb_missed);nb_stop(NB_DONE);}
static void nb_step(void){
 if(!nb_f){if(!nb_begin_part())nb_card();return;}
 if(!nb_checking){
  size_t n=nb_size-nb_off<NB_CHUNK?(size_t)(nb_size-nb_off):NB_CHUNK;
  if(!nb_read(nb_off,nb_in,n)){char m[200];snprintf(m,sizeof(m),T("The console's memory could not be read (%s)."),nb_code());nb_fail(m);return;}
  size_t k=nb_frame(nb_out,nb_in,n);update(&nb_hash,nb_out,k);
  if(fwrite(nb_out,1,k,nb_f)!=k){nb_card();return;}
  nb_wrote+=k;nb_written+=k;nb_off+=n;
  if(nb_off<nb_size&&nb_wrote+NB_FRAME<=NB_PART)return;
  int bad=fclose(nb_f);nb_f=NULL;if(bad){nb_card();return;}
  finish(&nb_hash,nb_sum);nb_f=fopen(nb_file,"rb");if(!nb_f){nb_card();return;}
  setvbuf(nb_f,NULL,_IONBF,0);start(&nb_hash);nb_checking=1;return;}
 size_t n=nb_wrote-nb_checked<NB_CHUNK?(size_t)(nb_wrote-nb_checked):NB_CHUNK;
 if(n&&fread(nb_out,1,n,nb_f)!=n){nb_fail(T("The SD card doesn't give back what was written to it."));return;}
 update(&nb_hash,nb_out,n);nb_checked+=n;if(nb_checked<nb_wrote)return;
 unsigned char sum[32];finish(&nb_hash,sum);
 if(memcmp(sum,nb_sum,32)){nb_fail(T("The SD card doesn't give back what was written to it."));return;}
 fclose(nb_f);nb_f=NULL;nb_part_open=0;
 if(!nb_note(sum,strrchr(nb_file,'/')+1)){nb_part_open=1;nb_card();return;}
 nb_from=nb_off;nb_part++;
 if(nb_off<nb_size){if(!nb_state())nb_card();return;}
 nb_shut();nb_at++;
 if(nb_at==NB_SMALL){  /* (the calibration's files, after the small ones) */
  const char *from=nb_files_open();int bad=1;if(from){bad=nb_tree(from,"");nb_files_shut();}else nb_log("PRODINFOF: can't be opened (%s)",nb_code());
  if(bad)nb_missed++;}
 int r=nb_next();
 if(r<0){char m[200];snprintf(m,sizeof(m),T("The console's memory could not be read (%s)."),nb_code());nb_fail(m);return;}
 if(!r){nb_finished();return;}
 if(nb_at>=NB_SMALL&&!nb_state())nb_card();}

/* ---- a copy that is there, read whole again: every file of its SHA256SUMS ---- */
static int nb_last(char *out,size_t cap){  /* the newest: they are called by their day */
 DIR *d=opendir(NB_DIR);struct dirent *e;char best[100]="";if(!d)return 0;
 while((e=readdir(d))){char p[500];struct stat st;if(e->d_name[0]=='.'||strlen(e->d_name)>=sizeof(best))continue;
  snprintf(p,sizeof(p),NB_DIR "/%s/SHA256SUMS",e->d_name);if(!stat(p,&st)&&st.st_size&&strcmp(e->d_name,best)>0)snprintf(best,sizeof(best),"%s",e->d_name);}
 closedir(d);if(!best[0])return 0;
 snprintf(out,cap,NB_DIR "/%s",best);return 1;}
static void nb_look_step(void){
 if(!nb_f){
  char line[700];if(!fgets(line,sizeof(line),nb_sums)){fclose(nb_sums);nb_sums=NULL;nb_log("checked: %d files, %d wrong, %d not there",nb_files_n,nb_files_bad,nb_files_gone);nb_stop(nb_files_bad||!nb_files_n?NB_WRONG:NB_RIGHT);return;}
  line[strcspn(line,"\r\n")]=0;if(strlen(line)<67)return;
  for(int i=0;i<32;i++){unsigned v=0;sscanf(line+2*i,"%2x",&v);nb_sum[i]=(unsigned char)v;}
  if(snprintf(nb_file,sizeof(nb_file),"%s/%s",nb_to,line+66)>=(int)sizeof(nb_file))return;
  nb_files_n++;struct stat st;if(stat(nb_file,&st)){nb_files_gone++;nb_log("%s: not there",line+66);return;}
  nb_f=fopen(nb_file,"rb");if(!nb_f){nb_files_bad++;return;}
  setvbuf(nb_f,NULL,_IONBF,0);start(&nb_hash);return;}
 size_t n=fread(nb_in,1,NB_CHUNK,nb_f);update(&nb_hash,nb_in,n);nb_off+=n;if(n==NB_CHUNK)return;
 fclose(nb_f);nb_f=NULL;unsigned char sum[32];finish(&nb_hash,sum);if(memcmp(sum,nb_sum,32)){nb_files_bad++;nb_log("%s: WRONG",nb_file);}}
static uint64_t nb_weigh(void){  /* the bytes of its files */
 char line[700],p[1100];uint64_t all=0;struct stat st;while(fgets(line,sizeof(line),nb_sums)){line[strcspn(line,"\r\n")]=0;if(strlen(line)<67)continue;
  snprintf(p,sizeof(p),"%s/%s",nb_to,line+66);if(!stat(p,&st))all+=(uint64_t)st.st_size;}
 rewind(nb_sums);return all;}
static void nb_look(void){
 char p[400];nb_files_n=nb_files_bad=nb_files_gone=0;nb_off=0;if(!nb_last(nb_to,sizeof(nb_to)))return;
 snprintf(p,sizeof(p),"%s/SHA256SUMS",nb_to);nb_sums=fopen(p,"r");nb_in=malloc(NB_CHUNK);
 if(!nb_sums||!nb_in){if(nb_sums)fclose(nb_sums);nb_sums=NULL;nb_fail(T("The copy could not be read."));return;}
 nb_size=nb_weigh();nb_began=0;nb_since=nb_drawn=now();nb=NB_LOOK;fop_sleep(1);dirty=1;}

static void nb_tick(void){
 if(nb!=NB_RUN&&nb!=NB_LOOK)return;
 double t=now();while(now()-t<0.08){if(nb==NB_RUN)nb_step();else if(nb==NB_LOOK)nb_look_step();else break;}
 if(now()-nb_drawn>0.25){nb_drawn=now();dirty=1;}}

/* ---- starting it ---- */
/* about how much of UserDataRoot isn't zeros, from pieces all over it */
static uint64_t nb_used(void){
 enum {PIECES=768,PIECE=16384};uint64_t size=0;unsigned char *b=malloc(PIECE);int full=0,read=0;
 if(b&&nb_open(20,&size)){nb_total=size;
  for(int i=0;i<PIECES;i++){uint64_t at=(size/PIECES*(uint64_t)i)&~(uint64_t)(PIECE-1);if(at+PIECE>size||!nb_read(at,b,PIECE))continue;read++;if(b[0]||memcmp(b,b+1,PIECE-1))full++;}
  nb_shut();}
 free(b);return read?(uint64_t)((double)size*full/read):size;}
static void nb_open_ui(void){
 char to[300];int part;uint64_t from=0,size=0;mkdir(NB_DIR,0777);nb_why[0]=0;nb_total=0;nb_missed=0;
 nb_resume=nb_state_read(to,sizeof(to),&part,&from,&size);nb_from=nb_resume?from:0;
 nb_guess=nb_used();
 if(!nb_total){snprintf(nb_why,sizeof(nb_why),T("The console's memory could not be read (%s)."),nb_code());nb=NB_FAILED;dirty=1;return;}
 if(nb_resume&&size!=nb_total)nb_resume=0,nb_from=0;
 {char l[300];nb_there=nb_last(l,sizeof(l));}
 space_read(0);nb_pos=nb_resume;nb=NB_ASK;dirty=1;}
static uint64_t nb_need(void){return (uint64_t)((double)nb_guess*(1-(double)nb_from/(double)nb_total))+(100u<<20);}
static void nb_start(int whole){
 nb_whole=whole;nb_missed=0;nb_written=0;nb_in=malloc(NB_CHUNK);nb_out=malloc(NB_FRAME);
 if(!nb_in||!nb_out){nb_fail(T("There is not enough memory. Open NUPlay again and retry."));return;}
 nb_since=nb_drawn=now();
 if(whole&&nb_resume){
  uint64_t size;if(!nb_state_read(nb_to,sizeof(nb_to),&nb_part,&nb_from,&size)||!nb_open(20,&nb_size)||nb_size!=size){nb_fail(T("The unfinished copy could not be read."));return;}
  nb_at=NB_SMALL;nb_off=nb_from;nb_log("going on from part %d, %" PRIu64,nb_part,nb_from);
 }else{
  time_t t=time(NULL);struct tm *l=localtime(&t);struct stat st;char day[24]="copy";if(l)strftime(day,sizeof(day),"%Y-%m-%d",l);
  snprintf(nb_to,sizeof(nb_to),NB_DIR "/%s",day);for(int i=2;!stat(nb_to,&st)&&i<100;i++)snprintf(nb_to,sizeof(nb_to),NB_DIR "/%s-%d",day,i);
  if(mkdir(nb_to,0777)){nb_fail(T("The SD card can't be written."));return;}
  nb_log("[%lld] NUPlay, a copy of the NAND (%s) in %s",(long long)t,whole?"whole":"essential",nb_to);nb_readme();
  nb_at=0;int r=nb_next();if(r<=0){char m[200];snprintf(m,sizeof(m),T("The console's memory could not be read (%s)."),nb_code());nb_fail(m);return;}}
 nb_began=nb_at==NB_SMALL?nb_off:0;nb=NB_RUN;fop_sleep(1);dirty=1;}

/* ---- how it looks ---- */
static void nb_option(int i,int y,const char *name,const char *size,const char *note){
 int on=nb_pos==i;if(on)box(BOX_FILL,405,y-18,470,56,12,0,C(38,58,82),255);
 box(on?BOX_FILL:BOX_LINE,417,y-6,12,12,6,on?0:1.5f,on?ACCENT:MUTED,255);
 text(443,y,250,name,on?F_BOLD:F_BODY,WHITE);text_right(865,y,170,size,F_BOLD,on?ACCENT:MUTED);text(443,y+23,420,note,F_TEXT,MUTED);}
static void nb_draw(void){
 char v[300],a[40],b[40];ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);pop_panel(380,186,520,346);
 if(nb==NB_ASK){
  text(409,218,464,T("Copy of the NAND"),F_HEAD,WHITE);
  nb_option(0,258,T("Essential part"),T("Under 100 MB"),T("Startup and calibration. A moment."));
  fmt_space(a,sizeof(a),nb_need());snprintf(v,sizeof(v),T("About %s"),a);
  if(nb_resume){char c[100];snprintf(c,sizeof(c),T("It was left at %d %%"),(int)(nb_from*100/nb_total));nb_option(1,316,T("Go on with the copy"),v,c);}
  else nb_option(1,316,T("Whole copy"),v,T("All of it. It can take hours."));
  if(nb_there)nb_option(2,374,T("Check the last copy"),"",T("Every file is read again and compared."));
  fmt_space(b,sizeof(b),space_free);int fits=!space_total||nb_need()<=space_free;
  if(nb_pos==1&&!fits)text(409,430,464,T("It doesn't fit at once: it can be done in several goes."),F_SMALL,RED);
  else{snprintf(v,sizeof(v),T("Free on the card: %s"),b);text(409,430,464,v,F_SMALL,MUTED);}
  pop_button(409,T("Cancel"),0,ACCENT);pop_button(647,T("Start"),1,ACCENT);return;}
 if(nb==NB_LOOK){double part=nb_size?(double)nb_off/(double)nb_size:0;
  text(409,232,464,T("Checking the copy"),F_HEAD,WHITE);text(409,272,464,nb_f?strrchr(nb_file,'/')+1:"",F_TEXT,MUTED);
  draw_bar(409,304,462,10,part>1?1:part,ACCENT);snprintf(v,sizeof(v),"%d %%",(int)(part*100));text(409,342,100,v,F_BOLD,WHITE);
  fmt_space(a,sizeof(a),nb_off);fmt_space(b,sizeof(b),nb_size);snprintf(v,sizeof(v),T("%s of %s"),a,b);text_right(871,342,340,v,F_BODY,MUTED);
  text(409,404,464,T("Don't take out the card."),F_BOLD,ACCENT);pop_button(528,T("Cancel"),1,ACCENT);return;}
 if(nb==NB_RIGHT||nb==NB_WRONG){
  text(409,232,464,nb==NB_RIGHT?T("The copy is right"):T("The copy isn't right"),F_HEAD,nb==NB_RIGHT?GREEN:RED);
  snprintf(v,sizeof(v),T("%d files read, %d with errors."),nb_files_n-nb_files_gone,nb_files_bad);int y=hi_text(276,v,F_BODY,WHITE,1);
  if(nb_files_gone){snprintf(v,sizeof(v),T("%d are no longer on the card: check them on the computer."),nb_files_gone);y=hi_text(y+8,v,F_TEXT,MUTED,2);}
  if(nb==NB_WRONG)hi_text(y+8,T("The wrong ones are in /NAND/log.txt. Make the copy again, on another card if you can."),F_TEXT,MUTED,3);
  pop_button(528,T("Close"),1,ACCENT);return;}
 if(nb==NB_RUN){
  int big=nb_at>=NB_SMALL;double part=nb_size?(double)nb_off/(double)nb_size:0;
  text(409,232,464,big?T("Copying the whole NAND"):T("Copying the essential part"),F_HEAD,WHITE);
  if(nb_checking)snprintf(v,sizeof(v),"%s",T("Checking what was written..."));
  else if(big)snprintf(v,sizeof(v),T("Part %d"),nb_part+1);else snprintf(v,sizeof(v),"%s",nb_list[nb_at].name);
  text(409,272,464,v,F_TEXT,nb_checking?ACCENT:MUTED);
  draw_bar(409,304,462,10,part>1?1:part,ACCENT);
  snprintf(v,sizeof(v),"%d %%",(int)(part*100));text(409,342,100,v,F_BOLD,WHITE);
  fmt_space(a,sizeof(a),nb_off);fmt_space(b,sizeof(b),nb_size);snprintf(v,sizeof(v),T("%s of %s"),a,b);text_right(871,342,340,v,F_BODY,MUTED);
  double secs=now()-nb_since;
  if(big&&secs>60&&nb_off>nb_began){double left=(double)(nb_size-nb_off)*secs/(double)(nb_off-nb_began);int m=(int)(left/60+.5);
   if(m>=90)snprintf(v,sizeof(v),T("%d h %02d min left"),m/60,m%60);else snprintf(v,sizeof(v),T("%d min left"),m<1?1:m);
   text_right(871,374,300,v,F_TEXT,MUTED);}
  if(nb_written){fmt_space(a,sizeof(a),nb_written);snprintf(v,sizeof(v),T("%s written"),a);text(409,374,250,v,F_TEXT,MUTED);}
  text(409,414,464,T("Keep it plugged in and don't take out the card."),F_BOLD,ACCENT);
  if(big)text(409,438,464,T("If you stop, you can go on another day."),F_SMALL,MUTED);
  pop_button(528,big?T("Stop"):T("Cancel"),1,ACCENT);return;}
 if(nb==NB_DONE){
  text(409,232,464,T("The copy is made"),F_HEAD,WHITE);int y=hi_text(272,nb_whole?T("The whole NAND is on the card, read again and checked."):T("The essential part is on the card, read again and checked."),F_TEXT,MUTED,2);
  text(409,y+12,464,strncmp(nb_to,SD_PREFIX,strlen(SD_PREFIX))?nb_to:nb_to+strlen(SD_PREFIX),F_BOLD,WHITE);
  y=hi_text(y+50,T("Take it to a computer and don't share it: it is this console's only."),F_TEXT,MUTED,2);
  if(nb_missed)hi_text(y+6,T("Some calibration data could not be read: see log.txt."),F_TEXT,RED,2);
  pop_button(528,T("Close"),1,ACCENT);return;}
 if(nb==NB_FULL||nb==NB_PAUSED){int kept=nb_whole&&nb_at>=NB_SMALL;
  text(409,232,464,nb==NB_FULL?T("The SD card is full"):T("Copy stopped"),F_HEAD,WHITE);
  if(kept){int y=hi_text(276,T("The parts that are done are right and stay on the card."),F_TEXT,MUTED,2);
   hi_text(y+10,T("To make room, you can take them to the computer. Then open this again and choose to go on."),F_TEXT,MUTED,4);}
  else hi_text(276,T("Free some space and start again."),F_TEXT,MUTED,2);
  pop_button(528,T("Understood"),1,ACCENT);return;}
 text(409,232,464,T("The copy could not be made"),F_HEAD,WHITE);hi_text(276,nb_why,F_TEXT,MUTED,4);
 text(409,400,464,"/NAND/log.txt",F_BOLD,WHITE);pop_button(528,T("Close"),1,ACCENT);}
static void nb_keys(uint64_t k,int dy){
 if(nb==NB_RUN){if(k&(HidNpadButton_B|HidNpadButton_A)){int big=nb_at>=NB_SMALL;nb_log("stopped by the player");nb_stop(big?NB_PAUSED:NB_OFF);}return;}
 if(nb==NB_LOOK){if(k&(HidNpadButton_B|HidNpadButton_A)){if(nb_sums)fclose(nb_sums);nb_sums=NULL;nb_stop(NB_OFF);}return;}
 if(nb==NB_ASK){
  if(dy){nb_pos=clampi(nb_pos+dy,0,1+nb_there);dirty=1;}
  if(k&HidNpadButton_B){nb=NB_OFF;dirty=1;}
  else if((k&HidNpadButton_A)&&nb_pos==2)nb_look();
  else if(k&HidNpadButton_A)nb_start(nb_pos);
  return;}
 if(k&(HidNpadButton_A|HidNpadButton_B)){nb=NB_OFF;dirty=1;}}
static __attribute__((unused)) uint64_t nb_touch(int x,int y){
 uint64_t b=bar_hit(x,y);if(b)return b;
 dirty=1;if(x<380||x>=900||y<186||y>=532)return nb==NB_RUN||nb==NB_LOOK?0:HidNpadButton_B;
 if(nb==NB_ASK){
  if(y>=240&&y<298)nb_pos=0;else if(y>=298&&y<356)nb_pos=1;else if(y>=356&&y<414&&nb_there)nb_pos=2;
  else if(y>=POP_BUTTON_Y-6&&y<POP_BUTTON_Y+54){if(x>=409&&x<633)return HidNpadButton_B;if(x>=647&&x<871)return HidNpadButton_A;}
  return 0;}
 return y>=POP_BUTTON_Y-6&&y<POP_BUTTON_Y+54&&x>=528&&x<752?HidNpadButton_A:0;}
