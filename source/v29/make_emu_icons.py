#!/usr/bin/env python3
"""NUPlay's icons for its emulators' systems: drawn here (shapes of a disc, a cartridge or a handheld and the system's short
name in DejaVu Sans Bold; no console maker's logo or artwork). Writes <name>.png (128 px, for NUPlay's tiles) and <name>.jpg
(256 px, the emulator program's own icon) in the folder given.
  python3 make_emu_icons.py <folder>
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'
S = 512  # drawn at 512, then reduced (smooth edges)

SYSTEMS = {
    # name: label, the tile's two colors (top, bottom), the shape, the shape's color, its accent
    'psx': ('PS1', (150, 154, 166), (70, 74, 90), 'pad', (214, 216, 222), (110, 116, 132)),
    'ps2': ('PS2', (34, 52, 120), (6, 10, 30), 'pad', (34, 36, 44), (100, 150, 255)),
    'psp': ('PSP', (60, 62, 72), (12, 12, 16), 'pill', (26, 26, 30), (150, 170, 210)),
    'gb':  ('GB', (70, 140, 110), (24, 66, 52), 'handheld', (236, 240, 236), (150, 190, 120)),
    'gbc': ('GBC', (196, 110, 40), (110, 44, 20), 'handheld', (236, 240, 236), (255, 210, 120)),
    'gba': ('GBA', (40, 130, 190), (16, 52, 100), 'wide', (236, 240, 236), (170, 225, 255)),
    'nes': ('NES', (196, 52, 52), (96, 20, 24), 'cart', (200, 200, 196), (60, 60, 64)),
    'md':  ('MD', (64, 64, 72), (18, 18, 22), 'cart_md', (32, 32, 36), (220, 40, 40)),
    'snes': ('SNES', (150, 140, 200), (70, 60, 120), 'cart', (214, 214, 220), (120, 100, 200)),
    'saturn': ('SAT', (176, 180, 196), (72, 76, 98), 'pad6', (40, 42, 52), (170, 180, 205)),
    'dc':  ('DC', (240, 140, 40), (150, 56, 10), 'disc', (236, 236, 236), (255, 160, 50)),
}


def tile(top, bottom):
    img = Image.new('RGBA', (S, S))
    d = ImageDraw.Draw(img)
    for y in range(S):
        t = y / (S - 1)
        d.line([(0, y), (S, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,))
    mask = Image.new('L', (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, S - 1, S - 1], radius=110, fill=255)
    img.putalpha(mask)
    # a soft light at the top, as NUPlay's glass panels
    glow = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    ImageDraw.Draw(glow).ellipse([-120, -330, S + 120, 190], fill=(255, 255, 255, 46))
    return Image.alpha_composite(img, Image.composite(glow, Image.new('RGBA', (S, S), (0, 0, 0, 0)), mask))


def shape(d, kind, body, accent):
    cx = S // 2
    if kind == 'disc':
        d.ellipse([cx - 150, 60, cx + 150, 360], fill=body)
        d.ellipse([cx - 150, 60, cx + 150, 360], outline=accent, width=10)
        d.arc([cx - 110, 100, cx + 110, 320], 200, 250, fill=(255, 255, 255, 150), width=14)
        d.ellipse([cx - 40, 170, cx + 40, 250], fill=(0, 0, 0, 0))
        d.ellipse([cx - 40, 170, cx + 40, 250], outline=accent, width=8)
    elif kind in ('handheld', 'wide'):
        if kind == 'handheld':
            d.rounded_rectangle([cx - 105, 50, cx + 105, 370], radius=26, fill=body)
            d.rounded_rectangle([cx - 80, 78, cx + 80, 200], radius=10, fill=(40, 44, 40))
            d.rectangle([cx - 66, 92, cx + 66, 186], fill=accent)
            px, py = cx - 55, 290
            d.rectangle([px - 34, py - 11, px + 34, py + 11], fill=(40, 40, 44))
            d.rectangle([px - 11, py - 34, px + 11, py + 34], fill=(40, 40, 44))
            d.ellipse([cx + 14, 276, cx + 44, 306], fill=(90, 96, 110))
            d.ellipse([cx + 54, 276, cx + 84, 306], fill=(90, 96, 110))
        else:
            d.rounded_rectangle([cx - 190, 110, cx + 190, 330], radius=90, fill=body)
            d.rounded_rectangle([cx - 90, 140, cx + 90, 290], radius=10, fill=(30, 30, 40))
            d.rectangle([cx - 76, 154, cx + 76, 276], fill=accent)
            px, py = cx - 140, 220
            d.rectangle([px - 26, py - 9, px + 26, py + 9], fill=(40, 40, 50))
            d.rectangle([px - 9, py - 26, px + 9, py + 26], fill=(40, 40, 50))
            d.ellipse([cx + 112, 206, cx + 138, 232], fill=(90, 96, 110))
            d.ellipse([cx + 146, 206, cx + 172, 232], fill=(90, 96, 110))
    elif kind == 'pad':
        # a game controller of no make: two grips, a cross, four plain buttons, two sticks
        d.rounded_rectangle([cx - 170, 120, cx + 170, 260], radius=60, fill=body)
        d.ellipse([cx - 200, 150, cx - 70, 370], fill=body)
        d.ellipse([cx + 70, 150, cx + 200, 370], fill=body)
        dark = (40, 42, 50, 255) if sum(body[:3]) > 300 else (120, 126, 140, 255)
        px, py = cx - 115, 195
        d.rounded_rectangle([px - 40, py - 13, px + 40, py + 13], radius=5, fill=dark)
        d.rounded_rectangle([px - 13, py - 40, px + 13, py + 40], radius=5, fill=dark)
        bx, by = cx + 115, 195
        for ox, oy in ((0, -32), (32, 0), (0, 32), (-32, 0)):
            d.ellipse([bx + ox - 15, by + oy - 15, bx + ox + 15, by + oy + 15], fill=accent)
        for sx in (cx - 55, cx + 55):
            d.ellipse([sx - 34, 236, sx + 34, 304], fill=dark)
            d.ellipse([sx - 22, 248, sx + 22, 292], fill=body)
        d.rounded_rectangle([cx - 30, 160, cx - 8, 172], radius=5, fill=dark)
        d.rounded_rectangle([cx + 8, 160, cx + 30, 172], radius=5, fill=dark)
    elif kind == 'pad6':
        # a fighting game's pad of no make: a round-ended body, a cross, six plain buttons in two rows, no sticks
        d.rounded_rectangle([cx - 200, 120, cx + 200, 330], radius=105, fill=body)
        d.rounded_rectangle([cx - 200, 120, cx + 200, 330], radius=105, outline=accent, width=6)
        px, py = cx - 112, 225
        d.ellipse([px - 58, py - 58, px + 58, py + 58], fill=(70, 72, 84, 255))
        d.rounded_rectangle([px - 42, py - 14, px + 42, py + 14], radius=5, fill=(22, 22, 28, 255))
        d.rounded_rectangle([px - 14, py - 42, px + 14, py + 42], radius=5, fill=(22, 22, 28, 255))
        for row, y in enumerate((196, 254)):
            for i in range(3):
                bx = cx + 52 + i * 46 + (0 if row else 14)
                d.ellipse([bx - 18, y - 18, bx + 18, y + 18], fill=accent)
        d.rounded_rectangle([cx - 22, 290, cx + 22, 304], radius=6, fill=(22, 22, 28, 255))
    elif kind == 'pill':
        # a long handheld of no make: a wide screen between a cross and four plain buttons
        d.rounded_rectangle([cx - 215, 130, cx + 215, 320], radius=95, fill=body)
        d.rounded_rectangle([cx - 215, 130, cx + 215, 320], radius=95, outline=accent, width=6)
        d.rounded_rectangle([cx - 118, 150, cx + 118, 300], radius=8, fill=(10, 10, 12))
        d.rectangle([cx - 106, 162, cx + 106, 288], fill=(70, 110, 190))
        d.rectangle([cx - 106, 162, cx + 106, 200], fill=(110, 150, 220))
        px, py = cx - 165, 225
        d.rectangle([px - 26, py - 9, px + 26, py + 9], fill=(150, 154, 166))
        d.rectangle([px - 9, py - 26, px + 9, py + 26], fill=(150, 154, 166))
        bx, by = cx + 165, 225
        for ox, oy in ((0, -22), (22, 0), (0, 22), (-22, 0)):
            d.ellipse([bx + ox - 10, by + oy - 10, bx + ox + 10, by + oy + 10], fill=(150, 154, 166))
    else:
        top = 70 if kind == 'cart' else 90
        if kind == 'cart':
            d.rounded_rectangle([cx - 140, top, cx + 140, 360], radius=14, fill=body)
            d.rectangle([cx - 110, top + 40, cx + 110, top + 170], fill=accent)
            for i in range(6):
                d.rectangle([cx - 120 + i * 44, 300, cx - 96 + i * 44, 350], fill=(150, 150, 146))
        else:
            d.polygon([(cx - 150, top + 40), (cx - 110, top), (cx + 110, top), (cx + 150, top + 40), (cx + 150, 360),
                       (cx - 150, 360)], fill=body)
            d.rectangle([cx - 120, top + 50, cx + 120, top + 190], fill=(60, 60, 66))
            d.rectangle([cx - 120, top + 200, cx + 120, top + 214], fill=accent)


def make(name, out):
    label, top, bottom, kind, body, accent = SYSTEMS[name]
    img = tile(top, bottom)
    layer = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    shape(d, kind, body + (255,), accent + (255,))
    shadow = layer.split()[3].filter(ImageFilter.GaussianBlur(10))
    img = Image.alpha_composite(img, Image.merge('RGBA', [Image.new('L', (S, S), 0)] * 3 + [shadow.point(lambda a: a // 3)]))
    img = Image.alpha_composite(img, layer)
    d = ImageDraw.Draw(img)
    font = ImageFont.truetype(FONT, 104 if len(label) <= 2 else 92 if len(label) == 3 else 78)
    w = d.textlength(label, font=font)
    d.text(((S - w) / 2 + 3, 382 + 4), label, font=font, fill=(0, 0, 0, 90))
    d.text(((S - w) / 2, 382), label, font=font, fill=(255, 255, 255, 255))
    img.resize((128, 128), Image.LANCZOS).save(out / f'{name}.png', optimize=True)
    flat = Image.new('RGB', (S, S), (16, 24, 44))
    flat.paste(img, mask=img.split()[3])
    flat.resize((256, 256), Image.LANCZOS).save(out / f'{name}.jpg', quality=90)


def main():
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name in SYSTEMS:
        make(name, out)
    print('icons:', ', '.join(SYSTEMS))


if __name__ == '__main__':
    main()
