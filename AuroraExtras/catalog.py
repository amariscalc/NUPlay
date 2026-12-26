"""Interactive SteamGridDB assistant for a mounted switch/GAMES tree."""
from pathlib import Path
import getpass,os,re,sys,subprocess
if len(sys.argv)!=2:sys.exit('python3 AuroraExtras/catalog.py /mnt/e/switch/GAMES')
root=Path(sys.argv[1])
if not root.is_dir():sys.exit('Carpeta no encontrada')
skip={'bios','saves','states','covers','save','system','cache','mods','shaders'}
exts=set('nup xci nsp nsz xcz gb gbc gba nes fds unf unif sfc smc md gen smd sms gg sg chd cue m3u iso pbp cso zso gdi cdi rvz'.split())
todo=set()
def scan(d,depth,dest):
 for p in d.iterdir():
  if p.is_symlink() or p.name.startswith('.') or p.name.lower() in skip:continue
  if p.is_dir():
   if depth and p.name.lower()!='emulators':scan(p,depth-1,dest)
  elif p.suffix.lower()[1:] in exts:
   name=p.parent.name if p.name.lower()=='eboot.pbp' else p.stem
   todo.add((dest,name))
scan(root,1,root)
if (root/'emulators').is_dir():
 for d in (root/'emulators').iterdir():
  if d.is_dir() and not d.is_symlink() and not d.name.startswith('.'):scan(d,1,d)
key=os.getenv('SGDB_API_KEY')
for d,name in sorted(todo):
 if any((d/'covers'/(name+'.'+x)).exists() for x in ('jpg','jpeg','png','JPG','PNG')):continue
 q=re.sub(r'\[[^]]*\]|\([^)]*\)','',name).strip() or name
 print(d.name,'/',name)
 a=input('Intro busca «'+q+'» | texto cambia búsqueda | - omite | q sale > ').strip()
 if a=='q':break
 if a=='-':continue
 if not key:key=getpass.getpass('Clave SteamGridDB (solo sesión): ')
 r=subprocess.run([sys.executable,str(Path(__file__).with_name('covers.py')),str(d),name,a or q],env=dict(os.environ,SGDB_API_KEY=key))
 if r.returncode:print('Sin descarga. El archivo de juego sigue intacto.')
