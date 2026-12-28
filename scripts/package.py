"""Assemble the seven executable updates from one build."""
import hashlib,sys,zipfile
from pathlib import Path
run=Path(sys.argv[1])
version=Path('VERSION').read_text().strip()
items={'switch/NUPlay/NUPlay.nro':run/'aurora/switch/NUPlay/NUPlay.nro'}
for name,folder in [('psx','cores'),('ps2','ps2'),('psp','psp'),('3ds','3ds')]:
    key=f'switch/NUPlay/emulators/nuplay-{name}.nro'
    items[key]=run/folder/'dist-hybrid'/key
for name in ('retroarch_switch.nro','cores/flycast_libretro_libnx.nro'):
    key='switch/retroarch/'+name
    items[key]=run/'flycast'/'dist-hybrid'/key
target=Path('dist')/f'NUPlay-Aurora-{version}-components.zip'
tmp=run/target.name
with zipfile.ZipFile(tmp,'x',zipfile.ZIP_DEFLATED) as z:
    for key,p in items.items():
        with p.open('rb') as f: h=f.read(32)
        if h[16:20]!=b'NRO0' or not 128<=int.from_bytes(h[24:28],'little')<=p.stat().st_size:
            raise SystemExit(f'Invalid NRO: {p}')
        z.write(p,key)
with zipfile.ZipFile(tmp) as z:
    if z.testzip() or set(z.namelist())!=set(items): raise SystemExit('ZIP check failed')
sums=run/'SHA256SUMS'
sums.write_text(hashlib.sha256(tmp.read_bytes()).hexdigest()+'  '+target.name+'\n')
tmp.replace(target)
sums.replace(target.parent/'SHA256SUMS')
print(target)
