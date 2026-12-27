from pathlib import Path
import configparser,re,shutil,sys,os
root=Path(__file__).resolve().parent
def once(s,a,b):
 if s.count(a)!=1: raise SystemExit('Revisa el ancla '+a[:70]+' (coincidencias '+str(s.count(a))+')')
 return s.replace(a,b)
def transform(c):
 c=once(c,'int pos=0,changed=0,failed=0;', '''int pos=0,changed=0,failed=0,profile=0;
 const char *profiles[]={"Custom","Economy 30","Balanced 40","Smooth 60","Diagnostics","Default"};
 static char baseValues[32][128];static int baseFlags[32];
 const char *limits[]={"","30","40","60","",""};''')
 c=once(c,'text(755,118,460,files[selected],0,MUTED);','text(640,118,300,files[selected],0,MUTED);text(949,118,260,T(profiles[profile]),0,CYAN);')
 c=once(c,'Left / Right   Change     X   Default     A   Save     B   Cancel','L/R Profile    Left/Right Edit    X Reset    A Save    B Cancel')
 c=once(c,'if(k&HidNpadButton_Up)pos=(pos+AUN-1)%AUN;', '''if(k&(HidNpadButton_L|HidNpadButton_R)){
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
  if(k&HidNpadButton_Up)pos=(pos+AUN-1)%AUN;''')
 c=once(c,'auChanged[pos]=changed=1;', 'profile=0;auChanged[pos]=changed=1;')
 if (root/'shelf.h').exists():
  start=c.index(' FILE *f=fopen(emu_list.g[i].cover,"rb");')
  end=c.index('image_free(v);',start)+len('image_free(v);')
  decode=c[start:end].replace('emu_list.g[i].cover','filename')
  pos=c.index('static void card_cover(')
  pos=c.index('\n}',pos)+2
  c=c[:pos]+'\nstatic void auDecode(EmuCover *c,const char *filename){\n'+decode+'\n}\n'+(root/'shelf.h').read_text()+'\n'+c[pos:]
  c=once(c,'card_cover(a,x+6,y+6,218,137,"NUP",1);','auBox(a,files[i],j,x+1,y+1,i==selected,"NUP");')
  c=once(c,'card_cover(a,x+6,y+6,218,137,"Switch 1",1);','auBox(a,ns1_files[i],j,x+1,y+1,i==ns1_pos,"Switch 1");')
  c=once(c,'art_draw_wh(cv->px,cv->w,cv->h,bx+(box-dw)/2,by+(box-dh)/2,dw,dh,8);','(void)dw;(void)dh;auCase(cv,bx,by,box,box,i==emu_pos);')
 c=once(c,'static int present(void){',(root/'mouse.h').read_text()+'\nstatic int present(void){')
 c=once(c,'input_log("ready",0,0,0);','input_log("ready",0,0,0);auMouseStart();')
 c=once(c,'mtp_stop_integrated();\n#ifdef NX2_GPU','if(auMouseReady)hidFinalizeNmouse();\n mtp_stop_integrated();\n#ifdef NX2_GPU')
 c=once(c,'int x,y;if(touch_press(&x,&y)){input_log("touch",0,x,y);k|=touch_action(x,y);}',"""int x,y;int click=auMousePoll(&k);
  if(click&&game_tab_index(tab)>=0&&auMX>=1024&&auMX<1230&&auMY>=184&&auMY<218)k|=HidNpadButton_StickR;
  else if(click)k|=touch_action(auMX,auMY);
  else if(touch_press(&x,&y)){input_log("touch",0,x,y);k|=touch_action(x,y);}""")
 c=once(c,'if(dirty){draw();dirty=0;if(!present())','if(dirty){dirty=0;draw();auPointer();if(!present())')
 c=once(c,'if(!present())break;\n  padUpdate(&app_pad);uint64_t k=padGetButtonsDown(&app_pad);',"""auPointer();if(!present())break;
  padUpdate(&app_pad);uint64_t k=padGetButtonsDown(&app_pad);
  if(auMousePoll(&k)){
   if(auMY>=164&&auMY<556&&auMX>=273&&auMX<1225){pos=first+(auMY-164)/49;k|=HidNpadButton_Right;}
   else if(auMY>=110&&auMY<156&&auMX>=940)k|=HidNpadButton_R;
   else if(auMY>=565&&auMY<605)k|=HidNpadButton_A;
  }""")
 c=c.replace('mkdir(ARCHIVES,0777);','mkdir(ARCHIVES,0777);mkdir(ARCHIVES "/covers",0777);')
 c=once(c,"static const EmuSystem emu_systems[]={","static const EmuSystem auBuiltins[]={")
 c=once(c,"#define EMU_SYSTEMS ((int)(sizeof(emu_systems)/sizeof(*emu_systems)))",(root/'plugins.h').read_text())
 c=once(c,"#define EMU_STEP 76","#define EMU_STEP 69")
 c=once(c,"if(!emu_icon_px[k]){","if(emu_systems[k].icon && !emu_icon_px[k]){")
 c=once(c,"for(int i=0;i<EMU_SYSTEMS;i++)emu_dirs","auPlugins();for(int i=0;i<EMU_SYSTEMS;i++)emu_dirs")
 c=once(c,"emu_sys=0;tab=EMU_TAB;content_focus=1;emu_pos=1;", "auPlugins();emu_sys=0;tab=EMU_TAB;content_focus=1;emu_pos=1;")
 return c
def apply(c,base,add,nro):
 c=transform(c)
 add(root/'plugins/example.ini','NUPlay/plugins/example.ini.disabled')
 return c
if __name__=='__main__':
 p=Path('build-nuplay-0.5.2-aurora.sh')
 s=p.read_text()
 if 'static void auMenu' not in s:sys.exit('Instala aurora-settings-052.py primero')
 if 'AuroraExtras/extras.py' in s:print('Generador ya conectado. Extras actualizados.');sys.exit(0)
 a="    (t/'inspector.c').write_text(c)"
 s=once(s,a,"    import runpy\n    c=runpy.run_path('AuroraExtras/extras.py')['apply'](c,base,add,nro)\n"+a)
 compile(s.split("<<'PY'\n",1)[1].rsplit('\nPY',1)[0],'build','exec')
 backup=Path(str(p)+'.pre-extras')
 if backup.exists():sys.exit('Ya existe '+str(backup))
 shutil.copy2(p,backup);p.write_text(s);print('Instalado. Conserva AuroraExtras en la raíz del proyecto.')
