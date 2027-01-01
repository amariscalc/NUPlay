/* Native diagnostic for the real engine and portable/native player.
 * No cloud allocation or credentials; local UDP + independent synthetic media. */
#include "con_player_nx2.h"
#include "con_local_worker.h"
#include "bench_fixtures.h"
#include <stdio.h>
#include <sys/stat.h>
static void log_result(FILE *f,const char *label,int ok){
    if(f){fprintf(f,"%s: %s\n",label,ok?"PASS":"FAIL");fflush(f);}
}
int main(void){
    mkdir("sdmc:/switch/con-nx2-combined",0777);
    FILE *f=fopen("sdmc:/switch/con-nx2-combined/combined.log","w");
    if(f){fprintf(f,"Con NX2 0.0.4 combined offline diagnostic; Rust %s ABI %u\n",con_engine_version(),con_engine_abi_version());fflush(f);}
    PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    int socket_ok=R_SUCCEEDED(socketInitializeDefault()),fd=-1;
    ConNx2 *s=con_nx2_create();
    ConPlayer *p=s?con_player_create(s):NULL;
    log_result(f,"Player creation",p!=NULL);
    int worker=socket_ok&&s&&con_local_worker_start(s,&fd)==0&&con_local_worker_seen(fd);
    log_result(f,"Real UDP loopback worker",worker);
    log_result(f,"Player connecting step",worker&&p&&con_player_step(p,&pad)==CON_OK);
    /* Render independent patterns with the real worker alive. Release player's
     * output before opening a second framebuffer/audio service. */
    con_player_destroy(p);
    ConOutput *out=con_output_create();
    log_result(f,"Local framebuffer",out!=NULL);
    if(out){
        ConBenchResult a=con_bench_run(bench_h264,sizeof(bench_h264),packets_h264,120,CON_CODEC_H264,1280,720,con_output_present,out);
        con_bench_report(f,"H264 local fixture",a);
        ConBenchResult b=con_bench_run(bench_h265,sizeof(bench_h265),packets_h265,120,CON_CODEC_H265,1280,720,con_output_present,out);
        con_bench_report(f,"HEVC local fixture",b);
        log_result(f,"Local frame counts",!a.errors&&!b.errors&&a.frames==120&&b.frames==120);
        int16_t pcm[960]={0};
        ConNx2Audio meta={.pcm_count=960,.samples_per_channel=960,.sample_rate=48000,.channels=1};
        int audio=con_output_audio_open(out)==0;
        u64 before=0,after=0;
        int submitted=audio&&R_SUCCEEDED(audoutGetAudioOutPlayedSampleCount(&before))&&con_output_audio(out,&meta,pcm)==0;
        if(submitted)svcSleepThread(200000000LL);
        log_result(f,"Local audio counter",submitted&&R_SUCCEEDED(audoutGetAudioOutPlayedSampleCount(&after))&&after>before);
    }
    log_result(f,"No cloud connection",s&&con_nx2_status(s).state!=CNX2_CONNECTED);
    con_local_worker_stop(s,&fd);
    log_result(f,"Engine stopped",s&&con_nx2_status(s).state==CNX2_IDLE);
    con_nx2_destroy(s);if(socket_ok)socketExit();
    if(f){fprintf(f,"PLUS: exit.\n");fflush(f);}
    while(appletMainLoop()){padUpdate(&pad);if(padGetButtonsDown(&pad)&HidNpadButton_Plus)break;svcSleepThread(16000000);}
    con_output_destroy(out);if(f){fprintf(f,"Clean exit\n");fclose(f);}
    return 0;
}
