"""Rebuild a local SD test package from verified components and a local reference."""
from pathlib import Path
import argparse, hashlib, struct, tempfile, zipfile, stat

def check(ok, msg):
    if not ok:
        raise SystemExit('ERROR ' + str(msg))

def digest(f):
    h = hashlib.sha256()
    for block in iter(lambda: f.read(1048576), b''):
        h.update(block)
    return h.hexdigest()

def verified(p):
    sums = p.parent / 'SHA256SUMS'
    check(p.is_file(), p)
    check(sums.is_file(), sums)
    with p.open('rb') as f:
        sha = digest(f)
    check(sha + '  ' + p.name in sums.read_text().splitlines(), 'SHA256 ' + p.name)
    print('SHA256 OK', p.name, flush=True)

def validate(z):
    seen = set()
    for i in z.infolist():
        n = i.filename
        check(n.startswith('switch/') and not set(n.rstrip('/').split('/')) & {'','.','..'}
              and not any(c in n for c in '\\:') and not stat.S_ISLNK(i.external_attr >> 16), n)
        check(n.casefold() not in seen, 'duplicate ' + n)
        seen.add(n.casefold())
    check(z.testzip() is None,'ZIP CRC')

def parts(data):
    check(len(data)>=128 and data[16:20]==b'NRO0','NRO header')
    size=struct.unpack_from('<I',data,24)[0]
    check(128<=size<=len(data),'NRO size')
    d={'header':data[:64]+data[96:128], 'build-id':data[64:96]}
    for i,name in enumerate(('text','rodata','data')):
        off,n=struct.unpack_from('<II',data,32+8*i)
        check(off+n<=size,'NRO segment '+name)
        d[name]=data[max(off,128):off+n]
    d['assets']=data[size:]
    return d

def compare(name,a,b):
    x,y=parts(a),parts(b)
    print('\n'+Path(name).name, 'IGUAL' if a==b else 'DIFERENTE', len(a),'->',len(b))
    if a==b: return
    for k,v in x.items():
        w=y[k]
        if v==w: print(' ',k,'igual')
        else:
            pos=next((i for i,(l,r) in enumerate(zip(v,w)) if l!=r),min(len(v),len(w)))
            print(' ',k,'cambia',len(v),'->',len(w),'primer cambio relativo',hex(pos))

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('reference',type=Path)
    args=parser.parse_args()
    version=Path('VERSION').read_text().strip()
    check(version=='0.5.5','VERSION')
    dist=Path('dist')
    components=dist/f'NUPlay-Aurora-{version}-components.zip'
    verified(args.reference)
    verified(components)
    replace={'switch/NUPlay/NUPlay.nro'} | {f'switch/NUPlay/emulators/nuplay-{s}.nro' for s in ('psx','psp','ps2','3ds')}
    replace.update({'switch/retroarch/cores/flycast_libretro_libnx.nro','switch/retroarch/retroarch_switch.nro'})
    extra={'switch/GAMES/.nx2/nx2-game.nro','switch/NUPlay/switch1/nuplay-switch1.nro'}
    with zipfile.ZipFile(args.reference) as a, zipfile.ZipFile(components) as b:
        validate(a)
        validate(b)
        check(set(b.namelist())==replace,'component list')
        required=replace | extra | {'switch/NUPlay/THIRD_PARTY_NOTICES.txt'}
        check(required<=set(a.namelist()),'missing '+str(required-set(a.namelist())))
        for n in required: check(a.getinfo(n).file_size>0,n)
        for folder in ('assets','database','info'):
            check(any(n.startswith('switch/retroarch/'+folder+'/') and not n.endswith('/') for n in a.namelist()),folder)
        for n in sorted(replace): compare(n,a.read(n),b.read(n))
        print('\nGenerando ZIP local...',flush=True)
        dest=Path(tempfile.mkdtemp(prefix='sd-test-',dir=dist))
        target=dest/f'NUPlay-Aurora-{version}-SD-TEST.zip'
        tmp=target.with_suffix('.partial')
        hashes={}
        with zipfile.ZipFile(tmp,'x',zipfile.ZIP_DEFLATED,compresslevel=5) as z:
            for n in a.namelist():
                source=b if n in replace else a
                data=source.read(n)
                if n in extra: parts(data)
                hashes[n]=hashlib.sha256(data).hexdigest()
                z.writestr(n,data)
                del data
        with zipfile.ZipFile(tmp) as z:
            check(z.namelist()==a.namelist(),'ZIP structure')
            for n in hashes:
                with z.open(n) as f: check(digest(f)==hashes[n],n)
        tmp.rename(target)
        with target.open('rb') as f: sha=digest(f)
        (dest/'SHA256SUMS').write_text(sha+'  '+target.name+'\n')
        (dest/'contents.tsv').write_text('source\tsha256\tpath\n'+''.join(
            ('build' if n in replace else 'reference')+'\t'+h+'\t'+n+'\n' for n,h in hashes.items()))
        print('OK',len(hashes),'entradas verificadas')
        print(target.resolve())

if __name__=='__main__': main()
