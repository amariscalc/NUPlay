#include "../ports/con-nx2/con_nx2.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
struct ConSession { int live; };
static struct ConSession fake;
static ConEventCallback cb;
static void *ctx;
static unsigned abi=2, idrs, inputs, stopped;
uint32_t con_engine_abi_version(void){return abi;}
int32_t con_session_options_default(ConSessionOptions *o){memset(o,0,sizeof(*o));return CON_OK;}
int32_t con_session_start_cloud(const ConCloudConfig *c,const ConSessionOptions *o,ConEventCallback f,void *u,ConSession **s){
    assert(c&&o->decode_audio&&o->idr_on_fec_failure&&o->log_level==CON_LOG_NONE&&!o->video_capture_path);
    cb=f;ctx=u;fake.live=1;*s=&fake;return CON_OK;
}
int32_t con_session_set_controller_state(ConSession *s,const ConControllerState *c){assert(s==&fake&&s->live&&c->buttons==3);inputs++;return CON_OK;}
int32_t con_session_request_keyframe(ConSession *s){assert(s==&fake&&s->live);idrs++;return CON_OK;}
void con_session_stop(ConSession *s){assert(s==&fake);stopped++;}
void con_session_free(ConSession *s){assert(s==&fake);s->live=0;cb=NULL;ctx=NULL;}
static int video(uint16_t i,uint8_t *buf,size_t n,size_t pad){
    ConEvent e={.type=CON_EVENT_VIDEO,.data.video={.data=buf,.size=n,.padded_size=pad,.frame_index=i,.width=1920,.height=1080,.kind=CON_VIDEO_PICTURE,.keyframe=1,.accepted=1,.flags=CON_VIDEO_FLAG_DECODE_ONLY}};
    cb(ctx,&e);return e.data.video.accepted;
}
static void audio(uint16_t i,int16_t *pcm){
    ConEvent e={.type=CON_EVENT_AUDIO,.data.audio={.pcm=pcm,.pcm_count=4,.samples_per_channel=2,.sample_rate=48000,.frame_index=i,.channels=2,.decoded=1}};
    cb(ctx,&e);
}
int main(void){
    abi=1;assert(!con_nx2_create());abi=2;
    ConNx2 *b=con_nx2_create();assert(b);ConCloudConfig c={0};
    assert(con_nx2_status(b).state==CNX2_IDLE);
    assert(con_nx2_start(b,&c)==CON_OK);assert(con_nx2_status(b).state==CNX2_CONNECTING);
    assert(con_nx2_start(b,&c)==CON_ERR_INVALID_ARGUMENT);
    ConEvent e={.type=CON_EVENT_CONNECTED};cb(ctx,&e);
    assert(con_nx2_status(b).state==CNX2_CONNECTED);
    uint8_t bytes[]={1,2,3,4,0xff,0xff};uint8_t out[16];
    for(int i=0;i<4;i++){assert(video(i,bytes,4,6));}assert(!video(4,bytes,4,6));
    assert(!video(5,bytes,4,3));assert(!video(6,bytes,4,CNX2_VIDEO_CAP+1));
    memset(bytes,99,sizeof(bytes));
    ConNx2Video v;
    assert(con_nx2_video(b,&v,out,4)==-1&&v.padded_size==6);
    for(int i=0;i<4;i++){
        assert(con_nx2_video(b,&v,out,sizeof(out))==1&&v.frame_index==i&&v.width==1920&&v.flags==CON_VIDEO_FLAG_DECODE_ONLY);
        assert(out[0]==1&&out[3]==4&&out[4]==0&&out[5]==0);
    }
    assert(!con_nx2_video(b,&v,out,sizeof(out)));
    assert(con_nx2_pump(b)==CON_OK&&idrs==1);assert(con_nx2_pump(b)==CON_OK&&idrs==1);
    int16_t pcm[]={100,200,300,400}, sound[4];ConNx2Audio a;
    for(int i=0;i<20;i++)audio(i,pcm);
    memset(pcm,0,sizeof(pcm));
    assert(con_nx2_audio(b,&a,sound,1)==-1);
    for(int i=4;i<20;i++){assert(con_nx2_audio(b,&a,sound,4)==1&&a.frame_index==i&&sound[3]==400);}
    assert(!con_nx2_audio(b,&a,sound,4));
    ConControllerState pad={.buttons=3};assert(con_nx2_controller(b,&pad)==CON_OK&&inputs==1);
    e=(ConEvent){.type=CON_EVENT_QUIT,.data.quit={.reason=10,.stage=7,.is_error=1}};cb(ctx,&e);
    ConNx2Status st=con_nx2_status(b);assert(st.state==CNX2_FAILED&&st.reason==10&&st.stage==7&&st.video_dropped==3&&st.audio_dropped==4);
    con_nx2_stop(b);assert(stopped==1&&!fake.live&&con_nx2_status(b).state==CNX2_IDLE);
    assert(con_nx2_start(b,&c)==CON_OK&&con_nx2_status(b).video_dropped==0);
    con_nx2_destroy(b);assert(stopped==2);
    puts("Con adapter: ABI guard, lifecycle, video/audio copies, bounded queues, recovery, controller and error events PASS (stub engine)");
}
