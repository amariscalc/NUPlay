#include "con_player_nx2.h"
#include <stdlib.h>
struct ConPlayer {
    ConNx2 *session;
    ConOutput *out;
    ConMedia *media;
    uint8_t *video;
    int16_t *audio;
    unsigned dropped;
    int have_audio;
    ConPlayerStats stats;
};
ConPlayer *con_player_create(ConNx2 *s){
    if(!s)return NULL;
    ConPlayer *p=calloc(1,sizeof(*p));if(!p)return NULL;
    p->session=s;p->out=con_output_create();
    if(p->out)p->media=con_media_create(con_output_present,p->out);
    p->video=malloc(CNX2_VIDEO_CAP);p->audio=malloc(CNX2_AUDIO_CAP);
    if(!p->media||!p->video||!p->audio){con_player_destroy(p);return NULL;}
    p->have_audio=con_output_audio_open(p->out)==0;
    if(!p->have_audio)p->stats.audio_errors++;
    p->dropped=con_nx2_status(s).video_dropped;
    return p;
}
void con_player_destroy(ConPlayer *p){
    if(!p)return;
    con_media_destroy(p->media);con_output_destroy(p->out);
    free(p->video);free(p->audio);free(p);
}
ConPlayerStats con_player_stats(const ConPlayer *p){return p?p->stats:(ConPlayerStats){0};}
int con_player_step(ConPlayer *p,PadState *pad){
    if(!p||!pad)return -1;
    ConNx2Status st=con_nx2_status(p->session);
    if(st.state!=CNX2_CONNECTED)return st.state==CNX2_CONNECTING?0:-1;
    if(st.video_dropped!=p->dropped){p->dropped=st.video_dropped;con_media_discontinuity(p->media);}
    ConControllerState state;con_input_read(pad,&state);
    int input=con_nx2_controller(p->session,&state);
    /* Bound work per tick and drain audio before potentially blocking presentation. */
    for(int i=0;i<8;i++){
        ConNx2Audio a;int rc=con_nx2_audio(p->session,&a,p->audio,CNX2_AUDIO_CAP/sizeof(int16_t));
        if(rc<=0){if(rc<0)p->stats.audio_errors++;break;}
        if(!p->have_audio)continue;
        rc=con_output_audio(p->out,&a,p->audio);
        if(rc>0)p->stats.audio_backpressure++;else if(rc<0)p->stats.audio_errors++;
    }
    for(int i=0;i<2;i++){
        ConNx2Video v;int rc=con_nx2_video(p->session,&v,p->video,CNX2_VIDEO_CAP);
        if(rc==0)break;
        if(rc<0){p->stats.video_errors++;con_nx2_need_keyframe(p->session);break;}
        rc=con_media_submit(p->media,&v,p->video);
        if(rc<0){p->stats.video_errors++;con_media_discontinuity(p->media);con_nx2_need_keyframe(p->session);}
        else p->stats.pictures+=(unsigned)rc;
    }
    int recovery=con_nx2_pump(p->session);
    return input==CON_OK&&recovery==CON_OK?0:-1;
}
