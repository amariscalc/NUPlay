#ifndef NUPLAY_MEDIA_MANAGER_UI_H
#define NUPLAY_MEDIA_MANAGER_UI_H
/* UI uses Aurora's existing text, panels, bars, colours, controls and touch handling. */
enum {MM_UI_NONE,MM_UI_CHECK,MM_UI_INFO,MM_UI_PROMPT,MM_UI_DOWNLOAD,MM_UI_RESULT};
static int media_ui,media_check_kind,media_info_k,media_info_platform_ok,media_pending_prompt,media_prompt_pos,media_prompt_mask,media_batch_pos,media_batch_count,media_batch_done;
static char media_info_path[MM_PATH],media_info_version[MM_VERSION],media_result[200];
typedef struct {int k,selected;char path[MM_PATH],version[MM_VERSION];} MMChoice;
static MMChoice media_choices[MEDIA_MAX],media_queue[MEDIA_MAX];static int media_choice_n;
static double media_progress_time,media_progress_sample,media_speed,media_redraw;static uint64_t media_progress_last;
static int media_find_path(const char *path,int k){for(int i=0;i<media_n;i++)if(media_at(i)->known==k&&!strcmp(media_at(i)->path,path))return i;return -1;}
static void media_choice_set(MMChoice *c,const MediaApp *a){c->k=a->known;c->selected=1;snprintf(c->path,sizeof(c->path),"%s",a->path);snprintf(c->version,sizeof(c->version),"%s",a->version);}
static void media_choice_list(void){
 media_choice_n=0;media_prompt_pos=0;
 for(int i=0;i<media_total&&media_choice_n<MEDIA_MAX;i++)if(media_app[i].known>=0&&(media_prompt_mask&(1<<media_app[i].known))&&media_update(&media_app[i]))media_choice_set(&media_choices[media_choice_n++],&media_app[i]);
}
static void media_result_set(const char *s){snprintf(media_result,sizeof(media_result),"%s",s);media_ui=MM_UI_RESULT;dirty=1;}
static void media_check(int kind,int mask){ /* 0 boot, 1 all, 2 individual */
 if(mm_job.mode!=MM_IDLE)return;
 media_check_kind=kind;if(kind)media_batch_count=media_batch_done=0;mm_job.mode=MM_CHECK;mm_job.mask=mask;
 memset(mm_job.results,0,sizeof(mm_job.results));
 if(kind)media_ui=MM_UI_CHECK;
 mm_start();dirty=1;
}
static void media_boot_check(void){media_refresh();media_check(0,MM_ALL_MASK);}
static void media_check_all(void){
 if(mm_job.mode==MM_CHECK&&media_check_kind==0){media_check_kind=1;media_ui=MM_UI_CHECK;dirty=1;return;}
 if(mm_job.mode!=MM_IDLE)return;
 media_refresh();media_check(1,mm_group_mask(media_scope));
}
static void media_manage(void){
 if(!media_managed())return;
 MediaApp *a=media_at(media_pos);
 media_info_k=a->known;media_info_platform_ok=a->platform_ok;snprintf(media_info_path,sizeof(media_info_path),"%s",a->path);
 snprintf(media_info_version,sizeof(media_info_version),"%s",a->version);
 if(mm_job.mode==MM_CHECK){media_ui=MM_UI_INFO;dirty=1;return;}
 if(mm_job.mode==MM_IDLE)media_check(2,1<<a->known);
}
static int media_can_install(void){
 if(mm_job.mode!=MM_IDLE||media_releases[media_info_k].state!=MM_OK)return 0;
 if(!media_info_path[0])return 1;
 int c=mm_compare(media_info_version,media_releases[media_info_k].tag);
 if(c==-1||c==2)return 1;
 char p[MM_PATH];struct stat st;
 return c==0&&mm_sources[media_info_k].companion&&(!mm_resource(media_info_path,p)||!mm_regular(p,&st)||!st.st_size);
}
static void media_begin_next(void){
 if(media_batch_pos>=media_batch_count){media_result_set("Installation completed");return;}
 if(xfer.on||mtp_running){media_result_set("Stop FTP and USB transfer before installing");return;}
 MMChoice *q=&media_queue[media_batch_pos];MMRelease *r=&media_releases[q->k];
 if(r->state!=MM_OK){media_result_set("No compatible release");return;}
 memset(mm_job.target,0,sizeof(mm_job.target));
 if(q->path[0])snprintf(mm_job.target,sizeof(mm_job.target),"%s",q->path);
 else snprintf(mm_job.target,sizeof(mm_job.target),SD_PREFIX "%s",mm_sources[q->k].dest);
 struct stat st;mm_job.had=mm_regular(mm_job.target,&st);
 if(mm_job.had!=(q->path[0]!=0)){media_result_set("Application changed; check again");return;}
 if(mm_job.had){char version[MM_VERSION];mm_app_version(q->k,mm_job.target,version);
  if(strcmp(version,q->version)){media_result_set("Application changed; check again");return;}
  mm_job.expected_size=(uint64_t)st.st_size;mm_job.expected_time=(long long)st.st_mtime;}
 mm_job.k=q->k;mm_job.release=*r;mm_job.mode=MM_DOWNLOAD;
 media_progress_time=media_progress_sample=now();media_speed=0;media_progress_last=0;
 media_ui=MM_UI_DOWNLOAD;mm_start();dirty=1;
}
static void media_start_queue(void){media_batch_pos=media_batch_done=0;media_begin_next();}
static void media_start_one(void){
 if(!media_can_install())return;
 MMChoice *q=&media_queue[0];q->k=media_info_k;q->selected=1;
 snprintf(q->path,sizeof(q->path),"%s",media_info_path);snprintf(q->version,sizeof(q->version),"%s",media_info_version);
 media_batch_count=1;media_start_queue();
}
static void media_start_selected(void){
 media_batch_count=0;for(int i=0;i<media_choice_n;i++)if(media_choices[i].selected)media_queue[media_batch_count++]=media_choices[i];
 if(media_batch_count)media_start_queue();
}
static int media_prompt_allowed(void){return !lg_open&&!busy&&!pop&&!fold_on&&!cov&&!hi&&!nb&&!mem&&dm!=DM_RUN&&!media_ui;}
static void media_tick(void){
 if(mm_job.mode!=MM_IDLE&&atomic_load(&mm_job.done)){
  mm_join();int mode=mm_job.mode;mm_job.mode=MM_IDLE;
  if(mode==MM_CHECK){
   for(int k=0;k<MM_COUNT;k++)if((mm_job.mask&(1<<k))&&!mm_cancelled(&mm_job)){media_releases[k]=mm_job.results[k];if(media_releases[k].state==MM_UNKNOWN)media_releases[k].state=MM_ERROR;}
   if(mm_cancelled(&mm_job)){if(media_ui==MM_UI_CHECK)media_ui=MM_UI_NONE;}
   else if(media_check_kind==2)media_ui=MM_UI_INFO;
   else{
    media_refresh();media_prompt_mask=mm_job.mask;media_choice_list();
    if(media_choice_n){media_pending_prompt=1;if(media_ui==MM_UI_CHECK)media_ui=MM_UI_NONE;}
    else if(media_check_kind==1&&media_ui==MM_UI_CHECK){int errors=0;for(int k=0;k<MM_COUNT;k++)if(mm_job.mask&(1<<k))errors+=media_releases[k].state==MM_ERROR||media_releases[k].state==MM_UNKNOWN;
     media_result_set(errors?"Some update checks failed":"No updates available");}
   }
   dirty=1;
  }else{
   if(mm_job.success){media_batch_done++;media_refresh();int at=media_find_path(mm_job.target,mm_job.k);if(at>=0)media_pos=at;
    if(mm_job.warning){media_result_set("Installed; check multimedia.log for cleanup");return;}
    media_batch_pos++;media_begin_next();}
   else media_result_set(mm_job.error[0]?mm_job.error:"Installation failed");
   dirty=1;
  }
 }
 if(media_pending_prompt&&media_prompt_allowed()){media_pending_prompt=0;media_choice_list();if(media_choice_n)media_ui=MM_UI_PROMPT;dirty=1;}
 if(media_ui==MM_UI_DOWNLOAD||media_ui==MM_UI_CHECK||(media_tab(tab)&&mm_job.mode==MM_CHECK)){
  double t=now();if(t-media_redraw>=.15){media_redraw=t;dirty=1;}
  if(media_ui==MM_UI_DOWNLOAD&&t-media_progress_sample>=.5){uint64_t z=atomic_load(&mm_job.received);double rate=(double)(z-media_progress_last)/(t-media_progress_sample);
   media_speed=media_speed?media_speed*.6+rate*.4:rate;media_progress_sample=t;media_progress_last=z;}
 }
}
static int media_modal(void){return media_ui!=MM_UI_NONE;}
static int media_bar(void){
 if(!media_ui)return 0;
 const uint64_t A=HidNpadButton_A,B=HidNpadButton_B,X=HidNpadButton_X,Y=HidNpadButton_Y;
 if(media_ui==MM_UI_CHECK){bar_add(T("B Cancel"),B);}
 else if(media_ui==MM_UI_INFO){if(media_can_install())bar_add(media_info_path[0]?T("A Update"):T("A Install"),A);if(mm_job.mode==MM_IDLE)bar_add(T("Y Check"),Y);bar_add(T("B Close"),B);}
 else if(media_ui==MM_UI_PROMPT){bar_add(T("A Update selected"),A);bar_add(T("X Select"),X);bar_add(T("B Later"),B);}
 else if(media_ui==MM_UI_DOWNLOAD){if(atomic_load(&mm_job.phase)!=MM_PHASE_INSTALL)bar_add(T("B Cancel"),B);}
 else {bar_add(T("A Close"),A);bar_add(T("B Close"),B);}
 return 1;
}
static void media_keys(uint64_t k,int dy){
 if(media_ui==MM_UI_CHECK){if(k&HidNpadButton_B){atomic_store(&mm_job.stop,1);dirty=1;}return;}
 if(media_ui==MM_UI_INFO){
  if(k&HidNpadButton_B){media_ui=MM_UI_NONE;dirty=1;return;}
  if((k&HidNpadButton_Y)&&mm_job.mode==MM_IDLE){media_check(2,1<<media_info_k);return;}
  if(k&HidNpadButton_A)media_start_one();
 }else if(media_ui==MM_UI_PROMPT){
  if(dy){media_prompt_pos=clampi(media_prompt_pos+dy,0,media_choice_n-1);dirty=1;}
  if(k&HidNpadButton_X){media_choices[media_prompt_pos].selected=!media_choices[media_prompt_pos].selected;dirty=1;}
  if(k&HidNpadButton_B){media_ui=MM_UI_NONE;dirty=1;return;}
  if(k&HidNpadButton_A)media_start_selected();
 }else if(media_ui==MM_UI_DOWNLOAD){
  if((k&HidNpadButton_B)&&atomic_load(&mm_job.phase)!=MM_PHASE_INSTALL){atomic_store(&mm_job.stop,1);dirty=1;}
 }else if(media_ui==MM_UI_RESULT&&(k&(HidNpadButton_A|HidNpadButton_B))){media_ui=MM_UI_NONE;dirty=1;}
}
static uint64_t media_touch(int x,int y){
 uint64_t k=bar_hit(x,y);if(k)return k;
 if(media_ui==MM_UI_PROMPT&&x>=360&&x<920&&y>=228&&y<478){int i=media_prompt_pos/5*5+(y-228)/50;if(i<media_choice_n){media_prompt_pos=i;return HidNpadButton_X;}}
 return 0;
}
static void media_pair(int y,const char *label,const char *value,uint32_t color){text(360,y,225,T(label),F_TEXT,MUTED);text(590,y,330,value,F_BOLD,color);}
static void media_dialog(void){
 if(!media_ui)return;
 char v[400],a[64],b[64];ring_on=0;rect(0,0,LOG_W,LOG_H,C(3,6,14),166);pop_panel(330,145,620,455);
 if(media_ui==MM_UI_CHECK){
  text(360,190,560,T(mm_job.mask==MM_ALL_MASK?"Checking app updates...":media_scope==MM_CLOUD?"Checking cloud updates...":"Checking multimedia updates..."),F_HEAD,WHITE);
  int done=atomic_load(&mm_job.checked),total=0;for(int k=0;k<MM_COUNT;k++)total+=!!(mm_job.mask&(1<<k));
  snprintf(v,sizeof(v),"%d / %d",done,total);text(360,270,560,v,F_BODY,MUTED);draw_bar(360,300,560,8,total?(double)done/total:0,ACCENT);
  if(mm_cancelled(&mm_job))text(360,355,560,T("Stopping..."),F_BODY,MUTED);
  return;
 }
 if(media_ui==MM_UI_INFO){
  MMRelease *r=&media_releases[media_info_k];text(360,190,560,mm_sources[media_info_k].name,F_HEAD,WHITE);
  text(360,224,560,mm_sources[media_info_k].repo,F_TEXT,ACCENT);
  media_pair(273,"Current version",media_info_path[0]?(media_info_version[0]?media_info_version:T("Version unknown")):T("Not Installed"),WHITE);
  media_pair(311,"Latest version",r->tag[0]?r->tag:T("Version unknown"),ACCENT);
  if(r->state==MM_OK){fmt_size(a,sizeof(a),r->size);snprintf(v,sizeof(v),"%s (%s)",a,r->zip?"ZIP":"NRO");media_pair(349,"Download size",v,WHITE);
   uint64_t space;if(mm_free(&space))fmt_size(a,sizeof(a),space);else snprintf(a,sizeof(a),"%s",T("Version unknown"));media_pair(387,"Free space",a,WHITE);
   media_pair(425,"Integrity",r->digest[0]||r->sums[0]?"SHA-256":T("Size and NRO validation"),MUTED);
   if(!media_info_path[0])text(360,463,560,mm_sources[media_info_k].dest,F_SMALL,MUTED);
   else text(360,463,560,sd_less(media_info_path),F_SMALL,MUTED);
   if(media_info_path[0]&&!media_info_platform_ok)text(360,510,560,T("Verify Switch 2 build"),F_TEXT,ACCENT);
   else if(media_info_path[0]&&mm_compare(media_info_version,r->tag)==2)text(360,510,560,T("Installed version unknown; confirm replacement"),F_TEXT,ACCENT);
   else if(!media_can_install()&&mm_job.mode==MM_IDLE)text(360,510,560,T("No newer version"),F_TEXT,GREEN);
   else if(media_info_k==MM_MOONLIGHT)text(360,510,560,T("PC with Sunshine required"),F_TEXT,ACCENT);
   else if(mm_sources[media_info_k].group==MM_CLOUD)text(360,510,560,T("Unofficial client; own account required"),F_TEXT,ACCENT);
  }else text(360,365,560,mm_job.mode==MM_CHECK?T(mm_job.mask==MM_ALL_MASK?"Checking app updates...":media_scope==MM_CLOUD?"Checking cloud updates...":"Checking multimedia updates..."):r->state==MM_NO_ASSET?T("No compatible release"):T("Check failed"),F_BODY,MUTED);
  return;
 }
 if(media_ui==MM_UI_PROMPT){
  text(360,190,560,T(media_prompt_mask==MM_ALL_MASK?"App updates available":media_prompt_mask==mm_group_mask(MM_CLOUD)?"Cloud updates available":"Multimedia updates available"),F_HEAD,WHITE);
  int base=media_prompt_pos/5*5;unsigned selected=0;uint64_t bytes=0;
  for(int i=0;i<media_choice_n;i++)if(media_choices[i].selected){selected++;bytes+=media_releases[media_choices[i].k].size;}
  for(int i=base;i<media_choice_n&&i<base+5;i++){
   MMChoice *c=&media_choices[i];MMRelease *r=&media_releases[c->k];int y=228+(i-base)*50;
   if(i==media_prompt_pos)soft(351,y,577,47,10,1);
   text(360,y+12,32,c->selected?"[X]":"[ ]",F_SMALL,c->selected?ACCENT:MUTED);
   text(400,y+12,295,mm_sources[c->k].name,F_BOLD,WHITE);
   snprintf(v,sizeof(v),"%s > %s",c->version,r->tag);text(400,y+34,250,v,F_SMALL,MUTED);
   fmt_size(a,sizeof(a),r->size);text_right(915,y+12,170,a,F_SMALL,WHITE);
   text_right(915,y+34,280,sd_less(c->path),F_SMALL,QUIET);
  }
  fmt_size(a,sizeof(a),bytes);snprintf(v,sizeof(v),T("%u selected / %s"),selected,a);text(360,523,560,v,F_BODY,ACCENT);
  return;
 }
 if(media_ui==MM_UI_DOWNLOAD){
  text(360,190,560,mm_sources[mm_job.k].name,F_HEAD,WHITE);
  snprintf(v,sizeof(v),"%s > %s  |  %d / %d",media_queue[media_batch_pos].version[0]?media_queue[media_batch_pos].version:T("Not Installed"),mm_job.release.tag,media_batch_pos+1,media_batch_count);text(360,224,560,v,F_BODY,MUTED);
  int phase=atomic_load(&mm_job.phase);uint64_t got=atomic_load(&mm_job.received),total=mm_job.release.size;
  const char *phase_s=phase==MM_PHASE_NETWORK?"Preparing download":phase==MM_PHASE_DOWNLOAD?"Downloading...":phase==MM_PHASE_VERIFY?(mm_job.release.digest[0]||mm_job.release.sums[0]?"Verifying SHA-256...":"Verifying package..."):phase==MM_PHASE_EXTRACT?"Extracting ZIP...":"Installing...";
  text(360,273,470,T(mm_cancelled(&mm_job)?"Stopping...":phase_s),F_BOLD,ACCENT);
  double part=total?(double)got/total:0;snprintf(v,sizeof(v),"%.0f%%",part*100);text_right(920,273,100,v,F_BOLD,ACCENT);draw_bar(360,306,560,8,part,ACCENT);
  fmt_size(a,sizeof(a),got);fmt_size(b,sizeof(b),total);snprintf(v,sizeof(v),"%s / %s",a,b);media_pair(350,"Download size",v,WHITE);
  fmt_size(a,sizeof(a),(uint64_t)media_speed);snprintf(v,sizeof(v),"%s/s",a);media_pair(388,"Speed",phase==MM_PHASE_DOWNLOAD?v:"-",WHITE);
  snprintf(v,sizeof(v),"%.0f s",now()-media_progress_time);media_pair(426,"Elapsed",v,WHITE);
  if(media_speed>0&&got<total)snprintf(v,sizeof(v),"%.0f s",(total-got)/media_speed);else snprintf(v,sizeof(v),"-");media_pair(464,"Time remaining",v,WHITE);
  text(360,510,560,mm_job.release.name,F_SMALL,MUTED);return;
 }
 text(360,190,560,T(media_title()),F_HEAD,WHITE);
 cov_lines(360,275,560,4,T(media_result),F_BODY,WHITE);
 if(media_batch_count){snprintf(v,sizeof(v),T("%d / %d installed"),media_batch_done,media_batch_count);text(360,420,560,v,F_BODY,media_batch_count==media_batch_done?GREEN:MUTED);}
}
#endif
