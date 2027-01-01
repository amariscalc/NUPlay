/* NUPlay: the Multimedia screen. Programs for YouTube, videos, music and radio that are on the card, with the icon and the name
 * that each has inside. NUPlay does not bring them: they are other people's, and some update themselves. It opens them as hbmenu
 * would. Any other program works too, in multimedia/. */
#include <dirent.h>
#define MEDIA_DIR ROOT "/multimedia"
#define CLOUD_DIR ROOT "/cloud"
#define MEDIA_FUTURE (-2)
#include "media_manager_net.h"
#define MEDIA_MAX 40
#define MEDIA_X(c) GRID_X(c)
#define MEDIA_Y(r) GRID_Y(r)
/* the ones it knows by the start of their file's name; `show`: also when it is not on the card, to say where it goes */
static const struct {const char *file,*name,*what,*folder,*web;int show;} media_known[]={
 {"ouncetube","OunceTube","YouTube","/switch/ouncetube/","github.com/nyathea/ouncetube",1},
 {"kaitube","KaiTube","YouTube","/switch/","github.com/Sank-kab/KaiTube",1},
 {"kaivideo","KaiVideo","Videos","/switch/kaivideo/","github.com/mizuiroame/kaivideo",1},
 {"kaiplayer","KaiPlayer","Music","/switch/kaiplayer/","github.com/mizuiroame/kaiplayer",1},
 {"kairadio","KaiRadio","Radio","/switch/kairadio/","github.com/mizuiroame/kairadio",1},
 {"green-nx","Xbox Cloud Gaming","Cloud streaming","/switch/green-nx/","github.com/davidkalil10/green-nx_switch-2",1},
 {"SwitchNOW","GeForce NOW","Cloud streaming","/switch/SwitchNOW/","github.com/davidkalil10/Switch2NOW",1},
 {"akira","PlayStation Remote Play","Own PS4 or PS5 required","/switch/akira/","github.com/chiaki-ng/akira-ounce",1},
 {"moonlight-nx2","Moonlight / Sunshine","PC with Sunshine required","/switch/moonlight-nx2/","github.com/davidkalil10/super-moonlight-nx2",1},
 {"con-nx2","PS Plus Cloud Gaming","Cloud streaming","/switch/con-nx2/","github.com/amariscalc/Con-NX2",1}};
#define MEDIA_KNOWN ((int)(sizeof(media_known)/sizeof(*media_known)))
_Static_assert(MEDIA_KNOWN==MM_COUNT,"Multimedia catalogue and release sources must match");
typedef struct {char path[600],name[128],version[MM_VERSION];int known,platform_ok;EmuCover icon;} MediaApp;  /* path: empty when it is not on the card */
static MediaApp media_app[MEDIA_MAX];static int media_total,media_n,media_pos,media_view[MEDIA_MAX],media_scope;static char media_msg[200];
static MMRelease media_releases[MM_COUNT];
static MediaApp *media_at(int i){return &media_app[media_view[i]];}
static const char *media_title(void){return media_scope==MM_CLOUD?"Cloud Gaming":"Multimedia";}
static void media_filter(int scope){
 media_scope=scope;media_n=0;
 for(int i=0;i<media_total;i++){int k=media_app[i].known;
  if((k>=0?mm_sources[k].group:k==MEDIA_FUTURE?MM_CLOUD:MM_MULTIMEDIA)==scope)media_view[media_n++]=i;}
 media_pos=clampi(media_pos,0,media_n?media_n-1:0);
}

