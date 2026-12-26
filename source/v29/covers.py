#!/usr/bin/env python3
"""NUPlay: covers for the Emulators section's games, fetched on the PC and put on the console (or on its SD card).

  python3 covers.py --ftp 192.168.1.50:1337 [--systems PSX,GBA] [--force]
  python3 covers.py --sd /mnt/e [--systems ...] [--force]

For each system's folder (/switch/GAMES/emulators/<system>/) the games are named as NUPlay names them (a .cue without its
tracks, discs "(Disc N)" as one game...). Each one without a cover gets the front of its box from libretro's thumbnails
(https://thumbnails.libretro.com, the libretro-thumbnails repositories), found by its name: the same name first, then the same
title in another region or version, then a close title. It is written as covers/<the game's name>.png, where NUPlay looks.
A cover you put there yourself is kept (--force fetches them all again). The names that found none are listed at the end.
"""
import argparse
import difflib
import ftplib
import io
import json
import posixpath
import re
import sys
import urllib.parse
import urllib.request

GAMES = '/switch/GAMES/emulators'
HIDE = {'bios', 'saves', 'states', 'covers'}
# NUPlay's folder: its extensions, and libretro's database for each (a Mega Drive folder may hold Master System and Game Gear games)
SYSTEMS = {
    'PSX': ('cue chd pbp m3u iso img bin mdf toc cbn exe', {'*': 'Sony - PlayStation'}),
    'GB': ('gb dmg', {'*': 'Nintendo - Game Boy'}),
    'GBC': ('gbc gb', {'*': 'Nintendo - Game Boy Color'}),
    'GBA': ('gba', {'*': 'Nintendo - Game Boy Advance'}),
    'NES': ('nes fds unf unif', {'*': 'Nintendo - Nintendo Entertainment System', 'fds': 'Nintendo - Family Computer Disk System'}),
    'MD': ('md gen smd bin sms gg sg 68k', {'*': 'Sega - Mega Drive - Genesis', 'sms': 'Sega - Master System - Mark III',
                                            'gg': 'Sega - Game Gear', 'sg': 'Sega - SG-1000'}),
    'PS2': ('iso chd cso zso ciso gz m3u cue', {'*': 'Sony - PlayStation 2'}),
    'PSP': ('iso cso chd pbp elf', {'*': 'Sony - PlayStation Portable'}),
    'SNES': ('sfc smc fig swc bs', {'*': 'Nintendo - Super Nintendo Entertainment System'}),
    'SATURN': ('cue chd m3u iso ccd mds', {'*': 'Sega - Saturn'}),
    'DC': ('cdi gdi chd cue m3u', {'*': 'Sega - Dreamcast'}),
}
DISC = re.compile(r'\s*\((?:disc|disco|disk|cd)\s+(\d+)\)', re.I)
UA = {'User-Agent': 'NUPlay-covers/1'}


# ------------------------------------------------------------------ where the games are: an FTP server, or an SD card
class Ftp:
    def __init__(self, hostport):
        host, _, port = hostport.partition(':')
        self.f = ftplib.FTP()
        self.f.connect(host, int(port or 21), timeout=30)
        self.f.login()
        self.f.set_pasv(True)

    def list(self, path):
        """(name, is a folder) of a folder; [] when it isn't there"""
        try:
            return [(n, f.get('type') == 'dir') for n, f in self.f.mlsd(path) if n not in ('.', '..')]
        except ftplib.error_perm as e:
            if not str(e).startswith('500') and not str(e).startswith('502'):
                return []
        except ftplib.all_errors:
            pass
        lines = []
        try:
            self.f.retrlines('LIST ' + path, lines.append)
        except ftplib.all_errors:
            return []
        out = []
        for l in lines:
            parts = l.split(None, 8)
            if len(parts) == 9 and parts[8] not in ('.', '..'):
                out.append((parts[8], l[:1] == 'd'))
        return out

    def read(self, path):
        b = io.BytesIO()
        try:
            self.f.retrbinary('RETR ' + path, b.write)
        except ftplib.all_errors:
            return b''
        return b.getvalue()

    def write(self, path, data):
        try:
            self.f.mkd(posixpath.dirname(path))
        except ftplib.all_errors:
            pass
        self.f.storbinary('STOR ' + path, io.BytesIO(data))


class Sd:
    def __init__(self, root):
        self.root = root.rstrip('/')

    def _p(self, path):
        return self.root + path

    def list(self, path):
        import os
        try:
            return [(e.name, e.is_dir()) for e in os.scandir(self._p(path))]
        except OSError:
            return []

    def read(self, path):
        try:
            return open(self._p(path), 'rb').read()
        except OSError:
            return b''

    def write(self, path, data):
        import os
        os.makedirs(posixpath.dirname(self._p(path)), exist_ok=True)
        open(self._p(path), 'wb').write(data)


