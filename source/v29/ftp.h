/* NUPlay (amariscalc) - a small FTP server: the SD card, from a computer on the same network.
 *
 * Anyone may sign in, and nothing is encrypted: it is on only from the moment its button is pressed until it is stopped. Passive
 * connections only (PASV and EPSV). Clients see the card except reserved cloud app directories, and can send, fetch, rename and remove files and
 * make folders; nothing above `root` can be named (ftp_resolve).
 * A .nup is written as "<name>.part" and given its name when it has all its bytes and its header says the same size (a NUP the
 * Games list reads), so a transfer that breaks never shows up as a game. A broken one can be resumed: the client sees the part under
 * the game's name, with the size it has (REST, then STOR). Any other file is written in place.
 * The calls are the C library's sockets, so the same code runs on a computer (tests/test_ftp.py) and on the console (whose sockets
 * are opened by the caller). Nothing waits: ftp_poll does what can be done in the time it is given, and the screen is drawn between.
 * Up to FTP_CONNS connections at once: clients such as FileZilla browse on one and send on another (and send two files at a time).
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <stdarg.h>
#include <strings.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#ifndef FTP_PORT
#define FTP_PORT 5000
#endif
#ifndef FTP_USUAL_PORT
#define FTP_SHELL_PORT 1337 /* ounceshell's, which people already have saved in their client */
#define FTP_USUAL_PORT 21   /* the one FTP clients assume when no port is given */
#endif
#define FTP_BUF (4u << 20)
#define FTP_CONNS 4
#define FTP_SEND (1u << 20)   /* a file being fetched is read in pieces of this */
#define FTP_VPATH 700         /* a path on the card, as the client names it (the console takes 768) */
#define FTP_FULL (FTP_VPATH+320)
#define FTP_GAMES "/switch/GAMES/"
typedef struct {     /* one connection of a client's */
 int cfd,pfd,dfd;
 char in[1200];size_t inlen;
 char cwd[FTP_VPATH],from[FTP_VPATH];   /* the folder it is in; RNFR's file, until RNTO */
 int want;            /* a command waiting for its data connection: 1 a list, 3 STOR, 4 RETR */
 int busy;            /* the data connection is open for it */
 FILE *f;char path[FTP_VPATH],name[256];uint64_t done,rest;   /* the file being received or sent; name: its last part */
double t0,last_t;uint64_t last_done;double speed;
 char *list;size_t listlen,listat;     /* what is being sent: the list, or a piece of the file */
} FtpConn;
typedef struct {
 int lfd,on;
 char root[300];
 unsigned char *buf;
 FtpConn c[FTP_CONNS];
 /* what the screen shows: cfd >= 0 while a computer is connected (clients: how many connections); busy, want (3 or 4), name, done
  * and speed: a file being received or sent (the first, when there are two; more says how many others) */
 int cfd,clients,busy,want,more;char name[256];uint64_t done;double speed;
 char status[200];char log[6][200];int nlog;uint32_t ip;int port;
 char refused[256];uint64_t refused_size,refused_left;   /* the last file, when the card has no room for it: its bytes (0: not known) and the free ones */
 int received,changed;   /* games received; anything written, renamed or removed on the card */
} Ftp;
static double ftp_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static void ftp_note(Ftp *s,const char *fmt,...){char line[200];va_list ap;va_start(ap,fmt);vsnprintf(line,sizeof(line),fmt,ap);va_end(ap);
 if(s->nlog==6){memmove(s->log,s->log+1,sizeof(s->log[0])*5);s->nlog=5;}snprintf(s->log[s->nlog++],sizeof(s->log[0]),"%s",line);}
static int ftp_nonblock(int fd,int on){int fl=fcntl(fd,F_GETFL,0);if(fl<0)return -1;return fcntl(fd,F_SETFL,on?fl|O_NONBLOCK:fl&~O_NONBLOCK);}
static void ftp_close(int *fd){if(*fd>=0){close(*fd);*fd=-1;}}
static void ftp_reply(FtpConn *c,const char *fmt,...){
 char line[512];va_list ap;va_start(ap,fmt);int n=vsnprintf(line,sizeof(line)-2,fmt,ap);va_end(ap);if(n<0)return;if(n>(int)sizeof(line)-3)n=sizeof(line)-3;
 line[n++]='\r';line[n++]='\n';
 for(int at=0,tries=0;at<n&&c->cfd>=0&&tries<2000;){ssize_t k=send(c->cfd,line+at,(size_t)(n-at),MSG_NOSIGNAL);
  if(k>0)at+=(int)k;else if(k<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){tries++;struct timespec w={0,1000000};nanosleep(&w,NULL);}else{ftp_close(&c->cfd);break;}}
}
/* Third-party cloud clients cache account tokens on the SD card. Do not expose their
 * documented app directories through this unauthenticated, plaintext FTP server.
 * Reject alternate FAT short names at the switch directory boundary as well. */
