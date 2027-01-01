/* Local generated H264/H265 patterns and silent PCM; no network or Rust runtime. */
#include "con_output_nx2.h"
#include "media_fixture.h"
#include <stdio.h>
#include <sys/stat.h>
#include <time.h>
static FILE *log_file;
static void report(const char *label,int ok){
    if(log_file){fprintf(log_file,"%s: %s\n",label,ok?"PASS":"FAIL");fflush(log_file);}
}
static int decode(ConMedia *m,uint32_t codec,const uint8_t *data,size_t n){
    con_media_reset(m);
    ConNx2Video v={.codec=codec,.kind=CON_VIDEO_PICTURE,.size=n,.keyframe=1,.width=320,.height=180};
    int a=con_media_submit(m,&v,data),b=con_media_flush(m);
    return a>=0&&b>=0&&a+b>0;
}
int main(void){
    (void)mkdir("sdmc:/switch/con-nx2-media",0777);
    log_file=fopen("sdmc:/switch/con-nx2-media/media.log","w");
    if(log_file){fprintf(log_file,"Con NX2 media diagnostic 0.0.2 (offline)\n");fflush(log_file);}
    PadState pad;padConfigureInput(1,HidNpadStyleSet_NpadStandard);padInitializeDefault(&pad);
    ConOutput *out=con_output_create();
    report("Framebuffer initialization",out!=NULL);
    ConMedia *m=out?con_media_create(con_output_present,out):NULL;
    report("Media decoder allocation",m!=NULL);
    int h264=m?decode(m,CON_CODEC_H264,fixture_h264,sizeof(fixture_h264)):0;
    report("H264 decode and framebuffer submit",h264);
    if(h264)svcSleepThread(1500000000LL);
    int hevc=m?decode(m,CON_CODEC_H265,fixture_h265,sizeof(fixture_h265)):0;
    report("H265 decode and framebuffer submit",hevc);
    int16_t pcm[960]={0};
    ConNx2Audio a={.pcm_count=960,.samples_per_channel=960,.sample_rate=48000,.channels=1};
    int audio=out&&con_output_audio_open(out)==0;
    report("Audio output initialization",audio);
    u64 before=0,after=0;
    int submitted=audio&&R_SUCCEEDED(audoutGetAudioOutPlayedSampleCount(&before))&&con_output_audio(out,&a,pcm)==0;
    report("Silent PCM submission",submitted);
    if(submitted){svcSleepThread(200000000LL);report("Audio played sample counter",R_SUCCEEDED(audoutGetAudioOutPlayedSampleCount(&after))&&after>before);}
    if(log_file){fprintf(log_file,"A: toggle picture; PLUS: exit.\n");fflush(log_file);}
    int selected=1;
    while(appletMainLoop()){
        ConControllerState state;con_input_read(&pad,&state);u64 down=padGetButtonsDown(&pad);
        if(down&HidNpadButton_Plus)break;
        if(down&HidNpadButton_A){report("A mapped to Circle",!!(state.buttons&CON_BUTTON_CIRCLE));selected=!selected;
            if(m)decode(m,selected?CON_CODEC_H265:CON_CODEC_H264,selected?fixture_h265:fixture_h264,selected?sizeof(fixture_h265):sizeof(fixture_h264));}
        svcSleepThread(16000000);
    }
    con_media_destroy(m);con_output_destroy(out);
    if(log_file){fprintf(log_file,"Clean exit\n");fclose(log_file);}
    return 0;
}
