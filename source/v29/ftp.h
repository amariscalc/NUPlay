/* NUPlay (amariscalc) - receive games: a small FTP server, open while NUPlay's Transfer screen is.
 *
 * Only what a computer's FTP client needs to send NUP files to the games folder: anyone may sign in; passive connections only
 * (PASV and EPSV); one folder, the games folder, and nothing above or below it; only .nup files are taken. A file is written as
 * "<name>.part" and given its name when it has all its bytes and its header says the same size (a NUP the Games list reads), so a
 * transfer that breaks never shows up as a game. A broken one can be resumed: the client sees the part under the game's name, with
 * the size it has (REST, then STOR). DELE removes a game; RETR isn't offered.
 * The calls are the C library's sockets, so the same code runs on a computer (test_ftp.py) and on the console (whose sockets are
 * opened by the caller). Nothing waits: ftp_poll does what can be done in the time it is given, and the screen is drawn between.
 * Up to FTP_CONNS connections at once: clients such as FileZilla browse on one and send on another (and send two files at a time).
 */
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <dirent.h>
#include <time.h>
#include <unistd.h>
#include <stdarg.h>
#include <strings.h>
#ifndef FTP_PORT
#define FTP_PORT 5000
#endif
#ifndef FTP_USUAL_PORT
#define FTP_SHELL_PORT 1337 /* ounceshell's, which people already have saved in their client */
#define FTP_USUAL_PORT 21   /* the one FTP clients assume when no port is given */
#endif
#define FTP_BUF (4u << 20)
#define FTP_CONNS 4
typedef struct {     /* one connection of a client's */
 int cfd,pfd,dfd;
 char in[1024];size_t inlen;
 int want;            /* a command waiting for its data connection: 1 LIST, 2 NLST, 3 STOR */
 int busy;            /* the data connection is open for it */
 FILE *f;char name[256];uint64_t done,rest;double t0,last_t;uint64_t last_done;double speed;
 char *list;size_t listlen,listat;
} FtpConn;
typedef struct {
 int lfd,on;
 char root[300];
 unsigned char *buf;
 FtpConn c[FTP_CONNS];
 /* what the screen shows: cfd >= 0 while a computer is connected (clients: how many connections); busy, want 3, name, done and
  * speed: a file being received (the first, when there are two; more says how many others) */
 int cfd,clients,busy,want,more;char name[256];uint64_t done;double speed;
 char status[200];char log[6][200];int nlog;uint32_t ip;int port,received;
} Ftp;
static double ftp_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static void ftp_note(Ftp *s,const char *fmt,...){char line[200];va_list ap;va_start(ap,fmt);vsnprintf(line,sizeof(line),fmt,ap);va_end(ap);
 if(s->nlog==6){memmove(s->log,s->log+1,sizeof(s->log[0])*5);s->nlog=5;}snprintf(s->log[s->nlog++],sizeof(s->log[0]),"%s",line);}
