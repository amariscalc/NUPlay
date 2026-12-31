#!/usr/bin/env python3
"""Writes source/v29/font_ja.h: the Japanese letters of NUPlay's own screens, those its texts have (lang_ja.h, lang_pick.h) and all kana.

  python3 scripts/make_ja_font.py NOTO_SANS_JP

NOTO_SANS_JP is the folder of npm's @expo-google-fonts/noto-sans-jp (SIL Open Font License, docs/licensing/fonts/). Run it again
after a change to those texts: tests/test_lang.py says when it is needed. The sizes are make_ui_font.py's. Needs Pillow and numpy."""
import re, sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).resolve().parent.parent
SCALE = 1.5
# make_ui_font.py's fonts, in its order: size, and which of Noto's weights goes with it
FONTS = [('text', 18, '500Medium'), ('body', 20, '500Medium'), ('title', 40, '700Bold'), ('bold', 20, '700Bold'),
         ('head', 28, '700Bold'), ('small', 16, '500Medium'), ('smallbold', 16, '700Bold')]


def wanted():
    said = ''.join((root / 'source/v29' / n).read_text(encoding='utf-8') for n in ('lang_ja.h', 'lang_pick.h'))
    codes = {ord(c) for c in said if ord(c) >= 0x2E80 and not 0xFF01 <= ord(c) <= 0xFF5E}  # (full-width ASCII is drawn as ASCII)
    codes |= set(range(0x3041, 0x3097)) | set(range(0x30A1, 0x30FD)) | {0x3001, 0x3002, 0x3005, 0x300C, 0x300D, 0x300E, 0x300F, 0x3010, 0x3011, 0x301C}
    return sorted(codes - {0x3000})


def rle(data):
    a = np.frombuffer(data, np.uint8)
    cut = np.concatenate(([0], np.nonzero(np.diff(a))[0] + 1, [len(a)]))
    out = []
    for i, j in zip(cut, cut[1:]):
        n = int(j - i)
        while n: out += [min(n, 255), int(a[i])]; n -= min(n, 255)
    return out


def array(name, values, kind='unsigned char'):
    lines = [','.join(map(str, values[i:i + 60])) for i in range(0, len(values), 60)]
    return f'static const {kind} {name}[]={{\n' + ',\n'.join(lines) + '\n};\n'


def main():
    noto, codes = Path(sys.argv[1]), wanted()
    out = ['/* Written by scripts/make_ja_font.py. Letters: Noto Sans JP (SIL OFL 1.1). Runs of (count, coverage). */',
           f'#define JA_COUNT {len(codes)}', array('ja_codes', codes, 'uint32_t')]
    info = []
    for name, size, weight in FONTS:
        px = round(size * SCALE)
        font = ImageFont.truetype(str(noto / weight / f'NotoSansJP_{weight}.ttf'), round(px * .94))
        base, h, w, left = round(px * .98), round(px * 1.26), px + 2, 2
        cells, adv = np.zeros((len(codes), h, w), np.uint8), []
        for k, c in enumerate(codes):
            if font.getmask(chr(c)).getbbox() is None: sys.exit(f'Noto Sans JP has no U+{c:04X}')
            im = Image.new('L', (w, h)); ImageDraw.Draw(im).text((left, base), chr(c), fill=255, font=font, anchor='ls')
            cells[k] = np.round(np.array(im) / 17).astype(np.uint8) * 17
            adv.append(round(font.getlength(chr(c))))
        out += [array(f'ja_{name}_rle', rle(cells.tobytes())), array(f'ja_{name}_adv', adv)]
        info.append(f' {{ja_{name}_rle,sizeof(ja_{name}_rle),ja_{name}_adv,{w},{h},{left},0}}')
    out.append('static const UiFont ja_font[FONTS]={\n' + ',\n'.join(info) + '\n};\n')
    (root / 'source/v29/font_ja.h').write_text('\n'.join(out))
    print(len(codes), 'characters')


if __name__ == '__main__': main()
