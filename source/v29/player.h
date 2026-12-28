#ifdef NX2_MEDIA
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
typedef struct {FILE *f; uint64_t base,len,pos;} VideoIO;
static int video_read(void *opaque,uint8_t *buf,int count){VideoIO *v=opaque;if(count<=0)return AVERROR(EINVAL);if(v->pos>=v->len)return AVERROR_EOF;size_t n=(uint64_t)count>v->len-v->pos?(size_t)(v->len-v->pos):(size_t)count;if(fseeko(v->f,(off_t)(v->base+v->pos),SEEK_SET))return AVERROR(EIO);size_t got=fread(buf,1,n,v->f);v->pos+=got;return got?(int)got:AVERROR(EIO);}
static int64_t video_seek(void *opaque,int64_t off,int whence){VideoIO *v=opaque;if(whence&AVSEEK_SIZE)return (int64_t)v->len;whence&=~AVSEEK_FORCE;int64_t base=whence==SEEK_SET?0:whence==SEEK_CUR?(int64_t)v->pos:whence==SEEK_END?(int64_t)v->len:-1;if(base<0||off < -base||off>(int64_t)v->len-base)return AVERROR(EINVAL);v->pos=(uint64_t)(base+off);return (int64_t)v->pos;}
static int video_open(const char *path,uint64_t ordinal,VideoIO *v){uint8_t h[128],dig[32],*toc=NULL;Hash hash;int ok=0;memset(v,0,sizeof(*v));v->f=fopen(path,"rb");if(!v->f)return 0;if(fseeko(v->f,0,SEEK_END))goto end;off_t sz=ftello(v->f);if(sz<128||fseeko(v->f,0,SEEK_SET)||fread(h,1,128,v->f)!=128)goto end;if(memcmp(h,"NUP\1",4)||le32(h+4)!=0x00010080u||le64(h+8)!=128||le64(h+64)!=(uint64_t)sz)goto end;uint64_t n=le64(h+16),blob=le64(h+56);uint32_t pk=le32(h+72);if(n<48||n>TOC_CAP||!within(128,n,sz)||blob<128+n||blob>(uint64_t)sz)goto end;toc=malloc(n);if(!toc||fread(toc,1,n,v->f)!=n)goto end;start(&hash);update(&hash,toc,n);finish(&hash,dig);if(memcmp(dig,h+24,32)||memcmp(toc,"TOC\1",4)||le32(toc+4)!=pk)goto end;uint64_t p=48,nd=le64(toc+8),nf=le64(toc+16);if(pk>(n-p)/64)goto end;p+=(uint64_t)pk*64;if(nd>(n-p)/24)goto end;p+=nd*24;if(nf>(n-p)/80||ordinal>=nf)goto end;const uint8_t *r=toc+p+ordinal*80;v->len=le64(r+8);v->base=le64(r+16);if(r[64]||r[65]||!v->len||v->len>DATA_CAP||le64(r+24)!=v->len||v->base<blob||!within(v->base,v->len,sz))goto end;ok=1;end:free(toc);if(!ok){fclose(v->f);v->f=NULL;}return ok;}
#include <libswresample/swresample.h>
#include <libavutil/channel_layout.h>
#include <libavutil/samplefmt.h>
#include <malloc.h>
#define AC_SLOTS 8
#define AC_BLOCK 4096
#define AC_PCM 32768
#define AC_RATE 48000
typedef struct {
 VideoIO v; AVFormatContext *fmt; AVIOContext *io; AVCodecContext *dec;
 AVPacket *pkt; AVFrame *frame; SwrContext *swr;
 int opened, stream, service, active, eof, drain, pending, used, rate;
 double epoch, offset, tb, last_move, clock;
 uint64_t submitted, base_count, played;
 int64_t pcm_start, next_sample;
 int16_t *pcm; AudioOutBuffer slots[AC_SLOTS]; int busy[AC_SLOTS];
} AudioClock;
static void ac_close(AudioClock *a){
 if(a->service){audoutStopAudioOut();bool flushed=false;audoutFlushAudioOutBuffers(&flushed);audoutExit();}
 for(int i=0;i<AC_SLOTS;i++)free(a->slots[i].buffer);
 free(a->pcm);swr_free(&a->swr);av_frame_free(&a->frame);av_packet_free(&a->pkt);avcodec_free_context(&a->dec);
 if(a->opened)avformat_close_input(&a->fmt);else avformat_free_context(a->fmt);
 if(a->io){av_freep(&a->io->buffer);avio_context_free(&a->io);}if(a->v.f)fclose(a->v.f);
 memset(a,0,sizeof(*a));
}
static int ac_resampler(AudioClock *a,AVFrame *f){
 if(a->swr)return f->sample_rate==a->rate;
 a->rate=f->sample_rate;if(a->rate<8000||a->rate>192000)return 0;
#if LIBAVUTIL_VERSION_MAJOR >= 57
 AVChannelLayout out=AV_CHANNEL_LAYOUT_STEREO;
 AVChannelLayout in={0};if(f->ch_layout.nb_channels<1||f->ch_layout.nb_channels>8)return 0;
 if(av_channel_layout_copy(&in,&f->ch_layout)<0)return 0;
 if(in.order==AV_CHANNEL_ORDER_UNSPEC){int c=in.nb_channels;av_channel_layout_uninit(&in);av_channel_layout_default(&in,c);}
 int ret=swr_alloc_set_opts2(&a->swr,&out,AV_SAMPLE_FMT_S16,AC_RATE,&in,f->format,a->rate,0,NULL);av_channel_layout_uninit(&in);if(ret<0)return 0;
#else
 if(f->channels<1||f->channels>8)return 0;
 int64_t layout=f->channel_layout?f->channel_layout:av_get_default_channel_layout(f->channels);
 a->swr=swr_alloc_set_opts(NULL,AV_CH_LAYOUT_STEREO,AV_SAMPLE_FMT_S16,AC_RATE,layout,f->format,a->rate,0,NULL);
#endif
 return a->swr&&swr_init(a->swr)>=0;
}
/* Decode one frame from the independent audio reader; preserve a single
   timeline in 48 kHz sample units, relative to the actual video seek point. */
