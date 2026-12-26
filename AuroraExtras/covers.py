import os,sys,json,getpass,urllib.request as http,urllib.parse as url
from pathlib import Path
if len(sys.argv)<3:sys.exit('python3 AuroraExtras/covers.py carpeta_plataforma "Nombre del juego"')
folder=Path(sys.argv[1]);name=sys.argv[2]
if not folder.is_dir() or not name.strip() or '/' in name or '\\' in name:sys.exit('Revisa la carpeta y el nombre')
dst=folder/'covers'
if any((dst/(name+x)).exists() for x in ['.png','.jpg','.jpeg']):sys.exit('Ya existe carátula')
key=os.getenv('SGDB_API_KEY') or getpass.getpass('Clave personal SteamGridDB (no se guarda): ')
class Local(http.HTTPRedirectHandler):
 def redirect_request(self,*a):return None
def api(route):
 r=http.Request('https://www.steamgriddb.com/api/v2/'+route,headers={'Authorization':'Bearer '+key,'User-Agent':'Aurora/0.5.2'})
 with http.build_opener(Local).open(r,timeout=25) as f:return json.load(f)['data']
def choose(items,field):
 if not items:sys.exit('Sin resultados')
 for i,x in enumerate(items[:15],1):print(i,x[field])
 i=int(input('Número (0 cancela): '))
 if not 1<=i<=min(15,len(items)):sys.exit('Cancelado')
 return items[i-1]
game=choose(api('search/autocomplete/'+url.quote(sys.argv[3] if len(sys.argv)>3 else name,safe='')),'name')
art=choose(api('grids/game/'+str(int(game['id']))+'?dimensions=600x900&nsfw=false&humor=false'),'url')
u=art['url'];parsed=url.urlsplit(u)
if parsed.scheme!='https' or parsed.hostname!='cdn2.steamgriddb.com':sys.exit('CDN desconocida')
with http.build_opener(Local).open(u,timeout=30) as f:data=f.read(8388609)
ext='.png' if data.startswith(b'\x89PNG\r\n\x1a\n') else '.jpg' if data.startswith(b'\xff\xd8\xff') else ''
if not ext or len(data)>8388608:sys.exit('Se necesita PNG o JPEG hasta 8 MiB')
dst.mkdir(exist_ok=True)
with (dst/(name+ext)).open('xb') as f:f.write(data)
print(dst/(name+ext))
