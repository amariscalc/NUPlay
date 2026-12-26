static void art_draw_wh(const uint32_t*,int,int,int,int,int,int,int);
static void auCase(const EmuCover *cv,int x,int y,int w,int h,int focus){
 static int lastTab=-1,lastIndex=-1,lastSys=-1;
 static double since;
 int lift=0;
 if(focus){
  int ix=tab==EMU_TAB?emu_pos:tab==SWITCH1_TAB?ns1_pos:selected;
  double tm=now();
  if(tab!=lastTab||ix!=lastIndex||emu_sys!=lastSys){
   lastTab=tab;lastIndex=ix;lastSys=emu_sys;since=tm;
  }
  double f=motion?fmin(1.0,fmax(0.0,(tm-since)/0.18)):1.0;
  lift=(int)(10*(1-(1-f)*(1-f)*(1-f))+.5);
  if(f<1.0)dirty=1;
 }
 int dh=h-18+lift,dw=dh*cv->w/cv->h;
 if(dw>w-20){dw=w-20;dh=dw*cv->h/cv->w;}
 if(dw<1||dh<1)return;
 int l=x+(w-dw)/2,t=y+h-dh-5-lift/4;
 rect(x+2,y+h-4,w-4,4,C(47,68,92),255);
 rect(x+2,y+h-4,w-4,1,focus?CYAN:C(102,128,154),220);
 rect(l+3,t+3,dw+3,dh,C(1,5,12),200);
 rect(l-5,t-1,dw+6,dh+2,focus?CYAN:C(97,112,135),255);
 rect(l-4,t,4,dh,C(26,38,61),255);
 rect(l-3,t,1,dh,WHITE,90);
 art_draw_wh(cv->px,cv->w,cv->h,l,t,dw,dh,2);
 rect(l+1,t,1,dh,WHITE,72);
}
static void auBox(const Artwork *a,const char *file,int slot,int x,int y,int focus,const char *label){
 static EmuCover cache[8];static char paths[8][768];
 char path[768];const char *base=strrchr(file,'/');base=base?base+1:file;
 int n=snprintf(path,sizeof path,"%s/covers/%s",ARCHIVES,base);
 if(n<0||n>=(int)sizeof path-6){card_cover(a,x,y,228,144,label,1);return;}
 char *dot=strrchr(path,'.');if(dot)*dot=0;
 EmuCover *cv=&cache[slot%8];
 if(strcmp(paths[slot%8],path)){
  free(cv->px);*cv=(EmuCover){0};strcpy(paths[slot%8],path);
  char full[800];const char *ext[]={".jpg",".png",".jpeg"};
  for(int e=0;e<3&&!cv->px;e++){snprintf(full,sizeof full,"%s%s",path,ext[e]);auDecode(cv,full);}
 }
 if(cv->px)auCase(cv,x,y,228,144,focus);
 else card_cover(a,x,y,228,144,label,1);
}