static int ac_decode(AudioClock *a,double deadline){
 while(now()<deadline){
  int z=avcodec_receive_frame(a->dec,a->frame);
  if(z==AVERROR_EOF)return 0;
  if(z==AVERROR(EAGAIN)){
   if(a->eof){if(a->drain)return 0;z=avcodec_send_packet(a->dec,NULL);a->drain=1;if(z<0&&z!=AVERROR_EOF)return -1;continue;}
   z=av_read_frame(a->fmt,a->pkt);if(z<0){a->eof=1;continue;}
   if(a->pkt->stream_index==a->stream){z=avcodec_send_packet(a->dec,a->pkt);av_packet_unref(a->pkt);if(z<0)return -1;}else av_packet_unref(a->pkt);
   continue;
  }
  if(z<0)return -1;
  AVFrame *f=a->frame;if(!ac_resampler(a,f)||f->nb_samples<0||f->nb_samples>AC_PCM){av_frame_unref(f);return -1;}
  int64_t d=swr_get_delay(a->swr,a->rate);if(av_rescale_rnd(d+f->nb_samples,AC_RATE,a->rate,AV_ROUND_UP)>AC_PCM){av_frame_unref(f);return -1;}
  int64_t ts=f->best_effort_timestamp;int64_t start=ts==AV_NOPTS_VALUE?a->next_sample:(int64_t)llround((ts*a->tb-a->offset-a->epoch)*AC_RATE-d*(double)AC_RATE/a->rate);
  /* Millisecond-scale timestamp quantization must not add gaps or overlap. */
  if(a->next_sample!=INT64_MIN&&llabs(start-a->next_sample)<96)start=a->next_sample;
  if(start==INT64_MIN)start=(int64_t)a->submitted;
  uint8_t *dst=(uint8_t*)a->pcm;z=swr_convert(a->swr,&dst,AC_PCM,(const uint8_t**)f->extended_data,f->nb_samples);av_frame_unref(f);
  if(z<0)return -1;if(!z)continue;
  a->pcm_start=start;a->next_sample=start+z;a->pending=z;a->used=0;return 1;
 }
 return 2;
}
static int ac_pump(AudioClock *a,double deadline){
 if(!a->service)return 0;
 AudioOutBuffer *released=NULL;uint32_t count=0;
 /* Drain the released-buffer queue before reusing any DMA memory. */
 if(R_FAILED(audoutGetReleasedAudioOutBuffer(&released,&count)))return -1;
 for(int i=0;i<AC_SLOTS;i++)if(a->busy[i]){bool contains=true;Result r=audoutContainsAudioOutBuffer(&a->slots[i],&contains);if(R_FAILED(r))return -1;if(!contains)a->busy[i]=0;}
 for(int i=0;i<AC_SLOTS&&now()<deadline;i++)if(!a->busy[i]){
  while(a->used>=a->pending||a->pcm_start+a->pending<=(int64_t)a->submitted){
   int z=ac_decode(a,deadline);if(z==0||z==2)return 1;if(z<0)return -1;
  }
  int64_t pos=a->pcm_start+a->used;int n;int16_t *out=a->slots[i].buffer;
  if(pos>(int64_t)a->submitted){int64_t gap=pos-(int64_t)a->submitted;n=gap>AC_BLOCK?AC_BLOCK:(int)gap;memset(out,0,(size_t)n*4);}
  else {if(pos<(int64_t)a->submitted)a->used+=(int)((int64_t)a->submitted-pos);n=a->pending-a->used;if(n>AC_BLOCK)n=AC_BLOCK;if(n<=0)continue;memcpy(out,a->pcm+a->used*2,(size_t)n*4);a->used+=n;}
  a->slots[i].data_size=(uint64_t)n*4;
  armDCacheFlush(out,(size_t)n*4);
  Result r=audoutAppendAudioOutBuffer(&a->slots[i]);if(R_FAILED(r)){report("Audio submit failed: 0x%08X\n",(unsigned)r);return -1;}
  a->busy[i]=1;a->submitted+=n;
 }
 return 1;
}
static int ac_open(AudioClock *a,const char *path,uint64_t ordinal,double pts,double offset){
 ac_close(a);a->epoch=pts;a->offset=offset;a->next_sample=INT64_MIN;
 if(!video_open(path,ordinal,&a->v))goto fail;
 uint8_t *b=av_malloc(65536);if(!b)goto fail;
 a->io=avio_alloc_context(b,65536,0,&a->v,video_read,NULL,video_seek);if(!a->io){av_free(b);goto fail;}
 a->fmt=avformat_alloc_context();if(!a->fmt)goto fail;a->fmt->pb=a->io;a->fmt->flags|=AVFMT_FLAG_CUSTOM_IO;a->fmt->probesize=2*1024*1024;a->fmt->max_analyze_duration=2*AV_TIME_BASE;
 if(avformat_open_input(&a->fmt,NULL,av_find_input_format("matroska"),NULL)<0)goto fail;a->opened=1;
 if(avformat_find_stream_info(a->fmt,NULL)<0)goto fail;
 a->stream=av_find_best_stream(a->fmt,AVMEDIA_TYPE_AUDIO,-1,-1,NULL,0);if(a->stream<0)goto fail;
 AVStream *s=a->fmt->streams[a->stream];a->tb=av_q2d(s->time_base);if(a->tb<=0)goto fail;
 const AVCodec *codec=avcodec_find_decoder(s->codecpar->codec_id);if(!codec)goto fail;
 a->dec=avcodec_alloc_context3(codec);if(!a->dec||avcodec_parameters_to_context(a->dec,s->codecpar)<0||avcodec_open2(a->dec,codec,NULL)<0)goto fail;
 a->pkt=av_packet_alloc();a->frame=av_frame_alloc();a->pcm=malloc(AC_PCM*4);if(!a->pkt||!a->frame||!a->pcm)goto fail;
 if(pts>0.05){int64_t seek=(int64_t)((pts+offset-0.10)/a->tb);if(av_seek_frame(a->fmt,a->stream,seek,AVSEEK_FLAG_BACKWARD)<0)goto fail;avcodec_flush_buffers(a->dec);}
 Result r=audoutInitialize();if(R_FAILED(r))goto fail;a->service=1;
 if(audoutGetSampleRate()!=AC_RATE||audoutGetChannelCount()!=2)goto fail;
 for(int i=0;i<AC_SLOTS;i++){a->slots[i].buffer=memalign(4096,AC_BLOCK*4);if(!a->slots[i].buffer)goto fail;a->slots[i].buffer_size=AC_BLOCK*4;}
 if(ac_pump(a,now()+3.0)<0||!a->submitted)goto fail;
 if(R_FAILED(audoutGetAudioOutPlayedSampleCount(&a->base_count)))goto fail;
 if(R_FAILED(audoutStartAudioOut()))goto fail;
 a->active=1;a->clock=pts;a->last_move=now();report("Audio epoch %.3f: %s, 48 kHz stereo, queued=%llu\n",pts,codec->name,(unsigned long long)a->submitted);return 1;
 fail:report("Audio start failed at %.3f\n",pts);ac_close(a);return 0;
}
static int ac_tick(AudioClock *a){
 if(!a->active)return 0;
 if(ac_pump(a,now()+0.08)<0)return -1;
 uint64_t count=0;if(R_FAILED(audoutGetAudioOutPlayedSampleCount(&count))||count<a->base_count)return -1;
 uint64_t played=count-a->base_count;if(played>a->submitted)played=a->submitted;
 if(played!=a->played){a->played=played;a->last_move=now();}
 a->clock=a->epoch+played/(double)AC_RATE;
 if(now()-a->last_move>0.6)return -1;
 return 1;
}

