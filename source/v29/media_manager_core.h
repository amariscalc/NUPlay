#ifndef NUPLAY_MEDIA_MANAGER_CORE_H
#define NUPLAY_MEDIA_MANAGER_CORE_H
/* Portable, bounded release metadata, version and package handling. No network or UI. */
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <zlib.h>

#define MM_LIMIT (512ULL*1024*1024)
#define MM_JSON_LIMIT (512*1024)
#define MM_PATH 800
#define MM_VERSION 64
#define MM_URL 1024
enum {MM_MULTIMEDIA,MM_CLOUD};
enum {MM_OUNCETUBE,MM_KAITUBE,MM_KAIVIDEO,MM_KAIPLAYER,MM_KAIRADIO,MM_GREEN,MM_GEFORCE,MM_AKIRA,MM_MOONLIGHT,MM_CON};
typedef struct { const char *repo,*prefix,*name,*dest; int companion,group; const char *exact_nro; } MMSource;
static const MMSource mm_sources[]={
 {"nyathea/ouncetube","ouncetube","OunceTube","/switch/ouncetube/ouncetube.nro",1,MM_MULTIMEDIA,NULL},
 {"Sank-kab/KaiTube","kaitube","KaiTube","/switch/KaiTube.nro",0,MM_MULTIMEDIA,NULL},
 {"mizuiroame/kaivideo","kaivideo","KaiVideo","/switch/kaivideo/KaiVideo.nro",0,MM_MULTIMEDIA,NULL},
 {"mizuiroame/kaiplayer","kaiplayer","KaiPlayer","/switch/kaiplayer/KaiPlayer.nro",0,MM_MULTIMEDIA,NULL},
 {"mizuiroame/kairadio","kairadio","KaiRadio","/switch/kairadio/KaiRadio.nro",0,MM_MULTIMEDIA,NULL},
 {"davidkalil10/green-nx_switch-2","green-nx","Xbox Cloud Gaming","/switch/green-nx/green-nx-switch2.nro",0,MM_CLOUD,"green-nx-switch2.nro"},
 {"davidkalil10/Switch2NOW","SwitchNOW","GeForce NOW","/switch/SwitchNOW/SwitchNOW-switch2.nro",0,MM_CLOUD,"SwitchNOW-switch2.nro"},
 {"chiaki-ng/akira-ounce","akira","PlayStation Remote Play","/switch/akira/akira.nro",0,MM_CLOUD,"akira.nro"},
 {"davidkalil10/super-moonlight-nx2","moonlight-nx2","Moonlight / Sunshine","/switch/moonlight-nx2/moonlight-nx2.nro",0,MM_CLOUD,"moonlight-nx2.nro"},
 {"amariscalc/Con-NX2","con-nx2","PS Plus Cloud Gaming","/switch/con-nx2/con-nx2.nro",0,MM_CLOUD,"con-nx2.nro"}
};
#define MM_COUNT ((int)(sizeof(mm_sources)/sizeof(*mm_sources)))
#define MM_ALL_MASK ((1<<MM_COUNT)-1)
static int mm_group_mask(int group){int mask=0;for(int k=0;k<MM_COUNT;k++)if(mm_sources[k].group==group)mask|=1<<k;return mask;}
enum {MM_UNKNOWN,MM_OK,MM_NO_ASSET,MM_ERROR};
typedef struct {int state,zip; uint64_t size; char tag[MM_VERSION],name[256],url[MM_URL],digest[65],sums[MM_URL];} MMRelease;

