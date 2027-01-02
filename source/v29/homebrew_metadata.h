#ifndef NX2_HOMEBREW_METADATA_H
#define NX2_HOMEBREW_METADATA_H
#include "homebrew.h"
#include <limits.h>
typedef struct {
 char title[513], author[257], version[17];
 uint64_t icon_offset, icon_size;
} HbMetadata;
static inline uint64_t hb_le(const unsigned char *p,unsigned n){
 uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;
}
static inline int hb_asset_range(uint64_t base,uint64_t off,uint64_t size,uint64_t end){
 return off>=56 && base<=end && off<=end-base && size<=end-base-off;
}
static inline void hb_field(char *out,const unsigned char *in,size_t n){
 size_t i=0;for(;i<n&&in[i];i++)out[i]=in[i]<32?' ':(char)in[i];out[i]=0;
}
/* NRO ASET offsets are relative to the asset header, not the NRO start.
 * preferred_language uses the NACP language index (0..15). */
static inline int hb_metadata(const char *path,unsigned preferred_language,HbMetadata *m){
 memset(m,0,sizeof(*m));
 if(!hb_valid(path))return 0;
 FILE *f=fopen(path,"rb");if(!f)return 0;
 unsigned char h[32],a[56],nacp[0x3070];int ok=0;
 if(fread(h,1,sizeof(h),f)!=sizeof(h))goto done;
 uint64_t base=hb_le(h+24,4);
 if(fseek(f,0,SEEK_END))goto done;
 long end=ftell(f);
 if(end<0||base>(uint64_t)end||base>LONG_MAX||(uint64_t)end-base<sizeof(a))goto done;
 if(fseek(f,(long)base,SEEK_SET)||fread(a,1,sizeof(a),f)!=sizeof(a)||memcmp(a,"ASET",4)||hb_le(a+4,4)!=0)goto done;
 uint64_t io=hb_le(a+8,8),is=hb_le(a+16,8),no=hb_le(a+24,8),ns=hb_le(a+32,8);
 if(is&&is<=4u*1024u*1024u&&hb_asset_range(base,io,is,(uint64_t)end)){m->icon_offset=base+io;m->icon_size=is;}
 if(ns<sizeof(nacp)||!hb_asset_range(base,no,ns,(uint64_t)end)||fseek(f,(long)(base+no),SEEK_SET)||fread(nacp,1,sizeof(nacp),f)!=sizeof(nacp))goto done;
 unsigned lang=preferred_language<16?preferred_language:0;
 if(!nacp[lang*0x300]){lang=0;while(lang<16&&!nacp[lang*0x300])lang++;}
 if(lang<16){hb_field(m->title,nacp+lang*0x300,512);hb_field(m->author,nacp+lang*0x300+512,256);}
 hb_field(m->version,nacp+0x3060,16);ok=1;
done:
 fclose(f);return ok;
}
/* Read bounded embedded JPEG/PNG bytes for the existing image decoder.
 * Caller owns the returned buffer; missing or invalid icons use fallback. */
static inline unsigned char *hb_icon_read(const char *path,size_t *size){
 if(!size)return NULL;*size=0;HbMetadata m;
 hb_metadata(path,0,&m);
 if(!m.icon_size||m.icon_size>4u*1024u*1024u||m.icon_offset>LONG_MAX)return NULL;
 FILE *f=fopen(path,"rb");if(!f)return NULL;
 size_t n=(size_t)m.icon_size;unsigned char *p=malloc(n);
 int ok=p&&!fseek(f,(long)m.icon_offset,SEEK_SET)&&fread(p,1,n,f)==n;
 fclose(f);
 if(!ok||!((n>=3&&p[0]==0xff&&p[1]==0xd8&&p[2]==0xff)||(n>=8&&!memcmp(p,(const unsigned char[]){0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a},8)))){free(p);return NULL;}
 *size=n;return p;
}
#endif
