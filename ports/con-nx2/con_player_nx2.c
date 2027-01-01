#include "con_player_nx2.h"
#include <stdlib.h>
struct ConPlayer {
    ConPlayerCore *core;
    ConOutput *out;
    int audio_ready;
};
static int audio_sink(void *user,const ConNx2Audio *a,const int16_t *pcm){
    return con_output_audio(user,a,pcm);
}
ConPlayer *con_player_create(ConNx2 *s){
    if(!s)return NULL;
    ConPlayer *p=calloc(1,sizeof(*p));if(!p)return NULL;
    p->out=con_output_create();
    if(!p->out){con_player_destroy(p);return NULL;}
    p->audio_ready=con_output_audio_open(p->out)==0;
    p->core=con_player_core_create(s,con_output_present,p->audio_ready?audio_sink:NULL,p->out);
    if(!p->core){con_player_destroy(p);return NULL;}
    return p;
}
void con_player_destroy(ConPlayer *p){
    if(!p)return;
    con_player_core_destroy(p->core);con_output_destroy(p->out);free(p);
}
ConPlayerStats con_player_stats(const ConPlayer *p){
    ConPlayerStats st=con_player_core_stats(p?p->core:NULL);
    if(p&&!p->audio_ready)st.audio_errors++;
    return st;
}
int con_player_step(ConPlayer *p,PadState *pad){
    if(!p||!pad)return CON_ERR_INVALID_ARGUMENT;
    ConControllerState state;con_input_read(pad,&state);
    return con_player_core_step(p->core,&state);
}