/* A small JSON tokenizer. Object members and array entries are walked structurally, never by substring. */
typedef struct {size_t a,b; int next,n; char type;} MMToken;
typedef struct {const char *s; size_t len,p; MMToken *t; int used,cap;} MMJson;
static void mm_ws(MMJson *j){while(j->p<j->len&&isspace((unsigned char)j->s[j->p]))j->p++;}
static int mm_json_value(MMJson *j,int depth){
 mm_ws(j);if(depth>32||j->p>=j->len||j->used>=j->cap)return -1;
 int i=j->used++;MMToken *t=&j->t[i];t->a=j->p;t->type=j->s[j->p++];
 if(t->type=='{'||t->type=='['){char end=t->type=='{'?'}':']';mm_ws(j);
  if(j->p<j->len&&j->s[j->p]==end)j->p++;
  else for(;;){int k=mm_json_value(j,depth+1);if(k<0)return -1;t->n++;mm_ws(j);
   if(t->type=='{'){if(j->t[k].type!='"'||j->p>=j->len||j->s[j->p++]!=':')return -1;if(mm_json_value(j,depth+1)<0)return -1;t->n++;mm_ws(j);}
   if(j->p>=j->len)return -1;
   char c=j->s[j->p++];if(c==end)break;if(c!=',')return -1;}}
 else if(t->type=='"'){int done=0;while(j->p<j->len){unsigned char c=j->s[j->p++];if(c=='"'){done=1;break;}if(c<32)return -1;if(c=='\\'){if(j->p>=j->len)return -1;c=j->s[j->p++];if(c=='u'){for(int z=0;z<4;z++)if(j->p>=j->len||!isxdigit((unsigned char)j->s[j->p++]))return -1;}else if(!strchr("\"\\/bfnrt",c))return -1;}}if(!done)return -1;}
 else{while(j->p<j->len&&!strchr(",]} \t\r\n",j->s[j->p]))j->p++;size_t n=j->p-t->a;const char *s=j->s+t->a;
  if(!((n==4&&(!memcmp(s,"true",4)||!memcmp(s,"null",4)))||(n==5&&!memcmp(s,"false",5))||s[0]=='-'||isdigit((unsigned char)s[0])))return -1;}
 t->b=j->p;t->next=j->used;return i;
}
static int mm_key(MMJson *j,int i,const char *key){
 if(i<0||j->t[i].type!='{')return -1;
 for(int k=i+1;k<j->t[i].next;){MMToken *t=&j->t[k];size_t n=t->b-t->a-2;int v=t->next;
  if(strlen(key)==n&&!memcmp(j->s+t->a+1,key,n))return v;
  k=j->t[v].next;}
 return -1;
}
static int mm_str(MMJson *j,int i,char *out,size_t cap){
 if(i<0||j->t[i].type!='"')return 0;
 MMToken *t=&j->t[i];size_t n=t->b-t->a-2;const char *s=j->s+t->a+1;
 if(!n||n>=cap)return 0;
 for(size_t k=0;k<n;k++)if((unsigned char)s[k]<32||s[k]=='\\'||(unsigned char)s[k]==127)return 0;
 memcpy(out,s,n);out[n]=0;return 1;
}
static int mm_false(MMJson *j,int i){return i>=0&&j->t[i].b-j->t[i].a==5&&!memcmp(j->s+j->t[i].a,"false",5);}
static uint64_t mm_number(MMJson *j,int i){
 if(i<0)return 0;
 const char *p=j->s+j->t[i].a,*end=j->s+j->t[i].b;uint64_t n=0;
 for(;p<end;p++){if(*p<'0'||*p>'9'||n>(UINT64_MAX-9)/10)return 0;n=n*10+(unsigned)(*p-'0');}return n;
}
static int mm_safe_value(const char *s){
 if(!*s)return 0;
 for(;*s;s++)if(!isalnum((unsigned char)*s)&&!strchr("-_.+",*s))return 0;
 return 1;
}
static int mm_suffix(const char *name,const char *ext){size_t n=strlen(name),e=strlen(ext);return n>=e&&!strcasecmp(name+n-e,ext);}
static int mm_nro_name(int k,const char *name){if(k==MM_MOONLIGHT&&!strcasecmp(name,"super-moonlight-nx2.nro"))return 1;return mm_sources[k].exact_nro?!strcasecmp(name,mm_sources[k].exact_nro):!strncasecmp(name,mm_sources[k].prefix,strlen(mm_sources[k].prefix))&&mm_suffix(name,".nro");}
/* The Switch 2 forks publish both platforms. Accept only the explicit Switch 2 asset;
 * ZIP fallback is allowed only with an explicitly platform-labelled archive. */
