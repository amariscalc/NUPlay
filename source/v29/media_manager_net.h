#ifndef NUPLAY_MEDIA_MANAGER_NET_H
#define NUPLAY_MEDIA_MANAGER_NET_H
#include "media_manager_core.h"
#include <stdatomic.h>
#include <sys/statvfs.h>

enum {MM_IDLE,MM_CHECK,MM_DOWNLOAD};
enum {MM_PHASE_NETWORK,MM_PHASE_DOWNLOAD,MM_PHASE_VERIFY,MM_PHASE_EXTRACT,MM_PHASE_INSTALL};
typedef struct {
 int mode,k,mask,success,warning; MMRelease release,results[MM_COUNT];
 char target[MM_PATH],error[160]; uint64_t expected_size; long long expected_time; int had;
 atomic_int stop,done,phase,checked;
 atomic_uint_fast64_t received,total;
} MMJob;
static MMJob mm_job;
static int mm_thread_open;
#ifndef UI_PREVIEW
static Thread mm_thread_handle;
#endif
static int mm_cancelled(void *arg){return atomic_load(&((MMJob *)arg)->stop);}
static int mm_free(uint64_t *out){struct statvfs st;if(statvfs(SD_PREFIX "/",&st))return 0;*out=(uint64_t)st.f_bavail*st.f_frsize;return 1;}
static int mm_room(uint64_t amount){uint64_t freebytes;return mm_free(&freebytes)&&amount<=freebytes;}
static int mm_parent(const char *p){char dir[MM_PATH];snprintf(dir,sizeof(dir),"%s",p);char *s=strrchr(dir,'/');if(!s)return 0;*s=0;struct stat st;if(!stat(dir,&st))return S_ISDIR(st.st_mode);return !mkdir(dir,0777);}
static int mm_resource(const char *target,char out[MM_PATH]){const char *s=strrchr(target,'/');if(!s)return 0;int n=snprintf(out,MM_PATH,"%.*s/libcobalt.img",(int)(s-target),target);return n>0&&n<MM_PATH;}
static void mm_log(const char *line,const char *path){FILE *f=fopen(ROOT "/multimedia.log","a");if(f){fprintf(f,"%s: %s\n",line,path);fclose(f);}}
typedef struct {char final[MM_PATH],stage[MM_PATH],backup[MM_PATH];} MMFile;
static int mm_file(MMFile *f,const char *target){
 if(strlen(target)>=sizeof(f->final))return 0;
 strcpy(f->final,target);
 return mm_path_suffix(f->stage,sizeof(f->stage),target,".nuplay-part")&&mm_path_suffix(f->backup,sizeof(f->backup),target,".nuplay-backup");
}
/* Journal lives next to the executable; recovery happens before the application appears in the grid.
 * Marking a transaction committed is a rename. A pending transaction rolls back, a committed one
 * just cleans staging and backup files. User settings are never among the managed paths. */