static void video_player(void){Row *r=row_at(listpos);if(!r||r->dir||r->codec||!index_ok||selected<0||selected>=narch)return;const char *ext=strrchr(r->name,'.');if(!ext||strcasecmp(ext,".webm"))return;char path[600],msg[160];snprintf(path,sizeof(path),"%s/%s",ARCHIVES,files[selected]);VideoIO v={0};AudioClock audio={0};int audio_restart=1,audio_failed=0;AVFormatContext *fmt=NULL;AVIOContext *io=NULL;AVCodecContext *dec=NULL;AVPacket *pkt=NULL;AVFrame *frame=NULL;struct SwsContext *sws=NULL;uint8_t *buf=NULL;int opened=0,vs=-1,paused=0,stop=0,failed=1,frames=0;double origin=0,wall=0,last=0,duration=0; char resume_path[640]={0}; double resume=0;sky_hidden=1;logfile=fopen(ROOT "/media.log","w");report("Video begin: %s\n",r->name);strcpy(msg,T("Cannot open RAW video"));if(!video_open(path,r->ordinal,&v))goto end;buf=av_malloc(65536);if(!buf)goto end;io=avio_alloc_context(buf,65536,0,&v,video_read,NULL,video_seek);if(!io)goto end;buf=NULL;fmt=avformat_alloc_context();if(!fmt)goto end;fmt->pb=io;fmt->flags|=AVFMT_FLAG_CUSTOM_IO;fmt->probesize=2*1024*1024;fmt->max_analyze_duration=2*AV_TIME_BASE;strcpy(msg,"WebM demux failed");if(avformat_open_input(&fmt,NULL,av_find_input_format("matroska"),NULL)<0)goto end;opened=1;if(avformat_find_stream_info(fmt,NULL)<0)goto end;vs=av_find_best_stream(fmt,AVMEDIA_TYPE_VIDEO,-1,-1,NULL,0);if(vs<0)goto end;AVStream *st=fmt->streams[vs];strcpy(msg,"Unsupported video codec or dimensions");if((st->codecpar->codec_id!=AV_CODEC_ID_VP9&&st->codecpar->codec_id!=AV_CODEC_ID_VP8)||st->codecpar->width<=0||st->codecpar->height<=0||st->codecpar->width>3840||st->codecpar->height>2160)goto end;const AVCodec *codec=avcodec_find_decoder(st->codecpar->codec_id);if(!codec)goto end;dec=avcodec_alloc_context3(codec);if(!dec||avcodec_parameters_to_context(dec,st->codecpar)<0)goto end;dec->thread_count=2;dec->max_pixels=3840LL*2160;if(avcodec_open2(dec,codec,NULL)<0)goto end;pkt=av_packet_alloc();frame=av_frame_alloc();if(!pkt||!frame)goto end;duration=fmt->duration>0?fmt->duration/(double)AV_TIME_BASE:0;report("%s %dx%d; duration %.2f; A/V playback\n",codec->name,dec->width,dec->height,duration);int as=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,-1,NULL,0);report("Audio track: %s\n",as>=0?"present":"none");snprintf(resume_path,sizeof(resume_path),ROOT "/resume-%08x-%llu.txt",(unsigned)({uint32_t h=2166136261u;for(const unsigned char *q=(const unsigned char*)files[selected];*q;q++)h=(h^*q)*16777619u;h;}),(unsigned long long)r->ordinal); FILE *rf=fopen(resume_path,"r");if(rf){if(fscanf(rf,"%lf",&resume)!=1||!isfinite(resume)||resume<5||duration<=0||resume>=duration-5)resume=0;fclose(rf);} failed=0;int eof=0,draining=0,seek_pending=0;double target=0,cursor=0,last_notice=0;double tb=av_q2d(st->time_base);double offset=st->start_time==AV_NOPTS_VALUE?0:st->start_time*tb;uint64_t prev=padGetButtons(&app_pad),latched=0; double seek_started=0; int first_resume=resume>0;while(!stop&&appletMainLoop()){
 padUpdate(&app_pad);uint64_t held=padGetButtons(&app_pad),k=(held&~prev)|latched;latched=0;prev=held;int tx,ty;double requested=-1;
 if(first_resume){requested=resume;first_resume=0;report("Resume request %.3f\n",resume);}
 if(touch_press(&tx,&ty)){report("Touch raw: %d,%d\n",tx,ty);if(ty>=674&&ty<720&&tx>=16&&tx<=1264&&duration>0)requested=duration*fmin(1.,fmax(0.,(tx-24)/1232.));else if(ty>=645&&ty<674&&tx>1050)k|=HidNpadButton_B;else if(ty>=645&&ty<674&&tx<350)k|=HidNpadButton_A;}
 if(k&(HidNpadButton_B|HidNpadButton_Plus))break;
 if(k&HidNpadButton_A){paused=!paused;if(paused){ac_close(&audio);}else{wall=now()-(last-origin);audio_restart=1;}rect(0,650,1280,36,C(8,18,36),255);text(24,668,1200,paused?T("Paused — A resume / B back"):T("Playing — A pause / B back"),0,WHITE);if(!present()){failed=1;strcpy(msg,T("Video presentation failed"));break;}}
 const uint64_t right=HidNpadButton_Right|HidNpadButton_StickLRight|HidNpadButton_StickRRight,left=HidNpadButton_Left|HidNpadButton_StickLLeft|HidNpadButton_StickRLeft;
 if(requested>=0||(k&(left|right))){double next=requested>=0?requested:(seek_pending?target:last)+((k&right)?10:-10);next=fmax(0,next);if(duration>0)next=fmin(next,fmax(0,duration-0.2));int accepted=0;
  if(tb>0){int64_t ts=(int64_t)((next+offset)/tb);int sr=av_seek_frame(fmt,vs,ts,AVSEEK_FLAG_BACKWARD);report("Seek request %.3f -> %.3f; result=%d\n",cursor,next,sr);if(sr>=0){avcodec_flush_buffers(dec);av_packet_unref(pkt);av_frame_unref(frame);eof=draining=0;accepted=1;}}
  if(accepted){ac_close(&audio);audio_restart=1;audio_failed=0;target=next;seek_pending=1;paused=0;last_notice=0;seek_started=now();}

  else {rect(0,650,1280,36,C(8,18,36),255);text(24,668,1200,T("Seek unavailable for this file"),0,WHITE);if(!present()){failed=1;strcpy(msg,T("Video presentation failed"));break;}}
 }
 if(paused){svcSleepThread(10000000LL);continue;}
 int z=avcodec_receive_frame(dec,frame);if(z==AVERROR(EAGAIN)){if(eof){if(draining)break;avcodec_send_packet(dec,NULL);draining=1;continue;}int rr=av_read_frame(fmt,pkt);if(rr<0){eof=1;continue;}if(pkt->stream_index==vs){z=avcodec_send_packet(dec,pkt);if(z<0&&z!=AVERROR(EAGAIN)){failed=1;strcpy(msg,T("Video packet decode failed"));stop=1;}}av_packet_unref(pkt);continue;}if(z==AVERROR_EOF)break;if(z<0){failed=1;strcpy(msg,T("Video frame decode failed"));break;}
 double pts=frame->best_effort_timestamp==AV_NOPTS_VALUE?(frames||seek_pending?cursor+1./30.:0):frame->best_effort_timestamp*tb-offset;cursor=pts;
 if(seek_pending&&pts+0.05<target&&now()-seek_started<5.0){if(now()-last_notice<0.20){av_frame_unref(frame);continue;}last_notice=now();report("Seek decoding pts=%.3f target=%.3f\n",pts,target);}
 int preview=seek_pending&&pts+0.05<target&&now()-seek_started<5.0;
 if(seek_pending&&!preview&&pts+0.05<target)report("Seek timeout; resuming at decoded frame %.3f\n",pts);
 if(seek_pending&&!preview){report("Seek reached: target=%.3f actual=%.3f\n",target,pts);seek_pending=0;origin=pts;wall=now();}else if(!frames){origin=pts;wall=now();}if(!preview&&audio_restart){audio_restart=0;if(as>=0&&!audio_failed&&!ac_open(&audio,path,r->ordinal,pts,offset)){audio_failed=1;report("Audio unavailable; continuing video only\n");}origin=pts;wall=now();}
 if(audio.active&&ac_tick(&audio)<0){report("Audio clock stalled or failed; continuing video only\n");double clock=audio.clock;ac_close(&audio);audio_failed=1;origin=clock;wall=now();}
 last=pts;double delay=preview?0:audio.active?pts-audio.clock:wall+(pts-origin)-now();if(!audio.active&&delay>2){wall=now()-(pts-origin);delay=0;}
 if(audio.active&&!preview&&delay < -0.12&&frames){av_frame_unref(frame);continue;}while(delay>0&&!stop&&appletMainLoop()){padUpdate(&app_pad);uint64_t h=padGetButtons(&app_pad);uint64_t pressed=h&~prev;prev=h;latched|=pressed;if(pressed&(HidNpadButton_B|HidNpadButton_Plus)){stop=1;break;}if(pressed)break;svcSleepThread((int64_t)(fmin(delay,0.005)*1e9));if(audio.active&&ac_tick(&audio)<0){report("Audio clock stalled or failed during wait\n");double clock=audio.clock;ac_close(&audio);audio_failed=1;origin=clock;wall=now();}delay=audio.active?pts-audio.clock:wall+(pts-origin)-now();}if(stop)break;
 if(frame->width<=0||frame->height<=0||frame->width>3840||frame->height>2160){failed=1;strcpy(msg,T("Frame dimensions out of bounds"));break;}int dw=W,dh=(int)((int64_t)W*frame->height/frame->width);if(dh>H){dh=H;dw=(int)((int64_t)H*frame->width/frame->height);}if(dw<1||dh<1){failed=1;break;}memset(screen,0,(size_t)W*H*4);sws=sws_getCachedContext(sws,frame->width,frame->height,frame->format,dw,dh,AV_PIX_FMT_RGBA,SWS_BILINEAR,NULL,NULL,NULL);if(!sws){failed=1;strcpy(msg,T("Video conversion failed"));break;}uint8_t *dst[4]={(uint8_t*)(screen+(H-dh)/2*W+(W-dw)/2),NULL,NULL,NULL};int strides[4]={W*4,0,0,0};if(sws_scale(sws,(const uint8_t*const*)frame->data,frame->linesize,0,frame->height,dst,strides)!=dh){failed=1;break;}rect(0,650,1280,70,C(8,18,36),225);snprintf(msg,sizeof(msg),T("%s  |  %.1f / %.1f s  |  A Pause  •  LEFT/RIGHT Seek  •  B Back"),r->name,last,duration);text(24,675,1230,msg,0,WHITE);if(duration>0){rect(24,694,1232,5,C(48,64,84),255);rect(24,694,(int)(1232*fmin(1.,fmax(0.,last/duration))),5,CYAN,255);}if(!present()){failed=1;strcpy(msg,T("Video presentation failed"));break;}frames++;if(frames==1||frames%120==0)report("Video frames=%d pts=%.3f audio=%.3f drift=%.3f\n",frames,last,audio.active?audio.clock:-1.,audio.active?last-audio.clock:0.);av_frame_unref(frame);
 }if(!failed){if(seek_pending)report("Seek ended before target %.3f; last decoded %.3f\n",target,cursor);strcpy(msg,T("Video closed"));}end:sky_hidden=0;ac_close(&audio);if(opened&&frames>0&&!failed){FILE *rf=fopen(resume_path,"w");if(rf){fprintf(rf,"%.3f\n",duration>0&&last>=duration-5?0:last);fclose(rf);}}report("%s; frames=%d\n",msg,frames);sws_freeContext(sws);av_frame_free(&frame);av_packet_free(&pkt);avcodec_free_context(&dec);if(opened)avformat_close_input(&fmt);else avformat_free_context(fmt);if(io){av_freep(&io->buffer);avio_context_free(&io);}av_free(buf);if(v.f)fclose(v.f);if(logfile){fclose(logfile);logfile=NULL;}snprintf(selected_info.line[4],160,"%s",msg);dirty=1;}
#endif