static int mm_zip_asset(int k,const char *name){
 if(!mm_suffix(name,".zip")||!strncasecmp(name,"Source",6))return 0;
 if(k==MM_MOONLIGHT)return !strncasecmp(name,"super-moonlight-nx2-",20)&&mm_suffix(name,"-switch2.zip");
 if(k==MM_CON)return 0; /* Official stable Con release exposes the exact NRO directly. */
 if(strncasecmp(name,mm_sources[k].prefix,strlen(mm_sources[k].prefix)))return 0;
 if(mm_sources[k].group!=MM_CLOUD)return 1;
 return mm_suffix(name,"-switch2.zip")||mm_suffix(name,"_switch2.zip")||
        (k==MM_AKIRA&&!strncasecmp(name,"akira-ounce-",12)&&!mm_suffix(name,"-debug-symbols.zip"));
}
static int mm_asset_url(int k,const char *url,const char *tag,const char *name){
 char expect[MM_URL];int n=snprintf(expect,sizeof(expect),"https://github.com/%s/releases/download/%s/%s",mm_sources[k].repo,tag,name);
 return n>0&&(size_t)n<sizeof(expect)&&!strcasecmp(url,expect);
}
static int mm_hex(const char *s){if(strlen(s)!=64)return 0;for(int i=0;i<64;i++)if(!isxdigit((unsigned char)s[i]))return 0;return 1;}
static int mm_release_object(int k,MMJson j,int root,MMRelease *r){
 memset(r,0,sizeof(*r));r->state=MM_ERROR;
 MMToken *t=j.t;
 if(t[root].type!='{'||!mm_false(&j,mm_key(&j,root,"draft"))||!mm_false(&j,mm_key(&j,root,"prerelease"))||!mm_str(&j,mm_key(&j,root,"tag_name"),r->tag,sizeof(r->tag))||!mm_safe_value(r->tag))return 0;
 int a=mm_key(&j,root,"assets"),rank=0,ambiguous=0;
 if(a<0||t[a].type!='[')return 0;
 r->state=MM_NO_ASSET;
 for(int i=a+1;i<t[a].next;i=t[i].next){
  char name[256],url[MM_URL],hash[80]="";uint64_t size=mm_number(&j,mm_key(&j,i,"size"));
  if(!size||!mm_str(&j,mm_key(&j,i,"name"),name,sizeof(name))||!mm_safe_value(name)||!mm_str(&j,mm_key(&j,i,"browser_download_url"),url,sizeof(url))||!mm_asset_url(k,url,r->tag,name))continue;
  if((!strcasecmp(name,"SHA256SUMS")||!strcasecmp(name,"SHA256SUMS.txt"))&&size<=65536){snprintf(r->sums,sizeof(r->sums),"%s",url);continue;}
  int z=mm_nro_name(k,name)?(mm_sources[k].companion?1:3):mm_zip_asset(k,name)?(mm_sources[k].companion?3:2):0;
  /* Upstream publishes two names for the same Moonlight client. Prefer the canonical NRO. */
  if(k==MM_MOONLIGHT&&z==3&&!strcasecmp(name,mm_sources[k].exact_nro))z=4;
  if(!z||size>MM_LIMIT||z<rank)continue;
  if(z==rank){ambiguous=1;continue;}
  rank=z;ambiguous=0;r->zip=mm_suffix(name,".zip");r->size=size;
  snprintf(r->name,sizeof(r->name),"%s",name);snprintf(r->url,sizeof(r->url),"%s",url);r->digest[0]=0;
  if(mm_str(&j,mm_key(&j,i,"digest"),hash,sizeof(hash))&&!strncmp(hash,"sha256:",7)&&mm_hex(hash+7))memcpy(r->digest,hash+7,65);
 }
 /* OunceTube needs its paired resource; a bare NRO is not a complete official installation. */
 if(rank&&!ambiguous&&(!mm_sources[k].companion||r->zip)&&(k!=MM_CON||r->digest[0]||r->sums[0]))r->state=MM_OK;
 return r->state!=MM_ERROR;
}
/* List fallback is deliberately bounded. GitHub returns releases newest first;
 * skip drafts/prereleases and incompatible/ambiguous assets, never guess a filename. */
