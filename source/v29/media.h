/* NUPlay: the Multimedia screen. Programs for YouTube, videos, music and radio that are on the card, with the icon and the name
 * that each has inside. NUPlay does not bring them: they are other people's, and some update themselves. It opens them as hbmenu
 * would. Any other program works too, in multimedia/. */
#include <dirent.h>
#define MEDIA_DIR ROOT "/multimedia"
#define MEDIA_MAX 40
#define MEDIA_X(c) GRID_X(c)
#define MEDIA_Y(r) GRID_Y(r)
/* the ones it knows by the start of their file's name; `show`: also when it is not on the card, to say where it goes */
static const struct {const char *file,*name,*what,*folder,*web;int show;} media_known[]={
 {"ouncetube","OunceTube","YouTube","/switch/ouncetube/","github.com/nyathea/ouncetube",1},
 {"kaitube","KaiTube","YouTube","/switch/","github.com/Sank-kab/KaiTube",0},
 {"kaivideo","KaiVideo","Videos","/switch/kaivideo/","github.com/mizuiroame/kaivideo",1},
 {"kaiplayer","KaiPlayer","Music","/switch/kaiplayer/","github.com/mizuiroame/kaiplayer",1},
 {"kairadio","KaiRadio","Radio","/switch/kairadio/","github.com/mizuiroame/kairadio",1}};
#define MEDIA_KNOWN ((int)(sizeof(media_known)/sizeof(*media_known)))
typedef struct {char path[600],name[128];int known;EmuCover icon;} MediaApp;  /* path: empty when it is not on the card */
static MediaApp media_app[MEDIA_MAX];static int media_n,media_pos;static char media_msg[200];

/* the name and the icon at the end of an NRO ("ASET") */
static void media_read(MediaApp *a){
 static const char *const ext[]={"png","jpg","jpeg"};unsigned char h[64];a->icon.tried=1;
 /* (a picture of the user's own, multimedia/<the file's name>.png or .jpg, goes before the program's) */
 const char *file=strrchr(a->path,'/')+1;
 for(int k=0;k<3&&!a->icon.px;k++){char p[600];snprintf(p,sizeof(p),MEDIA_DIR "/%.*s.%s",(int)(strlen(file)-4),file,ext[k]);cover_read(&a->icon,p);}
 FILE *f=fopen(a->path,"rb");if(!f)return;
 uint32_t end=0;if(!fseek(f,16,SEEK_SET)&&fread(h,1,16,f)==16&&!memcmp(h,"NRO0",4))end=le32(h+8);
 if(end&&!fseek(f,(long)end,SEEK_SET)&&fread(h,1,40,f)==40&&!memcmp(h,"ASET",4)){
  uint64_t icon_at=le64(h+8),icon_len=le64(h+16),nacp_at=le64(h+24),nacp_len=le64(h+32);
  /* (16 languages: the first that has a name) */
  if(nacp_at<1<<26&&nacp_len>=0x3000)for(int i=0;i<16;i++){char t[128];
   if(fseek(f,(long)(end+nacp_at+(uint64_t)i*0x300),SEEK_SET)||fread(t,1,sizeof(t),f)!=sizeof(t))break;
   t[sizeof(t)-1]=0;if(t[0]){snprintf(a->name,sizeof(a->name),"%s",t);break;}}
  if(!a->icon.px&&icon_at<1<<26&&icon_len&&icon_len<4<<20){unsigned char *b=malloc((size_t)icon_len);
   if(b&&!fseek(f,(long)(end+icon_at),SEEK_SET)&&fread(b,1,(size_t)icon_len,f)==icon_len)cover_decode(&a->icon,b,(size_t)icon_len);
   free(b);}}
 fclose(f);
}
static int media_which(const char *file){
 for(int k=0;k<MEDIA_KNOWN;k++)if(!strncasecmp(file,media_known[k].file,strlen(media_known[k].file)))return k;
 return -1;}
static void media_add(const char *dir,const char *file,int known){
 if(media_n==MEDIA_MAX)return;
 MediaApp *a=&media_app[media_n];memset(a,0,sizeof(*a));
 if(!hb_path(a->path,sizeof(a->path),dir,file)||!hb_valid(a->path))return;
 a->known=known;snprintf(a->name,sizeof(a->name),"%.*s",(int)(strlen(file)-4),file);media_n++;}
/* a folder's programs: all of them, or the ones it knows */
static void media_scan(const char *dir,int all){
 DIR *d=opendir(dir);if(!d)return;
 struct dirent *e;while((e=readdir(d))){int k=media_which(e->d_name);if((all||k>=0)&&hb_name(e->d_name))media_add(dir,e->d_name,k);}
 closedir(d);}
