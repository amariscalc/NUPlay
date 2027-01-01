#include "con_output_nx2.h"
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
enum { WIDTH=1280, HEIGHT=720, SLOTS=4, AUDIO_BYTES=65536 };
struct ConOutput {
    Framebuffer fb;
    AudioOutBuffer audio[SLOTS];
    bool busy[SLOTS], audio_open;
};
ConOutput *con_output_create(void){
    ConOutput *o=calloc(1,sizeof(*o));if(!o)return NULL;
    if(R_FAILED(framebufferCreate(&o->fb,nwindowGetDefault(),WIDTH,HEIGHT,PIXEL_FORMAT_RGBA_8888,2)) ||
       R_FAILED(framebufferMakeLinear(&o->fb))){con_output_destroy(o);return NULL;}
    return o;
}
void con_output_destroy(ConOutput *o){
    if(!o)return;
    if(o->audio_open){audoutStopAudioOut();audoutExit();}
    for(int i=0;i<SLOTS;i++)free(o->audio[i].buffer);
    if(o->fb.has_init)framebufferClose(&o->fb);
    free(o);
}
int con_output_present(void *user,const uint8_t *rgba,int w,int h,int pitch){
    ConOutput *o=user;
    if(!o||!rgba||w<=0||h<=0||w>1920||h>1080||pitch<w*4)return -1;
    int dw=WIDTH,dh=h*WIDTH/w;if(dh>HEIGHT){dh=HEIGHT;dw=w*HEIGHT/h;}
    if(dw<=0||dh<=0)return -1;
    u32 stride=0;uint8_t *fb=framebufferBegin(&o->fb,&stride);if(!fb)return -1;
    if(stride<WIDTH*4){framebufferEnd(&o->fb);return -1;}
    if(w==WIDTH&&h==HEIGHT){
        for(int y=0;y<HEIGHT;y++)memcpy(fb+y*stride,rgba+y*pitch,WIDTH*4);
        framebufferEnd(&o->fb);return 0;
    }
    int x0=(WIDTH-dw)/2,y0=(HEIGHT-dh)/2;
    for(int y=0;y<HEIGHT;y++){
        uint32_t *dst=(uint32_t *)(fb+y*stride);
        for(int x=0;x<WIDTH;x++)dst[x]=RGBA8(0,0,0,255);
        if(y<y0||y>=y0+dh)continue;
        const uint8_t *src=rgba+(y-y0)*h/dh*pitch;
        if(dw==w)memcpy(dst+x0,src,w*4);
        else for(int x=0;x<dw;x++)memcpy(dst+x0+x,src+(x*w/dw)*4,4);
    }
    framebufferEnd(&o->fb);return 0;
}
int con_output_audio_open(ConOutput *o){
    if(!o)return -1;
    if(o->audio_open)return 0;
    for(int i=0;i<SLOTS;i++){
        if(!o->audio[i].buffer)o->audio[i].buffer=memalign(0x1000,AUDIO_BYTES);
        if(!o->audio[i].buffer)return -1;
        o->audio[i].buffer_size=AUDIO_BYTES;
    }
    if(R_FAILED(audoutInitialize()))return -1;
    if(audoutGetSampleRate()!=48000||audoutGetChannelCount()!=2||
       audoutGetPcmFormat()!=PcmFormat_Int16||R_FAILED(audoutStartAudioOut())){
        audoutExit();return -1;
    }
    o->audio_open=true;return 0;
}
int con_output_audio(ConOutput *o,const ConNx2Audio *a,const int16_t *src){
    if(!o||!o->audio_open)return -1;
    /* Drain release notifications and only reuse buffers no longer owned by audout. */
    for(int i=0;i<SLOTS;i++){
        AudioOutBuffer *released=NULL;u32 count=0;
        if(R_FAILED(audoutGetReleasedAudioOutBuffer(&released,&count)))return -1;
        if(!count)break;
    }
    for(int i=0;i<SLOTS;i++){
        if(o->busy[i]){
            bool contains=true;
            if(R_FAILED(audoutContainsAudioOutBuffer(&o->audio[i],&contains)))return -1;
            o->busy[i]=contains;
        }
        if(o->busy[i])continue;
        int n=con_media_stereo(a,src,o->audio[i].buffer,AUDIO_BYTES/sizeof(int16_t));
        if(n<=0)return -1;
        o->audio[i].data_size=(u64)n*4;
        if(R_FAILED(audoutAppendAudioOutBuffer(&o->audio[i])))return -1;
        o->busy[i]=true;return 0;
    }
    return 1;
}
static int16_t stick(s32 v){return v>32767?32767:v<-32768?-32768:(int16_t)v;}
void con_input_read(PadState *pad,ConControllerState *s){
    memset(s,0,sizeof(*s));s->touches[0].id=s->touches[1].id=-1;s->orientation[3]=1;
    padUpdate(pad);u64 b=padGetButtons(pad);
#define MAP(a,c) if(b & HidNpadButton_##a)s->buttons|=CON_BUTTON_##c
    MAP(B,CROSS);MAP(A,CIRCLE);MAP(Y,SQUARE);MAP(X,TRIANGLE);
    MAP(Left,LEFT);MAP(Right,RIGHT);MAP(Up,UP);MAP(Down,DOWN);
    MAP(L,L1);MAP(R,R1);MAP(StickL,L3);MAP(StickR,R3);
    MAP(Plus,OPTIONS);MAP(Minus,SHARE);
#undef MAP
    s->l2=(b&HidNpadButton_ZL)?255:0;s->r2=(b&HidNpadButton_ZR)?255:0;
    HidAnalogStickState l=padGetStickPos(pad,0),r=padGetStickPos(pad,1);
    s->left_x=stick(l.x);s->left_y=stick(l.y);s->right_x=stick(r.x);s->right_y=stick(r.y);
}
