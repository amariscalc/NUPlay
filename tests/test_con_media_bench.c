#include "bench_fixtures.h"
#include <assert.h>
#include <stdio.h>
static int sink(void *n,const uint8_t *rgba,int w,int h,int pitch){
    unsigned *count=n;assert(rgba&&w==1280&&h==720&&pitch==5120);(*count)++;return 0;
}
static void run(const char *label,const uint8_t *data,size_t bytes,const ConBenchPacket *p,size_t n,uint32_t codec){
    unsigned frames=0;
    ConBenchResult a=con_bench_run(data,bytes,p,n,codec,1280,720,NULL,NULL);
    ConBenchResult b=con_bench_run(data,bytes,p,n,codec,1280,720,sink,&frames);
    con_bench_report(stdout,label,a);
    assert(n==120&&frames==n&&a.frames==n&&b.frames==n&&a.packets==n&&b.packets==n);
    assert(!a.errors&&!b.errors&&a.checksum&&a.checksum==b.checksum);
    assert(a.wall_ns&&a.p95_submit_ns<=a.max_submit_ns);
    ConBenchPacket bad={.offset=(uint32_t)bytes,.size=1,.key=1};
    ConBenchResult invalid=con_bench_run(data,bytes,&bad,1,codec,1280,720,NULL,NULL);
    assert(invalid.errors==1&&!invalid.frames);
}
int main(void){
    run("H264 720p",bench_h264,sizeof(bench_h264),packets_h264,sizeof(packets_h264)/sizeof(*packets_h264),CON_CODEC_H264);
    run("HEVC 720p",bench_h265,sizeof(bench_h265),packets_h265,sizeof(packets_h265)/sizeof(*packets_h265),CON_CODEC_H265);
    puts("720p benchmark: 240 frames per run, matching sink checksums and invalid packet rejection PASS");
}
