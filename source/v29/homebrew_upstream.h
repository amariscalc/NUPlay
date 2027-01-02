#ifndef NX2_HOMEBREW_UPSTREAM_H
#define NX2_HOMEBREW_UPSTREAM_H
#include "media_manager_core.h"
#include "homebrew_metadata.h"
typedef struct {char repo[256], asset[256];} HbUpstream;
static int hb_repo_valid(const char *s){
 if(!s||strlen(s)>=256)return 0;
 const char *slash=strchr(s,'/');
 if(!slash||slash==s||!slash[1]||strchr(slash+1,'/'))return 0;
 for(const char *p=s;*p;p++)if(p!=slash&&!isalnum((unsigned char)*p)&&!strchr("-_.",*p))return 0;
 return slash-s<=39&&strcmp(slash+1,".")&&strcmp(slash+1,"..")&&s[0]!='.';
}
static int hb_repo_url(const char *url,char out[256]){
 const char *prefix="https://github.com/";
 if(!url||strncasecmp(url,prefix,strlen(prefix)))return 0;
 const char *p=url+strlen(prefix);size_t n=strlen(p);
 if(n&&p[n-1]=='/')n--;
 if(n>=256)return 0;
 memcpy(out,p,n);out[n]=0;
 return hb_repo_valid(out);
}
/* Candidates are suggestions only: caller must obtain explicit confirmation.
 * Never infer official ownership solely from a matching filename. */
static int hb_candidates(const char *json,size_t len,HbUpstream *out,int cap){
 if(!json||!out||cap<=0||!len||len>MM_JSON_LIMIT)return 0;
 int tc=(int)(len/2+4),count=0;MMToken *t=calloc((size_t)tc,sizeof(*t));if(!t)return 0;
 MMJson j={json,len,0,t,0,tc};int root=mm_json_value(&j,0);mm_ws(&j);
 if(root<0||j.p!=len)goto done;
 int a=mm_key(&j,root,"items");if(a<0||t[a].type!='[')goto done;
 for(int i=a+1;i<t[a].next&&count<cap;i=t[i].next){
  char repo[256],url[MM_URL],canonical[256];
  if(!mm_false(&j,mm_key(&j,i,"fork"))||!mm_false(&j,mm_key(&j,i,"archived"))||
     !mm_str(&j,mm_key(&j,i,"full_name"),repo,sizeof(repo))||!hb_repo_valid(repo)||
     !mm_str(&j,mm_key(&j,i,"html_url"),url,sizeof(url))||!hb_repo_url(url,canonical)||strcasecmp(repo,canonical))continue;
  memset(&out[count],0,sizeof(out[count]));strcpy(out[count++].repo,repo);
 }
done:free(t);return count;
}
/* Only a confirmed exact asset is accepted. ZIP member selection and
 * platform verification must occur before any installation. */
static int hb_release(const HbUpstream *u,const char *json,size_t len,MMRelease *r){
 memset(r,0,sizeof(*r));r->state=MM_ERROR;
 if(!u||!hb_repo_valid(u->repo)||!mm_safe_value(u->asset)||(!mm_suffix(u->asset,".nro")&&!mm_suffix(u->asset,".zip"))||!json||!len||len>MM_JSON_LIMIT)return 0;
 int tc=(int)(len/2+4);MMToken *t=calloc((size_t)tc,sizeof(*t));if(!t)return 0;
 MMJson j={json,len,0,t,0,tc};int root=mm_json_value(&j,0);mm_ws(&j);
 if(root<0||j.p!=len||!mm_false(&j,mm_key(&j,root,"draft"))||!mm_false(&j,mm_key(&j,root,"prerelease"))||!mm_str(&j,mm_key(&j,root,"tag_name"),r->tag,sizeof(r->tag))||!mm_safe_value(r->tag))goto done;
 int a=mm_key(&j,root,"assets");if(a<0||t[a].type!='[')goto done;
 r->state=MM_NO_ASSET;int matches=0;
 for(int i=a+1;i<t[a].next;i=t[i].next){
  char name[256],url[MM_URL],expect[MM_URL],hash[80];
  if(!mm_str(&j,mm_key(&j,i,"name"),name,sizeof(name))||strcmp(name,u->asset))continue;
  uint64_t size=mm_number(&j,mm_key(&j,i,"size"));
  int n=snprintf(expect,sizeof(expect),"https://github.com/%s/releases/download/%s/%s",u->repo,r->tag,name);
  if(!size||size>MM_LIMIT||n<0||n>=MM_URL||!mm_str(&j,mm_key(&j,i,"browser_download_url"),url,sizeof(url))||strcmp(url,expect))continue;
  matches++;r->size=size;r->zip=mm_suffix(name,".zip");strcpy(r->name,name);strcpy(r->url,url);r->digest[0]=0;
  if(mm_str(&j,mm_key(&j,i,"digest"),hash,sizeof(hash))&&!strncmp(hash,"sha256:",7)&&mm_hex(hash+7))memcpy(r->digest,hash+7,65);
 }
 if(matches==1)r->state=MM_OK;
done:free(t);return r->state!=MM_ERROR;
}

/* Enumerate eligible release assets for explicit user selection. Each
 * candidate is checked by the same parser used for normal updates. */
static int hb_release_assets(const HbUpstream *u,const char *json,size_t len,MMRelease *out,int cap){
 if(!u||!hb_repo_valid(u->repo)||!json||!len||len>MM_JSON_LIMIT||!out||cap<=0)return 0;
 int tc=(int)(len/2+4),count=0;MMToken *t=calloc((size_t)tc,sizeof(*t));if(!t)return 0;
 MMJson j={json,len,0,t,0,tc};int root=mm_json_value(&j,0);mm_ws(&j);
 if(root<0||j.p!=len)goto done;
 int a=mm_key(&j,root,"assets");if(a<0||t[a].type!='[')goto done;
 for(int i=a+1;i<t[a].next&&count<cap;i=t[i].next){
  HbUpstream candidate=*u;
  if(!mm_str(&j,mm_key(&j,i,"name"),candidate.asset,sizeof(candidate.asset)))continue;
  if(!mm_safe_value(candidate.asset)||(!mm_suffix(candidate.asset,".nro")&&!mm_suffix(candidate.asset,".zip")))continue;
  MMRelease r;if(hb_release(&candidate,json,len,&r)&&r.state==MM_OK)out[count++]=r;
 }
done:free(t);return count;
}

#endif
