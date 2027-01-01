/* Separate offline throughput test. No Rust engine, credentials or network. */
#include "con_output_nx2.h"
#include "bench_fixtures.h"
#include <sys/stat.h>
static void run(FILE *f,ConOutput *o,const char *name,const uint8_t *data,size_t bytes,
    const ConBenchPacket *packets,size_t count,uint32_t codec){
    ConBenchResult a=con_bench_run(data,bytes,packets,count,codec,1280,720,NULL,NULL);
    con_bench_report(f,name,a);
    if(!o)return;
    ConBenchResult b=con_bench_run(data,bytes,packets,count,codec,1280,720,con_output_present,o);
    con_bench_report(f,codec==CON_CODEC_H264?"H264 with framebuffer":"HEVC with framebuffer",b);
    if(f){fprintf(f,"Frame count/checksum match: %s\n",a.frames==count&&b.frames==count&&!a.errors&&!b.errors&&a.checksum==b.checksum?"PASS":"FAIL");fflush(f);}
}
int main(void){
    mkdir("sdmc:/switch/con-nx2-bench",0777);
    FILE *f=fopen("sdmc:/switch/con-nx2-bench/bench.log","w");
    if(f){fprintf(f,"Con NX2 0.0.3 offline benchmark; 720p60 SDR, 120 frames per pass.\n");fflush(f);}
    PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    ConOutput *o=con_output_create();
    if(f){fprintf(f,"Framebuffer: %s\n",o?"PASS":"FAIL");fflush(f);}
    run(f,o,"H264 decode and RGBA",bench_h264,sizeof(bench_h264),packets_h264,sizeof(packets_h264)/sizeof(*packets_h264),CON_CODEC_H264);
    if(appletMainLoop())run(f,o,"HEVC decode and RGBA",bench_h265,sizeof(bench_h265),packets_h265,sizeof(packets_h265)/sizeof(*packets_h265),CON_CODEC_H265);
    if(f){fprintf(f,"Tests complete; press PLUS to exit.\n");fflush(f);}
    while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;svcSleepThread(16000000);}
    con_output_destroy(o);if(f){fprintf(f,"Clean exit\n");fclose(f);}
    return 0;
}
