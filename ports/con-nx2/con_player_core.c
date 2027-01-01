#include "con_player_core.h"
#include <stdlib.h>
struct ConPlayerCore {
    ConNx2 *session;
    ConMedia *media;
    ConPlayerAudio play_audio;
    void *user;
    uint8_t *video;
    int16_t *audio;
    ConNx2Audio pending;
    unsigned video_epoch,audio_dropped;
    uint16_t last_frame;
    int have_frame,audio_pending,have_codec;
    uint32_t codec;
    ConPlayerStats stats;
};
ConPlayerCore *con_player_core_create(ConNx2 *s,ConMediaPresent present,ConPlayerAudio audio,void *user){
    if(!s||!present)return NULL;
    ConPlayerCore *p=calloc(1,sizeof(*p));if(!p)return NULL;
    p->session=s;p->user=user;p->play_audio=audio;
    p->media=con_media_create(present,user);
    p->video=malloc(CNX2_VIDEO_CAP);p->audio=malloc(CNX2_AUDIO_CAP);
    if(!p->media||!p->video||!p->audio){con_player_core_destroy(p);return NULL;}
    ConNx2Status st=con_nx2_status(s);
    p->video_epoch=0;p->audio_dropped=st.audio_dropped;
    return p;
}
void con_player_core_destroy(ConPlayerCore *p){
    if(!p)return;
    con_media_destroy(p->media);free(p->video);free(p->audio);free(p);
}
ConPlayerStats con_player_core_stats(const ConPlayerCore *p){return p?p->stats:(ConPlayerStats){0};}
static void discontinuity(ConPlayerCore *p){
    con_media_discontinuity(p->media);p->have_frame=0;
    con_nx2_need_keyframe(p->session);p->stats.video_discontinuities++;
}
static void drain_audio(ConPlayerCore *p){
    for(int i=0;i<8;i++){
        if(!p->audio_pending){
            int rc=con_nx2_audio(p->session,&p->pending,p->audio,CNX2_AUDIO_CAP/sizeof(int16_t));
            if(rc<=0){if(rc<0)p->stats.audio_errors++;break;}
            p->audio_pending=1;
        }
        if(!p->play_audio){p->stats.audio_discarded++;p->audio_pending=0;continue;}
        int rc=p->play_audio(p->user,&p->pending,p->audio);
        if(rc>0){p->stats.audio_backpressure++;break;} /* preserve one bounded pending frame */
        p->audio_pending=0;
        if(rc<0)p->stats.audio_errors++;else p->stats.audio_submitted++;
    }
}
static void drain_video(ConPlayerCore *p){
    /* Native presentation may block on vblank. Keep the owner loop bounded. */
    for(int i=0;i<2;i++){
        ConNx2Video v;
        int rc=con_nx2_video(p->session,&v,p->video,CNX2_VIDEO_CAP);
        if(rc==0)break;
        if(rc<0){p->stats.video_errors++;discontinuity(p);break;}
        if(v.queue_epoch!=p->video_epoch){p->video_epoch=v.queue_epoch;discontinuity(p);}
        if(!p->have_codec||v.codec!=p->codec){
            p->have_codec=1;p->codec=v.codec;p->have_frame=0;
        }
        if(v.kind==CON_VIDEO_PICTURE){
            if(!(v.flags&CON_VIDEO_FLAG_DECODE_ONLY)&&
                (v.frames_lost||(p->have_frame&&(uint16_t)(p->last_frame+1)!=v.frame_index)))discontinuity(p);
            p->last_frame=v.frame_index;p->have_frame=1;
        }
        rc=con_media_submit(p->media,&v,p->video);
        if(rc<0){p->stats.video_errors++;discontinuity(p);}
        else p->stats.pictures+=(unsigned)rc;
    }
}
int con_player_core_step(ConPlayerCore *p,const ConControllerState *pad){
    if(!p||!pad)return CON_ERR_INVALID_ARGUMENT;
    ConNx2Status st=con_nx2_status(p->session);
    if(st.state==CNX2_CONNECTING)return CON_OK;
    if(st.state!=CNX2_CONNECTED)return CON_ERR_NOT_READY;
    if(st.audio_dropped!=p->audio_dropped){
        p->audio_dropped=st.audio_dropped;
        if(p->audio_pending){p->audio_pending=0;p->stats.audio_discarded++;}
    }
    int input=con_nx2_controller(p->session,pad);
    if(input!=CON_OK)p->stats.input_errors++;
    /* Input and audio first, then video, which may wait for a framebuffer. */
    drain_audio(p);drain_video(p);
    int recovery=con_nx2_pump(p->session);
    if(recovery!=CON_OK)p->stats.recovery_errors++;
    /* Transient input or recovery failures are recorded, not session termination. */
    return CON_OK;
}
