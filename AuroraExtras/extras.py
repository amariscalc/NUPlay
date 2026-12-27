from pathlib import Path
import configparser,re,shutil,sys,os
root=Path(__file__).resolve().parent
def once(s,a,b):
 if s.count(a)!=1: raise SystemExit('Revisa el ancla '+a[:70]+' (coincidencias '+str(s.count(a))+')')
 return s.replace(a,b)
def transform(c):
 if (root/'shelf.h').exists():
  start=c.index(' FILE *f=fopen(emu_list.g[i].cover,"rb");')
  end=c.index('image_free(v);',start)+len('image_free(v);')
  decode=c[start:end].replace('emu_list.g[i].cover','filename')
  pos=c.index('static void tile_art(')
  pos=c.index('\n}',pos)+2
  c=c[:pos]+'\nstatic void auDecode(EmuCover *c,const char *filename){\n'+decode+'\n}\n'+(root/'shelf.h').read_text()+'\n'+c[pos:]
  c=once(c,'tile_art(a,x,y,GRID_BOX,I_SW2);','auBox(a,files[i],j,x,y,GRID_BOX,I_SW2);')
  c=once(c,'tile_art(a,x,y,GRID_BOX,I_SW1);','auBox(a,ns1_files[i],j,x,y,GRID_BOX,I_SW1);')
 c=once(c,'static int present(void){',(root/'mouse.h').read_text()+'\nstatic int present(void){')
 c=once(c,'input_log("ready",0,0,0);','input_log("ready",0,0,0);auMouseStart();')
 c=once(c,'mtp_stop_integrated();\n#ifdef NX2_GPU','if(auMouseReady)hidFinalizeNmouse();\n mtp_stop_integrated();\n#ifdef NX2_GPU')
 c=once(c,'int x,y;if(touch_press(&x,&y)){input_log("touch",0,x,y);k|=touch_action(x,y);}',"""int x,y;int click=auMousePoll(&k);
  if(click)k|=touch_action(auMX,auMY);
  else if(touch_press(&x,&y)){input_log("touch",0,x,y);k|=touch_action(x,y);}""")
 c=once(c,'if(dirty){draw();dirty=0;if(!present())','if(dirty){dirty=0;draw();auPointer();if(!present())')
 c=c.replace('mkdir(ARCHIVES,0777);','mkdir(ARCHIVES,0777);mkdir(ARCHIVES "/covers",0777);')
 c=once(c,"static const EmuSystem emu_systems[]={","static const EmuSystem auBuiltins[]={")
 c=once(c,"#define EMU_SYSTEMS ((int)(sizeof(emu_systems)/sizeof(*emu_systems)))",(root/'plugins.h').read_text())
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
