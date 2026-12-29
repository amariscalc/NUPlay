/* NX2 NUP Explorer v0.29 - NX2 Relink port registry (pure logic, host-testable).
 *
 * A "port" is what NX2 Relink (Olmectron, MIT) builds from a NUP on a PC:
 *   /switch/nx2-relink/<name>.nro      the program (relinked game modules + NX2 Relink runtime)
 *   /nx2-relink/<name>/romfs.bin[.NN]  the game's files
 *   /nx2-relink/<name>/save/           saved data
 *   /nx2-relink/<name>/log.txt, log.prev.txt, crash.txt
 * This header only looks at those paths and never touches game bytes. Launching is done by the
 * caller through the standard hbmenu next-load API.
 */
#ifdef HOST_TEST
#define SD_PREFIX "./sdroot"
#else
#define SD_PREFIX "sdmc:"
#endif
/* opendir, for a folder that may be the card's root: "sdmc:" alone would be the folder the program runs in */
static __attribute__((unused)) DIR *dir_open(const char *path){return opendir(strcmp(path,SD_PREFIX)?path:SD_PREFIX "/");}
#define PORT_TOOL "nx2-relink"
#define PORT_NAME_CAP 48
typedef struct {
 char archive[256],slug[PORT_NAME_CAP];
 char nro[200],home[200];
 int nro_ok,romfs_ok,crash,log;
 unsigned romfs_parts;uint64_t romfs_bytes;
 time_t crash_time,log_time,nro_time;
} PortStatus;

