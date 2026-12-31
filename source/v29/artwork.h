#include <strings.h>
/* Native metadata and artwork reader. No filesystem extraction. */
#define ART_CAP (4u*1024u*1024u)
#define ART_EDGE 2048
#define THUMB 256
static int image_edge=ART_EDGE;static long long image_pixels;  /* the largest side read, and how many pixels (0: any), pick.h */
#define IMAGE_LARGE(w,h) ((w)>image_edge||(h)>image_edge||(image_pixels&&(long long)(w)*(h)>image_pixels))
#ifdef NX2_STB_IMAGE
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_SIMD
#define STBI_MAX_DIMENSIONS 8192
#include "stb_image.h"
static unsigned char *image_decode(const unsigned char *b,size_t n,int *w,int *h){int c=0;if(!stbi_info_from_memory(b,(int)n,w,h,&c)||*w<1||*h<1||IMAGE_LARGE(*w,*h))return NULL;return stbi_load_from_memory(b,(int)n,w,h,&c,4);}
static void image_free(void *p){stbi_image_free(p);}
#else
#include <jpeglib.h>
#include <png.h>
#include <setjmp.h>
typedef struct {struct jpeg_error_mgr pub;jmp_buf jump;} JError;
typedef struct {struct jpeg_decompress_struct c;JError e;unsigned char *pixels,*row;} JState;
static void jfail(j_common_ptr c){JError *e=(JError*)c->err;longjmp(e->jump,1);}
static unsigned char *image_decode(const unsigned char *b,size_t n,int *w,int *h){
 if(n>=8&&!memcmp(b,"\x89PNG\r\n\x1a\n",8)){png_image p;memset(&p,0,sizeof(p));p.version=PNG_IMAGE_VERSION;if(!png_image_begin_read_from_memory(&p,b,n))return NULL;if(!p.width||!p.height||IMAGE_LARGE((int)p.width,(int)p.height)){png_image_free(&p);return NULL;}p.format=PNG_FORMAT_RGBA;unsigned char *v=malloc(PNG_IMAGE_SIZE(p));if(!v||!png_image_finish_read(&p,NULL,v,0,NULL)){free(v);png_image_free(&p);return NULL;}*w=p.width;*h=p.height;png_image_free(&p);return v;}
 if(n<2||b[0]!=255||b[1]!=216)return NULL;
 JState *s=calloc(1,sizeof(*s));if(!s)return NULL;s->c.err=jpeg_std_error(&s->e.pub);s->e.pub.error_exit=jfail;
 if(setjmp(s->e.jump)){jpeg_destroy_decompress(&s->c);free(s->row);free(s->pixels);free(s);return NULL;}
 jpeg_create_decompress(&s->c);jpeg_mem_src(&s->c,b,n);jpeg_read_header(&s->c,TRUE);if(!s->c.image_width||!s->c.image_height||IMAGE_LARGE((int)s->c.image_width,(int)s->c.image_height))jfail((j_common_ptr)&s->c);
 s->c.out_color_space=JCS_RGB;jpeg_start_decompress(&s->c);*w=s->c.output_width;*h=s->c.output_height;if(s->c.output_components!=3)jfail((j_common_ptr)&s->c);
 s->pixels=malloc((size_t)*w* *h*4);s->row=malloc((size_t)*w*3);if(!s->pixels||!s->row)jfail((j_common_ptr)&s->c);
 while(s->c.output_scanline<s->c.output_height){unsigned y=s->c.output_scanline;JSAMPROW r=s->row;if(jpeg_read_scanlines(&s->c,&r,1)!=1)jfail((j_common_ptr)&s->c);for(int x=0;x<*w;x++){size_t i=((size_t)y* *w+x)*4;memcpy(s->pixels+i,s->row+x*3,3);s->pixels[i+3]=255;}}
 jpeg_finish_decompress(&s->c);jpeg_destroy_decompress(&s->c);free(s->row);unsigned char *v=s->pixels;free(s);return v;}
static void image_free(void *p){free(p);}
#endif
typedef struct {char title[128],publisher[96],display[32],buildid[65];uint64_t id,size;uint32_t version,packages,langs;unsigned kind,standalone,ok,art;uint32_t pixels[THUMB*THUMB];} Artwork;  /* langs: the control data's languages (bit n: nn::settings' language n; 0: not known) */
static void meta_text(char *d,size_t cap,const uint8_t *s,size_t n){if(!n||n>=cap)return;for(size_t i=0;i<n;i++)if(s[i]<32||s[i]==127)return;memcpy(d,s,n);d[n]=0;}
static int image_magic(const uint8_t *b,size_t n){return (n>=2&&b[0]==255&&b[1]==216)||(n>=8&&!memcmp(b,"\x89PNG\r\n\x1a\n",8));}
static void meta_image(Artwork *a,const uint8_t *b,size_t n){if(a->art||!image_magic(b,n))return;int w=0,h=0;unsigned char *v=image_decode(b,n,&w,&h);if(!v)return;int edge=w<h?w:h,ox=(w-edge)/2,oy=(h-edge)/2;for(int y=0;y<THUMB;y++)for(int x=0;x<THUMB;x++){size_t i=((size_t)(oy+y*edge/THUMB)*w+ox+x*edge/THUMB)*4;const unsigned char *q=v+i;a->pixels[y*THUMB+x]=(uint32_t)q[0]|((uint32_t)q[1]<<8)|((uint32_t)q[2]<<16)|((uint32_t)q[3]<<24);}a->art=1;image_free(v);}
/* the localized icons' record (type 0x000A): a language's tag (a byte of length before it) and its image (its size before it), one after the
 * other: the American English one, else the first that can be shown */
