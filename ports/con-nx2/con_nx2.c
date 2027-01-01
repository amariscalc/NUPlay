#include "con_nx2.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

enum { VIDEO_SLOTS=4, AUDIO_SLOTS=16 };
_Static_assert(CON_ENGINE_ABI_VERSION==2, "Review the upstream ABI before updating Con");
typedef struct { ConNx2Video meta; uint8_t data[CNX2_VIDEO_CAP]; } VideoSlot;
typedef struct { ConNx2Audio meta; int16_t pcm[CNX2_AUDIO_CAP/sizeof(int16_t)]; } AudioSlot;
struct ConNx2 {
    ConSession *session;
    pthread_mutex_t video_lock, audio_lock;
    VideoSlot video[VIDEO_SLOTS];
    AudioSlot audio[AUDIO_SLOTS];
    unsigned vr,vn,ar,an;
    atomic_uint state, reason, stage, video_dropped, audio_dropped, need_idr;
};

static void video_event(ConNx2 *b, ConVideoEvent *v) {
    v->accepted=0;
    if (!v->data || !v->size || v->size>v->padded_size ||
        v->padded_size>CNX2_VIDEO_CAP || pthread_mutex_trylock(&b->video_lock)) {
        atomic_fetch_add(&b->video_dropped,1);
        atomic_store(&b->need_idr,1);
        return;
    }
    if (b->vn<VIDEO_SLOTS) {
        VideoSlot *s=&b->video[(b->vr+b->vn)%VIDEO_SLOTS];
        s->meta=(ConNx2Video){v->size,v->padded_size,v->codec,v->width,v->height,
            v->kind,v->frames_lost,v->frame_index,v->keyframe,v->flags,v->profile,atomic_load(&b->video_dropped)};
        memcpy(s->data,v->data,v->size);
        /* Decoder padding is owned by us, not the transient engine buffer. */
        memset(s->data+v->size,0,v->padded_size-v->size);
        b->vn++;
        v->accepted=1;
    } else {
        atomic_fetch_add(&b->video_dropped,1);
        atomic_store(&b->need_idr,1);
    }
    pthread_mutex_unlock(&b->video_lock);
}

static void audio_event(ConNx2 *b, const ConAudioEvent *a) {
    if (!a->decoded || !a->pcm || !a->pcm_count || !a->channels ||
        a->channels>8 || !a->sample_rate || a->pcm_count>CNX2_AUDIO_CAP/sizeof(int16_t) ||
        a->pcm_count%a->channels || a->samples_per_channel!=a->pcm_count/a->channels ||
        pthread_mutex_trylock(&b->audio_lock)) {
        atomic_fetch_add(&b->audio_dropped,1);
        return;
    }
    if (b->an==AUDIO_SLOTS) {
        b->ar=(b->ar+1)%AUDIO_SLOTS;
        b->an--;
        atomic_fetch_add(&b->audio_dropped,1);
    }
    AudioSlot *s=&b->audio[(b->ar+b->an)%AUDIO_SLOTS];
    s->meta=(ConNx2Audio){a->pcm_count,a->samples_per_channel,a->sample_rate,
        a->frame_index,a->channels,a->concealed};
    memcpy(s->pcm,a->pcm,a->pcm_count*sizeof(int16_t));
    b->an++;
    pthread_mutex_unlock(&b->audio_lock);
}

static void dispatch(void *user, ConEvent *e) {
    ConNx2 *b=user;
    if (!b || !e) return;
    switch (e->type) {
    case CON_EVENT_VIDEO: video_event(b,&e->data.video); break;
    case CON_EVENT_AUDIO: audio_event(b,&e->data.audio); break;
    case CON_EVENT_CONNECTED:
        { unsigned expected=CNX2_CONNECTING;
          atomic_compare_exchange_strong(&b->state,&expected,CNX2_CONNECTED); }
        break;
    case CON_EVENT_QUIT:
        atomic_store(&b->reason,e->data.quit.reason);
        atomic_store(&b->stage,e->data.quit.stage);
        atomic_store(&b->state,e->data.quit.is_error?CNX2_FAILED:CNX2_FINISHED);
        break;
    default: break;
    }
}

ConNx2 *con_nx2_create(void) {
    if (con_engine_abi_version()!=CON_ENGINE_ABI_VERSION) return NULL;
    ConNx2 *b=calloc(1,sizeof(*b));
    if (!b) return NULL;
    if (pthread_mutex_init(&b->video_lock,NULL)) {free(b);return NULL;}
    if (pthread_mutex_init(&b->audio_lock,NULL)) {
        pthread_mutex_destroy(&b->video_lock);free(b);return NULL;
    }
    atomic_init(&b->state,CNX2_IDLE);
    atomic_init(&b->reason,0);atomic_init(&b->stage,0);
    atomic_init(&b->video_dropped,0);atomic_init(&b->audio_dropped,0);
    atomic_init(&b->need_idr,0);
    return b;
}