static int mm_recover(const char *target,int k){
 char pending[MM_PATH],committed[MM_PATH],resource[MM_PATH];MMFile files[2];int count=mm_sources[k].companion?2:1,mask=0;
 if(!mm_file(&files[0],target)||!mm_path_suffix(pending,sizeof(pending),target,".nuplay-txn")||!mm_path_suffix(committed,sizeof(committed),target,".nuplay-committed"))return 0;
 if(count==2&&(!mm_resource(target,resource)||!mm_file(&files[1],resource)))return 0;
 int complete=mm_exists(committed);const char *marker=complete?committed:pending;FILE *f=fopen(marker,"r");
 if(!f)return !mm_exists(marker);
 char magic[16];int valid=fscanf(f,"%15s %d",magic,&mask)==2&&!strcmp(magic,"NUPLAY-MM1")&&mask>=0&&mask<(1<<count);fclose(f);if(!valid)return 0;
 int ok=1;
 for(int i=0;i<count;i++){
  MMFile *v=&files[i];
  if(complete){if(mm_exists(v->backup)&&remove(v->backup))ok=0;}
  else if(mm_exists(v->backup)){if(mm_exists(v->final)&&remove(v->final))ok=0;else if(rename(v->backup,v->final))ok=0;}
  else if(!(mask&(1<<i))&&!mm_exists(v->stage)&&mm_exists(v->final)&&remove(v->final))ok=0;
  if(mm_exists(v->stage)&&remove(v->stage))ok=0;
 }
 if(ok&&remove(marker))ok=0;
 return ok;
}
static int mm_commit(MMJob *j,MMFile *files,int count){
 char pending[MM_PATH],committed[MM_PATH];int mask=0;
 if(!mm_path_suffix(pending,sizeof(pending),j->target,".nuplay-txn")||!mm_path_suffix(committed,sizeof(committed),j->target,".nuplay-committed")||mm_exists(pending)||mm_exists(committed))return 0;
 for(int i=0;i<count;i++){struct stat st;if(mm_exists(files[i].backup)||!mm_regular(files[i].stage,&st))return 0;
  if(mm_exists(files[i].final)){if(!mm_regular(files[i].final,&st))return 0;mask|=1<<i;}}
 FILE *f=fopen(pending,"w");if(!f)return 0;int ok=fprintf(f,"NUPLAY-MM1 %d\n",mask)>0;if(!mm_sync(f))ok=0;
 if(!ok){remove(pending);return 0;}
 for(int i=0;i<count;i++)if(mask&(1<<i)){if(rename(files[i].final,files[i].backup)){ok=0;break;}}
 if(ok)for(int i=0;i<count;i++)if(rename(files[i].stage,files[i].final)){ok=0;break;}
 if(ok&&rename(pending,committed))ok=0;
 if(!ok){mm_recover(j->target,j->k);return 0;}
 if(!mm_save_version(j->target,j->release.tag))j->warning=1;
 if(!mm_recover(j->target,j->k))j->warning=1;
 if(j->warning)mm_log("Installation completed with metadata/cleanup warning",j->target);
 return 1;
}
#ifdef NX2_NET
typedef struct {MMJob *j;char *mem;size_t len,cap;FILE *file;uint64_t limit,written;Hash *hash;} MMReceive;
static size_t mm_receive(char *p,size_t size,size_t n,void *arg){
 MMReceive *r=arg;if(size&&n>SIZE_MAX/size)return 0;n*=size;
 if(mm_cancelled(r->j)||n>r->limit-r->written)return 0;
 if(r->file){if(fwrite(p,1,n,r->file)!=n)return 0;if(r->hash)update(r->hash,p,n);}
 else{if(n>r->cap-r->len-1)return 0;memcpy(r->mem+r->len,p,n);r->len+=n;r->mem[r->len]=0;}
 r->written+=n;if(r->file)atomic_store(&r->j->received,r->written);return n;
}
static int mm_xfer(void *u,curl_off_t a,curl_off_t b,curl_off_t c,curl_off_t d){(void)a;(void)b;(void)c;(void)d;return mm_cancelled(u);}
#define MM_PREVIEW_URL "https://raw.githubusercontent.com/amariscalc/Con-NX2/"
#define MM_CHANNEL MM_PREVIEW_URL "refs/heads/downloads/con-008/preview/channel.txt"
static int mm_final_url(const char *url){
 if(!strncmp(url,MM_PREVIEW_URL,sizeof(MM_PREVIEW_URL)-1))return 1;
 const char *hosts[]={"https://api.github.com/","https://github.com/","https://release-assets.githubusercontent.com/","https://objects.githubusercontent.com/","https://github-releases.githubusercontent.com/"};
 for(unsigned i=0;i<sizeof(hosts)/sizeof(*hosts);i++)if(!strncasecmp(url,hosts[i],strlen(hosts[i])))return 1;
 return 0;
}
static int mm_ca_file(void){
 const char *p=ROOT "/media-roots.crt";FILE *f=fopen(p,"wb");if(!f)return 0;
 size_t n=(size_t)(cov_roots_end-cov_roots);int ok=fwrite(cov_roots,1,n,f)==n;if(!mm_sync(f))ok=0;return ok;
}
static CURL *mm_curl(MMJob *j){
 CURL *c=curl_easy_init();if(!c)return NULL;
 curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);curl_easy_setopt(c,CURLOPT_NOSIGNAL,1L);
 curl_easy_setopt(c,CURLOPT_USERAGENT,"NUPlay-Multimedia/1");curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);curl_easy_setopt(c,CURLOPT_MAXREDIRS,5L);