static int mm_parse_releases(int k,const char *s,size_t len,int list,MMRelease *r,int *entries){
 memset(r,0,sizeof(*r));r->state=MM_ERROR;if(entries)*entries=0;
 if(k<0||k>=MM_COUNT||!len||len>MM_JSON_LIMIT)return 0;
 int cap=(int)(len/2+4);MMToken *t=calloc((size_t)cap,sizeof(*t));if(!t)return 0;
 MMJson j={s,len,0,t,0,cap};int root=mm_json_value(&j,0);mm_ws(&j);
 if(root<0||j.p!=len||t[0].type!=(list?'[':'{'))goto end;
 if(!list)mm_release_object(k,j,root,r);
 else{
  r->state=MM_NO_ASSET;
  for(int i=root+1;i<t[root].next;i=t[i].next){
   if(entries)(*entries)++;
   MMRelease candidate;
   if(mm_release_object(k,j,i,&candidate)&&candidate.state==MM_OK){*r=candidate;break;}
  }
 }
 end:free(t);return r->state!=MM_ERROR;
}
static int mm_parse_release(int k,const char *s,size_t len,MMRelease *r){return mm_parse_releases(k,s,len,0,r,NULL);}
/* Numeric release tags, with explicit pre/rc stages and Switch 2 platform suffix.
 * Unknown formats remain unknown, never trigger replacement automatically. */
typedef struct {unsigned part[4],stage,serial;} MMVersion;
static int mm_uint(const char **p,unsigned *out){
 if(!isdigit((unsigned char)**p))return 0;
 unsigned n=0;while(isdigit((unsigned char)**p)){if(n>10000000)return 0;n=n*10+(unsigned)(*(*p)++-'0');}*out=n;return 1;
}
static int mm_parts(const char *p,MMVersion *v){
 memset(v,0,sizeof(*v));v->stage=2;if(*p=='v'||*p=='V')p++;
 for(int i=0;i<4;i++){if(!mm_uint(&p,&v->part[i]))return 0;if(*p!='.')break;if(i==3)return 0;p++;}
 if(!strncmp(p,"pre",3)){v->stage=0;p+=3;if(!mm_uint(&p,&v->serial))return 0;}
 else if(!strncmp(p,"-rc.",4)){v->stage=1;p+=4;if(!mm_uint(&p,&v->serial))return 0;}
 if(!strcasecmp(p,"-switch2"))p+=8;
 return !*p;
}
static int mm_compare(const char *current,const char *latest){ /* 2 unknown, -1 update, 0 same, 1 installed newer */
 if(*current&&!strcasecmp(current,latest))return 0;
 MMVersion a,b;if(!mm_parts(current,&a)||!mm_parts(latest,&b))return 2;
 for(int i=0;i<4;i++)if(a.part[i]!=b.part[i])return a.part[i]<b.part[i]?-1:1;
 if(a.stage!=b.stage)return a.stage<b.stage?-1:1;
 return a.serial==b.serial?0:a.serial<b.serial?-1:1;
}
static uint16_t mm_le16(const unsigned char *p){return (uint16_t)(p[0]|(unsigned)p[1]<<8);}
static uint32_t mm_le32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t mm_le64(const unsigned char *p){return mm_le32(p)|(uint64_t)mm_le32(p+4)<<32;}
static int mm_at(FILE *f,uint64_t pos,void *b,size_t n){return pos<=INT64_MAX&&!fseeko(f,(off_t)pos,SEEK_SET)&&fread(b,1,n,f)==n;}
static int mm_nro_version(const char *path,char out[MM_VERSION]){
 out[0]=0;FILE *f=fopen(path,"rb");if(!f)return 0;
 unsigned char h[40],a[40],v[16];int ok=0;uint64_t size=0,end=0,nacp=0,n=0;
 if(fseeko(f,0,SEEK_END)||ftello(f)<128)goto done;
 size=(uint64_t)ftello(f);
 if(!mm_at(f,16,h,16)||memcmp(h,"NRO0",4))goto done;
 end=mm_le32(h+8);if(end<128||end>size)goto done;ok=1;
 if(size-end<40||!mm_at(f,end,a,40)||memcmp(a,"ASET",4))goto done;
 nacp=mm_le64(a+24);n=mm_le64(a+32);
 if(n<0x3070||nacp>size-end||n>size-end-nacp||!mm_at(f,end+nacp+0x3060,v,16))goto done;
 size_t z=0;while(z<sizeof(v)&&v[z]){if(v[z]<32||v[z]>126)goto done;z++;}
 memcpy(out,v,z);out[z]=0;
 done:fclose(f);return ok;
}
/* libounce/ounce-hbmenu's Switch 2 startup marker. Read at most the first
 * page, after MOD0 and up to eight 12-byte extension records. A filename,
 * NACP version or installation sidecar alone does not establish platform. */
