#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The styles of the place drawn on a game's HOME icon (the microSD card, a USB drive or a PC, in its corner): each drawn here
as a picture of 66 x 66 pixels with its see-through parts, for each place, and written as PNG files in a C header, the same
for nx2-flow (menu/source/home_marks.h: the example in Settings) and for nx2-home (nx2-home/seedswap/source/marks.h: the
icon itself). Needs Pillow. Run from the repository's root:

    python3 menu/tools/make_marks.py
"""
import io
import os
import sys
from PIL import Image, ImageChops, ImageDraw, ImageFilter

N, B, M = 256, 66, 10
SS = 4  # (drawn 4 times larger, then made smaller: smooth edges)


def rr(d, box, r, fill):
    d.rounded_rectangle([round(v) for v in box], round(r), fill=fill)


# The symbol of a place, white on black, in a square of `size`, from its drawing in 100 units (inset: the units it fills)
def glyph(place, size, inset=(0, 0, 100, 100)):
    k = size / (inset[2] - inset[0])
    ox, oy = inset[0], inset[1]
    T = lambda x, y: ((x - ox) * k, (y - oy) * k)
    box = lambda x0, y0, x1, y1: (*T(x0, y0), *T(x1, y1))
    m = Image.new('L', (size, size), 0)
    d = ImageDraw.Draw(m)
    if place == 0:  # a microSD card, its step and its contacts
        d.polygon([T(*p) for p in [(30, 18), (60, 18), (60, 36), (70, 46), (70, 82), (30, 82)]], fill=255)
        for j in range(4):
            rr(d, box(35 + j * 6.5, 23, 39 + j * 6.5, 36), k, 0)
    elif place == 1:  # a USB stick: its body, its plug and the plug's two windows
        rr(d, box(30, 40, 70, 84), 9 * k, 255)
        rr(d, box(36, 14, 64, 42), 3 * k, 255)
        rr(d, box(41, 19, 59, 40), k, 0)
        rr(d, box(44, 24, 49, 30), k, 255)
        rr(d, box(52, 24, 57, 30), k, 255)
    else:  # a PC: its screen and its stand
        rr(d, box(16, 22, 84, 68), 7 * k, 255)
        rr(d, box(23, 29, 77, 61), 3 * k, 0)
        d.rectangle(box(45, 67, 55, 78), fill=255)
        rr(d, box(32, 76, 68, 83), 3 * k, 255)
    return m


SPRITES = [
    ["..#######.....",
     "..#.#.#.##....",
     "..#.#.#.###...",
     "..#.#.#.####..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     ".............."],
    ["....######....",
     "....#.##.#....",
     "....#.##.#....",
     "....######....",
     "...########...",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "..##########..",
     "...########...",
     ".............."],
    ["..............",
     "##############",
     "#............#",
     "#............#",
     "#............#",
     "#............#",
     "#............#",
     "#............#",
     "##############",
     ".....####.....",
     ".....####.....",
     "...########...",
     "..............",
     ".............."],
]


def pixel_glyph(place, cells, inset=None):  # (drawn by hand, a pixel at a time: 14 x 14 in the middle of the square)
    m = Image.new('L', (cells, cells), 0)
    o = (cells - 14) // 2
    for y, row in enumerate(SPRITES[place]):
        for x, ch in enumerate(row):
            if ch == '#':
                m.putpixel((o + x, o + y), 255)
    return m


def outline(mask, width):
    return ImageChops.subtract(mask, mask.filter(ImageFilter.MinFilter(width * 2 + 1)))


def solid(size, rgba):
    return Image.new('RGBA', (size, size), rgba)


def put(dst, src, mask, at=(0, 0)):
    dst.paste(src, at, mask)


PLACES = ['microSD', 'USB', 'PC']

# ---- the looks --------------------------------------------------------------------------------------------------------------


def look_now(place):  # 0.9.1-home.5's: a rounded square of the place's colour at 62%, edged in white
    col = [(40, 150, 90), (36, 108, 226), (124, 78, 206)][place]
    s = B * SS
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    rr(d, (0, 0, s - 1, s - 1), 26 / 100 * s, (255, 255, 255, 255))
    rr(d, (6 / 100 * s, 6 / 100 * s, 94 / 100 * s, 94 / 100 * s), 21 / 100 * s, col + (158,))
    put(im, solid(s, (255, 255, 255, 255)), glyph(place, s))
    return im.resize((B, B), Image.LANCZOS)


def look_pixel(place):  # 8 bits: a square of 22 big pixels, black edge, bright console colours, a lit edge and a shade
    c = 22
    col = [(0, 168, 0), (0, 88, 248), (216, 40, 0)][place]
    lit = tuple(min(255, v + 90) for v in col)
    dark = tuple(v // 2 for v in col)
    im = Image.new('RGBA', (c, c), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((1, 0, c - 2, c - 1), fill=(0, 0, 0, 255))
    d.rectangle((0, 1, c - 1, c - 2), fill=(0, 0, 0, 255))
    d.rectangle((1, 1, c - 2, c - 2), fill=col + (255,))
    d.line((2, 1, c - 3, 1), fill=lit + (255,))
    d.line((1, 2, 1, c - 3), fill=lit + (255,))
    d.line((2, c - 2, c - 3, c - 2), fill=dark + (255,))
    d.line((c - 2, 2, c - 2, c - 3), fill=dark + (255,))
    g = pixel_glyph(place, c, (0, 0, 100, 100))
    sh = Image.new('L', (c, c), 0)
    sh.paste(g, (1, 1))
    put(im, solid(c, (0, 0, 0, 200)), ImageChops.subtract(sh, g))
    put(im, solid(c, (255, 255, 255, 255)), g)
    return im.resize((B, B), Image.NEAREST)


def look_lcd(place):  # the green screen of an old handheld: four greens, a dark frame, the symbol in the darkest
    c = 22
    g0, g1, g2, g3 = (15, 56, 15), (48, 98, 48), (139, 172, 15), (155, 188, 15)
    im = Image.new('RGBA', (c, c), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rectangle((1, 0, c - 2, c - 1), fill=g0 + (255,))
    d.rectangle((0, 1, c - 1, c - 2), fill=g0 + (255,))
    d.rectangle((2, 2, c - 3, c - 3), fill=g3 + (255,))
    d.line((2, 2, c - 3, 2), fill=g2 + (255,))
    d.line((2, 2, 2, c - 3), fill=g2 + (255,))
    g = pixel_glyph(place, c, (2, 2, 98, 98))
    sh = Image.new('L', (c, c), 0)
    sh.paste(g, (1, 1))
    put(im, solid(c, g2 + (255,)), ImageChops.subtract(sh, g))
    put(im, solid(c, g0 + (255,)), g)
    return im.resize((B, B), Image.NEAREST)


def look_neon(place):  # neon: a dark glass circle, the symbol's outline lit, with its glow
    col = [(57, 255, 20), (0, 229, 255), (255, 43, 214)][place]
    s = B * SS
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((0, 0, s - 1, s - 1), fill=(8, 6, 20, 170))
    ring = Image.new('L', (s, s), 0)
    ImageDraw.Draw(ring).ellipse((5 * SS, 5 * SS, s - 5 * SS, s - 5 * SS), outline=255, width=2 * SS)
    line = outline(glyph(place, s, (6, 6, 94, 94)), int(1.6 * SS))
    lit = ImageChops.lighter(ring, line)
    glow = lit.filter(ImageFilter.GaussianBlur(4 * SS)).point(lambda v: min(255, v * 3))
    put(im, solid(s, col + (255,)), glow)
    put(im, solid(s, tuple(min(255, v + 120) for v in col) + (255,)), lit)
    return im.resize((B, B), Image.LANCZOS)


def look_dual(place):  # two colours of the hybrid console's controllers, side by side, a white symbol with its shade
    s = B * SS
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    left = Image.new('L', (s, s), 0)
    rr(ImageDraw.Draw(left), (0, 0, s - 1, s - 1), 0.3 * s, 255)
    half = Image.new('L', (s, s), 0)
    ImageDraw.Draw(half).rectangle((0, 0, s // 2 - SS, s), fill=255)
    put(im, solid(s, (0, 195, 227, 235)), ImageChops.multiply(left, half))
    half2 = Image.new('L', (s, s), 0)
    ImageDraw.Draw(half2).rectangle((s // 2 + SS, 0, s, s), fill=255)
    put(im, solid(s, (255, 69, 84, 235)), ImageChops.multiply(left, half2))
    g = glyph(place, s, (10, 10, 90, 90))
    sh = g.filter(ImageFilter.GaussianBlur(2 * SS))
    put(im, solid(s, (0, 0, 0, 120)), sh)
    put(im, solid(s, (255, 255, 255, 255)), g)
    return im.resize((B, B), Image.LANCZOS)


def look_cart(place):  # a cartridge: grey, its ridges at the top, a label of the place's colour with the symbol
    col = [(46, 160, 90), (40, 110, 230), (200, 60, 60)][place]
    s = B * SS
    u = s / 100
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    body = [(14, 4), (86, 4), (86, 88), (80, 96), (20, 96), (14, 88)]
    d.polygon([(x * u, y * u) for x, y in body], fill=(40, 40, 44, 255))
    inner = [(18, 8), (82, 8), (82, 86), (77, 92), (23, 92), (18, 86)]
    d.polygon([(x * u, y * u) for x, y in inner], fill=(150, 150, 156, 255))
    for j in range(4):
        d.rectangle((24 * u, (12 + j * 4) * u, 76 * u, (13.6 + j * 4) * u), fill=(110, 110, 116, 255))
    rr(d, (22 * u, 30 * u, 78 * u, 88 * u), 4 * u, col + (255,))
    g = glyph(place, int(56 * u), (10, 10, 90, 90))
    put(im, solid(g.size[0], (255, 255, 255, 255)), g, (int(22 * u), int(31 * u)))
    return im.resize((B, B), Image.LANCZOS)


def look_holo(place):  # a hexagon of light: a see-through cyan to violet, a bright edge, the symbol in thin lines
    s = B * SS
    u = s / 100
    hexagon = [(50, 1), (93, 25), (93, 75), (50, 99), (7, 75), (7, 25)]
    mask = Image.new('L', (s, s), 0)
    ImageDraw.Draw(mask).polygon([(x * u, y * u) for x, y in hexagon], fill=255)
    grad = Image.new('RGBA', (s, s))
    for y in range(s):
        t = y / s
        c = (int(0 + 150 * t), int(220 - 140 * t), 255)
        ImageDraw.Draw(grad).line((0, y, s, y), fill=c + (150,))
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    put(im, grad, mask)
    edge = outline(mask, int(1.6 * SS))
    put(im, solid(s, (220, 250, 255, 255)), edge)
    line = outline(glyph(place, s, (8, 8, 92, 92)), int(1.8 * SS))
    put(im, solid(s, (0, 0, 0, 90)), line.filter(ImageFilter.GaussianBlur(SS)))
    put(im, solid(s, (255, 255, 255, 255)), line)
    return im.resize((B, B), Image.LANCZOS)


def look_min(place):  # only the symbol, white, with a soft shade under it: all of the game's picture seen
    s = B * SS
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    g = glyph(place, s, (2, 2, 98, 98))
    sh = Image.new('L', (s, s), 0)
    sh.paste(g, (SS, 2 * SS))
    put(im, solid(s, (0, 0, 0, 170)), sh.filter(ImageFilter.GaussianBlur(3 * SS)))
    put(im, solid(s, (255, 255, 255, 255)), g)
    return im.resize((B, B), Image.LANCZOS)


def look_red(place):  # red on black, as the stereoscopic console of 1995: lines in depth and the symbol in red light
    s = B * SS
    u = s / 100
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    rr(d, (0, 0, s - 1, s - 1), 12 * u, (0, 0, 0, 235))
    for j in range(0, 6):  # (the floor, going away)
        y = 70 + j * j * 0.9
        d.line((6 * u, y * u, 94 * u, y * u), fill=(120, 0, 0, 255), width=int(0.8 * u))
    for x in (10, 30, 50, 70, 90):
        d.line((50 * u, 62 * u, x * u, 98 * u), fill=(120, 0, 0, 255), width=int(0.8 * u))
    g = glyph(place, int(70 * u), (12, 12, 88, 88))
    line = outline(g, int(2.4 * SS))
    put(im, solid(line.size[0], (255, 0, 0, 255)), line, (int(15 * u), int(4 * u)))
    edge = Image.new('L', (s, s), 0)
    rr(ImageDraw.Draw(edge), (0, 0, s - 1, s - 1), 12 * u, 255)
    inner = Image.new('L', (s, s), 0)
    rr(ImageDraw.Draw(inner), (1.6 * u, 1.6 * u, s - 1 - 1.6 * u, s - 1 - 1.6 * u), 10.4 * u, 255)
    put(im, solid(s, (200, 0, 0, 255)), ImageChops.subtract(edge, inner))
    return im.resize((B, B), Image.LANCZOS)


def look_crt(place):  # a little television: beige case, a dark screen with lines, the symbol glowing on it
    col = [(90, 255, 120), (110, 200, 255), (255, 190, 90)][place]
    s = B * SS
    u = s / 100
    im = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    rr(d, (2 * u, 6 * u, 98 * u, 90 * u), 14 * u, (214, 204, 180, 255))
    d.rectangle((30 * u, 90 * u, 70 * u, 97 * u), fill=(170, 160, 140, 255))
    scr = Image.new('L', (s, s), 0)
    rr(ImageDraw.Draw(scr), (10 * u, 13 * u, 82 * u, 83 * u), 12 * u, 255)
    put(im, solid(s, (18, 24, 22, 255)), scr)
    g = glyph(place, int(60 * u), (6, 6, 94, 94))
    gl = Image.new('L', (s, s), 0)
    gl.paste(g, (int(16 * u), int(18 * u)))
    gl = ImageChops.multiply(gl, scr)
    put(im, solid(s, col + (255,)), gl.filter(ImageFilter.GaussianBlur(2 * SS)))
    put(im, solid(s, tuple(min(255, v + 60) for v in col) + (255,)), gl)
    lines = Image.new('L', (s, s), 0)
    ld = ImageDraw.Draw(lines)
    for y in range(int(13 * u), int(83 * u), 3 * SS):
        ld.rectangle((0, y, s, y + SS), fill=110)
    put(im, solid(s, (0, 0, 0, 255)), ImageChops.multiply(lines, scr))
    d.ellipse((86 * u, 20 * u, 94 * u, 28 * u), fill=(200, 60, 50, 255))
    d.ellipse((86 * u, 34 * u, 94 * u, 42 * u), fill=(120, 110, 95, 255))
    return im.resize((B, B), Image.LANCZOS)


# (in the order of the menu's list: the first is the default; the keys are menu.cfg's home_marks= and nx2-home's marks=)
LOOKS = [
    ('default', look_min),
    ('classic', look_now),
    ('pixel', look_pixel),
    ('lcd', look_lcd),
    ('neon', look_neon),
    ('dual', look_dual),
    ('cartridge', look_cart),
    ('holo', look_holo),
    ('red3d', look_red),
    ('crt', look_crt),
]


def header(guard):
    lines = ['// Made by menu/tools/make_marks.py: the styles of the place drawn on a HOME icon, as PNG files. Not to be changed by hand.',
             '#ifndef ' + guard, '#define ' + guard, '', '#define MARK_SIZE %d' % B, '#define MARK_MARGIN %d' % M,
             '#define MARK_STYLES %d' % len(LOOKS), '',
             'static const char *const mark_keys[MARK_STYLES] = {%s};' % ', '.join('"%s"' % k for k, _ in LOOKS), '']
    table = []
    for i, (key, look) in enumerate(LOOKS):
        for place in range(3):
            im = look(place)
            assert im.size == (B, B), (key, im.size)
            buf = io.BytesIO()
            im.save(buf, 'PNG', optimize=True)
            data = buf.getvalue()
            name = 'mark_%s_%d' % (key, place)
            lines.append('static const unsigned char %s[%d] = {' % (name, len(data)))
            for at in range(0, len(data), 24):
                lines.append('    ' + ','.join(str(b) for b in data[at:at + 24]) + ',')
            lines.append('};')
            table.append('    {%s, sizeof %s},' % (name, name))
    lines += ['', '// [style * 3 + place]: 0 the microSD card, 1 a USB drive, 2 a PC',
              'static const struct { const unsigned char *png; unsigned size; } mark_png[MARK_STYLES * 3] = {'] + table + ['};', '', '#endif', '']
    return '\n'.join(lines)


def main():
    root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
    for path, guard in ((root + '/menu/source/home_marks.h', 'NX2FLOW_HOME_MARKS_H'),
                        (root + '/nx2-home/seedswap/source/marks.h', 'NX2HOME_MARKS_H')):
        with open(path, 'w') as f:
            f.write(header(guard))
        print(path, os.path.getsize(path) >> 10, 'KB')
    if len(sys.argv) > 1:  # (a picture of every style's three, side by side, to look at)
        z = 2
        sheet = Image.new('RGB', (20 + len(LOOKS) * (B * z + 16), 20 + 3 * (B * z + 10)), (70, 74, 82))
        for i, (_, look) in enumerate(LOOKS):
            for p in range(3):
                b = look(p).resize((B * z, B * z), Image.NEAREST)
                sheet.paste(b, (10 + i * (B * z + 16), 10 + p * (B * z + 10)), b)
        sheet.save(sys.argv[1])


main()