static int ftp_nonblock(int fd,int on){int fl=fcntl(fd,F_GETFL,0);if(fl<0)return -1;return fcntl(fd,F_SETFL,on?fl|O_NONBLOCK:fl&~O_NONBLOCK);}
static void ftp_close(int *fd){if(*fd>=0){close(*fd);*fd=-1;}}
static void ftp_reply(FtpConn *c,const char *fmt,...){
 char line[512];va_list ap;va_start(ap,fmt);int n=vsnprintf(line,sizeof(line)-2,fmt,ap);va_end(ap);if(n<0)return;if(n>(int)sizeof(line)-3)n=sizeof(line)-3;
 line[n++]='\r';line[n++]='\n';
 for(int at=0,tries=0;at<n&&c->cfd>=0&&tries<2000;){ssize_t k=send(c->cfd,line+at,(size_t)(n-at),0);
  if(k>0)at+=(int)k;else if(k<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){tries++;struct timespec w={0,1000000};nanosleep(&w,NULL);}else{ftp_close(&c->cfd);break;}}
}
/* A file name the client gave: its last part, a .nup, not hidden. 1, or 0 (then nothing is to be done with it). */
static int ftp_name(const char *arg,char *out,size_t cap,int need_nup){
 const char *b=strrchr(arg,'/');b=b?b+1:arg;size_t n=strlen(b);
 if(!n||n>=cap||n>200||b[0]=='.'||strchr(b,'\\'))return 0;
 for(size_t i=0;i<n;i++)if((unsigned char)b[i]<32)return 0;
 if(need_nup&&(n<5||strcasecmp(b+n-4,".nup")))return 0;
 memcpy(out,b,n+1);return 1;
}
static void ftp_path(const Ftp *s,char *out,size_t cap,const char *name,int part){snprintf(out,cap,"%s/%s%s",s->root,name,part?".part":"");}
static int64_t ftp_size(const char *p){struct stat st;return stat(p,&st)||!S_ISREG(st.st_mode)?-1:(int64_t)st.st_size;}
static void ftp_end_data(FtpConn *c){ftp_close(&c->dfd);ftp_close(&c->pfd);c->busy=0;c->want=0;free(c->list);c->list=NULL;}
/* another connection is writing that game now */
static int ftp_taken(const Ftp *s,const FtpConn *c,const char *name){for(int i=0;i<FTP_CONNS;i++)if(&s->c[i]!=c&&s->c[i].f&&!strcmp(s->c[i].name,name))return 1;return 0;}
/* The games folder as a client sees it: each game, and each part of one under the game's own name (the size it has so far). */
static void ftp_make_list(const Ftp *s,FtpConn *c,int names_only){
 size_t cap=4096,len=0;char *o=malloc(cap);DIR *d=opendir(s->root);struct dirent *e;
 if(!o){if(d)closedir(d);return;}
 while(d&&(e=readdir(d))){char name[256];const char *n=e->d_name;size_t l=strlen(n);int part=l>9&&!strcasecmp(n+l-9,".nup.part");
  if(n[0]=='.'||l>=sizeof(name))continue;
  if(!part&&(l<5||strcasecmp(n+l-4,".nup")))continue;
  memcpy(name,n,l+1);if(part){name[l-5]=0;char full[600];ftp_path(s,full,sizeof(full),name,0);if(ftp_size(full)>=0)continue;}
  char p[600];snprintf(p,sizeof(p),"%s/%s",s->root,n);int64_t sz=ftp_size(p);if(sz<0)continue;
  char line[400];int k=names_only?snprintf(line,sizeof(line),"%s\r\n",name):snprintf(line,sizeof(line),"-rw-r--r-- 1 nuplay nuplay %lld Jan 01 2026 %s\r\n",(long long)sz,name);
  if(k<=0)continue;
  if(len+(size_t)k+1>cap){cap=(cap+(size_t)k)*2;char *q=realloc(o,cap);if(!q)break;o=q;}memcpy(o+len,line,(size_t)k);len+=(size_t)k;}
 if(d)closedir(d);
 c->list=o;c->listlen=len;c->listat=0;
}
/* All of a file's bytes are in: its name, if it is a NUP whole (the header's own size is the file's), else it stays a part. */
static void ftp_finish(Ftp *s,FtpConn *c){
 char part[600],full[600];ftp_path(s,part,sizeof(part),c->name,1);ftp_path(s,full,sizeof(full),c->name,0);
 int ok=c->f&&!fflush(c->f);if(c->f){if(fclose(c->f))ok=0;c->f=NULL;}
 int64_t sz=ftp_size(part);unsigned char h[0x80];FILE *g=ok?fopen(part,"rb"):NULL;int whole=0;
 if(g){whole=fread(h,1,sizeof(h),g)==sizeof(h)&&!memcmp(h,"NUP\x01",4)&&sz>=0&&(uint64_t)sz==((uint64_t)h[64]|(uint64_t)h[65]<<8|(uint64_t)h[66]<<16|(uint64_t)h[67]<<24|(uint64_t)h[68]<<32|(uint64_t)h[69]<<40|(uint64_t)h[70]<<48|(uint64_t)h[71]<<56);fclose(g);}
 double secs=ftp_now()-c->t0;double mb=(double)(c->done)/1e6;
 if(!ok){ftp_reply(c,"451 Could not write to the card (full?)");ftp_note(s,T("%s: could not be written (card full?)"),c->name);}
 else if(!whole){ftp_reply(c,"226 Received; not a whole NUP yet: kept as %s.part (resume to finish it)",c->name);ftp_note(s,T("%s: %.0f MB in, not whole yet (kept as .part)"),c->name,(double)(sz>0?sz:0)/1e6);}
 else{remove(full);if(rename(part,full)){ftp_reply(c,"451 Received, but could not be named %s",c->name);ftp_note(s,T("%s: received, could not be renamed"),c->name);}
  else{ftp_reply(c,"226 Received: %s is in the games folder",c->name);s->received++;ftp_note(s,T("%s: %.0f MB in %.0f s (%.1f MB/s) - ready"),c->name,(double)sz/1e6,secs,secs>0?mb/secs:0);}}
}
static void ftp_command(Ftp *s,FtpConn *c,char *line){
 char *arg=strchr(line,' ');if(arg){*arg++=0;while(*arg==' ')arg++;}else arg=line+strlen(line);
 for(char *x=line;*x;x++)if(*x>='a'&&*x<='z')*x-=32;
 char name[256],p[600];
 if(!strcmp(line,"USER"))ftp_reply(c,"331 Any password will do");
 else if(!strcmp(line,"PASS"))ftp_reply(c,"230 Welcome to NUPlay: send your .nup files here");
 else if(!strcmp(line,"SYST"))ftp_reply(c,"215 UNIX Type: L8");
 else if(!strcmp(line,"FEAT")){ftp_reply(c,"211-Features:");ftp_reply(c," SIZE");ftp_reply(c," REST STREAM");ftp_reply(c," PASV");ftp_reply(c," EPSV");ftp_reply(c," UTF8");ftp_reply(c,"211 End");}
 else if(!strcmp(line,"OPTS"))ftp_reply(c,"200 OK");
 else if(!strcmp(line,"PWD")||!strcmp(line,"XPWD"))ftp_reply(c,"257 \"/\" is the games folder");
 else if(!strcmp(line,"CWD")){if(!*arg||!strcmp(arg,"/")||!strcmp(arg,".")||!strcmp(arg,".."))ftp_reply(c,"250 OK");else ftp_reply(c,"550 Only the games folder is here");}
 else if(!strcmp(line,"CDUP"))ftp_reply(c,"250 OK");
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
 else if(!strcmp(line,"LIST")||!strcmp(line,"NLST")){if(c->pfd<0&&c->dfd<0){ftp_reply(c,"425 Use PASV first");return;}
  ftp_make_list(s,c,line[0]=='N');c->want=line[0]=='N'?2:1;ftp_reply(c,"150 Here is the games folder");}
 else if(!strcmp(line,"MLSD")||!strcmp(line,"MLST")||!strcmp(line,"MDTM")||!strcmp(line,"RETR")||!strcmp(line,"MKD")||!strcmp(line,"RMD")||!strcmp(line,"RNFR")||!strcmp(line,"RNTO"))
  ftp_reply(c,"502 Not here: this only receives games");
 else if(!strcmp(line,"SIZE")){if(!ftp_name(arg,name,sizeof(name),0)){ftp_reply(c,"550 No such file");return;}
  ftp_path(s,p,sizeof(p),name,0);int64_t z=ftp_size(p);if(z<0){ftp_path(s,p,sizeof(p),name,1);z=ftp_size(p);}
  if(z<0)ftp_reply(c,"550 No such file");else ftp_reply(c,"213 %lld",(long long)z);}
 else if(!strcmp(line,"REST")){char *e;unsigned long long v=strtoull(arg,&e,10);if(*e){ftp_reply(c,"501 A number");return;}c->rest=v;ftp_reply(c,"350 From byte %llu",v);}
 else if(!strcmp(line,"DELE")){if(!ftp_name(arg,name,sizeof(name),1)){ftp_reply(c,"550 Only .nup files");return;}
  if(ftp_taken(s,c,name)){ftp_reply(c,"450 It is being received");return;}
  int gone=0;ftp_path(s,p,sizeof(p),name,0);gone|=!remove(p);ftp_path(s,p,sizeof(p),name,1);gone|=!remove(p);
  if(gone){ftp_reply(c,"250 Removed");ftp_note(s,T("%s: removed"),name);}else ftp_reply(c,"550 No such file");}
 else if(!strcmp(line,"STOR")||!strcmp(line,"APPE")){
  if(c->pfd<0&&c->dfd<0){ftp_reply(c,"425 Use PASV first");return;}
  if(!ftp_name(arg,name,sizeof(name),1)){ftp_reply(c,"553 Only .nup files go to the games folder");c->rest=0;return;}
  if(ftp_taken(s,c,name)){ftp_reply(c,"450 %s is being received on another connection",name);c->rest=0;return;}
  char part[600],full[600];ftp_path(s,part,sizeof(part),name,1);ftp_path(s,full,sizeof(full),name,0);
  uint64_t from=c->rest;c->rest=0;
  if(line[0]=='A'){int64_t z=ftp_size(part);from=z>0?(uint64_t)z:0;}
  if(from){int64_t z=ftp_size(part);if(z<0&&ftp_size(full)>=0){rename(full,part);z=ftp_size(part);}
   if(z<(int64_t)from){ftp_reply(c,"554 Can't resume from %llu: %lld bytes here",(unsigned long long)from,(long long)z);return;}
   c->f=fopen(part,"r+b");if(c->f&&fseeko(c->f,(off_t)from,SEEK_SET)){fclose(c->f);c->f=NULL;}}
  else c->f=fopen(part,"wb");
  if(!c->f){ftp_reply(c,"553 Can't write %s",name);return;}
  setvbuf(c->f,NULL,_IOFBF,1u<<20);snprintf(c->name,sizeof(c->name),"%s",name);c->done=from;c->t0=c->last_t=ftp_now();c->last_done=from;c->speed=0;
  c->want=3;ftp_reply(c,"150 Send %s%s",name,from?" (resumed)":"");
  ftp_note(s,T("%s: receiving%s"),name,from?T(" (resumed)"):"");}
 else if(!strcmp(line,"ABOR")){if(c->f){fclose(c->f);c->f=NULL;ftp_note(s,T("%s: stopped, kept as .part"),c->name);}ftp_end_data(c);ftp_reply(c,"226 Stopped");}
 else if(!strcmp(line,"QUIT")){ftp_reply(c,"221 Bye");ftp_close(&c->cfd);}
 else ftp_reply(c,"502 Not here");
}
static void ftp_conn_reset(FtpConn *c){memset(c,0,sizeof(*c));c->cfd=c->pfd=c->dfd=-1;}
static void ftp_conn_gone(Ftp *s,FtpConn *c,const char *why){
 if(c->f){fclose(c->f);c->f=NULL;ftp_note(s,T("%s: %s, kept as .part"),c->name,why);}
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
static __attribute__((unused)) void ftp_stop(Ftp *s){for(int i=0;i<FTP_CONNS;i++)if(s->c[i].cfd>=0)ftp_conn_gone(s,&s->c[i],"NUPlay's server stopped");ftp_close(&s->lfd);free(s->buf);s->buf=NULL;s->on=0;s->cfd=-1;s->clients=0;}
/* One connection's turn: its data connection, its data, then one command if a whole line is in. 1 when it is receiving a file. */
static int ftp_conn_step(Ftp *s,FtpConn *c,double until){
 if(c->dfd<0&&c->pfd>=0&&c->want){int d=accept(c->pfd,NULL,NULL);if(d>=0){c->dfd=d;ftp_close(&c->pfd);int sz=1<<20;setsockopt(d,SOL_SOCKET,SO_RCVBUF,&sz,sizeof(sz));ftp_nonblock(d,1);c->busy=1;}}
 if(c->busy&&(c->want==1||c->want==2)){
  while(c->listat<c->listlen){ssize_t k=send(c->dfd,c->list+c->listat,c->listlen-c->listat,0);if(k>0)c->listat+=(size_t)k;else if(k<0&&(errno==EAGAIN||errno==EWOULDBLOCK))break;else{c->listat=c->listlen;break;}}
  if(c->listat>=c->listlen){ftp_end_data(c);ftp_reply(c,"226 Done");}
 }
 else if(c->busy&&c->want==3){
  for(;;){ssize_t k=recv(c->dfd,s->buf,FTP_BUF,0);
   if(k>0){if(c->f&&fwrite(s->buf,1,(size_t)k,c->f)!=(size_t)k){fclose(c->f);c->f=NULL;}c->done+=(uint64_t)k;if(ftp_now()>=until)break;continue;}
   if(k==0){ftp_end_data(c);ftp_finish(s,c);break;}
   if(errno==EAGAIN||errno==EWOULDBLOCK)break;
   ftp_end_data(c);if(c->f){fclose(c->f);c->f=NULL;}ftp_reply(c,"426 The connection was lost: kept as .part");ftp_note(s,T("%s: connection lost, kept as .part"),c->name);break;}
  double t=ftp_now();if(t-c->last_t>=1){c->speed=(double)(c->done-c->last_done)/(t-c->last_t);c->last_t=t;c->last_done=c->done;}
 }
 /* a command, when there is a whole line */
 if(c->cfd>=0&&c->inlen<sizeof(c->in)-1){ssize_t k=recv(c->cfd,c->in+c->inlen,sizeof(c->in)-1-c->inlen,0);
  if(k>0)c->inlen+=(size_t)k;else if(k==0||(errno!=EAGAIN&&errno!=EWOULDBLOCK)){ftp_conn_gone(s,c,"computer gone");return 0;}}
 char *nl=memchr(c->in,'\n',c->inlen);
 if(nl){*nl=0;if(nl>c->in&&nl[-1]=='\r')nl[-1]=0;char line[1024];snprintf(line,sizeof(line),"%s",c->in);size_t rest=c->inlen-(size_t)(nl+1-c->in);memmove(c->in,nl+1,rest);c->inlen=rest;
  /* (a data transfer under way takes ABOR and status only) */
  if(c->busy&&c->want==3&&strncasecmp(line,"ABOR",4)&&strncasecmp(line,"NOOP",4))ftp_reply(c,"503 A transfer is under way");
  else ftp_command(s,c,line);}
 else if(c->inlen>=sizeof(c->in)-1)c->inlen=0;
 if(c->cfd<0){ftp_conn_gone(s,c,"computer gone");return 0;}
 return c->busy&&c->want==3;
}
/* What can be done in `budget` seconds: new connections, their commands, their data. */
static __attribute__((unused)) void ftp_poll(Ftp *s,double budget){
 if(!s->on)return;
 double until=ftp_now()+budget;
 for(;;){int a=accept(s->lfd,NULL,NULL);if(a<0)break;
  FtpConn *c=NULL;for(int i=0;i<FTP_CONNS&&!c;i++)if(s->c[i].cfd<0)c=&s->c[i];
  if(!c){const char *busy="421 Too many connections; try again later\r\n";ssize_t k=send(a,busy,strlen(busy),0);(void)k;close(a);continue;}
  ftp_conn_reset(c);c->cfd=a;ftp_nonblock(a,1);ftp_reply(c,"220 NUPlay: send your games (.nup) here");}
 for(;;){
  int receiving=0;
  for(int i=0;i<FTP_CONNS;i++)if(s->c[i].cfd>=0)receiving|=ftp_conn_step(s,&s->c[i],until);
  if(!receiving){struct timespec w={0,2000000};nanosleep(&w,NULL);break;}
  if(ftp_now()>=until)break;
 }
 /* what the screen shows */
 s->clients=0;s->busy=0;s->want=0;s->more=0;
 for(int i=0;i<FTP_CONNS;i++){FtpConn *c=&s->c[i];if(c->cfd<0)continue;s->clients++;
  if(c->busy&&c->want==3){if(!s->busy){s->busy=1;s->want=3;snprintf(s->name,sizeof(s->name),"%s",c->name);s->done=c->done;s->speed=c->speed;}else{s->more++;s->speed+=c->speed;}}}
 s->cfd=s->clients?1:-1;
 snprintf(s->status,sizeof(s->status),"%s",s->clients?"A computer is connected":"Waiting for a computer");
}
