#define _POSIX_C_SOURCE 200809L
#define ROOT "."
#define SD_PREFIX "."
#define UI_PREVIEW
#include "../source/v29/media_manager_net.h"
#include <assert.h>

static void file(const char *p,const char *s){FILE *f=fopen(p,"wb");assert(f);assert(fwrite(s,1,strlen(s),f)==strlen(s));assert(!fclose(f));}
static void expect(const char *p,const char *s){char b[128]={0};FILE *f=fopen(p,"rb");assert(f);assert(fread(b,1,sizeof(b)-1,f)==strlen(s));assert(!strcmp(b,s));fclose(f);}
static int cancel(void *arg){(void)arg;return 1;}
static void metadata(void){
 const char *json="{\"tag_name\":\"v1.18.0\",\"draft\":false,\"prerelease\":false,\"body\":\"asset \\\"nro\\\"\",\"assets\":[{\"name\":\"KaiVideo.nro\",\"size\":29192236,\"browser_download_url\":\"https://github.com/mizuiroame/kaivideo/releases/download/v1.18.0/KaiVideo.nro\",\"digest\":\"sha256:7a94072ad17215197650d9e4aae8f4827443ae0bcf79943e9072aaaf870ac540\"}]}";
 MMRelease r;assert(mm_parse_release(2,json,strlen(json),&r));assert(r.state==MM_OK&&!r.zip&&r.size==29192236&&strlen(r.digest)==64);
 const char *zip="{\"tag_name\":\"v0.15.2\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"ouncetube-0.15.2.zip\",\"size\":50443662,\"browser_download_url\":\"https://github.com/nyathea/ouncetube/releases/download/v0.15.2/ouncetube-0.15.2.zip\"}]}";
 assert(mm_parse_release(0,zip,strlen(zip),&r)&&r.state==MM_OK&&r.zip);
 const char *bad="{\"tag_name\":\"v1.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"KaiVideo.nro\",\"size\":10,\"browser_download_url\":\"https://evil.invalid/KaiVideo.nro\"}]}";
 assert(mm_parse_release(2,bad,strlen(bad),&r)&&r.state==MM_NO_ASSET);
 const char *pre="{\"tag_name\":\"v1.0\",\"draft\":false,\"prerelease\":true,\"assets\":[]}";
 assert(!mm_parse_release(2,pre,strlen(pre),&r));
 assert(!mm_parse_release(2,json,strlen(json)-1,&r));
 assert(mm_compare("v1.9","v1.10.0")==-1);
 assert(mm_compare("1.2","v1.2.0")==0);
 assert(mm_compare("v1.3","v1.2.0")==1);
 assert(mm_compare("unknown","v1.2.0")==2);
 assert(mm_compare("v1.2-alpha","v1.2.0")==2);
}
/* Both platform-specific release assets may be present in arbitrary order. */
static void cloud_metadata(void){
 MMRelease r;char json[4096];
 assert(MM_COUNT==10&&mm_group_mask(MM_MULTIMEDIA)==31&&mm_group_mask(MM_CLOUD)==992);
 for(int k=5;k<=6;k++){
  const MMSource *m=&mm_sources[k];const char *tag=k==5?"v1.0.31pre1-switch2":"v1.3.0";
  snprintf(json,sizeof(json),"{\"tag_name\":\"%s\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"%s.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/%s/releases/download/%s/%s.nro\"},{\"name\":\"%s\",\"size\":256,\"browser_download_url\":\"https://github.com/%s/releases/download/%s/%s\"},{\"name\":\"SHA256SUMS.txt\",\"size\":160,\"browser_download_url\":\"https://github.com/%s/releases/download/%s/SHA256SUMS.txt\"}]}",tag,m->prefix,m->repo,tag,m->prefix,m->exact_nro,m->repo,tag,m->exact_nro,m->repo,tag);
  assert(mm_parse_release(k,json,strlen(json),&r)&&r.state==MM_OK&&!r.zip&&r.size==256&&!strcmp(r.name,m->exact_nro)&&r.sums[0]);
  snprintf(json,sizeof(json),"{\"tag_name\":\"%s\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"%s.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/%s/releases/download/%s/%s.nro\"}]}",tag,m->prefix,m->repo,tag,m->prefix);
  assert(mm_parse_release(k,json,strlen(json),&r)&&r.state==MM_NO_ASSET);
 }
 const char *akira="{\"tag_name\":\"v1.2.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"akira-ounce-1.2.0-debug-symbols.zip\",\"size\":256,\"browser_download_url\":\"https://github.com/chiaki-ng/akira-ounce/releases/download/v1.2.0/akira-ounce-1.2.0-debug-symbols.zip\"},{\"name\":\"akira.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/chiaki-ng/akira-ounce/releases/download/v1.2.0/akira.nro\"}]}";
 assert(mm_parse_release(7,akira,strlen(akira),&r)&&r.state==MM_OK&&!r.zip&&!strcmp(r.name,"akira.nro"));
 assert(mm_compare("v1.0.31pre1-switch2","v1.0.31pre2-switch2")==-1);
 assert(mm_compare("v1.0.31pre1-switch2","1.0.31")==-1);
 assert(mm_compare("v1.0.31-switch2","1.0.31")==0);
 assert(mm_compare("v1.3.0-rc.2","v1.3.0-rc.1")==1);
 assert(mm_compare("1.0.32","v1.0.31pre1-switch2")==1);
 assert(!mm_zip_asset(5,"green-nx.zip")&&mm_zip_asset(5,"green-nx-switch2.zip"));
 assert(!mm_zip_asset(7,"akira-ounce-1.2.0-debug-symbols.zip")&&mm_zip_asset(7,"akira-ounce-1.2.0.zip"));
}
static void moonlight(void){
 MMRelease r;const char *j="{\"tag_name\":\"v1.0.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"super-moonlight-nx2.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/davidkalil10/super-moonlight-nx2/releases/download/v1.0.0/super-moonlight-nx2.nro\"},{\"name\":\"moonlight-nx2.nro\",\"size\":256,\"browser_download_url\":\"https://github.com/davidkalil10/super-moonlight-nx2/releases/download/v1.0.0/moonlight-nx2.nro\"},{\"name\":\"super-moonlight-nx2-v1.0.0-switch2.zip\",\"size\":128,\"browser_download_url\":\"https://github.com/davidkalil10/super-moonlight-nx2/releases/download/v1.0.0/super-moonlight-nx2-v1.0.0-switch2.zip\"}]}";
 assert(mm_parse_release(MM_MOONLIGHT,j,strlen(j),&r)&&r.state==MM_OK&&!r.zip&&!strcmp(r.name,"moonlight-nx2.nro"));
 assert(mm_zip_asset(MM_MOONLIGHT,"super-moonlight-nx2-v1.0.0-switch2.zip"));
 assert(!mm_zip_asset(MM_MOONLIGHT,"super-moonlight-nx2-v1.0.0-switch1.zip"));
 assert(!mm_nro_name(MM_MOONLIGHT,"moonlight-switch.nro"));
}
static void platform(void){
 assert(mm_switch2_nro("switch2.nro")&&mm_switch2_nro("extension.nro"));
 assert(!mm_switch2_nro("switch1.nro")&&!mm_switch2_nro("future.nro")&&!mm_switch2_nro("bad-mod.nro")&&!mm_switch2_nro("truncated.nro"));
 assert(mm_save_version("switch1.nro","v9.0.0"));
 char v[MM_VERSION];mm_app_version(MM_GREEN,"switch1.nro",v);assert(!v[0]);
 for(int k=0;k<MM_COUNT;k++){assert(!mm_platform_ok(k,"switch1.nro"));assert(mm_platform_ok(k,"switch2.nro"));}
}
static void release_history(void){
 const char *no="{\"tag_name\":\"v3.0\",\"draft\":false,\"prerelease\":false,\"assets\":[]}";
 const char *pre="{\"tag_name\":\"v2.9\",\"draft\":false,\"prerelease\":true,\"assets\":[{\"name\":\"green-nx-switch2.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/davidkalil10/green-nx_switch-2/releases/download/v2.9/green-nx-switch2.nro\"}]}";
 const char *yes="{\"tag_name\":\"v2.8\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"green-nx-switch2.nro\",\"size\":128,\"browser_download_url\":\"https://github.com/davidkalil10/green-nx_switch-2/releases/download/v2.8/green-nx-switch2.nro\"}]}";
 char json[2048];MMRelease r;int n;
 snprintf(json,sizeof(json),"[%s,%s,%s]",no,pre,yes);
 assert(mm_parse_releases(MM_GREEN,json,strlen(json),1,&r,&n)&&r.state==MM_OK&&n==3&&!strcmp(r.tag,"v2.8"));
 snprintf(json,sizeof(json),"[%s,%s]",no,pre);
 assert(mm_parse_releases(MM_GREEN,json,strlen(json),1,&r,&n)&&r.state==MM_NO_ASSET&&n==2);
 assert(!mm_parse_releases(MM_GREEN,json,strlen(json)-1,1,&r,&n));
 assert(mm_parse_releases(MM_GREEN,"[]",2,1,&r,&n)&&n==0&&r.state==MM_NO_ASSET);
}
static void archives(void){
 FILE *f=fopen("good.zip","rb");assert(f);MMZipEntry e[2];assert(mm_zip_find(f,0,e));assert(mm_zip_extract(f,&e[0],"test.nro",NULL,NULL));assert(mm_zip_extract(f,&e[1],"resource.img",NULL,NULL));expect("resource.img","resource contents");char v[MM_VERSION];assert(mm_nro_version("test.nro",v)&&!strcmp(v,"1.2.3"));
 assert(!mm_zip_extract(f,&e[0],"cancel.nro",cancel,NULL));assert(!mm_exists("cancel.nro"));e[0].crc^=1;assert(!mm_zip_extract(f,&e[0],"bad.nro",NULL,NULL));assert(!mm_exists("bad.nro"));fclose(f);
 const char *bad[]={"traversal.zip","duplicate.zip","missing.zip","symlink.zip"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++){f=fopen(bad[i],"rb");assert(f);assert(!mm_zip_find(f,0,e));fclose(f);}
 f=fopen("single.zip","rb");assert(f);assert(mm_zip_find(f,2,e));assert(mm_zip_extract(f,&e[0],"single.nro",NULL,NULL));fclose(f);assert(mm_nro_version("single.nro",v));
 f=fopen("cloud.zip","rb");assert(f);assert(mm_zip_find(f,5,e));assert(!strcmp(e[0].name,"switch/green-nx/green-nx-switch2.nro"));fclose(f);
 f=fopen("wrong-cloud.zip","rb");assert(f);assert(!mm_zip_find(f,5,e));fclose(f);
 mm_app_version(7,"single.nro",v);assert(!strcmp(v,"1.2.3"));assert(mm_save_version("single.nro","v1.2.0"));mm_app_version(7,"single.nro",v);assert(!strcmp(v,"v1.2.0"));
 f=fopen("large.zip","rb");assert(f);assert(mm_zip_find(f,2,e));assert(mm_zip_extract(f,&e[0],"large.nro",NULL,NULL));fclose(f);assert(mm_nro_version("large.nro",v));
 assert(mm_save_version("test.nro","v1.2.4"));mm_local_version("test.nro",v);assert(!strcmp(v,"v1.2.4"));
 f=fopen("test.nro","ab");assert(f);fputc(0,f);fclose(f);mm_local_version("test.nro",v);assert(!strcmp(v,"1.2.3"));
}
static void transaction(void){
 mkdir("app",0777);MMFile fs[2];MMJob j={0};j.k=0;strcpy(j.target,"app/ouncetube.nro");strcpy(j.release.tag,"v1.2.3");assert(mm_file(&fs[0],j.target));assert(mm_file(&fs[1],"app/libcobalt.img"));
 file(fs[0].final,"old executable");file(fs[1].final,"old resource");file(fs[0].stage,"new executable");file(fs[1].stage,"new resource");file("app/settings.txt","settings");
 assert(mm_commit(&j,fs,2));expect(fs[0].final,"new executable");expect(fs[1].final,"new resource");expect("app/settings.txt","settings");assert(!mm_exists(fs[0].backup)&&!mm_exists(fs[1].backup));
 /* Simulate power loss halfway through a two-file replacement. */
 file(fs[0].stage,"next executable");file(fs[1].stage,"next resource");file("app/ouncetube.nro.nuplay-txn","NUPLAY-MM1 3\n");
 assert(!rename(fs[0].final,fs[0].backup));assert(!rename(fs[1].final,fs[1].backup));assert(!rename(fs[0].stage,fs[0].final));
 assert(mm_recover(j.target,0));expect(fs[0].final,"new executable");expect(fs[1].final,"new resource");assert(!mm_exists(fs[1].stage));assert(!mm_exists("app/ouncetube.nro.nuplay-txn"));
 /* New install interrupted before the second file: roll back the first. */
 remove(fs[0].final);remove(fs[1].final);file(fs[0].final,"partial install");file(fs[1].stage,"staged resource");file("app/ouncetube.nro.nuplay-txn","NUPLAY-MM1 0\n");
 assert(mm_recover(j.target,0));assert(!mm_exists(fs[0].final)&&!mm_exists(fs[1].stage));expect("app/settings.txt","settings");
}
static void con_release(void){
 MMRelease r;const char *stable="{\"tag_name\":\"v1.0.0\",\"draft\":false,\"prerelease\":false,\"assets\":[{\"name\":\"con-nx2.nro\",\"size\":256,\"browser_download_url\":\"https://github.com/amariscalc/Con-NX2/releases/download/v1.0.0/con-nx2.nro\",\"digest\":\"sha256:0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}]}";
 assert(mm_parse_release(MM_CON,stable,strlen(stable),&r)&&r.state==MM_OK&&!r.zip&&!strcmp(r.name,"con-nx2.nro"));
 assert(!mm_nro_name(MM_CON,"con-nx2-combined.nro")&&!mm_zip_asset(MM_CON,"con-nx2-switch2.zip"));
 char buf[1024];strcpy(buf,stable);char *x=strstr(buf,"sha256:");x[0]='x';assert(mm_parse_release(MM_CON,buf,strlen(buf),&r)&&r.state==MM_NO_ASSET);
 strcpy(buf,stable);x=strstr(buf,"prerelease\":false");memcpy(x+12,"true ",5);assert(!mm_parse_release(MM_CON,buf,strlen(buf),&r));
}
int main(void){con_release();metadata();cloud_metadata();moonlight();release_history();platform();archives();transaction();puts("App manager: release, platform selection, version, ZIP, CRC, cancellation, transactional recovery PASS");return 0;}