/* the name and the icon at the end of an NRO ("ASET") */
static void media_read(MediaApp *a){
 static const char *const ext[]={"png","jpg","jpeg"};unsigned char h[64];a->icon.tried=1;
 /* (a picture of the user's own, multimedia/<the file's name>.png or .jpg, goes before the program's) */
 const char *file=strrchr(a->path,'/')+1;
 for(int k=0;k<3&&!a->icon.px;k++){char p[600];snprintf(p,sizeof(p),"%s/%.*s.%s",a->known>=0&&mm_sources[a->known].group==MM_CLOUD?CLOUD_DIR:MEDIA_DIR,(int)(strlen(file)-4),file,ext[k]);cover_read(&a->icon,p);}
 FILE *f=fopen(a->path,"rb");if(!f)return;
 uint32_t end=0;if(!fseek(f,16,SEEK_SET)&&fread(h,1,16,f)==16&&!memcmp(h,"NRO0",4))end=le32(h+8);
 if(end&&!fseek(f,(long)end,SEEK_SET)&&fread(h,1,40,f)==40&&!memcmp(h,"ASET",4)){
  uint64_t icon_at=le64(h+8),icon_len=le64(h+16),nacp_at=le64(h+24),nacp_len=le64(h+32);
  /* (16 languages: the first that has a name) */
  if(nacp_at<1<<26&&nacp_len>=0x3000)for(int i=0;i<16;i++){char t[128];
   if(fseek(f,(long)(end+nacp_at+(uint64_t)i*0x300),SEEK_SET)||fread(t,1,sizeof(t),f)!=sizeof(t))break;
   t[sizeof(t)-1]=0;if(t[0]){if(a->known<0||mm_sources[a->known].group!=MM_CLOUD)snprintf(a->name,sizeof(a->name),"%s",t);break;}}
  if(!a->icon.px&&icon_at<1<<26&&icon_len&&icon_len<4<<20){unsigned char *b=malloc((size_t)icon_len);
   if(b&&!fseek(f,(long)(end+icon_at),SEEK_SET)&&fread(b,1,(size_t)icon_len,f)==icon_len)cover_decode(&a->icon,b,(size_t)icon_len);
   free(b);}}
 fclose(f);
}
static int media_which(const char *file){
 if(!strncasecmp(file,"super-moonlight-nx2",19))return MM_MOONLIGHT;
 for(int k=0;k<MEDIA_KNOWN;k++)if(!strncasecmp(file,media_known[k].file,strlen(media_known[k].file)))return k;
 return -1;}
static void media_add(const char *dir,const char *file,int known){
 if(media_total>=MEDIA_MAX-1||(known>=0&&media_total>=MEDIA_MAX-MM_COUNT-1))return;
 if(known>=0&&!mm_nro_name(known,file))return;
 if(known>=0&&mm_sources[known].group==MM_CLOUD)for(int i=0;i<media_total;i++)if(media_app[i].known==known)return;
 MediaApp *a=&media_app[media_total];memset(a,0,sizeof(*a));
 if(!hb_path(a->path,sizeof(a->path),dir,file))return;
 int valid=hb_valid(a->path);
 if(!valid){struct stat st;if(known<0||!mm_regular(a->path,&st))return;a->icon.tried=1;}
 a->known=known;a->platform_ok=valid&&(known<0||mm_platform_ok(known,a->path));if(known>=0)mm_app_version(known,a->path,a->version);if(known>=0&&mm_sources[known].group==MM_CLOUD)snprintf(a->name,sizeof(a->name),"%s",media_known[known].name);else snprintf(a->name,sizeof(a->name),"%.*s",(int)(strlen(file)-4),file);media_total++;}
/* Recover interrupted transactions and delete only our own orphan downloads, before scanning NROs. */
static void media_recover_dir(const char *dir){
 if(mm_job.mode==MM_DOWNLOAD||xfer.on||mtp_running)return;
 DIR *d=opendir(dir);if(!d)return;struct dirent *e;
 while((e=readdir(d))){
  const char *suffixes[]={".nuplay-txn",".nuplay-committed",".nuplay-download.zip",".nuplay-part"};
  for(unsigned i=0;i<sizeof(suffixes)/sizeof(*suffixes);i++){
   size_t n=strlen(e->d_name),z=strlen(suffixes[i]);if(n<=z||strcmp(e->d_name+n-z,suffixes[i]))continue;
   char name[256],target[MM_PATH],p[MM_PATH];if(n-z>=sizeof(name))continue;memcpy(name,e->d_name,n-z);name[n-z]=0;
   int k=media_which(name);if(k<0||!hb_name(name)||!hb_path(target,sizeof(target),dir,name))continue;
   if(!mm_recover(target,k)){mm_log("Recovery requires attention",target);continue;}
   if(mm_path_suffix(p,sizeof(p),target,".nuplay-download.zip"))remove(p);
   if(mm_path_suffix(p,sizeof(p),target,".nuplay-part"))remove(p);
   if(mm_sources[k].companion&&mm_resource(target,p)){char part[MM_PATH];if(mm_path_suffix(part,sizeof(part),p,".nuplay-part"))remove(part);}
   break;
  }
 }
 closedir(d);
}
/* a folder's programs: all of them, or the ones it knows */
static void media_scan(const char *dir,int all){
 media_recover_dir(dir);DIR *d=opendir(dir);if(!d)return;
 struct dirent *e;while((e=readdir(d))){int k=media_which(e->d_name);if(((all==1)||(all==0&&k>=0)||(all==2&&k<0))&&hb_name(e->d_name))media_add(dir,e->d_name,k);}
 closedir(d);}