# ------------------------------------------------------------------ the games of a folder, named as NUPlay names them (emus.h)
def ext_of(n):
    return n.rsplit('.', 1)[1].lower() if '.' in n[1:] else ''


def stem(n):
    return n.rsplit('.', 1)[0] if '.' in n[1:] else n


def refs_of(text, m3u):
    out = set()
    for line in text.decode('utf-8', 'replace').splitlines():
        s = line.strip()
        if m3u:
            if s and not s.startswith('#'):
                out.add(re.split(r'[\\/]', s)[-1].lower())
            continue
        m = re.match(r'FILE\s+(?:"([^"]+)"|(\S+))', s, re.I)
        if m:
            out.add(re.split(r'[\\/]', m.group(1) or m.group(2))[-1].lower())
    return out


def games_in(store, folder, exts, depth=0):
    """[(NUPlay's name for it, its extension)]"""
    entries = store.list(folder)
    files = [n for n, d in entries if not d and not n.startswith('.')]
    refs = set()
    for n in files:
        if ext_of(n) in ('cue', 'm3u'):
            refs |= refs_of(store.read(folder + '/' + n), ext_of(n) == 'm3u')
    names = {n.lower() for n in files}
    out, discs = [], {}
    for n in files:
        e = ext_of(n)
        if e not in exts or n.lower() in refs:
            continue
        if e in ('bin', 'img') and (stem(n) + '.cue').lower() in names:
            continue
        m = DISC.search(stem(n))
        if m and e in ('cue', 'chd', 'pbp'):
            base = (stem(n)[:m.start()] + stem(n)[m.end():]).strip()
            discs.setdefault((base.lower(), e), []).append((base, n))
            continue
        # (a game of the PSP's own layout, <game>/EBOOT.PBP: named by its folder, as NUPlay does)
        out.append((folder.rstrip('/').rsplit('/', 1)[-1] if depth and stem(n).lower() == 'eboot' else stem(n), e))
    for (_, e), items in discs.items():
        if len(items) >= 2:
            out.append((items[0][0], e))       # (NUPlay writes their .m3u: one game, named without the disc)
        else:
            out += [(stem(n), e) for _, n in items]
    if depth == 0:
        for n, d in entries:
            if d and not n.startswith('.') and n not in HIDE:
                out += games_in(store, folder + '/' + n, exts, 1)
    return out


# ------------------------------------------------------------------ libretro's thumbnails: their names, and the best one for a game
def thumb_name(name):
    """libretro's file name for a game's name: &*/:`<>?\\| become _"""
    return re.sub(r'[&*/:`<>?\\|]', '_', name)


def key(name):
    n = re.sub(r'\([^)]*\)|\[[^\]]*\]', ' ', name.lower())
    n = re.sub(r'\bv\d+(\.\d+)*\b|\brev\s*\w+\b', ' ', n)
    n = re.sub(r'^the\s+|,\s*the\b', ' ', n)
    return re.sub(r'[^a-z0-9]', '', n)


REGIONS = {'es': ['spain', 'europe'], 'spain': ['spain', 'europe'], 'eu': ['europe'], 'europe': ['europe'], 'eur': ['europe'],
           'us': ['usa'], 'usa': ['usa'], 'jp': ['japan'], 'japan': ['japan'], 'jpn': ['japan'], 'fr': ['france', 'europe'],
           'de': ['germany', 'europe'], 'it': ['italy', 'europe'], 'uk': ['uk', 'europe']}


def wanted_regions(name):
    want = []
    for g in re.findall(r'\(([^)]*)\)', name.lower()):
        for t in re.split(r'[,\s]+', g):
            want += REGIONS.get(t, [])
    return want or ['europe', 'usa', 'world']


def best(name, index):
    """the thumbnail's name (without .png) for a game, or None"""
    if not index:
        return None
    exact = {n.lower(): n for n in index}
    t = thumb_name(name).lower()
    if t in exact:
        return exact[t]
    keys = {}
    for n in index:
        keys.setdefault(key(n), []).append(n)
    k = key(name)
    if len(k) < 3:
        return None
    cands = keys.get(k)
    if not cands:
        longer = [kk for kk in keys if len(k) >= 4 and kk.startswith(k)]
        if longer:   # (every title that begins with it: the region decides, then the shortest)
            cands = [n for kk in longer for n in keys[kk]]
        else:
            close = difflib.get_close_matches(k, list(keys), n=1, cutoff=0.85)
            cands = keys[close[0]] if close else None
    if not cands:
        return None
    want = wanted_regions(name)

    def score(n):
        tags = ' '.join(re.findall(r'\(([^)]*)\)', n.lower()))
        s = sum(10 - i for i, r in enumerate(want) if r in tags)
        return (s, -len(n))
    return max(cands, key=score)