/* the order of media_known, and then the others by name */
static int media_cmp(const void *x,const void *y){
 const MediaApp *a=x,*b=y;int i=a->known<0?MEDIA_KNOWN:a->known,j=b->known<0?MEDIA_KNOWN:b->known;
 return i!=j?i-j:strcasecmp(a->name,b->name);}
static void media_refresh(void){
 for(int i=0;i<media_n;i++)free(media_app[i].icon.px);
 media_n=0;media_msg[0]=0;
 media_scan(MEDIA_DIR,1);media_scan(SD_PREFIX "/switch",0);
 DIR *d=opendir(SD_PREFIX "/switch");struct dirent *e;
 while(d&&(e=readdir(d))){char p[600];  /* (one folder down, where they are usually copied) */
  if(media_which(e->d_name)<0||hb_name(e->d_name))continue;
  if(snprintf(p,sizeof(p),SD_PREFIX "/switch/%s",e->d_name)<(int)sizeof(p))media_scan(p,0);}
 if(d)closedir(d);
 for(int k=0;k<MEDIA_KNOWN;k++){int there=!media_known[k].show;for(int i=0;i<media_n&&!there;i++)there=media_app[i].known==k;
  if(!there&&media_n<MEDIA_MAX){MediaApp *a=&media_app[media_n++];memset(a,0,sizeof(*a));a->known=k;a->icon.tried=1;snprintf(a->name,sizeof(a->name),"%s",media_known[k].name);}}
 qsort(media_app,(size_t)media_n,sizeof(*media_app),media_cmp);
 media_pos=clampi(media_pos,0,media_n?media_n-1:0);dirty=1;
}
static int media_chosen(void){return media_pos<media_n&&media_app[media_pos].path[0];}
static void draw_media(void){
 char v[400];int have=0,loads=0,base=media_pos/8*8;for(int i=0;i<media_n;i++)have+=media_app[i].path[0]!=0;
 snprintf(v,sizeof(v),T("%d program%s"),have,have==1?"":"s");heading(T("Multimedia"),v);
 if(media_n&&content_focus)ring(MEDIA_X((media_pos-base)%4),MEDIA_Y((media_pos-base)/4),GRID_BOX);
 for(int i=base;i<media_n&&i<base+8;i++){int j=i-base,x=MEDIA_X(j%4),y=MEDIA_Y(j/4),on=i==media_pos&&content_focus;MediaApp *a=&media_app[i];
  if(!a->icon.tried){if(loads++<2)media_read(a);else dirty=1;}
  if(a->icon.px)tile(a->icon.px,a->icon.w,a->icon.h,x,y,GRID_BOX,14);
  else{tile_empty(x,y,GRID_BOX,14);icon(I_MEDIA,1,x+GRID_BOX/2-32,y+GRID_BOX/2-32,MUTED,a->path[0]?200:110);}
  if(!a->path[0])badge(x+9,y+GRID_BOX-34,T("Not Installed"),MUTED);
  text(x,y+GRID_BOX+23,GRID_BOX+26,a->name,on?F_BOLD:F_BODY,on?WHITE:MUTED);
  if(a->known>=0)text(x,y+GRID_BOX+44,GRID_BOX+26,T(media_known[a->known].what),F_SMALL,QUIET);}
 const int y=media_n-base>4?640:430;  /* (under the last row) */
 if(media_msg[0])text(LEFT,y,WIDE,T(media_msg),F_TEXT,RED);
 else if(media_n&&!media_app[media_pos].path[0]){const int k=media_app[media_pos].known;
  snprintf(v,sizeof(v),T("Download it from %s and copy it to %s"),media_known[k].web,media_known[k].folder);text(LEFT,y,WIDE,v,F_TEXT,CYAN);}
}
#ifndef UI_PREVIEW
/* 1: the program starts, and NUPlay ends for it */
static int media_launch(void){
 if(media_pos>=media_n||!media_app[media_pos].path[0])return 0;
 const MediaApp *a=&media_app[media_pos];char arg[620];dirty=1;
 if(!hb_valid(a->path)){snprintf(media_msg,sizeof(media_msg),"The program is no longer there: press Y");return 0;}
 if(!envHasNextLoad()){snprintf(media_msg,sizeof(media_msg),"Current loader does not support next-load (start from hbmenu)");return 0;}
 snprintf(arg,sizeof(arg),"\"%s\"",a->path);
 Result r=envSetNextLoad(a->path,arg);
 if(R_FAILED(r)){snprintf(media_msg,sizeof(media_msg),T("Next-load failed: %08X"),(unsigned)r);return 0;}
 input_log("multimedia handoff requested",0,media_pos,0);return 1;
}
#endif
