/* The opening of NUPlay: northern lights, the N of the logo drawn by a point of light, and the name; then it fades into the first
 * screen. Everything follows the clock, so a slow frame never makes it longer. Any button or a touch skips it. */
#define INTRO_TIME 2.6
#define INTRO_FADE 0.4
#define SKY_W 160
#define SKY_H 90
static float intro_step(double t,double from,double to){float v=(float)fmin(fmax((t-from)/(to-from),0),1);return v*v*(3-2*v);}
/* the sky is worked out small and drawn smoothly over the whole screen */
static void intro_sky(double t,float light){
 static float sky[SKY_H][SKY_W+1][3];
 static const float tint[3][3]={{40,214,190},{104,226,255},{150,112,255}};
 for(int y=0;y<SKY_H;y++)for(int x=0;x<=SKY_W;x++){float v=(float)y/SKY_H;sky[y][x][0]=6+8*v;sky[y][x][1]=11+11*v;sky[y][x][2]=22+16*v;}
 for(int k=0;k<3;k++)for(int x=0;x<=SKY_W;x++){
  float u=(float)x/SKY_W,p=(float)t*(.55f+.17f*k)+k*2.1f;
  float low=SKY_H*(.50f-.09f*k+.085f*sinf(u*5.2f+p)+.045f*sinf(u*11.f-p*1.4f));  /* the curtain's lower edge */
  float ray=.62f+.38f*sinf(u*(34+9*k)+p*2.2f+3*sinf(u*7+p));
  float power=light*ray*(.55f+.45f*sinf(u*3.1f-p*.7f+k))*.62f;if(power<=0)continue;
  float tall=SKY_H*(.26f+.07f*sinf(u*4+p));
  /* from its edge up it fades slowly, and down at once: each step is a product, with no exponential of its own */
  int edge=(int)fminf(fmaxf(ceilf(low),0),SKY_H);float up=expf(-1.9f/tall),down=expf(-1/2.6f);
  float a=power*expf(-(low-(edge-1))/tall*1.9f);for(int y=edge-1;y>=0;y--,a*=up)for(int c=0;c<3;c++)sky[y][x][c]+=tint[k][c]*a;
  a=power*expf((low-edge)/2.6f);for(int y=edge;y<SKY_H&&a>.002f;y++,a*=down)for(int c=0;c<3;c++)sky[y][x][c]+=tint[k][c]*a;
 }
 for(int j=0;j+1<H;j+=2){  /* two rows at once: nothing in the sky is that sharp */
  float fy=(float)j*(SKY_H-1)/H;int iy=(int)fy;float v=fy-iy;int row[SKY_W+1][3];
  for(int x=0;x<=SKY_W;x++)for(int c=0;c<3;c++)row[x][c]=(int)(fminf(sky[iy][x][c]*(1-v)+sky[iy+1][x][c]*v,247)*256);
  uint32_t *out=screen+(size_t)j*W,*start=out;enum {CELL=W/SKY_W};
  for(int x=0;x<SKY_W;x++){
   int r=row[x][0],g=row[x][1],b=row[x][2],dr=(row[x+1][0]-r)/CELL,dg=(row[x+1][1]-g)/CELL,db=(row[x+1][2]-b)/CELL;
   for(int i=0;i<CELL;i++,r+=dr,g+=dg,b+=db){int grain=((i*5+j*3)&7)*32;  /* (hides the steps of a dark gradient) */
    *out++=C((r+grain)>>8,(g+grain)>>8,(b+grain)>>8);}
  }
  memcpy(start+W,start,(size_t)W*4);
 }
}
static float intro_line(float px,float py,float ax,float ay,float bx,float by){
 float dx=bx-ax,dy=by-ay,n=dx*dx+dy*dy,u=n>0?fminf(fmaxf(((px-ax)*dx+(py-ay)*dy)/n,0),1):0;dx=px-ax-u*dx;dy=py-ay-u*dy;return sqrtf(dx*dx+dy*dy);}
