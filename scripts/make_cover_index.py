#!/usr/bin/env python3
"""source/v29/covers.bin: the names of the box fronts in the libretro-thumbnails repositories, which NUPlay searches to download a
game's cover (covers.h). Needs git, zstd and the network:  python3 scripts/make_cover_index.py <a folder for the repositories>

Text compressed with zstd: a line "=<database>" for each one, then its names, one a line, without .png.
"""
import subprocess
import sys
from pathlib import Path

BASES = ['Sony - PlayStation', 'Sony - PlayStation 2', 'Sony - PlayStation Portable', 'Nintendo - Game Boy', 'Nintendo - Game Boy Color',
         'Nintendo - Game Boy Advance', 'Nintendo - Nintendo Entertainment System', 'Nintendo - Family Computer Disk System',
         'Nintendo - Super Nintendo Entertainment System', 'Nintendo - Nintendo 3DS', 'Sega - Mega Drive - Genesis',
         'Sega - Master System - Mark III', 'Sega - Game Gear', 'Sega - SG-1000', 'Sega - Saturn', 'Sega - Dreamcast']
work = Path(sys.argv[1])
work.mkdir(parents=True, exist_ok=True)
out = []
for base in BASES:
    repo = base.replace(' ', '_')
    if not (work / repo).is_dir():
        subprocess.run(['git', 'clone', '-q', '--bare', '--depth', '1', '--filter=blob:none',
                        f'https://github.com/libretro-thumbnails/{repo}.git', str(work / repo)], check=True)
    tree = subprocess.run(['git', '-C', str(work / repo), 'ls-tree', '-z', '--name-only', 'HEAD:Named_Boxarts'], check=True, capture_output=True).stdout
    names = sorted(n[:-4] for n in tree.decode('utf-8', 'replace').split('\0') if n.endswith('.png') and '\n' not in n and '\ufffd' not in n)
    if not names:
        sys.exit(f'{base}: no names')
    print(f'{base}: {len(names)}')
    out += ['=' + base] + names
to = Path(__file__).resolve().parent.parent / 'source/v29/covers.bin'
text = ('\n'.join(out) + '\n').encode()
to.write_bytes(subprocess.run(['zstd', '-19', '-c', f'--stream-size={len(text)}'], input=text, check=True, capture_output=True).stdout)
print(to, to.stat().st_size)
