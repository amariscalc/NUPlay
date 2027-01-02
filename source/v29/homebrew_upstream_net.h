#ifndef NX2_HOMEBREW_UPSTREAM_NET_H
#define NX2_HOMEBREW_UPSTREAM_NET_H
#include "homebrew_upstream.h"
#include "media_manager_net.h"
#ifdef NX2_NET
/* Called on a background worker holding the existing media network lock.
 * The caller owns CURL and MMJob; no independent socket or TLS lifecycle. */
static int hb_search_online(CURL *c,MMJob *job,const HbMetadata *meta,HbUpstream *out,int cap){
 if(!meta||!meta->title[0]||cap<=0)return 0;
 char query[600],url[2048];size_t n=0;
 /* Avoid GitHub search operators embedded in untrusted NACP fields. */
 for(const unsigned char *p=(const unsigned char*)meta->title;*p&&n<sizeof(query)-32;p++){
  if((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-'||*p=='_')query[n++]=(char)*p;
  else if(n&&query[n-1]!=' ')query[n++]=' ';
 }
 while(n&&query[n-1]==' ')n--;
 if(!n)return 0;
 memcpy(query+n," in:name",9);
 char *encoded=curl_easy_escape(c,query,0);if(!encoded)return -1;
 int z=snprintf(url,sizeof(url),"https://api.github.com/search/repositories?q=%s&per_page=10",encoded);
 curl_free(encoded);if(z<0||(size_t)z>=sizeof(url))return -1;
 char *json=malloc(MM_JSON_LIMIT+1);if(!json)return -1;
 MMReceive recv={.j=job,.mem=json,.cap=MM_JSON_LIMIT+1,.limit=MM_JSON_LIMIT};long code=0;
 int count=mm_get(c,url,&recv,&code)?hb_candidates(json,recv.len,out,cap):-1;
 free(json);return count;
}
static int hb_check_online(CURL *c,MMJob *job,const HbUpstream *u,MMRelease *r,MMRelease *assets,int cap,int *count){
 *count=0;
 memset(r,0,sizeof(*r));r->state=MM_ERROR;
 if(!u||!hb_repo_valid(u->repo))return 0;
 char url[MM_URL];int z=snprintf(url,sizeof(url),"https://api.github.com/repos/%s/releases/latest",u->repo);
 if(z<0||(size_t)z>=sizeof(url))return 0;
 char *json=malloc(MM_JSON_LIMIT+1);if(!json)return 0;
 MMReceive recv={.j=job,.mem=json,.cap=MM_JSON_LIMIT+1,.limit=MM_JSON_LIMIT};long code=0;
 int ok=mm_get(c,url,&recv,&code)&&hb_release(u,json,recv.len,r);
 if(ok&&r->state==MM_NO_ASSET)*count=hb_release_assets(u,json,recv.len,assets,cap);
 if(!ok)r->state=code==404?MM_NO_ASSET:MM_ERROR;
 free(json);return r->state!=MM_ERROR;
}
#endif
#endif
