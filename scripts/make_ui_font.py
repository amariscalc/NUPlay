#!/usr/bin/env python3
"""Writes source/v29/font_ui.h: the letters, the icons and the AURORA wordmark of NUPlay's own screens.

  python3 scripts/make_ui_font.py FIGTREE_FILES JULIUS_WOFF2 DEJAVU_TTF [NOTO_JP_TTF [NOTO_JP_BOLD_TTF]]

FIGTREE_FILES is the files/ folder of npm's @fontsource-variable/figtree, JULIUS_WOFF2 the latin file of @fontsource/julius-sans-one
(both under the SIL Open Font License, docs/licensing/fonts/), and DejaVu Sans draws the few characters Figtree lacks.
NOTO_JP_TTF / NOTO_JP_BOLD_TTF (optional, Noto Sans CJK JP, SIL Open Font License: docs/licensing/fonts/NotoSansCJK-OFL.txt)
draw the Japanese characters: every character at or above U+3000 used in source/v29/lang.h and in the Settings
language names of source/v29/inspector_hybrid.c is added to the UI glyph table. Without them those characters
cannot be drawn, so pass them when building a font_ui.h that includes the Japanese table of lang.h.
source/v29/font.h stays as it is: the emulators use it. Needs Pillow, numpy, fontTools and brotli."""
import re, sys, tempfile
from pathlib import Path
import numpy as np
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent.parent
figtree, julius, dejavu = map(Path, sys.argv[1:4])
SCALE = 1.5  # the screens are laid out in 1280 x 720 and drawn in 1920 x 1080
# name, size, weight, extra space between letters
FONTS = [('text', 18, 500, 0), ('body', 20, 500, 0), ('title', 40, 650, -.6), ('bold', 20, 650, 0),
         ('head', 28, 700, -.4), ('small', 16, 500, 0), ('smallbold', 16, 650, 0)]

old = (root / 'source/v29/font.h').read_text()
compose = old[old.index('static const uint32_t glyph_compose[]'):old.index('static const unsigned char glyph18_rle[]')]
codes = [int(n) for n in re.findall(r'\d+', old[old.index('static const uint32_t glyph_codes[]'):old.index('static const uint32_t glyph_compose[]')])]
# Japanese (and the CJK punctuation that comes with it): every character at or above U+3000 that the UI texts use.
# glyph_codes must stay sorted for the binary search in glyph_index(), and U+FFFD stays last: it is the fallback.
ja_text = (root / 'source/v29/lang.h').read_text(encoding='utf-8') + (root / 'source/v29/inspector_hybrid.c').read_text(encoding='utf-8')
codes = sorted(set(codes) | {ord(ch) for ch in ja_text if ord(ch) >= 0x3000 and ord(ch) != 0xFFFD} | {0xFFFD})
def codes_array(codes):
    lines = [','.join(map(str, codes[i:i + 24])) for i in range(0, len(codes), 24)]
    return 'static const uint32_t glyph_codes[]={\n' + ',\n'.join(lines) + ',\n};\n'
tables = codes_array(codes) + '\n' + compose
tmp = Path(tempfile.mkdtemp())


def ttf(source, name, weight=None):
    f = TTFont(source)
    if weight: f = instancer.instantiateVariableFont(f, {'wght': weight})
    f.flavor = None
    f.save(tmp / name)
    return tmp / name, set(f.getBestCmap())


def rle(data):
    out, i, data = [], 0, bytes(data)
    while i < len(data):
        n = 1
        while n < 255 and i + n < len(data) and data[i + n] == data[i]: n += 1
        out += [n, data[i]]
        i += n
    return out


def array(name, values, kind='unsigned char'):
    lines = [','.join(map(str, values[i:i + 60])) for i in range(0, len(values), 60)]
    return f'static const {kind} {name}[]={{\n' + ',\n'.join(lines) + '\n};\n'


out = ['/* Written by scripts/make_ui_font.py. Letters: Figtree (SIL OFL 1.1), DejaVu Sans where it has none,',
       ' * and Noto Sans CJK JP (SIL OFL 1.1) for the Japanese characters. AURORA: Julius Sans One (SIL OFL 1.1).',
       ' * Runs of (count, coverage). */',
       f'#define GLYPH_COUNT {len(codes)}', tables]