static int mm_switch2_nro(const char *path){
 unsigned char p[4096];FILE *f=fopen(path,"rb");if(!f)return 0;
 size_t n=fread(p,1,sizeof(p),f);
 int seek=fseeko(f,0,SEEK_END);off_t actual=seek?-1:ftello(f);fclose(f);
 if(n<128||memcmp(p+16,"NRO0",4))return 0;
 uint32_t end=mm_le32(p+24),mod=mm_le32(p+4);
 if(end<128||actual<0||(uint64_t)actual<end||mod>n||n-mod<28||mod>end||end-mod<28||memcmp(p+mod,"MOD0",4))return 0;
 size_t at=(size_t)mod+28;
 for(int i=0;i<8;i++,at+=12){
  if(at>n||n-at<12||at>end||end-at<12)return 0;
  if(!memcmp(p+at,"OUN0",4))return mm_le32(p+at+4)==2&&mm_le32(p+at+8)==1;
  if(memcmp(p+at,"LNY",3))return 0;
 }
 return 0;
}
static int mm_platform_ok(int k,const char *path){
 return k>=0&&k<MM_COUNT&&mm_switch2_nro(path);
}
static int mm_path_suffix(char *out,size_t cap,const char *path,const char *suffix){int n=snprintf(out,cap,"%s%s",path,suffix);return n>0&&(size_t)n<cap;}
static int mm_regular(const char *path,struct stat *st){return !stat(path,st)&&S_ISREG(st->st_mode);}
static int mm_exists(const char *path){struct stat st;return !stat(path,&st);}
static int mm_local_version(const char *path,char out[MM_VERSION]){
 mm_nro_version(path,out);char side[MM_PATH],tag[MM_VERSION],nacp[MM_VERSION],current[MM_VERSION];struct stat st;unsigned long long z;long long mt;
 snprintf(current,sizeof(current),"%s",out);
 if(!mm_regular(path,&st)||!mm_path_suffix(side,sizeof(side),path,".nuplay-version"))return 0;
 FILE *f=fopen(side,"r");if(!f)return 0;
 int recorded=fscanf(f,"%llu %lld %63s %63s",&z,&mt,tag,nacp)==4&&z==(unsigned long long)st.st_size&&mt==(long long)st.st_mtime&&mm_safe_value(tag)&&!strcmp(nacp,current[0]?current:"-");
 if(recorded)snprintf(out,MM_VERSION,"%s",tag);
 fclose(f);return recorded;
}
/* An incompatible local binary is kept visible for explicit repair, but
 * cannot be considered a valid installed version or launched. */
