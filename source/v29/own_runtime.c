#include "own_runtime.h"
#include <string.h>
typedef struct { uint32_t guard0; unsigned char data[OWN_BYTES]; uint32_t guard1; int reject; } Context;
static int rd(void *p,size_t off,uint32_t *v){Context *c=p;if(!c||!v||off>OWN_BYTES-sizeof(*v)||c->reject)return 0;memcpy(v,c->data+off,sizeof(*v));return 1;}
static int wr(void *p,size_t off,uint32_t v){Context *c=p;if(!c||off>OWN_BYTES-sizeof(v)||c->reject)return 0;memcpy(c->data+off,&v,sizeof(v));return 1;}
int own_runtime_selftest(void){
 const OwnModule *m=&own_module;const OwnHost h={OWN_ABI,sizeof(OwnHost),rd,wr};
 if(m->version!=OWN_ABI||m->size!=sizeof(*m)||!m->init||!m->step||!m->stop)return 0;
 OwnState a={0},b={0};Context ca={.guard0=0xdeadbeefu,.guard1=0x12345678u},cb=ca;
 uint32_t refa[16]={0},refb[16]={0},v=0;
 if(m->step(&a,&h,&ca,&v)||m->stop(&a)||!m->init(&a,3)||!m->init(&b,17)||m->init(&a,9))return 0;
 OwnHost bad=h;bad.version=2;if(m->step(&a,&bad,&ca,&v)||a.counter)return 0;
 bad=h;bad.size=0;if(m->step(&a,&bad,&ca,&v)||a.counter)return 0;
 bad=h;bad.write=NULL;if(m->step(&a,&bad,&ca,&v)||a.counter)return 0;
 ca.reject=1;if(m->step(&a,&h,&ca,&v)||a.counter)return 0;ca.reject=0;
 if(rd(&ca,61,&v)||wr(&ca,61,9)||rd(&ca,SIZE_MAX,&v)||wr(&ca,SIZE_MAX,9))return 0;
 for(uint32_t i=0;i<512;i++){
  unsigned k=i%16;refa[k]+=3+i;refb[k]+=17+i;
  if(!m->step(&a,&h,&ca,&v)||v!=refa[k]||!m->step(&b,&h,&cb,&v)||v!=refb[k])return 0;
 }
 if(memcmp(ca.data,refa,sizeof(refa))||memcmp(cb.data,refb,sizeof(refb)))return 0;
 if(ca.guard0!=0xdeadbeefu||ca.guard1!=0x12345678u||cb.guard0!=ca.guard0||cb.guard1!=ca.guard1)return 0;
 if(!m->stop(&a)||!m->stop(&b)||m->step(&a,&h,&ca,&v)||m->stop(&a)||!m->init(&a,1)||!m->stop(&a))return 0;
 return 1;
}