static void meta_icons(Artwork *a,const uint8_t *b,size_t n){
 for(int pass=0;pass<2&&!a->art;pass++)for(size_t p=0;p<n&&!a->art;){
  size_t tag=b[p++];if(tag>n-p||n-p-tag<4)break;
  const uint8_t *t=b+p;p+=tag;uint32_t k=le32(b+p);p+=4;if(k>n-p)break;
  if(pass||(tag==5&&!strncasecmp((const char*)t,"en-us",5)))meta_image(a,b+p,k);
  p+=k;}}
/* a package's own facts. words: its name, maker and version too, where none is known yet */
static void meta_block(Artwork *a,const uint8_t *m,uint32_t ms,int words){
 int meta=-1;for(size_t p=0;p+8<=ms;){unsigned typ=m[p]|((unsigned)m[p+1]<<8);uint32_t k=le32(m+p+4);p+=8;if(k>ms-p)break;if(meta<0&&k>=4&&!memcmp(m+p,"META",4))meta=(int)typ;p+=k;}
 /* (the control data, NACP, is the entry after the program's description, META: nx2-flow's menu, nup.cpp; its languages at 0x302C) */
 int zero=meta==0;if(meta<0)meta=0;
 for(size_t p=0;p+8<=ms;){unsigned typ=m[p]|((unsigned)m[p+1]<<8);uint32_t k=le32(m+p+4);p+=8;if(k>ms-p)break;const uint8_t *b=m+p;
  if(words&&!a->langs&&(int)typ==meta+1&&k>=0x3030)a->langs=le32(b+0x302C)&0x3FFFF;
  if((typ==2||typ==3||typ==4)&&image_magic(b,k))meta_image(a,b,k);
  else if(words&&typ==4&&!a->display[0])meta_text(a->display,sizeof(a->display),b,k);
  else if(words&&typ==5&&!a->title[0])meta_text(a->title,sizeof(a->title),b,k);
  else if(words&&typ==6&&!a->publisher[0])meta_text(a->publisher,sizeof(a->publisher),b,k);
  else if(words&&typ==7&&k==32&&!a->buildid[0]){for(unsigned j=0;j<32;j++)snprintf(a->buildid+j*2,3,"%02x",b[j]);}
  p+=k;}
 for(size_t p=0;!a->art&&p+8<=ms;){unsigned typ=m[p]|((unsigned)m[p+1]<<8);uint32_t k=le32(m+p+4);p+=8;if(k>ms-p)break;if(typ==(zero?9u:10u))meta_icons(a,m+p,k);p+=k;}}
#define META_CAP (16u*1024u*1024u)  /* (an icon for each language can be there) */
static int artwork_read(const char *path,Artwork *a){
 memset(a,0,sizeof(*a));FILE *f=fopen(path,"rb");if(!f)return 0;uint8_t h[128],digest[32],*toc=NULL,*m=NULL;int ok=0;Hash hash;
 if(fseeko(f,0,SEEK_END))goto end;
 off_t endpos=ftello(f);if(endpos<128||fseeko(f,0,SEEK_SET)||fread(h,1,128,f)!=128||memcmp(h,"NUP\1",4)||le32(h+4)!=0x00010080u||le32(h+76))goto end;
 uint64_t size=(uint64_t)endpos,n=le64(h+16),off=le64(h+8),blob=le64(h+56);uint32_t pk=le32(h+72);if(le64(h+64)!=size||off!=128||n<48||n>TOC_CAP||!within(off,n,size)||blob<off+n||blob>size||(blob&15)||!pk||pk>(n-48)/64)goto end;
 toc=malloc((size_t)n);if(!toc||fseeko(f,(off_t)off,SEEK_SET)||fread(toc,1,(size_t)n,f)!=n)goto end;
 start(&hash);update(&hash,toc,(size_t)n);finish(&hash,digest);if(memcmp(digest,h+24,32)||memcmp(toc,"TOC\1",4)||le32(toc+4)!=pk)goto end;
 const uint8_t *r=toc+48;for(uint32_t i=0;i<pk;i++)if(toc[48+(uint64_t)i*64+24]==0){r=toc+48+(uint64_t)i*64;break;}
 if(r[24]>=5)goto end;
 a->id=le64(r);a->size=size;a->packages=pk;a->version=le32(r+20);a->kind=r[24];a->standalone=r[25]&1;a->ok=1;ok=1;
 /* the game's own package first, then the others until there is a picture: the games', the updates', and the add-on content's (a Switch 2
  * Edition's NUP can have its picture in any of them, 2026-12-30) */
 for(int pass=-1;pass<5&&(pass<0||!a->art||(pass<2&&!a->title[0]));pass++)for(uint32_t i=0;i<pk;i++){
  const uint8_t *q=toc+48+(uint64_t)i*64;if(pass<0?q!=r:q==r||q[24]!=pass)continue;
  uint64_t pos=le64(q+32);uint32_t ms=le32(q+40);if(!ms||ms>META_CAP||pos<off+n||!within(pos,ms,size))continue;
  free(m);m=malloc(ms);if(!m||fseeko(f,(off_t)pos,SEEK_SET)||fread(m,1,ms,f)!=ms)continue;
  meta_block(a,m,ms,pass<=1);}
 end:free(m);free(toc);fclose(f);return ok;
}
