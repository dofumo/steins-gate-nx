#!/usr/bin/env python3
"""Draws the Switch buttons that take the place of the keyboard keys in the game's hints (own drawings, no game art).
Writes nxfiles/resources/sg/*.png and profiles/sg-pc/buttons.lua. With a sheet of the game as argument it also notes a
4 x 2 brightness pattern of every place, so that a patched sheet with another layout is left as it is."""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
R = Path(__file__).resolve().parent.parent
FONT = str(R / 'resources/common/font/NotoSansCJKjp-Bold.otf')
S = 8
WHITE, DARK = (255, 255, 255, 255), (12, 16, 12, 255)


def text(d, box, s, size, fill):
    f = ImageFont.truetype(FONT, size)
    l, t, r, b = d.textbbox((0, 0), s, font=f)
    d.text(((box[0] + box[2] - l - r) / 2, (box[1] + box[3] - t - b) / 2), s, font=f, fill=fill)


def glyph(name, w, h, fg=WHITE, bg=DARK):
    im = Image.new('RGBA', (w * S, h * S), fg[:3] + (0,)); d = ImageDraw.Draw(im); W, H = w * S, h * S
    if name in 'ABXY+-':
        q = min(W, H) - 2 * S; x, y = (W - q) // 2, (H - q) // 2; b = (x, y, x + q, y + q); d.ellipse(b, fill=fg)
        if name in '+-':
            u = q // 9; c = (x + q // 2, y + q // 2); d.rectangle((c[0] - 3 * u, c[1] - u * .7, c[0] + 3 * u, c[1] + u * .7), fill=bg)
            if name == '+': d.rectangle((c[0] - u * .7, c[1] - 3 * u, c[0] + u * .7, c[1] + 3 * u), fill=bg)
        else: text(d, b, name, int(q * .74), bg)
    elif name in ('L', 'R', 'ZL', 'ZR'):
        q = H - 6 * S; ww = min(W - 2 * S, int(q * (1.25 if len(name) == 1 else 1.5))); x, y = (W - ww) // 2, (H - q) // 2; b = (x, y, x + ww, y + q)
        big = int(q * .45); d.rounded_rectangle(b, radius=int(q * .2), fill=fg)
        if name[-1] == 'L': d.pieslice((x, y, x + 2 * big, y + 2 * big), 180, 270, fill=fg); d.rectangle((x, y, x + big // 3, y + big // 3), fill=fg[:3] + (0,))
        else: d.rectangle((x + ww - big // 3, y, x + ww, y + big // 3), fill=fg[:3] + (0,)); d.pieslice((x + ww - 2 * big, y, x + ww, y + 2 * big), 270, 360, fill=fg)
        text(d, b, name, int(q * (.82 if len(name) == 1 else .66)), bg)
    elif name == 'dpad':
        q = min(W, H) - 2 * S; x, y = (W - q) // 2, (H - q) // 2; a = q / 3
        d.rounded_rectangle((x + a, y, x + 2 * a, y + q), radius=int(a * .25), fill=fg); d.rounded_rectangle((x, y + a, x + q, y + 2 * a), radius=int(a * .25), fill=fg)
        m = a * .28
        for cx, cy, dx, dy in ((x + q / 2, y + a / 2, 0, -1), (x + q / 2, y + q - a / 2, 0, 1), (x + a / 2, y + q / 2, -1, 0), (x + q - a / 2, y + q / 2, 1, 0)):
            d.polygon([(cx + dx * m, cy + dy * m), (cx - dx * m * .6 + dy * m, cy - dy * m * .6 + dx * m), (cx - dx * m * .6 - dy * m, cy - dy * m * .6 - dx * m)], fill=bg)
    elif name in ('rstick', 'rpress'):
        q = min(W, H) - 4 * S; x, y = (W - q) // 2, (H - q) // 2; d.ellipse((x, y, x + q, y + q), fill=fg); d.ellipse((x + q * .14, y + q * .14, x + q * .86, y + q * .86), fill=bg); d.ellipse((x + q * .22, y + q * .22, x + q * .78, y + q * .78), fill=fg)
        text(d, (x, y, x + q, y + q), 'R', int(q * .5), bg); m = q * .2; cy = y + q / 2
        if name == 'rstick' and W > q * 1.6:
            for sx, sy in ((-1, -1), (1, 1)): cx = x + q / 2 + sx * q * .82; d.polygon([(cx, cy + sy * m), (cx - m, cy - sy * m * .7), (cx + m, cy - sy * m * .7)], fill=fg)
    return im.resize((w, h), Image.LANCZOS)


K = dict(cl='dpad', en='A', bs='B', dl='Y', ins='X', q='L', e='R', z='ZL', c='ZR', br='rstick')
rows1 = [('cl', 64, 100, 'en', 225, 252, 'bs', 368, 403), ('bs', 66, 100), ('cl', 64, 100, 'en', 228, 254, 'dl', 364, 407, 'z', 637, 664, 'c', 665, 692, 'bs', 810, 845),
         ('cl', 64, 100, 'en', 228, 254, 'bs', 368, 403), ('cl', 64, 100, 'en', 228, 256, 'bs', 442, 477), ('q', 62, 89, 'e', 90, 118, 'bs', 223, 258)]
rows2 = [('cl', 59, 96, 'en', 227, 256, 'ins', 367, 410, 'bs', 586, 621), ('cl', 59, 96, 'en', 227, 256, 'q', 382, 409, 'e', 409, 437, 'bs', 541, 577),
         ('cl', 59, 96, 'en', 227, 256, 'dl', 356, 399, 'ins', 500, 543, 'bs', 765, 800), ('cl', 59, 96, 'br', 228, 283, 'en', 487, 515, 'bs', 636, 670), ('cl', 59, 96, 'bs', 228, 263)]
OX, OY = 0, 1530
hints = Image.new('RGBA', (2480, 258)); rects = []
for ox, rows in ((0, rows1), (1540, rows2)):
    for i, r in enumerate(rows):
        for j in range(0, len(r), 3):
            n, a, b = r[j:j + 3]; x, y, w, h = ox + a - 2, 10 + 42 * i, b - a + 4, 34; hints.paste(glyph(K[n], w, h), (x, y)); rects.append((x + OX, y + OY, w, h))
CX, CY = 0, 1081   # the two strips of CONFIG
chints = Image.new('RGBA', (2400, 46)); crects = []
for ox, r in ((1, ('cl', 40, 76, 'en', 207, 235, 'dl', 369, 412, 'ins', 573, 616, 'bs', 1005, 1040)), (1361, ('cl', 40, 76, 'en', 206, 233, 'q', 356, 382, 'e', 383, 410, 'dl', 529, 572, 'bs', 734, 768))):
    for j in range(0, len(r), 3):
        n, a, b = r[j:j + 3]; x, w = ox + a - 2, b - a + 4; chints.paste(glyph(K[n], w, 34), (x, 9)); crects.append((x, CY + 9, w, 34))
chints.save(R / 'nxfiles/resources/sg/config.png')
# "Press Enter" of the title -> Press (A)
press = Image.new('RGBA', (130, 44)); g = glyph('A', 40, 40, (255, 255, 255, 255), (24, 14, 6, 255)); px = g.load()
for y in range(40):
    t = y / 39; c = (int(255 - 14 * t), int(150 + 78 * t), int(78 + 112 * t))
    for x in range(40):
        r_, g_, b_, a_ = px[x, y]; k = r_ / 255; px[x, y] = tuple(int(c[q] * k + (24, 14, 6)[q] * (1 - k)) for q in range(3)) + (a_,)
press.paste(g, (6, 1)); press.save(R / 'nxfiles/resources/sg/press.png')
# the labels AUTO and SKIP under the text
lab = Image.new('RGBA', (62, 30), (0, 41, 58, 255))
for i, n in enumerate(('Y', 'R')): g = glyph(n, 30, 30, WHITE, (0, 41, 58, 255)); lab.alpha_composite(g, (32 * i, 0))
hints.paste(lab, (2400, 220)); hints.save(R / 'nxfiles/resources/sg/hints.png')   # (over the keys F3 and E of the two labels)
# the controller page of HELP: the empty column of button names
pad = Image.new('RGBA', (220, 630)); L = [None, 'R', 'Y', 'A', 'B', '+', 'ZR', 'ZL', '-', 'L', 'X', 'rpress']
for i, n in enumerate(L):
    if n: im = glyph(n, 60, 40, (232, 244, 255, 255), (8, 18, 48, 255)); pad.paste(im, (80, int(6 + 52.45 * i)))
pad.save(R / 'nxfiles/resources/sg/controller.png')


def check(sheet, r):
    x, y, w, h = r; im = sheet.crop((x, y, x + w, y + h)); b = Image.new('RGBA', im.size, (0, 0, 0, 255)); b.alpha_composite(im); return list(b.convert('L').resize((4, 2), Image.BOX).getdata())


out = ['-- Written by nxtools/mkbuttons.py: places on DATA01 where a keyboard key is drawn, and their brightness pattern', 'root.SgPcButtonRects = {']
sheet = Image.open(sys.argv[1]).convert('RGBA') if len(sys.argv) > 1 else None
for r in rects: out.append('    { X = %d, Y = %d, Width = %d, Height = %d%s },' % (*r, ', Check = { %s }' % ', '.join(map(str, check(sheet, r))) if sheet else ''))
for i, x in enumerate((7, 117)): out.append('    { X = %d, Y = 727, Width = 30, Height = 30, FromX = %d, FromY = 220%s },' % (x, 2400 + 32 * i, ', Check = { %s }' % ', '.join(map(str, check(sheet, (x, 727, 30, 30)))) if sheet else ''))
out.append('};'); out.append('root.SgPcConfigRects = {'); sheet = Image.open(sys.argv[2]).convert('RGBA') if len(sys.argv) > 2 else None
for r in crects: out.append('    { X = %d, Y = %d, Width = %d, Height = %d%s },' % (*r, ', Check = { %s }' % ', '.join(map(str, check(sheet, r))) if sheet else ''))
out.append('};'); (R / 'profiles/sg-pc/buttons.lua').write_text('\n'.join(out) + '\n')
