/* Opt-in live test for the production HTTP/installation worker. It never
 * executes the downloaded NROs and must run in a disposable SD tree. */
#define _POSIX_C_SOURCE 200809L
#define ROOT "./switch/NUPlay"
#define SD_PREFIX "."
#define UI_PREVIEW
#define NX2_NET
#include <curl/curl.h>
#include <openssl/sha.h>
#include <assert.h>
typedef SHA256_CTX Hash;
static void start(Hash *h){SHA256_Init(h);}
static void update(Hash *h,const void *p,size_t n){SHA256_Update(h,p,n);}
static void finish(Hash *h,unsigned char *o){SHA256_Final(o,h);}
/* Host uses its own trusted CA store; no console bundle is embedded in this executable. */
static const unsigned char cov_roots[]={0};
#define cov_roots_end (cov_roots+sizeof(cov_roots)-1)
#include "../source/v29/media_manager_net.h"

static int fixture_release(int k,const char *path,MMRelease *r){
 FILE *f=fopen(path,"rb");if(!f)return 0;
 char *buf=malloc(MM_JSON_LIMIT+1);if(!buf){fclose(f);return 0;}
 size_t n=fread(buf,1,MM_JSON_LIMIT+1,f);fclose(f);
 int ok=mm_parse_release(k,buf,n,r);free(buf);return ok;
}
int main(int argc,char **argv){
 if(argc<2||argc>4){fprintf(stderr,"usage: %s provider-index [install|replace|check] [release.json]\n",argv[0]);return 2;}
 char *end=NULL;long idx=strtol(argv[1],&end,10);
 if(*end||idx<0||idx>=MM_COUNT)return 2;
 int k=(int)idx,replace=argc>=3&&!strcmp(argv[2],"replace");
 int install=replace||(argc>=3&&!strcmp(argv[2],"install"));
 if(argc>=3&&!install&&strcmp(argv[2],"check"))return 2;
 /* Work only in a freshly prepared temporary test root. */
 struct stat marker;if(!mm_regular(".nuplay-test-root",&marker))return 2;
 assert(!curl_global_init(CURL_GLOBAL_DEFAULT));
 MMJob j={0};j.k=k;
 CURL *curl=mm_curl(&j);assert(curl);
 const char *ca=getenv("SSL_CERT_FILE");if(ca&&*ca)curl_easy_setopt(curl,CURLOPT_CAINFO,ca);
 int ok=argc==4?fixture_release(k,argv[3],&j.release):mm_fetch_release(curl,&j,k,&j.release);
 if(!ok||j.release.state!=MM_OK){fprintf(stderr,"%s: release check failed (%d)\n",mm_sources[k].name,j.release.state);return 1;}
 printf("%s %s %s (%llu bytes, SHA-256 %s)\n",mm_sources[k].name,j.release.tag,j.release.name,(unsigned long long)j.release.size,j.release.digest[0]?"published":"manifest/none");fflush(stdout);
 if(install){
  snprintf(j.target,sizeof(j.target),SD_PREFIX "%s",mm_sources[k].dest);
  struct stat st;j.had=mm_regular(j.target,&st);
  if(j.had){j.expected_size=st.st_size;j.expected_time=st.st_mtime;}
  if(replace){
   char old[MM_VERSION];assert(j.had&&mm_save_version(j.target,"v0.0.0"));
   mm_app_version(k,j.target,old);assert(mm_compare(old,j.release.tag)==-1);
   puts("Update detected from simulated old version metadata");
  }
  if(!mm_download(curl,&j)){fprintf(stderr,"%s: %s\n",mm_sources[k].name,j.error);return 1;}
  char version[MM_VERSION];mm_app_version(k,j.target,version);
  assert(!strcmp(version,j.release.tag)&&mm_platform_ok(k,j.target));
  assert(!j.warning);
  if(mm_sources[k].companion){
   char companion[MM_PATH];struct stat cs;
   assert(mm_resource(j.target,companion)&&mm_regular(companion,&cs)&&cs.st_size>0);
   printf("Companion installed: %s (%llu bytes)\n",companion,(unsigned long long)cs.st_size);
  }
  printf("Internal OUN0 marker: %s\n",mm_switch2_nro(j.target)?"Switch 2":"absent");
  const char *suffixes[]={".nuplay-part",".nuplay-download.zip",".nuplay-txn",".nuplay-committed",".nuplay-backup"};
  for(unsigned i=0;i<sizeof(suffixes)/sizeof(*suffixes);i++){char p[MM_PATH];assert(mm_path_suffix(p,sizeof(p),j.target,suffixes[i])&&!mm_exists(p));}
  printf("Installed and verified %s (tag %s); staging clean\n",j.target,version);
 }
 curl_easy_cleanup(curl);curl_global_cleanup();return 0;
}
