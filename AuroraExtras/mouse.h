#include <switch2/services/nmouse.h>
static int auMouseReady,auVisible,auMX,auMY,auHad;
static u32 auButtons;
static double auLast;
static HidNmouseHandle auHandle;
static void auMouseStart(void){
 if(R_FAILED(hidInitializeNmouse(NULL,HID_NMOUSE_TRANSFER_MEMORY_SIZE,1280,720,HidNmousePointerType_Default)))return;
 auMouseReady=1;
 hidSetMergedNmouseSourceTypes(HidNmouseType_JoyLeft|HidNmouseType_JoyRight|HidNmouseType_StandardMouse);
}
static int auMousePoll(uint64_t *k){
 if(!auMouseReady)return 0;
 double tm=now();
 if(auVisible&&tm-auLast>3){auVisible=0;dirty=1;}
 if(!auHad){
  if(R_FAILED(hidGetMergedNmouseHandle(&auHandle)))return 0;
  hidEnableNmousePointer(auHandle,true);
 }
 HidNmouseState s={0};size_t count=0;
 if(R_FAILED(hidGetNmouseStates(auHandle,&s,1,&count))){auHad=0;return 0;}
 if(!count)return 0;
 int x=clampi(s.x,0,1279),y=clampi(s.y,0,719);
 if(auHad&&(x!=auMX||y!=auMY)){auLast=tm;auVisible=1;dirty=1;}
 u32 click=auHad?s.buttons&~auButtons:0;
 auMX=x;auMY=y;auButtons=s.buttons;auHad=1;
 if(!auVisible)return 0;
 if(s.buttons||click){*k&=~(uint64_t)(HidNpadButton_R|HidNpadButton_L|HidNpadButton_ZR|HidNpadButton_ZL);auLast=tm;}
 if(click&2)*k|=HidNpadButton_B;
 return (click&1)!=0;
}
static void auPointer(void){
 if(!auVisible)return;
 int x=clampi(auMX,8,1271),y=clampi(auMY,8,711);
 rect(x-8,y-2,17,5,C(4,9,16),255);rect(x-2,y-8,5,17,C(4,9,16),255);
 rect(x-7,y-1,15,3,CYAN,255);rect(x-1,y-7,3,15,CYAN,255);
}
