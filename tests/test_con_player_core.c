/* Real FFmpeg and production C queues/player, synthetic events from a stub
 * engine. No service is contacted or falsely declared connected. */
#include "bench_fixtures.h"
#include "con_player_core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct ConSession { int live; };
static struct ConSession fake;
static ConEventCallback cb;
static void *ctx;
static unsigned idrs,inputs,shown,played,tries;
static int blocked=1,input_fail;
uint32_t con_engine_abi_version(void){return CON_ENGINE_ABI_VERSION;}
int32_t con_session_options_default(ConSessionOptions *o){memset(o,0,sizeof(*o));return CON_OK;}
int32_t con_session_start_cloud(const ConCloudConfig *c,const ConSessionOptions *o,ConEventCallback f,void *u,ConSession **s){
    assert(c&&o->decode_audio);cb=f;ctx=u;fake.live=1;*s=&fake;return CON_OK;
}
int32_t con_session_set_controller_state(ConSession *s,const ConControllerState *c){
    assert(s==&fake&&s->live&&c->buttons==3);inputs++;return input_fail?CON_ERR_SEND_FAILED:CON_OK;
}
int32_t con_session_request_keyframe(ConSession *s){assert(s==&fake&&s->live);idrs++;return CON_OK;}
void con_session_stop(ConSession *s){assert(s==&fake);}
void con_session_free(ConSession *s){assert(s==&fake);s->live=0;cb=NULL;ctx=NULL;}
static int video(const uint8_t *data,const ConBenchPacket *p,unsigned i,unsigned codec,unsigned flags,unsigned lost){
    ConEvent e={.type=CON_EVENT_VIDEO,.data.video={.data=data+p->offset,.size=p->size,.padded_size=p->size,
        .frame_index=(uint16_t)i,.width=1280,.height=720,.codec=codec,.kind=CON_VIDEO_PICTURE,.keyframe=p->key,.flags=(uint8_t)flags,.frames_lost=lost}};
    cb(ctx,&e);return e.data.video.accepted;
}
static void audio(void){
    int16_t pcm[4]={1,-2,3,-4};
    ConEvent e={.type=CON_EVENT_AUDIO,.data.audio={.pcm=pcm,.pcm_count=4,.samples_per_channel=2,.sample_rate=48000,.channels=2,.decoded=1}};
    cb(ctx,&e);memset(pcm,0,sizeof(pcm));
}
static int show(void *u,const uint8_t *rgba,int w,int h,int pitch){
    (void)u;assert(rgba&&w==1280&&h==720&&pitch==5120);shown++;return 0;
}
static int sound(void *u,const ConNx2Audio *a,const int16_t *pcm){
    (void)u;assert(a->pcm_count==4&&pcm[1]==-2&&pcm[3]==-4);tries++;
    if(blocked)return 1;
    int16_t stereo[4];assert(con_media_stereo(a,pcm,stereo,4)==2&&stereo[3]==-4);played++;return 0;
}
int main(void){
    ConNx2 *s=con_nx2_create();assert(s);ConCloudConfig cfg={0};assert(con_nx2_start(s,&cfg)==CON_OK);
    ConPlayerCore *p=con_player_core_create(s,show,sound,NULL);assert(p);
    ConControllerState pad={.buttons=3};
    assert(con_player_core_step(p,&pad)==CON_OK&&!inputs);
    ConEvent e={.type=CON_EVENT_CONNECTED};cb(ctx,&e);
    audio();audio();
    for(unsigned i=0;i<4;i++)assert(video(bench_h264,&packets_h264[i],i,CON_CODEC_H264,0,0));
    assert(!video(bench_h264,&packets_h264[4],4,CON_CODEC_H264,0,0));
    assert(con_player_core_step(p,&pad)==CON_OK&&shown==2&&tries==1&&!played&&idrs==1);
    blocked=0;assert(con_player_core_step(p,&pad)==CON_OK&&shown==4&&played==2&&tries==3);
    /* New epoch must not decode a predictive picture following the local loss. */
    assert(video(bench_h264,&packets_h264[5],5,CON_CODEC_H264,0,0));
    assert(con_player_core_step(p,&pad)==CON_OK&&shown==4&&idrs==2);
    assert(video(bench_h264,&packets_h264[60],60,CON_CODEC_H264,0,0));
    assert(con_player_core_step(p,&pad)==CON_OK&&shown==5);
    /* Codec switch, plus a transient input error, must not terminate the player. */
    input_fail=1;
    assert(video(bench_h265,&packets_h265[0],0,CON_CODEC_H265,0,0));
    assert(con_player_core_step(p,&pad)==CON_OK&&shown==6);
    /* Upstream repaired frame is decoded but not shown; do not throw away
     * known references before the following visible picture. */
    assert(video(bench_h265,&packets_h265[1],1,CON_CODEC_H265,CON_VIDEO_FLAG_DECODE_ONLY,1));
    assert(video(bench_h265,&packets_h265[2],2,CON_CODEC_H265,0,0));
    input_fail=0;
    assert(con_player_core_step(p,&pad)==CON_OK&&shown==7);
    ConPlayerStats st=con_player_core_stats(p);
    assert(st.pictures==7&&!st.video_errors&&!st.audio_errors&&st.audio_submitted==2&&st.audio_backpressure==1&&st.input_errors==1&&st.video_discontinuities>=1);
    /* Held audio must be discarded on queue overflow, then latest bounded queue drained. */
    blocked=1;audio();assert(con_player_core_step(p,&pad)==CON_OK);
    for(int i=0;i<20;i++)audio();
    blocked=0;assert(con_player_core_step(p,&pad)==CON_OK);
    assert(con_player_core_stats(p).audio_discarded==1);
    e=(ConEvent){.type=CON_EVENT_QUIT,.data.quit={.is_error=1}};cb(ctx,&e);
    assert(con_player_core_step(p,&pad)==CON_ERR_NOT_READY);
    con_nx2_stop(s);con_player_core_destroy(p);con_nx2_destroy(s);
    puts("Player integration: actual FFmpeg through adapter queues, loss epoch and keyframe recovery, audio backpressure, controller and terminal state PASS (synthetic engine events)");
}
