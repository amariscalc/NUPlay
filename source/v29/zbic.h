/* Bounded C adaptation of tools/zbic.py, NX2 Relink, Olmectron (MIT),
 * commit 314bb4eab2bae6310ec490b4e14ea08b2661f39d. See THIRD_PARTY_NOTICES.md. */
typedef struct {uint8_t *p;size_t n,cap;} ZBuf;
static int zb_put(ZBuf *b,const void *p,size_t n){if(n>b->cap-b->n)return 0;memcpy(b->p+b->n,p,n);b->n+=n;return 1;}
static int zb_num(ZBuf *b,uint64_t v,unsigned n){uint8_t a[8];for(unsigned i=0;i<n;i++)a[i]=(uint8_t)(v>>(8*i));return zb_put(b,a,n);}
static uint64_t zb_read(const uint8_t *p,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;i++)v|=(uint64_t)p[i]<<(8*i);return v;}
typedef struct {const uint8_t *p;unsigned left;uint64_t value;} ZDigits;
static void zd_fill(ZDigits *d){while(d->left&&d->value<(UINT64_C(1)<<40))d->value=(d->value<<8)|d->p[--d->left];}
static unsigned zd_digit(ZDigits *d,unsigned radix){unsigned r=d->value%radix;d->value/=radix;zd_fill(d);return r;}
static void zd_mid(ZDigits *d,unsigned *s,unsigned lo,unsigned hi){if(hi-lo<2)return;unsigned mid=(lo+hi)/2,a=s[lo],b=s[hi];s[mid]=a+(a==b?0:zd_digit(d,b-a+1));zd_mid(d,s,mid,hi);zd_mid(d,s,lo,mid);}
static int zb_table(const uint8_t *p,size_t n,unsigned max,int *counts,unsigned *cnt,unsigned *log,size_t *used){
 if(!n)return 0;unsigned more=p[0]&127,shift=p[0]>>7;if(more>n-1)return 0;
 ZDigits d={p+1,more,0};zd_fill(&d);unsigned last=zd_digit(&d,52)+1;if(last>max)return 0;
 *log=zd_digit(&d,8)+5;unsigned whole=1u<<*log,total=zd_digit(&d,whole)+1+(shift?last+1:0),span=2,s[257]={0};
 while(span<=last)span*=2;s[span]=total;zd_mid(&d,s,0,span);if(s[1])zd_digit(&d,s[1]+1);
 unsigned sum=0;for(unsigned k=0;k<=last;k++){int c=(int)(s[k+1]-s[k])-(int)shift;if(c< -1)return 0;counts[k]=c;sum+=(unsigned)(c<0?-c:c);}
 if(d.left||sum!=whole)return 0;*cnt=last+1;*used=more+1;return 1;
}
typedef struct{ZBuf *out;uint64_t bits;unsigned n;} ZBits;
static int zb_bits(ZBits *b,unsigned v,unsigned n){b->bits|=(uint64_t)v<<b->n;b->n+=n;while(b->n>=8){if(!zb_num(b->out,b->bits,1))return 0;b->bits>>=8;b->n-=8;}return 1;}
static int zb_standard(ZBuf *out,const int *c,unsigned cnt,unsigned log){
 ZBits b={out,0,0};if(!zb_bits(&b,log-5,4))return 0;int rem=(1<<log)+1,threshold=1<<log,width=(int)log+1;unsigned k=0;
 while(rem>1){if(k>=cnt||width<1)return 0;int count=c[k++],v=count+1,lim=2*threshold-1-rem;if(v<lim){if(!zb_bits(&b,v,width-1))return 0;}else if(v<threshold){if(!zb_bits(&b,v,width))return 0;}else if(!zb_bits(&b,v+lim,width))return 0;
 rem-=abs(count);if(rem<1)return 0;while(rem<threshold){width--;threshold>>=1;}if(!count){unsigned run=0;while(k<cnt&&!c[k]){run++;k++;}while(run>=3){if(!zb_bits(&b,3,2))return 0;run-=3;}if(!zb_bits(&b,run,2))return 0;}}
 return !b.n||zb_num(out,b.bits,1);
}
static int zb_retable(ZBuf *out,const uint8_t *p,size_t n,unsigned max,size_t *used){int counts[256];unsigned cnt,log;return zb_table(p,n,max,counts,&cnt,&log,used)&&zb_standard(out,counts,cnt,log);}
static int zb_literals(ZBuf *out,const uint8_t *p,size_t n,size_t *used){
 if(!n)return 0;unsigned kind=p[0]&3,form=(p[0]>>2)&3;const unsigned heads[]={3,3,4,5},bits[]={10,10,14,18};
 if(kind<2){unsigned head=(form==0||form==2)?1:form==1?2:3;if(n<head)return 0;size_t size=zb_read(p,head)>>(head==1?3:4),body=kind?1:size;if(body>n-head)return 0;*used=head+body;return zb_put(out,p,*used);}
 unsigned head=heads[form],b=bits[form];if(n<head)return 0;uint64_t v=zb_read(p,head);size_t raw=(v>>4)&((1u<<b)-1),packed=(v>>(4+b))&((1u<<b)-1);if(packed>n-head)return 0;*used=head+packed;const uint8_t *body=p+head;
 uint8_t weights[128];ZBuf w={weights,1,sizeof(weights)};size_t old=0;
 if(kind==2&&packed&&body[0]<128){unsigned count=body[0];size_t took;if(count>packed-1||!zb_retable(&w,body+1,count,255,&took)||took>count||!zb_put(&w,body+1+took,count-took)||w.n>128)return 0;weights[0]=(uint8_t)(w.n-1);old=1+count;}
 size_t newsize=old?w.n+packed-old:packed;while(form&&form<3&&(raw>=(1u<<bits[form])||newsize>=(1u<<bits[form])))form++;
 b=bits[form];if(raw>=(1u<<b)||newsize>=(1u<<b))return 0;
 if(!zb_num(out,kind|((uint64_t)form<<2)|((uint64_t)raw<<4)|((uint64_t)newsize<<(4+b)),heads[form]))return 0;
 return (!old||zb_put(out,weights,w.n))&&zb_put(out,body+old,packed-old);
}
static int zb_block(ZBuf *out,const uint8_t *p,size_t n){size_t at;if(!zb_literals(out,p,n,&at)||at>=n)return 0;unsigned count=p[at],num=count<128?1:count<255?2:3;if(num>n-at||!zb_put(out,p+at,num))return 0;at+=num;
 if(count){if(at>=n)return 0;unsigned modes=p[at++];if(!zb_num(out,modes,1))return 0;const unsigned max[]={35,31,52};for(unsigned k=0;k<3;k++){unsigned mode=(modes>>(6-2*k))&3;if(mode==1){if(at>=n||!zb_num(out,p[at++],1))return 0;}else if(mode==2){size_t used;if(!zb_retable(out,p+at,n-at,max[k],&used))return 0;at+=used;}}}
 return zb_put(out,p+at,n-at);
}
/* 1 success, 0 invalid/unsupported, -1 memory or bounded conversion limit. */
static int zbic_decode(const uint8_t *p,size_t n,uint8_t *dst,size_t size){
 if(n<5||n>MODULE_CAP)return 0;
 size_t cap=n+n/2+131072;if(cap>MODULE_CAP)cap=MODULE_CAP;uint8_t *mem=malloc(cap),*block=malloc(131072);if(!mem||!block){free(mem);free(block);return -1;}
 ZBuf out={mem,0,cap};size_t at=0;int rc=0;const uint8_t magic[]={0x28,0xb5,0x2f,0xfd};
 /* Single frame only, as used for NSO segments. */
 if(memcmp(p,"ZBIC",4))goto end;
 unsigned f=p[4],one=(f>>5)&1,dict[]={0,1,2,4},sizes[]={one?1:0,2,4,8};size_t head=1+!one+dict[f&3]+sizes[f>>6];
 if(head>n-4||!zb_put(&out,magic,4)||!zb_put(&out,p+4,head))goto end;at=4+head;
 for(;;){if(n-at<3)goto end;unsigned h=(unsigned)zb_read(p+at,3),last=h&1,kind=(h>>1)&3,sz=h>>3;size_t bytes=kind==1?1:sz;if(kind==3||sz>131072||bytes>n-at-3)goto end;
 if(kind==2){ZBuf b={block,0,131072};if(!zb_block(&b,p+at+3,bytes)||!zb_num(&out,(b.n<<3)|4|last,3)||!zb_put(&out,b.p,b.n))goto end;}else if(!zb_put(&out,p+at,3+bytes))goto end;
 at+=3+bytes;if(last)break;}
 if(f&4){if(n-at<4||!zb_put(&out,p+at,4))goto end;at+=4;}if(at!=n)goto end;
 ZSTD_DCtx *ctx=ZSTD_createDCtx();if(!ctx){rc=-1;goto end;}size_t got=ZSTD_DCtx_setParameter(ctx,ZSTD_d_windowLogMax,MAX_WINDOW_LOG);if(!ZSTD_isError(got))got=ZSTD_decompressDCtx(ctx,dst,size,out.p,out.n);ZSTD_freeDCtx(ctx);rc=!ZSTD_isError(got)&&got==size;
 end:free(block);free(mem);return rc;
}
static int zbic_selftest(void){
 /* Synthetic normalized table [16,16] at log 5; independently calculated mixed-radix digits. */
 const uint8_t table[]={3,0x60,0x72,0x03},expected[]={0x10,0x3f};uint8_t buf[32],decoded[60];ZBuf b={buf,0,sizeof(buf)};size_t used;
 if(!zb_retable(&b,table,sizeof(table),35,&used)||used!=sizeof(table)||b.n!=sizeof(expected)||memcmp(buf,expected,b.n))return 0;
 const uint8_t raw[]={'Z','B','I','C',0x20,3,25,0,0,'a','b','c'};
 const uint8_t rle[]={'Z','B','I','C',0x20,60,0xe3,1,0,'Q'};
 const uint8_t compressed[]={'Z','B','I','C',0x20,60,37,0,0,0xc5,3,'Z',0};
 if(zbic_decode(raw,sizeof(raw),decoded,3)!=1||memcmp(decoded,"abc",3))return 0;
 if(zbic_decode(rle,sizeof(rle),decoded,60)!=1)return 0;for(unsigned i=0;i<60;i++)if(decoded[i]!='Q')return 0;
 if(zbic_decode(compressed,sizeof(compressed),decoded,60)!=1)return 0;for(unsigned i=0;i<60;i++)if(decoded[i]!='Z')return 0;
 return zbic_decode(raw,sizeof(raw)-1,decoded,3)==0;
}