#if LIBCURL_VERSION_NUM >= 0x075500
 curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
 curl_easy_setopt(c,CURLOPT_PROTOCOLS,(long)CURLPROTO_HTTPS);curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS,(long)CURLPROTO_HTTPS);
#endif
 curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,10L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,200L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,15L);
 curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,mm_receive);curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,mm_xfer);curl_easy_setopt(c,CURLOPT_XFERINFODATA,j);
 return c;
}
static int mm_get(CURL *c,const char *url,MMReceive *r,long *code){
 curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_WRITEDATA,r);curl_easy_setopt(c,CURLOPT_TIMEOUT,r->file?600L:25L);
 curl_easy_setopt(c,CURLOPT_MAXFILESIZE_LARGE,(curl_off_t)r->limit);
 CURLcode rc=curl_easy_perform(c);
 if(!r->written&&!mm_cancelled(r->j)&&(rc==CURLE_PEER_FAILED_VERIFICATION||rc==CURLE_SSL_CONNECT_ERROR)&&mm_ca_file()){
  curl_easy_setopt(c,CURLOPT_CAINFO,ROOT "/media-roots.crt");rc=curl_easy_perform(c);}
 char *effective=NULL;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,code);curl_easy_getinfo(c,CURLINFO_EFFECTIVE_URL,&effective);
 return rc==CURLE_OK&&*code==200&&effective&&mm_final_url(effective);
}
static int mm_fetch_release(CURL *c,MMJob *j,int k,MMRelease *r){
 if(k==MM_CON){
  char buf[256]={0},rev[41],extra;long status=0;unsigned size=0;
  memset(r,0,sizeof(*r));r->state=MM_ERROR;
  MMReceive m={.j=j,.mem=buf,.cap=sizeof(buf),.limit=sizeof(buf)-1};
  if(!mm_get(c,MM_CHANNEL,&m,&status)||memchr(buf,0,m.len)||
     sscanf(buf,"%31[0-9.] %8u %64[0-9a-f] %40[0-9a-f] %c",r->tag,&size,r->digest,rev,&extra)!=4||
     strlen(rev)!=40||!mm_hex(r->digest)||size<128||size>64u*1024*1024||
     (mm_compare("0.0.8",r->tag)!=-1&&mm_compare("0.0.8",r->tag)!=0))return 0;
  snprintf(r->url,sizeof(r->url),MM_PREVIEW_URL "%s/preview/nro8.",rev);
  strcpy(r->name,"con-nx2.nro");r->size=size;r->state=MM_OK;
  return 1;
 }
 char url[MM_URL];snprintf(url,sizeof(url),"https://api.github.com/repos/%s/releases/latest",mm_sources[k].repo);
 char *json=malloc(MM_JSON_LIMIT+1);if(!json){r->state=MM_ERROR;return 0;}
 MMReceive recv={.j=j,.mem=json,.cap=MM_JSON_LIMIT+1,.limit=MM_JSON_LIMIT};long code=0;
 int ok=mm_get(c,url,&recv,&code)&&mm_parse_release(k,json,recv.len,r);
 if(!ok){memset(r,0,sizeof(*r));r->state=code==404?MM_NO_ASSET:MM_ERROR;}
 /* Only cloud repos may need an older platform release. Keep network errors
  * distinct from absent assets, and cap fallback requests to 15 releases. */
 if(mm_sources[k].group==MM_CLOUD&&r->state==MM_NO_ASSET){
  for(int page=1;page<=3&&!mm_cancelled(j);page++){
   snprintf(url,sizeof(url),"https://api.github.com/repos/%s/releases?per_page=5&page=%d",mm_sources[k].repo,page);
   recv=(MMReceive){.j=j,.mem=json,.cap=MM_JSON_LIMIT+1,.limit=MM_JSON_LIMIT};code=0;int entries=0;
   ok=mm_get(c,url,&recv,&code)&&mm_parse_releases(k,json,recv.len,1,r,&entries);
   if(!ok){memset(r,0,sizeof(*r));r->state=code==404?MM_NO_ASSET:MM_ERROR;break;}
   if(r->state==MM_OK||entries<5)break;
  }
 }
 free(json);return r->state!=MM_ERROR;
}
static int mm_manifest(CURL *c,MMJob *j,char out[65]){
 if(j->release.digest[0]){memcpy(out,j->release.digest,65);return 1;}
 if(!j->release.sums[0]){out[0]=0;return 1;}
 char *s=malloc(65537);if(!s)return 0;MMReceive r={.j=j,.mem=s,.cap=65537,.limit=65536};long code=0;
 int ok=0;if(mm_get(c,j->release.sums,&r,&code)){
  char *save=NULL;for(char *line=strtok_r(s,"\r\n",&save);line;line=strtok_r(NULL,"\r\n",&save)){
   if(strlen(line)<66||!isspace((unsigned char)line[64]))continue;
   char *name=line+64;while(*name==' '||*name=='\t')name++;if(*name=='*')name++;
   if(strcmp(name,j->release.name))continue;
   memcpy(out,line,64);out[64]=0;ok=mm_hex(out);break;}}
 free(s);return ok;
}
static int mm_download(CURL *c,MMJob *j){
 MMFile files[2];char resource[MM_PATH],package[MM_PATH],hash[65],actual[65],v[MM_VERSION];unsigned char digest[32];
 int count=mm_sources[j->k].companion?2:1,ok=0;FILE *f=NULL,*zip=NULL;
 package[0]=0;
 if(!mm_file(&files[0],j->target)||!mm_parent(j->target)||(count==2&&(!mm_resource(j->target,resource)||!mm_file(&files[1],resource)))){strcpy(j->error,"Cannot prepare installation");return 0;}
 struct stat existing;int had=mm_regular(j->target,&existing);
 if(had!=j->had||(had&&((uint64_t)existing.st_size!=j->expected_size||(long long)existing.st_mtime!=j->expected_time))||(!had&&mm_exists(j->target))){strcpy(j->error,"Application changed; check again");return 0;}
 if(!mm_recover(j->target,j->k)){strcpy(j->error,"Installation recovery failed");return 0;}
 for(int i=0;i<count;i++)if(mm_exists(files[i].backup)){strcpy(j->error,"Installation recovery failed");return 0;}
 if(!mm_room(j->release.size+1024*1024)){strcpy(j->error,"Not enough space on the SD card");return 0;}
 if(!mm_manifest(c,j,hash)){strcpy(j->error,"Cannot verify release checksum");return 0;}
 if(j->release.zip){if(!mm_path_suffix(package,sizeof(package),j->target,".nuplay-download.zip")){strcpy(j->error,"Cannot prepare installation");return 0;}}
 const char *stage=j->release.zip?package:files[0].stage;
 f=fopen(stage,"wb");if(!f){strcpy(j->error,"Cannot write to the SD card");goto end;}
 Hash h;start(&h);MMReceive r={.j=j,.file=f,.limit=j->release.size,.hash=&h};long code=0;
 atomic_store(&j->total,j->release.size);atomic_store(&j->phase,MM_PHASE_DOWNLOAD);
 int got=1;
 if(j->k==MM_CON){
  for(int part=0;r.written<j->release.size&&got;part++){
   char url[MM_URL];snprintf(url,sizeof(url),"%.*s%02d",200,j->release.url,part);
   uint64_t expected=(part+1)*1572864ULL;
   if(expected>j->release.size)expected=j->release.size;
   got=!mm_cancelled(j)&&mm_get(c,url,&r,&code)&&r.written==expected;
  }
 }else got=mm_get(c,j->release.url,&r,&code);
 int synced=mm_sync(f);f=NULL;
 if(!got||!synced||r.written!=j->release.size){strcpy(j->error,mm_cancelled(j)?"Cancelled":"Download failed or incomplete");goto end;}
 atomic_store(&j->phase,MM_PHASE_VERIFY);finish(&h,digest);
 for(int i=0;i<32;i++)snprintf(actual+i*2,3,"%02x",digest[i]);
 if(hash[0]&&strcasecmp(hash,actual)){strcpy(j->error,"SHA-256 mismatch");goto end;}
 if(mm_cancelled(j)){strcpy(j->error,"Cancelled");goto end;}
 if(j->release.zip){
  atomic_store(&j->phase,MM_PHASE_EXTRACT);zip=fopen(package,"rb");MMZipEntry e[2];
  if(!zip||!mm_zip_find(zip,j->k,e)){strcpy(j->error,"Unsupported or unsafe ZIP package");goto end;}
  if(!mm_room((uint64_t)e[0].size+e[1].size+1024*1024)){strcpy(j->error,"Not enough space on the SD card");goto end;}
  for(int i=0;i<count;i++)if(!mm_zip_extract(zip,&e[i],files[i].stage,mm_cancelled,j)){strcpy(j->error,mm_cancelled(j)?"Cancelled":"ZIP extraction failed");goto end;}
  fclose(zip);zip=NULL;
 }
 if(!mm_nro_version(files[0].stage,v)||(j->k==MM_CON&&strcmp(v,j->release.tag))){strcpy(j->error,"Invalid NRO executable");goto end;}
 if(!mm_platform_ok(j->k,files[0].stage)){strcpy(j->error,"Verify Switch 2 build");goto end;}
 if(mm_cancelled(j)){strcpy(j->error,"Cancelled");goto end;}
 atomic_store(&j->phase,MM_PHASE_INSTALL);
 if(!mm_commit(j,files,count)){strcpy(j->error,"Installation failed; check multimedia.log");goto end;}
 ok=1;mm_log("Installed",j->target);
 end:if(f)fclose(f);if(zip)fclose(zip);if(package[0])remove(package);
 /* Don't remove staging files needed by a pending rollback which itself failed. */
 char marker[MM_PATH];if(mm_path_suffix(marker,sizeof(marker),j->target,".nuplay-txn")&&!mm_exists(marker))for(int i=0;i<count;i++)remove(files[i].stage);
 if(!ok)mm_log(j->error,j->target);
 return ok;
}
#endif
static void mm_worker(void *arg){
 MMJob *j=arg;
#ifdef NX2_NET
#ifndef UI_PREVIEW
 /* Each worker owns a socket reference; the shared network lock serializes curl with cover downloads. */
 media_net_lock();
 int net=R_SUCCEEDED(socketInitializeDefault());
#else
 int net=1;
#endif
 if(net&&!mm_cancelled(j)&&!curl_global_init(CURL_GLOBAL_DEFAULT)){
  CURL *c=mm_curl(j);
  if(c){if(j->mode==MM_CHECK){for(int k=0;k<MM_COUNT&&!mm_cancelled(j);k++)if(j->mask&(1<<k)){mm_fetch_release(c,j,k,&j->results[k]);atomic_fetch_add(&j->checked,1);}j->success=!mm_cancelled(j);}
   else j->success=mm_download(c,j);
   curl_easy_cleanup(c);}
  curl_global_cleanup();
 }
#ifndef UI_PREVIEW
 if(net)socketExit();
 media_net_unlock();
#endif
#else
 (void)j;
#endif
 if(!j->success&&!j->error[0])strcpy(j->error,mm_cancelled(j)?"Cancelled":"Network unavailable");
 atomic_store(&j->done,1);
}
static void mm_join(void){
#ifndef UI_PREVIEW
 if(mm_thread_open){threadWaitForExit(&mm_thread_handle);threadClose(&mm_thread_handle);}
#endif
 mm_thread_open=0;
}
static void mm_start(void){
 atomic_store(&mm_job.stop,0);atomic_store(&mm_job.done,0);atomic_store(&mm_job.phase,MM_PHASE_NETWORK);
 atomic_store(&mm_job.received,0);atomic_store(&mm_job.total,0);atomic_store(&mm_job.checked,0);
 mm_job.success=mm_job.warning=0;mm_job.error[0]=0;
#ifdef UI_PREVIEW
 atomic_store(&mm_job.done,1);
#else
 if(R_SUCCEEDED(threadCreate(&mm_thread_handle,mm_worker,&mm_job,NULL,0x40000,0x2D,-2))){
  if(R_SUCCEEDED(threadStart(&mm_thread_handle))){mm_thread_open=1;return;}
  threadClose(&mm_thread_handle);}
 strcpy(mm_job.error,"Cannot start background task");atomic_store(&mm_job.done,1);
#endif
}
static void mm_shutdown(void){if(mm_job.mode!=MM_IDLE){atomic_store(&mm_job.stop,1);mm_join();mm_job.mode=MM_IDLE;}}
#endif
