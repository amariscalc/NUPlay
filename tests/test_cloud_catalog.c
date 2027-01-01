/* Compile the actual cloud/multimedia catalogue and manager UI on the host,
 * substituting only console rendering, time, and transfer state. */
#define _POSIX_C_SOURCE 200809L
#define ROOT "./switch/NUPlay"
#define SD_PREFIX "."
#define UI_PREVIEW
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../source/v29/lang.h"
#include "../source/v29/homebrew.h"
#define MEDIA_TAB 12
#define CLOUD_TAB 14
static int tab=MEDIA_TAB,dirty,content_focus,ring_on,mtp_running,lg_open,busy,pop,fold_on,cov,hi,nb,mem,dm;
static struct {int on;} xfer;
enum {DM_RUN=1, F_HEAD,F_BODY,F_SMALL,F_BOLD,F_TEXT,I_MEDIA,WHITE,MUTED,ACCENT,QUIET,RED,CYAN,GREEN};
enum {HidNpadButton_A=1,HidNpadButton_B=2,HidNpadButton_X=4,HidNpadButton_Y=8};
#define GRID_X(c) (300+(c)*236)
#define GRID_Y(r) (137+(r)*242)
#define GRID_BOX 184
#define LEFT 300
#define WIDE 940
#define LOG_W 1280
#define LOG_H 720
#define C(r,g,b) 0
typedef struct {uint32_t *px;int tried,w,h;} EmuCover;
static uint32_t le32(const unsigned char *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const unsigned char *p){return le32(p)|((uint64_t)le32(p+4)<<32);}
static int clampi(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static int media_tab(int t){return t==MEDIA_TAB||t==CLOUD_TAB;}
static double now(void){return 1;}
static const char *sd_less(const char *p){return p;}
static uint64_t bar_hit(int x,int y){(void)x;(void)y;return 0;}
static void fmt_size(char *s,size_t n,uint64_t v){snprintf(s,n,"%llu",(unsigned long long)v);}
/* Only rendering is mocked; all catalog, navigation indices, version, queue
 * and update-selection logic below is the same code compiled for the console. */
#define cover_read(...) ((void)0)
#define cover_decode(...) ((void)0)
#define heading(...) ((void)0)
#define ring(...) ((void)0)
#define tile(...) ((void)0)
#define tile_empty(...) ((void)0)
#define icon(...) ((void)0)
#define cloud_icon(...) ((void)0)
#define badge(...) ((void)0)
#define text(...) ((void)0)
#define text_right(...) ((void)0)
#define rect(...) ((void)0)
#define pop_panel(...) ((void)0)
#define draw_bar(...) ((void)0)
#define cov_lines(...) ((void)0)
#define soft(...) ((void)0)
#define bar_add(...) ((void)0)
#include "../source/v29/media.h"

static void nro(const char *p,int nx2){
 unsigned char b[128]={0};memcpy(b+16,"NRO0",4);b[24]=128;if(nx2){b[4]=64;memcpy(b+64,"MOD0",4);memcpy(b+92,"OUN0",4);b[96]=2;b[100]=1;}
 FILE *f=fopen(p,"wb");assert(f);assert(fwrite(b,1,sizeof(b),f)==sizeof(b));assert(!fclose(f));
}
int main(void){
 assert(!mkdir("switch",0777));assert(!mkdir("switch/NUPlay",0777));assert(!mkdir("switch/NUPlay/multimedia",0777));
 assert(!mkdir("switch/green-nx",0777));assert(!mkdir("switch/SwitchNOW",0777));assert(!mkdir("switch/akira",0777));assert(!mkdir("switch/moonlight-nx2",0777));
 nro("switch/green-nx/green-nx.nro",0); /* wrong platform */
 nro("switch/SwitchNOW/SwitchNOW.nro",0); /* wrong platform */
 nro("switch/akira/akira.nro",0); /* unidentified manual build */
 nro("switch/NUPlay/multimedia/user.nro",0);
 media_refresh();assert(media_n==6&&media_total==11);
 for(int i=0;i<media_n;i++)assert(media_at(i)->known<5&&media_at(i)->known!=MEDIA_FUTURE);
 tab=CLOUD_TAB;media_refresh();assert(media_n==5);
 assert(media_at(0)->known==5&&!media_at(0)->path[0]);
 assert(media_at(1)->known==6&&!media_at(1)->path[0]);
 assert(media_at(2)->known==7&&media_at(2)->path[0]&&!media_at(2)->version[0]);
 media_pos=2;assert(!media_chosen()&&media_managed());
 media_releases[MM_AKIRA].state=MM_OK;strcpy(media_releases[MM_AKIRA].tag,"v1.2.0");
 media_info_k=MM_AKIRA;strcpy(media_info_path,media_at(2)->path);media_info_version[0]=0;
 assert(media_can_install()); /* wrong-platform NRO can be repaired */
 media_info_k=MM_GREEN;media_info_path[0]=0;media_releases[MM_GREEN].state=MM_OK;
 assert(media_can_install()); /* missing known NRO can be installed */
 media_pos=3;assert(!media_chosen()&&media_managed()&&media_at(3)->known==MM_MOONLIGHT);
 media_pos=4;assert(!media_chosen()&&media_managed()&&media_at(4)->known==MM_CON);
 media_info_k=MM_CON;media_info_path[0]=0;media_releases[MM_CON].state=MM_NO_ASSET;assert(!media_can_install());
 assert(!strcmp(media_status(media_at(4)),T("In development")));
 nro("switch/green-nx/green-nx-switch2.nro",1);
 nro("switch/green-nx-switch2.nro",1); /* duplicate, canonical path wins */
 nro("switch/SwitchNOW/SwitchNOW-switch2.nro",1);
 nro("switch/akira/akira.nro",1);
 nro("switch/moonlight-nx2/moonlight-nx2.nro",1);nro("switch/moonlight-nx2/super-moonlight-nx2.nro",1);
 media_refresh();media_pos=2;assert(media_chosen()); /* valid manual OUN0, even without NACP */
 assert(mm_save_version("./switch/akira/akira.nro","v1.2.0"));
 assert(mm_save_version("./switch/green-nx/green-nx-switch2.nro","v1.0.31pre1-switch2"));
 assert(mm_save_version("./switch/SwitchNOW/SwitchNOW-switch2.nro","v1.3.0"));
 assert(mm_save_version("./switch/moonlight-nx2/moonlight-nx2.nro","v1.0.0"));
 media_refresh();assert(media_n==5);
 assert(!strcmp(media_at(0)->path,"./switch/green-nx/green-nx-switch2.nro"));
 media_pos=2;assert(media_chosen());
 media_info_k=MM_AKIRA;strcpy(media_info_path,media_at(2)->path);strcpy(media_info_version,"v1.2.0");
 assert(!media_can_install()); /* same version isn't offered as an update */
 media_pos=3;assert(media_chosen()&&!strcmp(media_at(3)->path,"./switch/moonlight-nx2/moonlight-nx2.nro"));
 media_pos=0;assert(media_chosen());
 media_releases[5].state=MM_OK;strcpy(media_releases[5].tag,"v1.0.31pre2-switch2");
 media_releases[6].state=MM_OK;strcpy(media_releases[6].tag,"v1.3.0");
 media_releases[7].state=MM_OK;strcpy(media_releases[7].tag,"v1.3.0");
 media_releases[MM_MOONLIGHT].state=MM_OK;strcpy(media_releases[MM_MOONLIGHT].tag,"v1.1.0");
 media_prompt_mask=MM_ALL_MASK;media_choice_list();assert(media_choice_n==3);
 tab=MEDIA_TAB;media_refresh();assert(media_n==6);
 media_prompt_mask=mm_group_mask(MM_MULTIMEDIA);media_choice_list();assert(!media_choice_n);
 media_prompt_mask=mm_group_mask(MM_CLOUD);media_choice_list();assert(media_choice_n==3);
 assert(media_choices[0].k==5&&media_choices[1].k==7&&media_choices[2].k==MM_MOONLIGHT);
 media_prompt_mask=MM_ALL_MASK;media_choice_list();assert(media_choice_n==3);
 puts("Cloud catalogue: isolated shelves, platform filtering, canonical install, provenance, update masks PASS");
 return 0;
}
