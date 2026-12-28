/* The opening of NUPlay: northern lights, the N of the logo drawn by a point of light, and the name; then the N goes to its corner
 * and the first screen appears over the same sky. Everything follows the clock, so a slow frame never makes it longer. Any button
 * or a touch skips it. */
#define INTRO_TIME 2.4
#define INTRO_FLY 0.8
#define INTRO_ALL 1.05  /* the flight, and the first screen appearing */
static float sky_light=.88f,sky_veil=1,ring_light=1;
static void intro_sky(double t,float light,float veil,uint32_t *out){
 sky_base=t+3;sky_from=now();sky_light=light;sky_veil=veil;
 if(using_gpu)memset(out,0,(size_t)W*H*4);else{sky_draw(sky_base,light);sky_paint(out,veil);}}
/* a text, letter by letter; `t` starts at its first one */
static void intro_text(int y,const char *s,int font,int gap,uint32_t color,double t,double each,float light){
 int width=-gap;char one[8];
 for(const char *q=s;*q;){const char *a=q;glyph_index(&q);snprintf(one,sizeof(one),"%.*s",(int)(q-a),a);width+=textwidth(one,font)+gap;}
 int x=(LOG_W-width)/2;
 for(int k=0;*s;k++){
  const char *a=s;glyph_index(&s);snprintf(one,sizeof(one),"%.*s",(int)(s-a),a);
  float v=ease(t,k*each,k*each+.35);text_alpha=(unsigned)(255*v*light);
  if(text_alpha)text(x,y+(int)((1-v)*14),200,one,font,color);
  x+=textwidth(one,font)+gap;}
 text_alpha=255;
}
static void intro_logo(double t,float light){
 intro_text(424,"NUPlay",F_TITLE,3,WHITE,t-1.0,.06,light);
 text_alpha=(unsigned)(255*ease(t,1.25,1.7)*light);if(text_alpha)wordmark((LOG_W-WORDMARK_W*2/3)/2,466);
 text_alpha=(unsigned)(255*ease(t,1.5,1.9)*light);if(text_alpha)text_mid(0,640,LOG_W,AURORA_AUTHOR,F_TEXT,MUTED);
 text_alpha=255;
}
static void intro_draw(double t){intro_sky(t,ease(t,0,.9),0,screen);mark(576,218,1,ease(t,.25,1.2));intro_logo(t,1);}
/* `u` seconds after the opening's time `t`: `to` is the first screen, without its logo, and `sky` what was behind (no GPU) */
static void intro_fly(double t,double u,const uint32_t *to,const uint32_t *sky){
 float f=ease(u,0,INTRO_FLY),in=ease(u,.45,INTRO_ALL),end=ease(u,.7,INTRO_ALL);unsigned a=(unsigned)(in*255);
 if(using_gpu){intro_sky(t+u*.7,1-.12f*f,f,screen);}
 ring_light=in;
 if(a==255)memcpy(screen,to,(size_t)W*H*4);
 else for(size_t i=0;i<(size_t)W*H;i++)screen[i]=mix(sky?sky[i]:0,to[i],a);
 intro_logo(9,1-ease(u,0,.25));
 mark(576+(48-576)*f,218+(40-218)*f,1+(MARK_SIZE-1)*f,1);
 text_alpha=(unsigned)(255*end);if(text_alpha){text(90,57,180,"NUPlay",F_HEAD,WHITE);wordmark(48,83);}text_alpha=255;
}
#ifndef UI_PREVIEW
static int touch_press(int *x,int *y);
static void input_log(const char *kind,uint64_t k,int x,int y);
/* the buttons held when it ends, so that the one that skipped it does nothing else */
static uint64_t intro_run(void){
 uint32_t *to=malloc((size_t)W*H*4),*sky=using_gpu?NULL:malloc((size_t)W*H*4);int ok=to&&(using_gpu||sky);
 double start=now(),t=0,u;int x,y,skip=0,frames=0;
 transition=0;  /* (no screen change of its own meanwhile) */
 padUpdate(&app_pad);uint64_t held=padGetButtons(&app_pad);
 while(ok&&!skip&&(t=now()-start)<INTRO_TIME&&app_running()){
  intro_draw(t);if(!present())break;
  padUpdate(&app_pad);uint64_t was=held;held=padGetButtons(&app_pad);
  /* (the press that opened NUPlay may still be held, and be seen only now) */
  int touched=touch_press(&x,&y);if(t>.6)skip=(held&~was)!=0||touched;
  frames++;
 }
 if(ok){
  if(sky)intro_sky(t,1,0,sky);
  logo_away=1;draw();memcpy(to,screen,(size_t)W*H*4);
  start=now();double speed=skip?2.5:1;
  while((u=(now()-start)*speed)<INTRO_ALL&&app_running()){intro_fly(t,u,to,sky);if(!present())break;}
  logo_away=0;
 }
 sky_light=.88f;sky_veil=ring_light=1;sky_from=now();
 input_log(skip?"intro skipped":"intro shown",held,frames,ok);  /* (x: its frames) */
 free(to);free(sky);dirty=1;
 padUpdate(&app_pad);return padGetButtons(&app_pad);
}
#endif