static void mm_app_version(int k,const char *path,char out[MM_VERSION]){
 mm_local_version(path,out);
 if(!mm_platform_ok(k,path))out[0]=0;
}
static int mm_sync(FILE *f){int ok=!fflush(f);if(ok&&fsync(fileno(f))&&errno!=ENOSYS&&errno!=EINVAL)ok=0;if(fclose(f))ok=0;return ok;}
static int mm_save_version(const char *path,const char *tag){
 char side[MM_PATH],tmp[MM_PATH],v[MM_VERSION];struct stat st;
 if(!mm_regular(path,&st)||!mm_path_suffix(side,sizeof(side),path,".nuplay-version")||!mm_path_suffix(tmp,sizeof(tmp),side,".tmp"))return 0;
 mm_nro_version(path,v);FILE *f=fopen(tmp,"w");if(!f)return 0;
 int ok=fprintf(f,"%llu %lld %s %s\n",(unsigned long long)st.st_size,(long long)st.st_mtime,tag,mm_safe_value(v)?v:"-")>0;
 if(!mm_sync(f))ok=0;
 if(ok&&rename(tmp,side))ok=0;
 if(!ok)remove(tmp);
 return ok;
}
/* ZIP central-directory reader. Only stored/deflate, no encryption, Zip64, links, absolute or traversal names.
 * Extract explicitly selected entries to fixed staging paths, never to archive-provided paths. */