/* Same rule as ./build-nx2-v29.sh (port_slug): file stem, lower case, [a-z0-9] runs, '-' between, max 24, as NX2 Relink's own name rule. */
static void port_slug(const char *archive,char *out,size_t cap){
 char tmp[300];size_t n=0,len=strlen(archive);int pending=0;
 if(len>=4&&!strcasecmp(archive+len-4,".nup"))len-=4;
 for(size_t i=0;i<len&&n+2<sizeof(tmp);i++){
  unsigned char c=(unsigned char)archive[i];
  if(c>='A'&&c<='Z')c=(unsigned char)(c+32);
  if((c>='a'&&c<='z')||(c>='0'&&c<='9')){if(pending&&n)tmp[n++]='-';pending=0;tmp[n++]=(char)c;}else pending=1;
 }
 if(n>24)n=24;
 while(n&&tmp[n-1]=='-')n--;
 if(!n){snprintf(out,cap,"game");return;}
 if(n>=cap)n=cap-1;
 memcpy(out,tmp,n);out[n]=0;
}
/* ports.txt: lines "archive-file.nup=port-name" written by build-nx2-v29.sh --port; overrides the slug. */
static int port_valid_name(const char *s){size_t n=strlen(s);if(!n||n>=PORT_NAME_CAP)return 0;for(size_t i=0;i<n;i++){unsigned char c=(unsigned char)s[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return 0;}return 1;}
static int port_map_lookup(const char *map_path,const char *archive,char *out,size_t cap){
 FILE *f=fopen(map_path,"r");if(!f)return 0;char line[400];int found=0;
 while(fgets(line,sizeof(line),f)){
  char *eq=strchr(line,'=');if(!eq)continue;*eq=0;char *v=eq+1;
  size_t l=strlen(v);while(l&&(v[l-1]=='\n'||v[l-1]=='\r'||v[l-1]==' '))v[--l]=0;
  if(!strcmp(line,archive)&&port_valid_name(v)){snprintf(out,cap,"%s",v);found=1;}  /* last entry wins */
 }
 fclose(f);return found;
}
static time_t port_mtime(const char *path,uint64_t *size){struct stat st;if(stat(path,&st)||!S_ISREG(st.st_mode))return -1;if(size)*size=(uint64_t)st.st_size;return st.st_mtime;}
static void port_status(const char *map_path,const char *archive,PortStatus *p){
 memset(p,0,sizeof(*p));snprintf(p->archive,sizeof(p->archive),"%s",archive);
 if(!port_map_lookup(map_path,archive,p->slug,sizeof(p->slug)))port_slug(archive,p->slug,sizeof(p->slug));
 snprintf(p->nro,sizeof(p->nro),SD_PREFIX "/switch/" PORT_TOOL "/%s.nro",p->slug);
 snprintf(p->home,sizeof(p->home),SD_PREFIX "/" PORT_TOOL "/%s",p->slug);
 p->nro_ok=hb_valid(p->nro);p->nro_time=port_mtime(p->nro,NULL);
 char path[320];uint64_t sz=0;
 snprintf(path,sizeof(path),"%s/romfs.bin",p->home);
 if(port_mtime(path,&sz)!=(time_t)-1){p->romfs_parts=1;p->romfs_bytes=sz;}
 else for(unsigned k=0;k<64;k++){snprintf(path,sizeof(path),"%s/romfs.bin.%02u",p->home,k);if(port_mtime(path,&sz)==(time_t)-1)break;p->romfs_parts++;p->romfs_bytes+=sz;}
 p->romfs_ok=p->romfs_parts&&p->romfs_bytes>=16;
 snprintf(path,sizeof(path),"%s/crash.txt",p->home);p->crash_time=port_mtime(path,NULL);p->crash=p->crash_time!=(time_t)-1;
 snprintf(path,sizeof(path),"%s/log.txt",p->home);p->log_time=port_mtime(path,NULL);p->log=p->log_time!=(time_t)-1;
}
#define PORT_VIEW_LINES 12
#define PORT_LINE 150
typedef struct {char line[PORT_VIEW_LINES][PORT_LINE];int count;uint64_t size;} PortTail;
/* Last PORT_VIEW_LINES lines (bounded read of the final 16 KiB). Control characters become spaces. */
static int port_tail(const char *path,PortTail *t){
 memset(t,0,sizeof(*t));FILE *f=fopen(path,"rb");if(!f)return 0;
 if(fseeko(f,0,SEEK_END)){fclose(f);return 0;}off_t end=ftello(f);if(end<0){fclose(f);return 0;}
 t->size=(uint64_t)end;size_t take=end>16384?16384:(size_t)end;
 char *buf=malloc(take+1);if(!buf){fclose(f);return 0;}
 if(fseeko(f,end-(off_t)take,SEEK_SET)||fread(buf,1,take,f)!=take){free(buf);fclose(f);return 0;}fclose(f);buf[take]=0;
 for(size_t i=0;i<take;i++)if((unsigned char)buf[i]<32&&buf[i]!='\n')buf[i]=' ';
 size_t starts[PORT_VIEW_LINES];unsigned ring=0,seen=0;size_t at=0;
 while(at<take){size_t e=at;while(e<take&&buf[e]!='\n')e++;if(e>at||e<take){starts[ring%PORT_VIEW_LINES]=at;ring++;seen++;}at=e+1;}
 unsigned n=seen<PORT_VIEW_LINES?seen:PORT_VIEW_LINES,first=ring-n;
 for(unsigned i=0;i<n;i++){size_t s=starts[(first+i)%PORT_VIEW_LINES],e=s;while(e<take&&buf[e]!='\n')e++;size_t l=e-s;if(l>=PORT_LINE)l=PORT_LINE-1;memcpy(t->line[i],buf+s,l);t->line[i][l]=0;}
 t->count=(int)n;free(buf);return 1;
}
/* last-port.txt: "<archive>\n<slug>\n" written right before the hand-off. */
static inline void port_note_launch(const char *record_path,const PortStatus *p){FILE *f=fopen(record_path,"w");if(!f)return;fprintf(f,"%s\n%s\n",p->archive,p->slug);fclose(f);}
static inline int port_last_launch(const char *record_path,char *archive,size_t acap,char *slug,size_t scap,time_t *when){
 uint64_t sz;time_t t=port_mtime(record_path,&sz);if(t==(time_t)-1)return 0;FILE *f=fopen(record_path,"r");if(!f)return 0;
 char a[300]="",s[100]="";if(!fgets(a,sizeof(a),f)||!fgets(s,sizeof(s),f)){fclose(f);return 0;}fclose(f);
 a[strcspn(a,"\r\n")]=0;s[strcspn(s,"\r\n")]=0;if(!port_valid_name(s))return 0;
 snprintf(archive,acap,"%s",a);snprintf(slug,scap,"%s",s);*when=t;return 1;
}