info = []
for name, size, weight, space in FONTS:
    px = round(size * SCALE)
    faces = []
    for part in ('latin', 'latin-ext'):
        p, have = ttf(figtree / f'figtree-{part}-wght-normal.woff2', f'{name}-{part}.ttf', weight)
        faces.append((ImageFont.truetype(str(p), px), have))
    if len(sys.argv) > 4:  # Japanese: Noto Sans CJK JP, the bold face for the heavy styles when given
        jp = Path(sys.argv[5]) if weight and weight >= 650 and len(sys.argv) > 5 else Path(sys.argv[4])
        faces.append((ImageFont.truetype(str(jp), px), set(TTFont(str(jp)).getBestCmap())))
    faces.append((ImageFont.truetype(str(dejavu), round(px * .92)), None))
    base, h = round(px * .98), round(px * 1.26)
    glyphs, adv = [], []
    for c in codes:
        font = next(f for f, have in faces if have is None or c in have)
        a = max(0, round(font.getlength(chr(c)) + space * SCALE))
        im = Image.new('L', (px * 3, h))
        ImageDraw.Draw(im).text((px, base), chr(c), fill=255, font=font, anchor='ls')
        glyphs.append(np.array(im)); adv.append(a)
    # one cell for all: a letter may begin a little before its place, so each is kept with that margin
    left = 2
    w = min(max(int(np.nonzero(g.max(0) > 8)[0].max()) + 1 - px if g.max() > 8 else 1 for g in glyphs) + left, round(px * 1.35))
    cells = np.stack([g[:, px - left:px - left + w] for g in glyphs])
    cells = np.round(cells / 17).astype(np.uint8) * 17
    box = np.nonzero(glyphs[codes.index(72)].max(1) > 128)[0]
    out += [array(f'ui_{name}_rle', rle(cells.tobytes())), array(f'ui_{name}_adv', adv)]
    info.append(f' {{ui_{name}_rle,sizeof(ui_{name}_rle),ui_{name}_adv,{w},{h},{left},{(int(box[0]) + int(box[-1]) + 1) / 2:.1f}f}}')
    print(name, px, 'cell', w, h)
out.append('/* cell, how far before its place a letter begins, and the middle of the capitals (all in screen pixels) */\n'
           'typedef struct {const unsigned char *rle;size_t len;const unsigned char *adv;int w,h,left;float middle;} UiFont;\n'
           'enum {' + ','.join('F_' + f[0].upper() for f in FONTS) + ',FONTS};\n'
           'static const UiFont ui_font[FONTS]={\n' + ',\n'.join(info) + '\n};\n')


# ---- the line icons, on a 24 x 24 grid ----
def arc(cx, cy, r, a, b, n=16): return [(cx + r * np.cos(np.radians(t)), cy + r * np.sin(np.radians(t))) for t in np.linspace(a, b, n)]
def rrect(x, y, w, h, r):
    p = arc(x + w - r, y + r, r, -90, 0) + arc(x + w - r, y + h - r, r, 0, 90) + arc(x + r, y + h - r, r, 90, 180) + arc(x + r, y + r, r, 180, 270)
    return p + p[:1]
