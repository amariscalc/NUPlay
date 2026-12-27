/* Game Settings: a NUP game's game.cfg, edited on the console (R3 on its page). generate.py puts it before ui_tick(). */
#define AU_Y 134
#define AU_STEP 55
#include <errno.h>
typedef struct {const char *name,*key,*values[10];} AuroraOpt;
static const AuroraOpt auopts[]={
 {"Overlay","overlay",{"","on","off"}},
 {"Show FPS","fps",{"","on","off"}},
 {"Panel","panel",{"","fps","compact","full","graphs"}},
 {"Visible panel","panelshown",{"","on","off"}},
 {"Metrics","show",{"","cpu,gpu,ram","cpu,gpu,ram,res,mode,graphs","res,mode","graphs"}},
 {"Opacity","opacity",{"","75","50","25"}},
 {"GPU timing","gputime",{"","on","off"}},
 {"Frame limit","framerate",{"","30","40","60","120","unlocked"}},
 {"Refresh (Switch 1)","refresh",{"","60","120"}},
 {"VRR","vrr",{"","on","off"}},
 {"Mode","mode",{"","handheld","docked"}},
 {"Handheld boost (charging)","handheldboost",{"","on"}},
 {"Boost","boost",{"","always"}},
 {"FSR (Switch 1)","fsr",{"","on","sharper","none"}},
 {"3D height (experimental)","resolution",{"","360","480","540","720","900","1080","1440","2160"}},
 {"Force FPS (experimental)","forcefps",{"","60","90","120"}}
};
#define AUN ((int)(sizeof auopts/sizeof *auopts))
static char auRaw[8192],auVal[32][128],auPath[512];
static int auChanged[32];
static int auKey(const char *s,size_t n,const char **value){
 while(n&&(*s==' '||*s=='\t')){s++;n--;}
 for(int j=0;j<AUN;j++){
  size_t l=strlen(auopts[j].key);
  if(l>=n||memcmp(s,auopts[j].key,l))continue;
  while(l<n&&(s[l]==' '||s[l]=='\t'))l++;
  if(l<n&&s[l]=='='){*value=s+l+1;return j;}
 }
 return -1;
}
static int auLoad(void){
 snprintf(auPath,sizeof auPath,"%s/game.cfg",run_home);
 memset(auVal,0,sizeof auVal);memset(auChanged,0,sizeof auChanged);auRaw[0]=0;
 FILE *f=fopen(auPath,"rb");if(!f)return errno==ENOENT;
 size_t n=fread(auRaw,1,sizeof auRaw,f);int bad=ferror(f);fclose(f);
 if(bad||n>=sizeof auRaw||memchr(auRaw,0,n))return 0;
 auRaw[n]=0;
 const char *end=strstr(auRaw,GAMECFG_MARK);if(!end)end=auRaw+n;
 for(const char *s=auRaw;s<end;){
  const char *v,*e=s+strcspn(s,"\n");int j=auKey(s,e-s,&v);
  if(j>=0){v+=strspn(v," \t");size_t l=strcspn(v," \t#\r\n");if(l>=128)return 0;
   memcpy(auVal[j],v,l);auVal[j][l]=0;}
  s=e+(*e!=0);
 }
 return 1;
}
static int auSave(void){
 char tmp[540],bak[540];static char out[16384],current[8192];size_t n=0;
 const char *end=strstr(auRaw,GAMECFG_MARK);if(!end)end=auRaw+strlen(auRaw);
 for(const char *s=auRaw;s<end;){
  const char *v,*e=s+strcspn(s,"\n");if(e>end)e=end;
  int j=auKey(s,e-s,&v);if(e<end)e++;
  if(j<0||!auChanged[j]){memcpy(out+n,s,e-s);n+=e-s;}
  else {const char *comment=memchr(s,'#',e-s);if(comment){memcpy(out+n,comment,e-comment);n+=e-comment;}}
  s=e;
 }
 if(n&&out[n-1]!='\n')out[n++]='\n';
 for(int i=0;i<AUN;i++)if(auChanged[i]&&*auVal[i]){
  int w=snprintf(out+n,sizeof out-n,"%s=%s\n",auopts[i].key,auVal[i]);
  if(w<0||(size_t)w>=sizeof out-n)return 0;
  n+=w;
 }
 if(n+strlen(end)>=8192)return 0;
 memcpy(out+n,end,strlen(end));n+=strlen(end);
 mkdir(LOADER_DIR,0777);mkdir(run_home,0777);
 snprintf(tmp,sizeof tmp,"%s.aurora-tmp",auPath);snprintf(bak,sizeof bak,"%s.aurora-bak",auPath);
 FILE *f=fopen(auPath,"rb");int had=f!=NULL;
 if(f){size_t r=fread(current,1,sizeof current,f);int bad=ferror(f);fclose(f);
  if(bad||r!=strlen(auRaw)||memcmp(current,auRaw,r))return 0;
 }else if(errno!=ENOENT||*auRaw)return 0;
 f=fopen(tmp,"wb");if(!f)return 0;
 int ok=fwrite(out,1,n,f)==n;if(fclose(f)||!ok)return 0;
 if(had){if(remove(bak)&&errno!=ENOENT)return 0;if(rename(auPath,bak))return 0;}
 else {struct stat st;if(!stat(bak,&st)||errno!=ENOENT)return 0;}
 if(rename(tmp,auPath)){if(had)rename(bak,auPath);return 0;}
 return 1;
}
static void auMenu(void){
 run_refresh();if(!run_game_ok||!auLoad()){snprintf(run_msg,sizeof run_msg,"%s",T("Cannot read game configuration"));dirty=1;return;}
 int pos=0,changed=0,failed=0,profile=0;
 const char *profiles[]={"Custom","Economy 30","Balanced 40","Smooth 60","Diagnostics","Default"};
 static char baseValues[32][128];static int baseFlags[32];
 const char *limits[]={"","30","40","60","",""};
 while(appletMainLoop()){
  frame_draw();ring_on=0;
  heading(T("Game Settings"),current_art&&current_art->title[0]?current_art->title:files[selected]);text_right(RIGHT,65,360,T(profiles[profile]),F_BOLD,ACCENT);
  int first=(pos/8)*8;
  for(int j=first;j<first+8&&j<AUN;j++){
   int y=AU_Y+(j-first)*AU_STEP,on=j==pos;
   if(on)soft(LEFT-20,y,WIDE+40,AU_STEP-4,14,1);
   text(LEFT,y+(AU_STEP-4)/2,500,T(auopts[j].name),on?F_BOLD:F_BODY,WHITE);
   text_right(RIGHT,y+(AU_STEP-4)/2,400,*auVal[j]?T(auVal[j]):T("Default"),on?F_BOLD:F_BODY,on||auChanged[j]?ACCENT:MUTED);
  }
  text(LEFT,606,WIDE,failed?T("Save failed. B cancels. Check game.cfg and SD space."):first?T("2 / 2    Performance     Changes apply at next launch"):T("1 / 2    Overlay     Default uses inherited settings"),F_TEXT,failed?RED:MUTED);
  bar_n=0;bar_add(T("L/R Profile"),HidNpadButton_R);bar_add(T("X Reset"),HidNpadButton_X);bar_add(T("A Save"),HidNpadButton_A);bar_add(T("B Cancel"),HidNpadButton_B);bar_draw();
  auPointer();if(!present())break;
  padUpdate(&app_pad);uint64_t k=padGetButtonsDown(&app_pad);
  int x,y,hit=auMousePoll(&k);if(hit){x=auMX;y=auMY;}else hit=touch_press(&x,&y);
  if(hit){
   k|=bar_hit(x,y);
   if(y>=AU_Y&&y<AU_Y+8*AU_STEP&&x>=LEFT-20&&first+(y-AU_Y)/AU_STEP<AUN){pos=first+(y-AU_Y)/AU_STEP;k|=HidNpadButton_Right;}
  }
  if(k&HidNpadButton_AnyUp)k|=HidNpadButton_Up;if(k&HidNpadButton_AnyDown)k|=HidNpadButton_Down;if(k&HidNpadButton_AnyLeft)k|=HidNpadButton_Left;if(k&HidNpadButton_AnyRight)k|=HidNpadButton_Right;
  if(k&HidNpadButton_B)break;
  if(k&HidNpadButton_A){if(!changed||auSave()){run_refresh();break;}failed=1;}
  if(k&(HidNpadButton_L|HidNpadButton_R)){
   if(!profile){memcpy(baseValues,auVal,sizeof auVal);memcpy(baseFlags,auChanged,sizeof auChanged);}
   memcpy(auVal,baseValues,sizeof auVal);memcpy(auChanged,baseFlags,sizeof auChanged);
   profile=profile?1+(profile-1+((k&HidNpadButton_L)?4:1))%5:((k&HidNpadButton_L)?5:1);
   for(int a=0;a<AUN;a++){
    const char *key=auopts[a].key,*v="";
    if(profile<5){
     if(profile<4){if(strcmp(key,"framerate"))continue;v=limits[profile];}
     else if(profile==4){
      if(!strcmp(key,"overlay")||!strcmp(key,"fps")||!strcmp(key,"panelshown"))v="on";
      if(!strcmp(key,"panel"))v="graphs";
      if(!strcmp(key,"show"))v="cpu,gpu,ram,res,mode,graphs";
      if(!*v)continue;
     }
    }
    snprintf(auVal[a],128,"%s",v);auChanged[a]=1;
   }
   changed=1;
  }
  if(k&HidNpadButton_Up)pos=(pos+AUN-1)%AUN;
  if(k&HidNpadButton_Down)pos=(pos+1)%AUN;
  if(k&(HidNpadButton_Left|HidNpadButton_Right|HidNpadButton_X)){
   int count=0,i=0;while(count<10&&auopts[pos].values[count]){if(!strcmp(auopts[pos].values[count],auVal[pos]))i=count;count++;}
   i=(k&HidNpadButton_X)?0:(i+count+((k&HidNpadButton_Left)?-1:1))%count;
   snprintf(auVal[pos],128,"%s",auopts[pos].values[i]);profile=0;auChanged[pos]=changed=1;
  }
  svcSleepThread(16000000LL);
 }
 dirty=1;
}