def fetch(url, timeout=60):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=timeout) as r:
        return r.read()


def index_of(system):
    """the names of the system's box fronts: from thumbnails.libretro.com's listing, else from GitHub's libretro-thumbnails"""
    base = 'https://thumbnails.libretro.com/' + urllib.parse.quote(system) + '/Named_Boxarts/'
    try:
        html = fetch(base).decode('utf-8', 'replace')
        names = [urllib.parse.unquote(h)[:-4] for h in re.findall(r'href="([^"?/]+\.png)"', html)]
        if names:
            return names, lambda n: base + urllib.parse.quote(n + '.png')
    except Exception as e:  # noqa: BLE001 (any failure: the other source)
        print(f'  ({system}: thumbnails.libretro.com: {e}; trying GitHub)')
    repo = system.replace(' ', '_')
    try:
        tree = json.loads(fetch(f'https://api.github.com/repos/libretro-thumbnails/{repo}/git/trees/master?recursive=1'))
        names = [p['path'][len('Named_Boxarts/'):-4] for p in tree.get('tree', [])
                 if p.get('path', '').startswith('Named_Boxarts/') and p['path'].endswith('.png')]
        raw = f'https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Boxarts/'
        return names, lambda n: raw + urllib.parse.quote(n + '.png')
    except Exception as e:  # noqa: BLE001
        print(f'  ({system}: GitHub: {e}; only names exactly as libretro\'s are tried)')
        return None, lambda n: base + urllib.parse.quote(n + '.png')


def shrink(png):
    """at most 400 px high (NUPlay shows them at 200): smaller to send and quicker to show; as it is without Pillow"""
    try:
        from PIL import Image
        im = Image.open(io.BytesIO(png))
        if im.height <= 400:
            return png
        im = im.convert('RGBA') if im.mode in ('P', 'LA', 'RGBA') else im.convert('RGB')
        im = im.resize((max(1, im.width * 400 // im.height), 400), Image.LANCZOS)
        b = io.BytesIO()
        im.save(b, 'PNG', optimize=True)
        return b.getvalue()
    except Exception:  # noqa: BLE001 (no Pillow, or an image it can't read: as it came)
        return png


def run(store, systems, force, fetch_index=index_of, get=fetch, out=print):
    found, missing, kept = 0, [], 0
    indexes = {}
    for sysdir in systems:
        exts, dbs = SYSTEMS[sysdir]
        folder = f'{GAMES}/{sysdir}'
        games = games_in(store, folder, set(exts.split()))
        if not games:
            continue
        have = {stem(n).lower() for n, d in store.list(folder + '/covers') if not d}
        out(f'{sysdir}: {len(games)} game(s)')
        for name, e in sorted(set(games)):
            if name.lower() in have and not force:
                kept += 1
                continue
            db = dbs.get(e, dbs['*'])
            if db not in indexes:
                indexes[db] = fetch_index(db)
            names, url = indexes[db]
            hit = best(name, names) if names is not None else thumb_name(name)   # (no list: the name as it is)
            if not hit:
                missing.append(f'{sysdir}/{name}')
                continue
            try:
                png = shrink(get(url(hit)))
            except Exception as ex:  # noqa: BLE001
                out(f'  {name}: {hit}: not fetched ({ex})')
                missing.append(f'{sysdir}/{name}')
                continue
            store.write(f'{folder}/covers/{name}.png', png)
            found += 1
            out(f'  {name}  <-  {hit}')
    out(f'Covers: {found} fetched, {kept} already there, {len(missing)} not found')
    for m in missing:
        out(f'  not found: {m}  (put its cover yourself as covers/<the name>.png or .jpg)')
    return found, kept, missing


def main():
    a = argparse.ArgumentParser(description='NUPlay: covers for the Emulators section')
    w = a.add_mutually_exclusive_group(required=True)
    w.add_argument('--ftp', help='the console: IP:port of an FTP server (as the build script\'s --ftp)')
    w.add_argument('--sd', help='the SD card, mounted on this PC')
    a.add_argument('--systems', default=','.join(SYSTEMS), help='which systems\' folders (default: all)')
    a.add_argument('--force', action='store_true', help='fetch them all again, the ones already there too')
    o = a.parse_args()
    systems = [s.strip().upper() for s in o.systems.split(',') if s.strip()]
    for s in systems:
        if s not in SYSTEMS:
            sys.exit(f'unknown system: {s} (known: {", ".join(SYSTEMS)})')
    store = Ftp(o.ftp) if o.ftp else Sd(o.sd)
    run(store, systems, o.force)


if __name__ == '__main__':
    main()