static int ftp_cloud_private(const char *path){
 static const char *const dirs[]={"/switch/green-nx","/switch/green-nx_switch-2","/switch/SwitchNOW","/switch/Switch2NOW","/switch/OpenNOWSwitch","/switch/akira","/switch/akira-ounce","/switch/moonlight-nx2","/switch/super-moonlight-nx2","/switch/con-nx2","/switch/NUPlay/cloud"};
 for(unsigned i=0;i<sizeof(dirs)/sizeof(*dirs);i++){size_t n=strlen(dirs[i]);if(!strncasecmp(path,dirs[i],n)&&(!path[n]||path[n]=='/'))return 1;}
 if(!strncasecmp(path,"/switch/",8)){
  const char *p=path+8,*q=strchr(p,'/');size_t n=q?(size_t)(q-p):strlen(p);
  if(memchr(p,'~',n))return 1;
  if(!strncasecmp(path,"/switch/NUPlay/",15)){
   p=path+15;q=strchr(p,'/');n=q?(size_t)(q-p):strlen(p);if(memchr(p,'~',n))return 1;
  }
 }
 return 0;
}
static int ftp_cloud_parent(const char *path){return !strcasecmp(path,"/switch")||!strcasecmp(path,"/switch/NUPlay");}
/* A path the client gave, from its folder or from the top, as "/a/b" ("/" is the card). 0 when it can't be a path here. */
static int ftp_resolve(const FtpConn *c,const char *arg,char *out){
 char in[FTP_VPATH*2];size_t n=0;
 if((size_t)snprintf(in,sizeof(in),"%s/%s",*arg=='/'?"":c->cwd,arg)>=sizeof(in))return 0;
 for(const char *p=in;*p;){while(*p=='/')p++;const char *e=p;while(*e&&*e!='/'){if((unsigned char)*e<32||*e=='\\'||*e==':')return 0;e++;}
  size_t l=(size_t)(e-p);
  if(!l||(l==1&&p[0]=='.'))l=0;
  else if(l==2&&p[0]=='.'&&p[1]=='.'){while(n&&out[--n]!='/'){}l=0;}
  if(l){if(l>250||n+l+2>FTP_VPATH||p[l-1]=='.'||p[l-1]==' ')return 0;out[n++]='/';memcpy(out+n,p,l);n+=l;}
  p=e;}
 if(!n)out[n++]='/';
 out[n]=0;return !ftp_cloud_private(out);
}
static const char *ftp_base(const char *path){const char *b=strrchr(path,'/');return b?b+1:path;}
static int ftp_nup(const char *path){size_t n=strlen(ftp_base(path));return n>4&&!strcasecmp(path+strlen(path)-4,".nup");}
static void ftp_path(const Ftp *s,char *out,size_t cap,const char *path,int part){snprintf(out,cap,"%s%s%s",s->root,path,part?".part":"");}
static int ftp_is_dir(const Ftp *s,const char *path){char p[FTP_FULL];struct stat st;if(!strcmp(path,"/"))return 1;ftp_path(s,p,sizeof(p),path,0);return !stat(p,&st)&&S_ISDIR(st.st_mode);}
static int64_t ftp_size(const char *p){struct stat st;return stat(p,&st)||!S_ISREG(st.st_mode)?-1:(int64_t)st.st_size;}
static uint64_t ftp_left(const Ftp *s){char p[FTP_FULL];struct statvfs v;ftp_path(s,p,sizeof(p),"/",0);return statvfs(p,&v)?UINT64_MAX:(uint64_t)v.f_bavail*v.f_frsize;}
static void ftp_no_room(Ftp *s,const char *name,uint64_t size,uint64_t left){snprintf(s->refused,sizeof(s->refused),"%s",name);s->refused_size=size;s->refused_left=left;ftp_note(s,T("%s: does not fit on the card"),name);}
static void ftp_end_data(FtpConn *c){ftp_close(&c->dfd);ftp_close(&c->pfd);c->busy=0;c->want=0;free(c->list);c->list=NULL;}
/* another connection is writing or sending that file now */
static int ftp_taken(const Ftp *s,const FtpConn *c,const char *path){for(int i=0;i<FTP_CONNS;i++)if(&s->c[i]!=c&&s->c[i].f&&!strcasecmp(s->c[i].path,path))return 1;return 0;}
/* One line of a list. how: 'L' as ls -l writes it, 'N' the name alone, 'M' the facts of MLSD. */
static int ftp_line(char *o,size_t cap,int how,const char *name,const struct stat *st){
 int dir=S_ISDIR(st->st_mode);long long sz=dir?0:(long long)st->st_size;char when[40];time_t at=st->st_mtime,today=time(NULL);struct tm t;
 if(how=='N')return snprintf(o,cap,"%s\r\n",name);
 if(!gmtime_r(&at,&t)){at=0;gmtime_r(&at,&t);}
 if(how=='M'){strftime(when,sizeof(when),"%Y%m%d%H%M%S",&t);
  return dir?snprintf(o,cap,"type=dir;modify=%s; %s\r\n",when,name):snprintf(o,cap,"type=file;size=%lld;modify=%s; %s\r\n",sz,when,name);}
 strftime(when,sizeof(when),at<=today&&today-at<180*86400?"%b %d %H:%M":"%b %d  %Y",&t);
 return snprintf(o,cap,"%s 1 nuplay nuplay %lld %s %s\r\n",dir?"drwxr-xr-x":"-rw-r--r--",sz,when,name);
}
/* A folder as a client sees it: everything in it, and each part of a game under the game's own name (the size it has so far). */
static int ftp_make_list(const Ftp *s,FtpConn *c,const char *path,int how){
 char dir[FTP_FULL],p[FTP_FULL+300];struct stat st;struct dirent *e;ftp_path(s,dir,sizeof(dir),path,0);size_t at=strlen(dir);if(dir[at-1]=='/')at--;
 size_t cap=8192,len=0;DIR *d=opendir(dir);char *o=d?malloc(cap):NULL;
 if(!o){if(d)closedir(d);return 0;}
 dir[at]=0;
 while((e=readdir(d))){char name[256];const char *n=e->d_name;size_t l=strlen(n);
  if(!strcmp(n,".")||!strcmp(n,"..")||l>=sizeof(name))continue;
  char virtual_path[FTP_VPATH];int vn=snprintf(virtual_path,sizeof(virtual_path),"%s%s%s",path,!strcmp(path,"/")?"":"/",n);
  if(vn<0||vn>=(int)sizeof(virtual_path)||ftp_cloud_private(virtual_path))continue;
  memcpy(name,n,l+1);
  if(l>9&&!strcasecmp(n+l-9,".nup.part")){name[l-5]=0;snprintf(p,sizeof(p),"%s/%s",dir,name);if(ftp_size(p)>=0)continue;}
  snprintf(p,sizeof(p),"%s/%s",dir,n);if(stat(p,&st))continue;
  char line[400];int k=ftp_line(line,sizeof(line),how,name,&st);if(k<=0||k>=(int)sizeof(line))continue;
  if(len+(size_t)k+1>cap){cap=(cap+(size_t)k)*2;char *q=realloc(o,cap);if(!q)break;o=q;}memcpy(o+len,line,(size_t)k);len+=(size_t)k;}
 closedir(d);
 c->list=o;c->listlen=len;c->listat=0;return 1;
}
/* All of a file's bytes are in: a game gets its name, if it is a NUP whole (the header's own size is the file's), else it stays a part. */
static void ftp_finish(Ftp *s,FtpConn *c){
 char part[FTP_FULL],full[FTP_FULL];int nup=ftp_nup(c->path);ftp_path(s,part,sizeof(part),c->path,nup);ftp_path(s,full,sizeof(full),c->path,0);
 int ok=c->f&&!fflush(c->f);if(c->f){if(fclose(c->f))ok=0;c->f=NULL;}
 int64_t sz=ftp_size(part);unsigned char h[0x80];FILE *g=ok&&nup?fopen(part,"rb"):NULL;int whole=0;
 if(g){whole=fread(h,1,sizeof(h),g)==sizeof(h)&&!memcmp(h,"NUP\x01",4)&&sz>=0&&(uint64_t)sz==((uint64_t)h[64]|(uint64_t)h[65]<<8|(uint64_t)h[66]<<16|(uint64_t)h[67]<<24|(uint64_t)h[68]<<32|(uint64_t)h[69]<<40|(uint64_t)h[70]<<48|(uint64_t)h[71]<<56);fclose(g);}
 double secs=ftp_now()-c->t0;double mb=(double)(c->done)/1e6;
 if(!ok){if(ftp_left(s)<FTP_BUF){ftp_reply(c,"552 The card is full");ftp_no_room(s,c->name,0,0);}else{ftp_reply(c,"451 Could not write to the card (full?)");ftp_note(s,T("%s: could not be written (card full?)"),c->name);}}
 else if(!nup){ftp_reply(c,"226 Received");s->changed++;
  if(sz<10000000)ftp_note(s,T("%s: received"),c->name);else ftp_note(s,T("%s: %.0f MB in %.0f s (%.1f MB/s) - ready"),c->name,(double)sz/1e6,secs,secs>0?mb/secs:0);}
 else if(!whole){ftp_reply(c,"226 Received; not a whole NUP yet: kept as %s.part (resume to finish it)",c->name);ftp_note(s,T("%s: %.0f MB in, not whole yet (kept as .part)"),c->name,(double)(sz>0?sz:0)/1e6);}
 else{remove(full);if(rename(part,full)){ftp_reply(c,"451 Received, but could not be named %s",c->name);ftp_note(s,T("%s: received, could not be renamed"),c->name);}
  else{ftp_reply(c,"226 Received: %s",c->name);s->changed++;if(!strncasecmp(c->path,FTP_GAMES,strlen(FTP_GAMES)))s->received++;ftp_note(s,T("%s: %.0f MB in %.0f s (%.1f MB/s) - ready"),c->name,(double)sz/1e6,secs,secs>0?mb/secs:0);}}
}
static void ftp_begin(FtpConn *c,const char *path,uint64_t from){snprintf(c->path,sizeof(c->path),"%s",path);snprintf(c->name,sizeof(c->name),"%s",ftp_base(path));c->done=from;c->t0=c->last_t=ftp_now();c->last_done=from;c->speed=0;}
/* A file left half way: what was received of a game can be resumed; one being sent needs nothing. */
static void ftp_leave(Ftp *s,FtpConn *c,const char *why){
 if(c->f){fclose(c->f);c->f=NULL;}
 if(c->want==3){s->changed++;ftp_note(s,ftp_nup(c->path)?T("%s: %s, kept as .part"):T("%s: %s, incomplete"),c->name,why);}
}
static void ftp_command(Ftp *s,FtpConn *c,char *line){
 char *arg=strchr(line,' ');if(arg){*arg++=0;while(*arg==' ')arg++;}else arg=line+strlen(line);
 for(char *x=line;*x;x++)if(*x>='a'&&*x<='z')*x-=32;
 char path[FTP_VPATH],p[FTP_FULL];
 if(!strcmp(line,"USER"))ftp_reply(c,"331 Any password will do");
 else if(!strcmp(line,"PASS"))ftp_reply(c,"230 Welcome to NUPlay: this is the SD card");
 else if(!strcmp(line,"SYST"))ftp_reply(c,"215 UNIX Type: L8");
 else if(!strcmp(line,"FEAT")){ftp_reply(c,"211-Features:");ftp_reply(c," SIZE");ftp_reply(c," MDTM");ftp_reply(c," MLST type*;size*;modify*;");ftp_reply(c," REST STREAM");ftp_reply(c," PASV");ftp_reply(c," EPSV");ftp_reply(c," UTF8");ftp_reply(c,"211 End");}
 else if(!strcmp(line,"OPTS"))ftp_reply(c,"200 OK");
 else if(!strcmp(line,"PWD")||!strcmp(line,"XPWD"))ftp_reply(c,"257 \"%s\" is the folder",c->cwd);
 else if(!strcmp(line,"CWD")||!strcmp(line,"XCWD")||!strcmp(line,"CDUP")){
  if(!ftp_resolve(c,line[1]=='D'?"..":arg,path)||!ftp_is_dir(s,path))ftp_reply(c,"550 No such folder");
  else{strcpy(c->cwd,path);ftp_reply(c,"250 OK");}}
 else if(!strcmp(line,"TYPE")||!strcmp(line,"MODE")||!strcmp(line,"STRU"))ftp_reply(c,"200 OK");
 else if(!strcmp(line,"NOOP"))ftp_reply(c,"200 OK");
 else if(!strcmp(line,"ALLO"))ftp_reply(c,"202 No need");
 else if(!strcmp(line,"PASV")||!strcmp(line,"EPSV")){
  ftp_end_data(c);struct sockaddr_in a;socklen_t al=sizeof(a);
  if(getsockname(c->cfd,(struct sockaddr*)&a,&al)){ftp_reply(c,"425 No address");return;}
  c->pfd=socket(AF_INET,SOCK_STREAM,0);struct sockaddr_in b=a;b.sin_port=0;
  if(c->pfd<0||bind(c->pfd,(struct sockaddr*)&b,sizeof(b))||listen(c->pfd,1)||getsockname(c->pfd,(struct sockaddr*)&b,&al)){ftp_close(&c->pfd);ftp_reply(c,"425 Can't open a data connection");return;}
  ftp_nonblock(c->pfd,1);unsigned ip=ntohl(a.sin_addr.s_addr),port=ntohs(b.sin_port);
  if(line[0]=='E')ftp_reply(c,"229 Entering Extended Passive Mode (|||%u|)",port);
  else ftp_reply(c,"227 Entering Passive Mode (%u,%u,%u,%u,%u,%u)",ip>>24,(ip>>16)&255,(ip>>8)&255,ip&255,port>>8,port&255);
 }
 else if(!strcmp(line,"PORT")||!strcmp(line,"EPRT"))ftp_reply(c,"502 Use passive mode (PASV)");
 else if(!strcmp(line,"LIST")||!strcmp(line,"NLST")||!strcmp(line,"MLSD")){if(c->pfd<0&&c->dfd<0){ftp_reply(c,"425 Use PASV first");return;}
  while(line[0]!='M'&&*arg=='-'){while(*arg&&*arg!=' ')arg++;while(*arg==' ')arg++;}   /* (ls's options: "LIST -la") */
  free(c->list);c->list=NULL;
  if(!ftp_resolve(c,arg,path)||!ftp_make_list(s,c,path,line[0])){ftp_end_data(c);ftp_reply(c,"550 No such folder");return;}
  c->want=1;ftp_reply(c,"150 Here it is");}
 else if(!strcmp(line,"MLST")||!strcmp(line,"MDTM")){struct stat st;char out[FTP_VPATH+100];
  if(!ftp_resolve(c,arg,path)||(ftp_path(s,p,sizeof(p),path,0),stat(p,&st))){ftp_reply(c,"550 No such file");return;}
  if(line[1]=='L'){ftp_line(out,sizeof(out)-1,'M',path,&st);out[strcspn(out,"\r")]=0;ftp_reply(c,"250-Here it is");ftp_reply(c," %s",out);ftp_reply(c,"250 End");}
  else{struct tm t;time_t at=st.st_mtime;if(!gmtime_r(&at,&t)){at=0;gmtime_r(&at,&t);}strftime(out,sizeof(out),"%Y%m%d%H%M%S",&t);ftp_reply(c,"213 %s",out);}}
 else if(!strcmp(line,"SIZE")){int64_t z=-1;
  if(ftp_resolve(c,arg,path)){ftp_path(s,p,sizeof(p),path,0);z=ftp_size(p);if(z<0&&ftp_nup(path)){ftp_path(s,p,sizeof(p),path,1);z=ftp_size(p);}}
  if(z<0)ftp_reply(c,"550 No such file");else ftp_reply(c,"213 %lld",(long long)z);}
 else if(!strcmp(line,"REST")){char *e;unsigned long long v=strtoull(arg,&e,10);if(*e){ftp_reply(c,"501 A number");return;}c->rest=v;ftp_reply(c,"350 From byte %llu",v);}
 else if(!strcmp(line,"DELE")){
  if(!ftp_resolve(c,arg,path)||ftp_is_dir(s,path)){ftp_reply(c,"550 No such file");return;}
  if(ftp_taken(s,c,path)){ftp_reply(c,"450 It is in use on another connection");return;}
  int gone;ftp_path(s,p,sizeof(p),path,0);gone=!remove(p);if(ftp_nup(path)){ftp_path(s,p,sizeof(p),path,1);gone|=!remove(p);}
  if(gone){ftp_reply(c,"250 Removed");s->changed++;ftp_note(s,T("%s: removed"),ftp_base(path));}else ftp_reply(c,"550 It could not be removed");}
 else if(!strcmp(line,"MKD")||!strcmp(line,"XMKD")||!strcmp(line,"RMD")||!strcmp(line,"XRMD")){int make=strchr(line,'M')[1]=='K';
  if(!ftp_resolve(c,arg,path)||!strcmp(path,"/")){ftp_reply(c,"550 Not a folder's name");return;}
  ftp_path(s,p,sizeof(p),path,0);
  if(make?mkdir(p,0777):rmdir(p)){ftp_reply(c,make?"550 It could not be made (is it there already?)":"550 It could not be removed (is it empty?)");return;}
  s->changed++;if(make)ftp_reply(c,"257 \"%s\" made",path);else ftp_reply(c,"250 Removed");}
 else if(!strcmp(line,"RNFR")){struct stat st;c->from[0]=0;int ok=ftp_resolve(c,arg,path)&&strcmp(path,"/")&&!ftp_cloud_parent(path);
  if(ok){ftp_path(s,p,sizeof(p),path,0);ok=!stat(p,&st);if(!ok&&ftp_nup(path)){ftp_path(s,p,sizeof(p),path,1);ok=!stat(p,&st);}}
  if(!ok){ftp_reply(c,"550 No such file");return;}
  if(ftp_taken(s,c,path)){ftp_reply(c,"450 It is in use on another connection");return;}
  strcpy(c->from,path);ftp_reply(c,"350 And its new name?");}
 else if(!strcmp(line,"RNTO")){char to[FTP_FULL];struct stat a,b;
  if(!c->from[0]){ftp_reply(c,"503 RNFR first");return;}
  if(!ftp_resolve(c,arg,path)||!strcmp(path,"/")||ftp_cloud_parent(path)){ftp_reply(c,"553 Not a name");return;}
  /* (a game that is not whole yet is on the card as its part, and stays one) */
  ftp_path(s,p,sizeof(p),c->from,0);int part=stat(p,&a)!=0;if(part)ftp_path(s,p,sizeof(p),c->from,1);
  ftp_path(s,to,sizeof(to),path,part&&ftp_nup(path));
  /* (the same name in other letters is the same file) */
  if(!stat(to,&b)&&strcasecmp(c->from,path)){ftp_reply(c,"553 That name is taken");return;}
  c->from[0]=0;
  if(rename(p,to))ftp_reply(c,"553 It could not be renamed");else{ftp_reply(c,"250 Renamed");s->changed++;}}
 else if(!strcmp(line,"RETR")){uint64_t from=c->rest;c->rest=0;
  if(c->pfd<0&&c->dfd<0){ftp_reply(c,"425 Use PASV first");return;}
  int64_t z=-1;if(ftp_resolve(c,arg,path)){ftp_path(s,p,sizeof(p),path,0);z=ftp_size(p);}
  if(z<0){ftp_reply(c,"550 No such file");return;}
  if(from>(uint64_t)z){ftp_reply(c,"554 It has %lld bytes",(long long)z);return;}
  free(c->list);c->list=malloc(FTP_SEND);c->listlen=c->listat=0;c->f=c->list?fopen(p,"rb"):NULL;
  if(c->f&&from&&fseeko(c->f,(off_t)from,SEEK_SET)){fclose(c->f);c->f=NULL;}
  if(!c->f){ftp_reply(c,"550 It could not be read");return;}
  setvbuf(c->f,NULL,_IONBF,0);ftp_begin(c,path,from);c->want=4;ftp_reply(c,"150 Here it is (%lld bytes)",(long long)z);}
 else if(!strcmp(line,"STOR")||!strcmp(line,"APPE")){
  if(c->pfd<0&&c->dfd<0){ftp_reply(c,"425 Use PASV first");return;}
  if(!ftp_resolve(c,arg,path)||ftp_is_dir(s,path)){ftp_reply(c,"553 Not a file's name");c->rest=0;return;}
  const char *name=ftp_base(path);int nup=ftp_nup(path);
  if(ftp_taken(s,c,path)){ftp_reply(c,"450 %s is in use on another connection",name);c->rest=0;return;}
  char part[FTP_FULL],full[FTP_FULL];ftp_path(s,part,sizeof(part),path,nup);ftp_path(s,full,sizeof(full),path,0);
  uint64_t from=c->rest;c->rest=0;
  if(line[0]=='A'){int64_t z=ftp_size(part);from=z>0?(uint64_t)z:0;}
  if(from){int64_t z=ftp_size(part);if(nup&&z<0&&ftp_size(full)>=0){rename(full,part);z=ftp_size(part);}
   if(z<(int64_t)from){ftp_reply(c,"554 Can't resume from %llu: %lld bytes here",(unsigned long long)from,(long long)z);return;}
   c->f=fopen(part,"r+b");if(c->f&&fseeko(c->f,(off_t)from,SEEK_SET)){fclose(c->f);c->f=NULL;}}
  else c->f=fopen(part,"wb");
  if(!c->f){ftp_reply(c,"553 Can't write %s",name);return;}
  setvbuf(c->f,NULL,_IOFBF,1u<<20);ftp_begin(c,path,from);
  s->refused[0]=0;c->want=3;ftp_reply(c,"150 Send %s%s",name,from?" (resumed)":"");
  if(nup)ftp_note(s,T("%s: receiving%s"),name,from?T(" (resumed)"):"");}
 else if(!strcmp(line,"ABOR")){int was=c->want;ftp_leave(s,c,T("stopped"));ftp_end_data(c);if(was>=3)ftp_reply(c,"426 Stopped");ftp_reply(c,"226 OK");}
 else if(!strcmp(line,"QUIT")){ftp_reply(c,"221 Bye");ftp_close(&c->cfd);}
 else ftp_reply(c,"502 Not here");
}
static void ftp_conn_reset(FtpConn *c){memset(c,0,sizeof(*c));c->cfd=c->pfd=c->dfd=-1;strcpy(c->cwd,"/");}
static void ftp_conn_gone(Ftp *s,FtpConn *c,const char *why){
 ftp_leave(s,c,why);
 ftp_end_data(c);ftp_close(&c->cfd);ftp_conn_reset(c);
}
static __attribute__((unused)) int ftp_start(Ftp *s,const char *root,int port){
 memset(s,0,sizeof(*s));s->lfd=s->cfd=-1;for(int i=0;i<FTP_CONNS;i++)ftp_conn_reset(&s->c[i]);
 snprintf(s->root,sizeof(s->root),"%s",root);s->port=port;
 s->buf=malloc(FTP_BUF);s->lfd=socket(AF_INET,SOCK_STREAM,0);
 struct sockaddr_in a;memset(&a,0,sizeof(a));a.sin_family=AF_INET;a.sin_port=htons((uint16_t)port);a.sin_addr.s_addr=htonl(INADDR_ANY);int one=1;
 if(s->lfd>=0)setsockopt(s->lfd,SOL_SOCKET,SO_REUSEADDR,&one,sizeof(one));
 if(!s->buf||s->lfd<0||bind(s->lfd,(struct sockaddr*)&a,sizeof(a))||listen(s->lfd,FTP_CONNS)){
  snprintf(s->status,sizeof(s->status),T("The port %d could not be opened (%s)"),port,strerror(errno));ftp_close(&s->lfd);free(s->buf);s->buf=NULL;return 0;}
 ftp_nonblock(s->lfd,1);s->on=1;snprintf(s->status,sizeof(s->status),"Waiting for a computer");return 1;
}
static __attribute__((unused)) void ftp_stop(Ftp *s){for(int i=0;i<FTP_CONNS;i++)if(s->c[i].cfd>=0)ftp_conn_gone(s,&s->c[i],T("NUPlay's server stopped"));ftp_close(&s->lfd);free(s->buf);s->buf=NULL;s->on=0;s->cfd=-1;s->clients=0;}
/* One connection's turn: its data connection, its data, then one command if a whole line is in. 1 when it is receiving or sending a file. */
static int ftp_conn_step(Ftp *s,FtpConn *c,double until){
 if(c->dfd<0&&c->pfd>=0&&c->want){int d=accept(c->pfd,NULL,NULL);if(d>=0){c->dfd=d;ftp_close(&c->pfd);int sz=1<<20;setsockopt(d,SOL_SOCKET,SO_RCVBUF,&sz,sizeof(sz));ftp_nonblock(d,1);c->busy=1;}}
 if(c->busy&&c->want==1){
  while(c->listat<c->listlen){ssize_t k=send(c->dfd,c->list+c->listat,c->listlen-c->listat,MSG_NOSIGNAL);if(k>0)c->listat+=(size_t)k;else if(k<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;else{c->listat=c->listlen;break;}}
  if(c->listat>=c->listlen){ftp_end_data(c);ftp_reply(c,"226 Done");}
 }
 else if(c->busy&&c->want==3){
  for(;;){ssize_t k=recv(c->dfd,s->buf,FTP_BUF,0);
   /* a game's own header says its size: one that does not fit is refused at once, before it fills the card */
   if(k>=72&&!c->done&&ftp_nup(c->path)&&!memcmp(s->buf,"NUP\x01",4)){uint64_t size=0,left=ftp_left(s);for(int i=7;i>=0;i--)size=size<<8|s->buf[64+i];
    if(size>left){char part[FTP_FULL];if(c->f){fclose(c->f);c->f=NULL;}ftp_path(s,part,sizeof(part),c->path,1);remove(part);ftp_no_room(s,c->name,size,left);ftp_end_data(c);ftp_reply(c,"552 It does not fit on the card");break;}}
   if(k>0){if(c->f&&fwrite(s->buf,1,(size_t)k,c->f)!=(size_t)k){fclose(c->f);c->f=NULL;}c->done+=(uint64_t)k;if(ftp_now()>=until)break;continue;}
   if(k==0){ftp_end_data(c);ftp_finish(s,c);break;}
   if(errno==EAGAIN||errno==EWOULDBLOCK)break;
   ftp_leave(s,c,T("connection lost"));ftp_end_data(c);ftp_reply(c,"426 The connection was lost");break;}
 }
 else if(c->busy&&c->want==4){
  for(;;){
   if(c->listat>=c->listlen){c->listat=0;c->listlen=fread(c->list,1,FTP_SEND,c->f);
    if(!c->listlen){int bad=ferror(c->f);ftp_leave(s,c,"");ftp_end_data(c);ftp_reply(c,bad?"451 It could not be read":"226 Sent");break;}}
   ssize_t k=send(c->dfd,c->list+c->listat,c->listlen-c->listat,MSG_NOSIGNAL);
   if(k>0){c->listat+=(size_t)k;c->done+=(uint64_t)k;if(ftp_now()>=until)break;continue;}
   if(k<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;
   ftp_leave(s,c,"");ftp_end_data(c);ftp_reply(c,"426 The connection was lost");break;}
 }
 if(c->busy&&c->want>=3){double t=ftp_now();if(t-c->last_t>=1){c->speed=(double)(c->done-c->last_done)/(t-c->last_t);c->last_t=t;c->last_done=c->done;}}
 /* a command, when there is a whole line */
 if(c->cfd>=0&&c->inlen<sizeof(c->in)-1){ssize_t k=recv(c->cfd,c->in+c->inlen,sizeof(c->in)-1-c->inlen,0);
  if(k>0)c->inlen+=(size_t)k;else if(k==0||(errno!=EAGAIN&&errno!=EWOULDBLOCK)){ftp_conn_gone(s,c,T("computer gone"));return 0;}}
 char *nl=memchr(c->in,'\n',c->inlen);
 if(nl){*nl=0;if(nl>c->in&&nl[-1]=='\r')nl[-1]=0;char line[sizeof(c->in)];snprintf(line,sizeof(line),"%s",c->in);size_t rest=c->inlen-(size_t)(nl+1-c->in);memmove(c->in,nl+1,rest);c->inlen=rest;
  /* (a data transfer under way takes ABOR and status only) */
  if(c->busy&&c->want>=3&&strncasecmp(line,"ABOR",4)&&strncasecmp(line,"NOOP",4))ftp_reply(c,"503 A transfer is under way");
  else ftp_command(s,c,line);}
 else if(c->inlen>=sizeof(c->in)-1)c->inlen=0;
 if(c->cfd<0){ftp_conn_gone(s,c,T("computer gone"));return 0;}
 return c->busy&&c->want>=3;
}
/* What can be done in `budget` seconds: new connections, their commands, their data. */
static __attribute__((unused)) void ftp_poll(Ftp *s,double budget){
 if(!s->on)return;
 double until=ftp_now()+budget;
 for(;;){int a=accept(s->lfd,NULL,NULL);if(a<0)break;
  FtpConn *c=NULL;for(int i=0;i<FTP_CONNS&&!c;i++)if(s->c[i].cfd<0)c=&s->c[i];
  if(!c){const char *busy="421 Too many connections; try again later\r\n";ssize_t k=send(a,busy,strlen(busy),0);(void)k;close(a);continue;}
  ftp_conn_reset(c);c->cfd=a;ftp_nonblock(a,1);ftp_reply(c,"220 NUPlay");}
 for(;;){
  int receiving=0;
  for(int i=0;i<FTP_CONNS;i++)if(s->c[i].cfd>=0)receiving|=ftp_conn_step(s,&s->c[i],until);
  if(!receiving){struct timespec w={0,2000000};nanosleep(&w,NULL);break;}
  if(ftp_now()>=until)break;
 }
 /* what the screen shows */
 s->clients=0;s->busy=0;s->want=0;s->more=0;
 for(int i=0;i<FTP_CONNS;i++){FtpConn *c=&s->c[i];if(c->cfd<0)continue;s->clients++;
  if(c->busy&&c->want>=3){if(!s->busy){s->busy=1;s->want=c->want;snprintf(s->name,sizeof(s->name),"%s",c->name);s->done=c->done;s->speed=c->speed;}else{s->more++;s->speed+=c->speed;}}}
 s->cfd=s->clients?1:-1;
 snprintf(s->status,sizeof(s->status),"%s",s->clients?"A computer is connected":"Waiting for a computer");
}
