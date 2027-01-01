#include "con_media.h"
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
struct ConMedia {
    AVCodecContext *ctx;
    AVFrame *frame;
    AVPacket *packet;
    struct SwsContext *sws;
    uint8_t *rgba, *params;
    size_t params_n, rgba_cap;
    uint32_t codec;
    int wait_key, have_codec;
    int64_t serial;
    ConMediaPresent present;
    void *user;
};
static void close_codec(ConMedia *m) {
    avcodec_free_context(&m->ctx);
    sws_freeContext(m->sws); m->sws=NULL;
    m->wait_key=1; m->have_codec=0;
}
ConMedia *con_media_create(ConMediaPresent cb, void *u) {
    if(!cb)return NULL;
    ConMedia *m=calloc(1,sizeof(*m)); if(!m)return NULL;
    m->present=cb;m->user=u;m->frame=av_frame_alloc();m->packet=av_packet_alloc();
    if(!m->frame||!m->packet){con_media_destroy(m);return NULL;}
    return m;
}
void con_media_destroy(ConMedia *m) {
    if(!m)return;
    close_codec(m); av_frame_free(&m->frame);av_packet_free(&m->packet);
    free(m->params);free(m->rgba);free(m);
}
void con_media_reset(ConMedia *m) {
    if(!m)return;
    close_codec(m);free(m->params);m->params=NULL;m->params_n=0;
}
void con_media_discontinuity(ConMedia *m){
    if(m&&m->ctx){avcodec_flush_buffers(m->ctx);m->wait_key=1;}
}
static int open_codec(ConMedia *m,uint32_t codec) {
    if(m->have_codec&&m->codec==codec)return 0;
    con_media_reset(m);
    enum AVCodecID id=codec==CON_CODEC_H264?AV_CODEC_ID_H264:
        codec==CON_CODEC_H265?AV_CODEC_ID_HEVC:AV_CODEC_ID_NONE;
    /* HDR requires a separate tone mapping path; do not silently display it as SDR. */
    const AVCodec *c=avcodec_find_decoder(id); if(!c)return -1;
    m->ctx=avcodec_alloc_context3(c);if(!m->ctx)return -1;
    m->ctx->thread_count=2;m->ctx->thread_type=FF_THREAD_SLICE;
    m->ctx->flags|=AV_CODEC_FLAG_LOW_DELAY;
    m->ctx->max_pixels=2048*1088;
    if(avcodec_open2(m->ctx,c,NULL)<0){close_codec(m);return -1;}
    m->codec=codec;m->have_codec=1;m->wait_key=1;return 0;
}
static int receive(ConMedia *m) {
    int result=0;
    for(;;){
        int rc=avcodec_receive_frame(m->ctx,m->frame);
        if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)return result;
        if(rc<0)return -1;
        AVFrame *f=m->frame;
        int w=f->width,h=f->height;
        if(w<=0||h<=0||w>1920||h>1080){av_frame_unref(f);return -1;}
        /* Timestamp low bit tracks decode-only pictures across delayed output. */
        int64_t pts=f->pts;
        if(pts==AV_NOPTS_VALUE||(pts&1)){av_frame_unref(f);continue;}
        size_t bytes=(size_t)w*h*4;
        if(bytes>m->rgba_cap){uint8_t *p=realloc(m->rgba,bytes+AV_INPUT_BUFFER_PADDING_SIZE);if(!p){av_frame_unref(f);return -1;}m->rgba=p;m->rgba_cap=bytes;}
        m->sws=sws_getCachedContext(m->sws,w,h,(enum AVPixelFormat)f->format,w,h,AV_PIX_FMT_RGBA,SWS_FAST_BILINEAR,NULL,NULL,NULL);
        if(!m->sws){av_frame_unref(f);return -1;}
        uint8_t *dst[4]={m->rgba};int strides[4]={w*4};
        int ok=sws_scale(m->sws,(const uint8_t *const *)f->data,f->linesize,0,h,dst,strides)==h;
        if(ok)ok=m->present(m->user,m->rgba,w,h,w*4)==0;
        av_frame_unref(f);if(!ok)return -1;result++;
    }
}
int con_media_submit(ConMedia *m,const ConNx2Video *v,const uint8_t *data) {
    if(!m||!v||!data||!v->size||v->size>CNX2_VIDEO_CAP||v->width>1920||v->height>1080)return -1;
    if(open_codec(m,v->codec)<0)return -1;
    if(v->kind==CON_VIDEO_PARAMETER_SETS){
        uint8_t *p=realloc(m->params,v->size);if(!p)return -1;
        m->params=p;memcpy(p,data,v->size);m->params_n=v->size;return 0;
    }
    if(v->kind!=CON_VIDEO_PICTURE)return -1;
    /* Upstream may deliberately supply a repaired picture as decode-only.
     * Local queue loss is signaled separately via con_media_discontinuity. */
    if(v->frames_lost&&!(v->flags&CON_VIDEO_FLAG_DECODE_ONLY))con_media_discontinuity(m);
    if(m->wait_key&&!v->keyframe)return 0;
    size_t prefix=v->keyframe?m->params_n:0;
    if(v->size>CNX2_VIDEO_CAP-prefix)return -1;
    av_packet_unref(m->packet);
    if(av_new_packet(m->packet,(int)(prefix+v->size))<0)return -1;
    if(prefix)memcpy(m->packet->data,m->params,prefix);
    memcpy(m->packet->data+prefix,data,v->size);
    m->packet->pts=(m->serial++*2)|!!(v->flags&CON_VIDEO_FLAG_DECODE_ONLY);
    m->packet->dts=m->packet->pts;
    if(v->keyframe)m->packet->flags|=AV_PKT_FLAG_KEY;
    int count=0;
    int rc=avcodec_send_packet(m->ctx,m->packet);
    if(rc==AVERROR(EAGAIN)){count=receive(m);if(count<0)rc=-1;else rc=avcodec_send_packet(m->ctx,m->packet);}
    av_packet_unref(m->packet);
    if(rc<0){avcodec_flush_buffers(m->ctx);m->wait_key=1;return -1;}
    m->wait_key=0;
    rc=receive(m);if(rc<0){avcodec_flush_buffers(m->ctx);m->wait_key=1;return rc;}return count+rc;
}
int con_media_flush(ConMedia *m){
    if(!m||!m->ctx)return -1;
    int rc=avcodec_send_packet(m->ctx,NULL);if(rc<0&&rc!=AVERROR_EOF)return -1;
    return receive(m);
}
int con_media_stereo(const ConNx2Audio *a,const int16_t *src,int16_t *dst,size_t cap){
    if(!a||!src||!dst||a->sample_rate!=48000||(a->channels!=1&&a->channels!=2)||
       a->samples_per_channel>INT_MAX||a->samples_per_channel>cap/2||
       a->pcm_count>CNX2_AUDIO_CAP/sizeof(int16_t)||a->pcm_count!=a->samples_per_channel*a->channels)return -1;
    for(size_t i=0;i<a->samples_per_channel;i++){dst[2*i]=src[a->channels*i];dst[2*i+1]=src[a->channels*i+a->channels-1];}
    return (int)a->samples_per_channel;
}
