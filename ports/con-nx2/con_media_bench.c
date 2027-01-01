#define _POSIX_C_SOURCE 200809L
#include "con_media_bench.h"
#include <stdlib.h>
#include <time.h>
typedef struct {
    ConBenchResult *r;
    ConMediaPresent present;
    void *user;
    int width,height;
} Bench;
static uint64_t ns(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;
}
static int frame(void *user,const uint8_t *rgba,int w,int h,int pitch){
    Bench *b=user;ConBenchResult *r=b->r;
    if(w!=b->width||h!=b->height||pitch<w*4||!rgba)return -1;
    /* Sample the moving pattern so headless decoding cannot be silently skipped. */
    unsigned x=(r->frames*37u)%(unsigned)w,y=(r->frames*19u)%(unsigned)h;
    const uint8_t *p=rgba+y*pitch+4*x;
    r->checksum=(r->checksum*1099511628211ull)^((uint64_t)p[0]<<16)^((uint64_t)p[1]<<8)^p[2];
    if(b->present){
        uint64_t start=ns();int rc=b->present(b->user,rgba,w,h,pitch);
        r->present_ns+=ns()-start;
        if(rc)return rc;
    }
    r->frames++;return 0;
}
static int cmp(const void *a,const void *b){
    uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;
    return (x>y)-(x<y);
}
ConBenchResult con_bench_run(const uint8_t *data,size_t bytes,const ConBenchPacket *packets,size_t count,
    uint32_t codec,int w,int h,ConMediaPresent present,void *user){
    ConBenchResult r={0};
    if(!data||!packets||!count||count>3600||w<=0||h<=0){r.errors=1;return r;}
    uint64_t *samples=calloc(count,sizeof(*samples));
    Bench b={&r,present,user,w,h};ConMedia *m=con_media_create(frame,&b);
    if(!m||!samples){r.errors=1;goto done;}
    uint64_t start=ns();
    for(size_t i=0;i<count;i++){
        ConBenchPacket p=packets[i];
        if(!p.size||p.offset>bytes||p.size>bytes-p.offset){r.errors++;break;}
        ConNx2Video v={.size=p.size,.codec=codec,.kind=CON_VIDEO_PICTURE,
            .width=(unsigned)w,.height=(unsigned)h,.frame_index=(uint16_t)i,.keyframe=!!p.key};
        uint64_t t=ns();int rc=con_media_submit(m,&v,data+p.offset);uint64_t elapsed=ns()-t;
        samples[r.packets++]=elapsed;r.submit_ns+=elapsed;
        if(elapsed>r.max_submit_ns)r.max_submit_ns=elapsed;
        if(elapsed>16666667ull)r.deadline_misses++;
        if(rc<0){r.errors++;break;}
    }
    if(!r.errors&&con_media_flush(m)<0)r.errors++;
    r.wall_ns=ns()-start;
    if(r.packets){qsort(samples,r.packets,sizeof(*samples),cmp);r.p95_submit_ns=samples[((size_t)r.packets*95+99)/100-1];}
done:
    con_media_destroy(m);free(samples);return r;
}
void con_bench_report(FILE *f,const char *label,ConBenchResult r){
    if(!f)return;
    double fps=r.wall_ns?(double)r.frames*1e9/r.wall_ns:0;
    fprintf(f,"%s: frames=%u packets=%u errors=%u wall_ms=%.2f fps=%.2f "
        "submit_avg_ms=%.3f submit_p95_ms=%.3f submit_max_ms=%.3f "
        "submit_over_16.67ms=%u presentation_ms=%.2f checksum=%016llx\n",
        label,r.frames,r.packets,r.errors,r.wall_ns/1e6,fps,
        r.packets?r.submit_ns/1e6/r.packets:0,r.p95_submit_ns/1e6,r.max_submit_ns/1e6,
        r.deadline_misses,r.present_ns/1e6,(unsigned long long)r.checksum);
    fflush(f);
}