/* the order of media_known, and then the others by name */
static int media_cmp(const void *x,const void *y){
 const MediaApp *a=x,*b=y;int i=a->known<0?MEDIA_KNOWN:a->known,j=b->known<0?MEDIA_KNOWN:b->known;
 return i!=j?i-j:strcasecmp(a->name,b->name);}
static void media_refresh(void){
 char selected_path[600]="";int selected_known=-1;
 if(media_pos>=0&&media_pos<media_n){snprintf(selected_path,sizeof(selected_path),"%s",media_at(media_pos)->path);selected_known=media_at(media_pos)->known;}
 for(int i=0;i<media_total;i++)free(media_app[i].icon.px);
 media_total=0;media_msg[0]=0;
 media_scan(SD_PREFIX "/switch/green-nx",0);media_scan(SD_PREFIX "/switch/SwitchNOW",0);media_scan(SD_PREFIX "/switch/akira",0);media_scan(SD_PREFIX "/switch/con-nx2",0);
 media_add(SD_PREFIX "/switch/moonlight-nx2","moonlight-nx2.nro",MM_MOONLIGHT);
 media_scan(SD_PREFIX "/switch/moonlight-nx2",0);media_scan(SD_PREFIX "/switch/super-moonlight-nx2",0);
 media_scan(MEDIA_DIR,0);media_scan(CLOUD_DIR,0);media_scan(SD_PREFIX "/switch",0);
 DIR *d=opendir(SD_PREFIX "/switch");struct dirent *e;
 while(d&&(e=readdir(d))){char p[600];  /* (one folder down, where they are usually copied) */
  if(media_which(e->d_name)<0||hb_name(e->d_name))continue;
  if(snprintf(p,sizeof(p),SD_PREFIX "/switch/%s",e->d_name)<(int)sizeof(p))media_scan(p,0);}
 if(d)closedir(d);
 for(int k=0;k<MEDIA_KNOWN;k++){int there=!media_known[k].show;for(int i=0;i<media_total&&!there;i++)there=media_app[i].known==k;
  if(!there&&media_total<MEDIA_MAX-1){MediaApp *a=&media_app[media_total++];memset(a,0,sizeof(*a));a->known=k;a->icon.tried=1;snprintf(a->name,sizeof(a->name),"%s",media_known[k].name);}}
 media_scan(MEDIA_DIR,2);
 qsort(media_app,(size_t)media_total,sizeof(*media_app),media_cmp);
 int scope=tab==CLOUD_TAB?MM_CLOUD:MM_MULTIMEDIA;if(scope!=media_scope)media_pos=0;
 media_filter(scope);
 media_pos=clampi(media_pos,0,media_n?media_n-1:0);
 for(int i=0;i<media_n;i++)if(media_at(i)->known==selected_known&&!strcmp(media_at(i)->path,selected_path)){media_pos=i;break;}
 dirty=1;
}
static int media_chosen(void){return media_pos<media_n&&media_at(media_pos)->path[0]&&media_at(media_pos)->platform_ok;}
static int media_managed(void){return media_pos<media_n&&media_at(media_pos)->known>=0;}
static int media_update(const MediaApp *a){return a->known>=0&&a->path[0]&&media_releases[a->known].state==MM_OK&&mm_compare(a->version,media_releases[a->known].tag)==-1;}
static int media_needs_resource(const MediaApp *a){char p[MM_PATH];struct stat st;return a->known>=0&&mm_sources[a->known].companion&&a->path[0]&&(!mm_resource(a->path,p)||!mm_regular(p,&st)||!st.st_size);}
static const char *media_status(const MediaApp *a){
 if(a->known==MEDIA_FUTURE||(a->known==MM_CON&&!a->path[0]&&media_releases[MM_CON].state!=MM_OK))return T("In development");
 if(a->known<0)return a->path[0]?T("Installed"):T("Not Installed");
 const MMRelease *r=&media_releases[a->known];
 if(!a->path[0])return T("Not Installed");
 if(!a->platform_ok)return T("Verify Switch 2 build");
 if(r->state==MM_OK){if(media_needs_resource(a))return T("Repair");int c=mm_compare(a->version,r->tag);return c==-1?T("Update available"):c==0?T("Up to date"):c==1?T("Newer version"):T("Version unknown");}
 return r->state==MM_NO_ASSET?T("No compatible release"):r->state==MM_ERROR?T("Check failed"):T("Installed");
}
static void draw_media(void){
 char v[400];int have=0,loads=0,base=media_pos/8*8;for(int i=0;i<media_n;i++)have+=media_at(i)->path[0]!=0;
 snprintf(v,sizeof(v),T("%d program%s"),have,have==1?"":"s");heading(T(media_title()),v);
 if(media_n&&content_focus)ring(MEDIA_X((media_pos-base)%4),MEDIA_Y((media_pos-base)/4),GRID_BOX);
 for(int i=base;i<media_n&&i<base+8;i++){int j=i-base,x=MEDIA_X(j%4),y=MEDIA_Y(j/4),on=i==media_pos&&content_focus;MediaApp *a=media_at(i);
  if(!a->icon.tried){if(loads++<2)media_read(a);else dirty=1;}
  if(a->icon.px)tile(a->icon.px,a->icon.w,a->icon.h,x,y,GRID_BOX,14);
  else{tile_empty(x,y,GRID_BOX,14);if(media_scope==MM_CLOUD)cloud_icon(1,x+GRID_BOX/2-32,y+GRID_BOX/2-32,MUTED,a->path[0]?200:110);else icon(I_MEDIA,1,x+GRID_BOX/2-32,y+GRID_BOX/2-32,MUTED,a->path[0]?200:110);}
  if(!a->path[0]||!a->platform_ok||media_update(a)||media_needs_resource(a))badge(x+9,y+GRID_BOX-34,(a->known==MEDIA_FUTURE||(a->known==MM_CON&&!a->path[0]&&media_releases[MM_CON].state!=MM_OK))?T("In development"):!a->path[0]?T("Not Installed"):!a->platform_ok?T("Repair"):media_needs_resource(a)?T("Repair"):T("Update available"),a->path[0]?ACCENT:MUTED);
  text(x,y+GRID_BOX+23,GRID_BOX+26,a->name,on?F_BOLD:F_BODY,on?WHITE:MUTED);
  if(a->known>=0){snprintf(v,sizeof(v),"%s  |  %s",T(media_known[a->known].what),a->path[0]?(a->version[0]?a->version:T("Version unknown")):T("Not Installed"));text(x,y+GRID_BOX+44,GRID_BOX+26,v,F_SMALL,QUIET);}}
 const int y=media_n-base>4?640:430;  /* (under the last row) */
 if(media_msg[0])text(LEFT,y,WIDE,T(media_msg),F_TEXT,RED);
 else if(mm_job.mode==MM_CHECK){text(LEFT,y,WIDE,T(media_scope==MM_CLOUD?"Checking cloud updates...":"Checking multimedia updates..."),F_TEXT,CYAN);}
 else if(media_n&&media_at(media_pos)->known==MEDIA_FUTURE)text(LEFT,y,WIDE,T("PS Plus cloud streaming is not available yet"),F_TEXT,MUTED);
 else if(media_n&&media_at(media_pos)->known>=0){MediaApp *a=media_at(media_pos);MMRelease *r=&media_releases[a->known];
  if(r->tag[0])snprintf(v,sizeof(v),"%s  |  %s: %s  |  %s: %s",media_status(a),T("Current version"),a->path[0]?(a->version[0]?a->version:T("Version unknown")):T("Not Installed"),T("Latest version"),r->tag);
  else snprintf(v,sizeof(v),"%s  |  %s",media_status(a),media_known[a->known].web);
  text(LEFT,y,WIDE,v,F_SMALL,CYAN);}
}
#include "media_manager_ui.h"
#ifndef UI_PREVIEW
/* 1: the program starts, and NUPlay ends for it */
static int media_launch(void){
 if(!media_chosen())return 0;
 const MediaApp *a=media_at(media_pos);char arg[620];dirty=1;
 if(!hb_valid(a->path)){snprintf(media_msg,sizeof(media_msg),"The program is no longer there: press Y");return 0;}
 if(a->known>=0&&!mm_platform_ok(a->known,a->path)){snprintf(media_msg,sizeof(media_msg),"Verify Switch 2 build");return 0;}
 if(!envHasNextLoad()){snprintf(media_msg,sizeof(media_msg),"Current loader does not support next-load (start from hbmenu)");return 0;}
 snprintf(arg,sizeof(arg),"\"%s\"",a->path);
 Result r=envSetNextLoad(a->path,arg);
 if(R_FAILED(r)){snprintf(media_msg,sizeof(media_msg),T("Next-load failed: %08X"),(unsigned)r);return 0;}
 input_log("multimedia handoff requested",0,media_pos,0);return 1;
}
#endif