/* the N, drawn up to `part` of its length, with its glow */
static void intro_mark(float part,float light){
 static const float pt[4][2]={{586,352},{586,228},{694,352},{694,228}};
 float len[3],total=0;for(int i=0;i<3;i++){len[i]=hypotf(pt[i+1][0]-pt[i][0],pt[i+1][1]-pt[i][1]);total+=len[i];}
 float left=total*part,end[3][2];int n=0;
 for(;n<3&&left>0;n++){float u=fminf(left/len[n],1);for(int c=0;c<2;c++)end[n][c]=pt[n][c]+(pt[n+1][c]-pt[n][c])*u;left-=len[n];}
 if(!n)return;
 float hx=end[n-1][0],hy=end[n-1][1],head=part<1?1:0;
 for(int j=sp(178);j<sp(402);j++)for(int i=sp(536);i<sp(744);i++){
  float x=(i+.5f)/UI_SCALE,y=(j+.5f)/UI_SCALE,d=1e9f;
  for(int k=0;k<n;k++)d=fminf(d,intro_line(x,y,pt[k][0],pt[k][1],end[k][0],end[k][1]));
  float r=head?hypotf(x-hx,y-hy):99;if(d>=46&&r>=26)continue;
  float g=fmaxf(0,1-d/46);if(d>7)pixel_hd(i,j,ACCENT,(unsigned)(g*g*g*105*light));
  unsigned core=coverage((7-d)*UI_SCALE+.5f);if(core)pixel_hd(i,j,mix(ACCENT,WHITE,(unsigned)(fmaxf(0,1-d/7)*190)),(unsigned)(core*light));
  if(r<26){float s=1-r/26;pixel_hd(i,j,WHITE,(unsigned)(s*s*255*light));}
 }
}
/* a text, letter by letter; `t` starts at its first one */
static void intro_text(int y,const char *s,int font,int gap,uint32_t color,double t,double each){
 int width=-gap;char one[8];
 for(const char *q=s;*q;){const char *a=q;glyph_index(&q);snprintf(one,sizeof(one),"%.*s",(int)(q-a),a);width+=textwidth(one,font)+gap;}
 int x=(LOG_W-width)/2;
 for(int k=0;*s;k++){
  const char *a=s;glyph_index(&s);snprintf(one,sizeof(one),"%.*s",(int)(s-a),a);
  float v=intro_step(t,k*each,k*each+.35);
  if(v>0){  /* (faded by drawing it over a copy of what is behind) */
   const char *q=one;const unsigned char *g=glyphs[font]+(size_t)glyph_index(&q)*GLYPH_W*GLYPH_H;int px=sp(x),py=sp(y+(int)((1-v)*14));
   for(int j=0;j<GLYPH_H;j++)for(int i=0;i<GLYPH_W;i++)if(g[j*GLYPH_W+i])pixel_hd(px+i,py+j,color,(unsigned)(g[j*GLYPH_W+i]*v));}
  x+=textwidth(one,font)+gap;}
}
static void intro_draw(double t){
 intro_sky(t+3,intro_step(t,0,.9));
 intro_mark(intro_step(t,.25,1.2),1);
 intro_text(424,"NUPlay",2,3,WHITE,t-1.0,.06);
 intro_text(484,"AURORA",0,13,CYAN,t-1.25,.05);
 float v=intro_step(t,1.6,2.0);
 if(v>0){const char *by=AURORA_AUTHOR;int w=textwidth(by,0);text((LOG_W-w)/2,640,w+4,by,0,mix(C(14,22,38),MUTED,(unsigned)(v*255)));}
}
#ifndef UI_PREVIEW
static int touch_press(int *x,int *y);
static void input_log(const char *kind,uint64_t k,int x,int y);
/* the buttons held when it ends, so that the one that skipped it does nothing else */
static uint64_t intro_run(void){
 uint32_t *from=malloc((size_t)W*H*4),*to=malloc((size_t)W*H*4);
 double start=now(),t;int x,y,skip=0,frames=0;
 transition=0;  /* (no screen change of its own meanwhile) */
 padUpdate(&app_pad);uint64_t held=padGetButtons(&app_pad);
 while(from&&to&&!skip&&(t=now()-start)<INTRO_TIME&&appletMainLoop()){
  intro_draw(t);if(!present())break;
  padUpdate(&app_pad);uint64_t was=held;held=padGetButtons(&app_pad);
  /* (the press that opened NUPlay may still be held, and be seen only now) */
  int touched=touch_press(&x,&y);if(t>.6)skip=(held&~was)!=0||touched;
  frames++;
 }
 if(from&&to){
  memcpy(from,screen,(size_t)W*H*4);draw();memcpy(to,screen,(size_t)W*H*4);
  start=now();double fade=skip?.15:INTRO_FADE;
  while((t=(now()-start)/fade)<1&&appletMainLoop()){unsigned v=(unsigned)(intro_step(t,0,1)*255);for(size_t i=0;i<(size_t)W*H;i++)screen[i]=mix(from[i],to[i],v);if(!present())break;}
 }
 input_log(skip?"intro skipped":"intro shown",held,frames,from&&to);  /* (x: its frames) */
 free(from);free(to);dirty=1;
 padUpdate(&app_pad);return padGetButtons(&app_pad);
}
#endif
