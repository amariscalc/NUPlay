#include "../ports/con-nx2/con_media.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int frames;
static int show(void *u,const uint8_t *rgba,int w,int h,int stride){
    (void)u;assert(w==320&&h==180&&stride==w*4);assert(rgba[3]==255);
    unsigned varied=0;for(int i=4;i<w*4;i+=4)if(memcmp(rgba,rgba+i,3))varied++;
    assert(varied);frames++;return 0;
}
static void submit(ConMedia *m,const char *file,unsigned codec,unsigned kind,unsigned flags,unsigned key){
    FILE *f=fopen(file,"rb");assert(f);assert(!fseek(f,0,SEEK_END));long n=ftell(f);assert(n>0&&n<CNX2_VIDEO_CAP);rewind(f);
    unsigned char *b=malloc((size_t)n);assert(b&&fread(b,1,(size_t)n,f)==(size_t)n);fclose(f);
    ConNx2Video v={.size=(size_t)n,.codec=codec,.width=320,.height=180,.kind=kind,.flags=flags,.keyframe=key};
    assert(con_media_submit(m,&v,b)>=0);free(b);
}
int main(int argc,char **argv){
    assert(argc==5);ConMedia *m=con_media_create(show,NULL);assert(m);
    for(int k=0;k<2;k++){
        unsigned codec=k?CON_CODEC_H265:CON_CODEC_H264;
        con_media_reset(m);
        submit(m,argv[k*2+1],codec,CON_VIDEO_PARAMETER_SETS,0,0);
        submit(m,argv[k*2+2],codec,CON_VIDEO_PICTURE,0,0);assert(frames==k);
        submit(m,argv[k*2+2],codec,CON_VIDEO_PICTURE,0,1);
        assert(con_media_flush(m)>=0&&frames==k+1);
        con_media_reset(m);
        submit(m,argv[k*2+1],codec,CON_VIDEO_PARAMETER_SETS,0,0);
        submit(m,argv[k*2+2],codec,CON_VIDEO_PICTURE,CON_VIDEO_FLAG_DECODE_ONLY,1);
        assert(con_media_flush(m)>=0&&frames==k+1);
    }
    con_media_destroy(m);
    int16_t mono[]={1,-2,3}, stereo[6];
    ConNx2Audio a={.pcm_count=3,.samples_per_channel=3,.channels=1,.sample_rate=48000};
    assert(con_media_stereo(&a,mono,stereo,6)==3&&stereo[0]==1&&stereo[1]==1&&stereo[2]==-2&&stereo[3]==-2);
    a.channels=2;a.pcm_count=6;int16_t out[6];assert(con_media_stereo(&a,stereo,out,6)==3&&!memcmp(stereo,out,sizeof(out)));
    a.sample_rate=44100;assert(con_media_stereo(&a,stereo,out,6)==-1);
    puts("H264/H265: real decode, parameter sets, keyframe gating, decode-only, RGBA and PCM PASS");
}