int con_nx2_start(ConNx2 *b, const ConCloudConfig *cfg) {
    if (!b || !cfg || b->session) return CON_ERR_INVALID_ARGUMENT;
    b->vr=b->vn=b->ar=b->an=0;
    atomic_store(&b->reason,0);atomic_store(&b->stage,0);
    atomic_store(&b->video_dropped,0);atomic_store(&b->audio_dropped,0);
    atomic_store(&b->need_idr,0);
    ConSessionOptions o;
    int rc=con_session_options_default(&o);
    if (rc!=CON_OK) return rc;
    o.log_level=CON_LOG_NONE; o.video_capture_path=NULL;
    o.stats_interval_ms=0; o.discard_video=0; o.discard_audio=0;
    o.decode_audio=1; o.idr_on_fec_failure=1;
    atomic_store(&b->state,CNX2_CONNECTING);
    rc=con_session_start_cloud(cfg,&o,dispatch,b,&b->session);
    if (rc!=CON_OK || !b->session) {
        con_nx2_stop(b);
        atomic_store(&b->state,CNX2_FAILED);
        return rc==CON_OK?CON_ERR_NOT_READY:rc;
    }
    return CON_OK;
}

int con_nx2_controller(ConNx2 *b,const ConControllerState *s) {
    if (!b || !s || !b->session) return CON_ERR_INVALID_ARGUMENT;
    return con_session_set_controller_state(b->session,s);
}
void con_nx2_need_keyframe(ConNx2 *b) { if (b) atomic_store(&b->need_idr,1); }
int con_nx2_pump(ConNx2 *b) {
    if (!b || !b->session) return CON_ERR_NOT_READY;
    if (atomic_load(&b->state)!=CNX2_CONNECTED) return CON_ERR_NOT_READY;
    if (!atomic_exchange(&b->need_idr,0)) return CON_OK;
    int rc=con_session_request_keyframe(b->session);
    if (rc!=CON_OK) atomic_store(&b->need_idr,1);
    return rc;
}
ConNx2Status con_nx2_status(const ConNx2 *b) {
    if (!b) return (ConNx2Status){CNX2_FAILED,0,0,0,0};
    unsigned state=atomic_load(&b->state);
    return (ConNx2Status){state,atomic_load(&b->reason),atomic_load(&b->stage),
        atomic_load(&b->video_dropped),atomic_load(&b->audio_dropped)};
}
int con_nx2_video(ConNx2 *b,ConNx2Video *m,void *dst,size_t cap) {
    if (!b || !m || !dst) return -1;
    pthread_mutex_lock(&b->video_lock);
    int rc=0;
    if (b->vn) {
        VideoSlot *s=&b->video[b->vr]; *m=s->meta;
        if (cap<m->padded_size) rc=-1;
        else {memcpy(dst,s->data,m->padded_size);b->vr=(b->vr+1)%VIDEO_SLOTS;b->vn--;rc=1;}
    }
    pthread_mutex_unlock(&b->video_lock);return rc;
}
int con_nx2_audio(ConNx2 *b,ConNx2Audio *m,int16_t *dst,size_t cap) {
    if (!b || !m || !dst) return -1;
    pthread_mutex_lock(&b->audio_lock);
    int rc=0;
    if (b->an) {
        AudioSlot *s=&b->audio[b->ar]; *m=s->meta;
        if (cap<m->pcm_count) rc=-1;
        else {memcpy(dst,s->pcm,m->pcm_count*sizeof(*dst));b->ar=(b->ar+1)%AUDIO_SLOTS;b->an--;rc=1;}
    }
    pthread_mutex_unlock(&b->audio_lock);return rc;
}
void con_nx2_stop(ConNx2 *b) {
    if (!b) return;
    if (b->session) {
        /* Called outside callbacks: upstream free joins the session workers. */
        con_session_stop(b->session);con_session_free(b->session);b->session=NULL;
    }
    b->vr=b->vn=b->ar=b->an=0;
    atomic_store(&b->state,CNX2_IDLE);
}
void con_nx2_destroy(ConNx2 *b) {
    if (!b) return;
    con_nx2_stop(b);
    pthread_mutex_destroy(&b->audio_lock);pthread_mutex_destroy(&b->video_lock);free(b);
}
