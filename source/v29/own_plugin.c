/* Original, compile-time linked test component. No external executable input. */
#include "own_runtime.h"
static int init(OwnState *s,uint32_t seed){if(!s||s->live)return 0;s->seed=seed;s->counter=0;s->live=1;return 1;}
static int step(OwnState *s,const OwnHost *h,void *ctx,uint32_t *out){
 if(!s||!s->live||!h||h->version!=OWN_ABI||h->size!=sizeof(*h)||!h->read||!h->write||!out)return 0;
 size_t off=(s->counter%16u)*4u;uint32_t value;
 if(!h->read(ctx,off,&value))return 0;
 value=value+s->seed+s->counter;
 if(!h->write(ctx,off,value))return 0;
 s->counter++;*out=value;return 1;
}
static int stop(OwnState *s){if(!s||!s->live)return 0;s->live=0;s->counter=0;s->seed=0;return 1;}
const OwnModule own_module={OWN_ABI,sizeof(OwnModule),init,step,stop};