def mirror(p): return [(24 - x, y) for x, y in p]
side2 = [(6, 4)] + arc(4.5, 6, 2, 270, 180) + arc(4.5, 18, 2, 180, 90) + [(6, 20)]
side1 = [(10, 3)] + arc(7, 7, 4, 270, 180) + arc(7, 17, 4, 180, 90) + [(10, 21), (10, 3)]
def star(r, R): return [(12 + (R if i % 2 == 0 else r) * np.sin(np.pi * i / 5), 12.4 - (R if i % 2 == 0 else r) * np.cos(np.pi * i / 5)) for i in range(11)]
ICONS = [
    ('HOME', [[(3.5, 11.5), (12, 4), (20.5, 11.5)], [(6, 9.5), (6, 20), (18, 20), (18, 9.5)]]),
    ('SW2', [rrect(6, 4, 12, 16, 1.5), side2, mirror(side2)]),
    ('SW1', [side1, mirror(side1)]),
    ('EMU', [rrect(2, 7, 20, 11, 5.5), [(7, 10.5), (7, 14.5)], [(5, 12.5), (9, 12.5)], [(16, 12.5), (16.01, 12.5)], [(18.5, 11), (18.51, 11)]]),
    ('MOVE', [[(7, 20), (7, 5)], [(3, 9), (7, 5), (11, 9)], [(17, 4), (17, 19)], [(13, 15), (17, 19), (21, 15)]]),
    ('SET', [[(4, 7), (13, 7)], [(17, 7), (20, 7)], [(4, 17), (7, 17)], [(11, 17), (20, 17)], arc(15, 7, 2, 0, 360, 33), arc(9, 17, 2, 0, 360, 33)]),
    ('PLAY', [[(7, 4.5), (19, 12), (7, 19.5), (7, 4.5)]]),
    ('STAR', [star(4, 9)]),
    ('STARRED', [star(q / 8 * 2.5, q / 8 * 5.6) for q in range(1, 9)]),  # (small, and filled by one star inside another)
    ('BIN', [[(4, 7), (20, 7)], [(9, 7), (9, 4), (15, 4), (15, 7)], [(6, 7), (7, 20.5), (17, 20.5), (18, 7)], [(10, 11), (10, 16.5)], [(14, 11), (14, 16.5)]]),
    ('MEDIA', [rrect(3, 4.5, 18, 12.5, 2), [(10, 8), (14.6, 10.75), (10, 13.5), (10, 8)], [(8, 20.5), (16, 20.5)]]),
    ('FOLDER', [[(3, 18.5), (3, 5.5), (9, 5.5), (11.2, 8), (21, 8), (21, 18.5), (3, 18.5)]]),
    ('FILE', [[(6, 3.5), (14, 3.5), (18, 7.5), (18, 20.5), (6, 20.5), (6, 3.5)], [(14, 3.5), (14, 7.5), (18, 7.5)]]),
    ('COPY', [rrect(8, 8, 12, 12.5, 2), [(5, 16), (4, 15), (4, 5), (5, 3.8), (15, 3.8), (16, 5)]]),
    ('CUT', [arc(6, 6.5, 2.7, 0, 360, 33), arc(6, 17.5, 2.7, 0, 360, 33), [(8.2, 8.2), (20, 18.5)], [(8.2, 15.8), (20, 5.5)]]),
    ('PASTE', [[(9, 5), (5.5, 5), (5.5, 20.5), (18.5, 20.5), (18.5, 5), (15, 5)], rrect(9, 3, 6, 4, 1), [(9, 12), (15, 12)], [(9, 16), (15, 16)]]),
    ('COVER', [[(12, 3.5), (12, 14.5)], [(7.5, 10), (12, 14.5), (16.5, 10)], [(4, 16), (4, 20.5), (20, 20.5), (20, 16)]]),
]
def draw_icon(lines, side, stroke):
    y, x = np.mgrid[0:side, 0:side]
    x, y, d = (x + .5) * 24 / side, (y + .5) * 24 / side, np.full((side, side), 99.)
    for line in lines:
        for (ax, ay), (bx, by) in zip(line, line[1:]):
            dx, dy = bx - ax, by - ay
            u = np.clip(((x - ax) * dx + (y - ay) * dy) / max(dx * dx + dy * dy, 1e-9), 0, 1)
            d = np.minimum(d, np.hypot(x - ax - u * dx, y - ay - u * dy))
    return np.round(np.clip((stroke / 2 - d) * side / 24 + .5, 0, 1) * 15).astype(np.uint8) * 17
for size, side, stroke in (('', 36, 1.8), ('_big', 96, 1.3)):
    out.append(f'#define ICON{size.upper()} {side}\n' + array('ui_icons' + size + '_rle', rle(b''.join(draw_icon(l, side, stroke).tobytes() for _, l in ICONS))))
out.append('enum {' + ','.join('I_' + n for n, _ in ICONS) + ',ICONS};\n')

# ---- AURORA ----
p, _ = ttf(julius, 'julius.ttf')
k = 8
f = ImageFont.truetype(str(p), 18.5 * SCALE * k)
im = Image.new('L', (300 * k, 48 * k)); d = ImageDraw.Draw(im); x = 4. * k
for ch in 'AURORA':
    d.text((x, 34 * k), ch, fill=255, font=f, anchor='ls', stroke_width=round(.3 * SCALE * k / 2 + 1))
    x += f.getlength(ch) + 10.6 * SCALE * k
im = im.resize((300, 48), Image.BOX); im = im.crop(im.getbbox())
out.append(f'#define WORDMARK_W {im.width}\n#define WORDMARK_H {im.height}\n' + array('ui_wordmark_rle', rle((np.round(np.array(im) / 17).astype(np.uint8) * 17).tobytes())))
print('wordmark', im.size)
(root / 'source/v29/font_ui.h').write_text('\n'.join(out))