typedef struct {uint32_t local,packed,size,crc;uint16_t method,flags;char name[256];} MMZipEntry;
static int mm_zip_name(const char *s){
 if(!*s||*s=='/'||strchr(s,'\\')||strchr(s,':'))return 0;
 for(const char *p=s;*p;){const char *q=strchr(p,'/');size_t n=q?(size_t)(q-p):strlen(p);
  if(!n||(n==1&&p[0]=='.')||(n==2&&p[0]=='.'&&p[1]=='.'))return 0;
  for(size_t i=0;i<n;i++)if((unsigned char)p[i]<32||(unsigned char)p[i]==127)return 0;
  if(!q)break;
  p=q+1;
 }return 1;
}
static int mm_zip_find(FILE *f,int k,MMZipEntry e[2]){
 if(fseeko(f,0,SEEK_END)||ftello(f)<22)return 0;
 uint64_t size=(uint64_t)ftello(f);size_t tail=(size_t)(size<65557?size:65557);unsigned char *b=malloc(tail);if(!b)return 0;
 if(!mm_at(f,size-tail,b,tail)){free(b);return 0;}
 size_t pos=tail-22;for(;;){if(mm_le32(b+pos)==0x06054b50&&pos+22+mm_le16(b+pos+20)==tail)break;if(!pos){free(b);return 0;}pos--;}
 unsigned char *p=b+pos;uint16_t count=mm_le16(p+10);uint32_t len=mm_le32(p+12),off=mm_le32(p+16);
 int ok=!mm_le16(p+4)&&!mm_le16(p+6)&&mm_le16(p+8)==count&&count>0&&count<=4096&&(uint64_t)off+len<=size-tail+pos;free(b);if(!ok)return 0;
 unsigned got=0;uint64_t at=off,limit=(uint64_t)off+len;memset(e,0,2*sizeof(*e));
 for(unsigned i=0;i<count;i++){
  unsigned char h[46];if(at>limit||limit-at<sizeof(h)||!mm_at(f,at,h,sizeof(h))||mm_le32(h)!=0x02014b50)return 0;
  unsigned nl=mm_le16(h+28),xl=mm_le16(h+30),cl=mm_le16(h+32);if(!nl||nl>=256||limit-at<46ULL+nl+xl+cl)return 0;
  char name[256];if(!mm_at(f,at+46,name,nl)||memchr(name,0,nl))return 0;name[nl]=0;at+=46ULL+nl+xl+cl;
  if(!mm_zip_name(name)||((mm_le32(h+38)>>16)&0170000)==0120000)return 0;
  const char *base=strrchr(name,'/');base=base?base+1:name;
  int which=mm_nro_name(k,base)?0:mm_sources[k].companion&&!strcasecmp(base,"libcobalt.img")?1:-1;
  if(which<0)continue;
  if(mm_sources[k].companion&&strncasecmp(name,"switch/ouncetube/",17))return 0;
  if(got&(1u<<which))return 0;
  got|=1u<<which;
  MMZipEntry *z=&e[which];z->method=mm_le16(h+10);z->flags=mm_le16(h+8);z->crc=mm_le32(h+16);z->packed=mm_le32(h+20);z->size=mm_le32(h+24);z->local=mm_le32(h+42);memcpy(z->name,name,nl+1);
  if(z->flags&1||mm_le16(h+34)||!z->packed||!z->size||z->size>MM_LIMIT||z->packed>MM_LIMIT||(z->method!=0&&z->method!=8)||z->local>=off||(uint64_t)z->local+30+z->packed>off)return 0;
  if(z->method==0&&z->packed!=z->size)return 0;
 }
 return at==limit&&got==(mm_sources[k].companion?3u:1u)&&((uint64_t)e[0].size+e[1].size)<=MM_LIMIT;
}
typedef int (*MMCancel)(void *);
static int mm_zip_extract(FILE *zip,const MMZipEntry *e,const char *dest,MMCancel cancel,void *arg){
 unsigned char h[30];if(!mm_at(zip,e->local,h,sizeof(h))||mm_le32(h)!=0x04034b50||mm_le16(h+6)!=e->flags||mm_le16(h+8)!=e->method)return 0;
 unsigned nl=mm_le16(h+26),xl=mm_le16(h+28);char name[256];if(nl!=strlen(e->name)||!mm_at(zip,(uint64_t)e->local+30,name,nl)||memcmp(name,e->name,nl)||fseeko(zip,(off_t)((uint64_t)e->local+30+nl+xl),SEEK_SET))return 0;
 FILE *f=fopen(dest,"wb");if(!f)return 0;
 unsigned char *in=malloc(65536),*out=malloc(65536);z_stream z={0};int init=0,ok=0,ended=0;uint64_t left=e->packed,written=0;uLong crc=crc32(0L,Z_NULL,0);
 if(!in||!out)goto end;
 if(e->method==8){if(inflateInit2(&z,-MAX_WBITS)!=Z_OK)goto end;init=1;}
 while(left){
  if(cancel&&cancel(arg))goto end;
  size_t n=left>65536?65536:(size_t)left;if(fread(in,1,n,zip)!=n)goto end;left-=n;
  if(!init){if(written+n>e->size||fwrite(in,1,n,f)!=n)goto end;crc=crc32(crc,in,(uInt)n);written+=n;continue;}
  z.next_in=in;z.avail_in=(uInt)n;
  do{z.next_out=out;z.avail_out=65536;uInt before=z.avail_in;int rc=inflate(&z,Z_NO_FLUSH);size_t nout=65536-z.avail_out;
   if(written+nout>e->size||fwrite(out,1,nout,f)!=nout)goto end;
   crc=crc32(crc,out,(uInt)nout);written+=nout;
   if(rc==Z_STREAM_END){if(left||z.avail_in)goto end;ended=1;break;}
   /* No input and no pending output: fetch the next compressed block. */
   if(rc==Z_BUF_ERROR&&!z.avail_in&&!nout&&left)break;
   if(rc!=Z_OK||(before==z.avail_in&&!nout))goto end;
   if(cancel&&cancel(arg))goto end;
  }while(z.avail_in||!z.avail_out);
 }
 ok=(!init||ended)&&written==e->size&&crc==e->crc;
 end:if(init)inflateEnd(&z);free(in);free(out);if(!mm_sync(f))ok=0;if(!ok)remove(dest);return ok;
}
#endif
