#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bakes the menu's font into source/font_baked.h.

The menu draws its text from glyph pictures made here, so that it builds with nothing but the
console's own library: no FreeType on the console, none on the PC that renders the previews.
The face is Aileron Regular (Sora Sagano, CC0 1.0, public domain), the one Pillow carries as its
default; each glyph is rendered once at BASE pixels and scaled to the size asked for when drawn.
The face has no accented letters, nor the turned ? and ! of Spanish: those are made here from its own
letters and marks (an accent over the plain letter, a ? or ! turned over), so that the menu's Spanish has them.

    python tools/bake_font.py            (needs Pillow 10.1 or newer)
"""
import os

from PIL import Image, ImageChops, ImageDraw, ImageFont

BASE = 48
RANGES = [(0x20, 0x7E), (0xA1, 0xFF)]
EXTRA = [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x2122, 0x20AC, 0x0152, 0x0153, 0x0160, 0x0161, 0x0178, 0x017D, 0x017E]


# The Latin-1 letters made of a plain one and a mark over it: grave, acute, circumflex, tilde, diaeresis, ring (- none).
MARKS = 'GACTDR--GACDGACD-TGACTD--GACDA-D'  # (the last only for y: there is no capital Y with dots in Latin-1)
PEN = (60, 130)  # (where the pen is on the canvas a glyph is drawn on: room above it for a capital's accent)


def drawn(font, ch):
    """The character drawn with its pen at PEN, on a canvas of its own."""
    im = Image.new('L', (200, 200), 0)
    ImageDraw.Draw(im).text(PEN, ch, font=font, fill=255, anchor='ls')
    return im


def mark_image(font, kind, capital):
    """The mark over a letter, cut to its ink: from the face's own grave, acute (as ´), circumflex, tilde and dots."""
    if kind == 'D':
        dot = drawn(font, '.')
        dot = dot.crop(dot.getbbox())
        gap = max(3, dot.width // 2 + 2)
        im = Image.new('L', (dot.width * 2 + gap, dot.height), 0)
        im.paste(dot, (0, 0))
        im.paste(dot, (dot.width + gap, 0))
    elif kind == 'R':
        o = drawn(font, 'o')
        o = o.crop(o.getbbox())
        im = o.resize((max(8, o.width * 2 // 3), max(8, o.height * 2 // 3)), Image.LANCZOS)
    else:
        im = drawn(font, {'G': '`', 'A': '\u00b4', 'C': '^', 'T': '~'}[kind])
        im = im.crop(im.getbbox())
        if kind == 'C':
            im = im.resize((max(8, im.width * 3 // 5), max(6, im.height * 2 // 3)), Image.LANCZOS)
    if capital and im.height > 8:
        im = im.resize((im.width, max(6, im.height * 3 // 4)), Image.LANCZOS)  # (flatter over a capital)
    return im


def composed(font, cp):
    """A glyph the face hasn't got, made of what it has: (canvas, ink box); None if it can't be."""
    ch = chr(cp)
    if cp in (0xA1, 0xBF):  # (inverted ! and ?: turned over, hanging down from the line as far as the plain one rises)
        plain = drawn(font, '!' if cp == 0xA1 else '?')
        box = plain.getbbox()
        ink = plain.crop(box).rotate(180)
        x_top = drawn(font, 'x').getbbox()[1]
        im = Image.new('L', plain.size, 0)
        im.paste(ink, (box[0], x_top))  # (its dot at the height of a small letter's top)
        return im
    if 0xC0 <= cp <= 0xFF and MARKS[(cp - 0xC0) % 32] != '-':
        capital = cp < 0xE0
        base = 'AAAAAA..EEEEIIII.NOOOOO..UUUUY..'[cp - 0xC0] if capital else 'aaaaaa..eeeeiiii.nooooo..uuuuy.y'[cp - 0xE0]
        if base == '.':
            return None
        im = drawn(font, base)
        if base == 'i':  # (a dotless i: its dot taken off, above the small letters' top)
            x_top = drawn(font, 'x').getbbox()[1]
            ImageDraw.Draw(im).rectangle((0, 0, im.width, x_top - 1), fill=0)
        box = im.getbbox()
        mark = mark_image(font, MARKS[(cp - 0xC0) % 32], capital)
        top = (drawn(font, 'H').getbbox()[1] if capital else drawn(font, 'x').getbbox()[1])
        gap = 3 if capital else 4
        x = (box[0] + box[2] - mark.width) // 2 + (1 if MARKS[(cp - 0xC0) % 32] == 'A' else 0)
        layer = Image.new('L', im.size, 0)
        layer.paste(mark, (x, top - gap - mark.height))
        return ImageChops.lighter(im, layer)
    return None


def main():
    font = ImageFont.load_default(BASE)
    missing = font.getmask(chr(0xFFFF)).getbbox(), bytes(font.getmask(chr(0xFFFF)))
    glyphs, blob = [], bytearray()
    for cp in [c for a, b in RANGES for c in range(a, b + 1)] + EXTRA:
        ch = chr(cp)
        advance = round(font.getlength(ch))
        box = font.getbbox(ch, anchor='ls')  # (left, top, right, bottom) from the pen on the baseline
        mask = font.getmask(ch)
        if cp != 0x20 and (mask.getbbox(), bytes(mask)) == missing:
            im = composed(font, cp)
            if im is None:
                continue  # (the face has no such glyph: it would be the empty box)
            box = im.getbbox()
            ink = im.crop(box)
            advance = round(font.getlength('aaaaaa..eeeeiiii.nooooo..uuuuy.y'[cp - 0xE0] if cp >= 0xE0 else
                                           'AAAAAA..EEEEIIII.NOOOOO..UUUUY..'[cp - 0xC0] if cp >= 0xC0 else
                                           ('!' if cp == 0xA1 else '?')))
            glyphs.append((cp, ink.width, ink.height, box[0] - PEN[0], PEN[1] - box[1], advance, len(blob)))
            blob += ink.tobytes()
            continue
        w, h = mask.size
        if cp == 0x20 or not w or not h:
            glyphs.append((cp, 0, 0, 0, 0, advance, len(blob)))
            continue
        glyphs.append((cp, w, h, box[0], -box[1], advance, len(blob)))
        blob += bytes(mask)
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'source', 'font_baked.h')
    with open(out, 'w', newline='\n') as f:
        f.write('// SPDX-License-Identifier: CC0-1.0\n')
        f.write('// Made by tools/bake_font.py: not to be edited. The glyphs of Aileron Regular (Sora Sagano, CC0 1.0)\n')
        f.write(f'// at {BASE} pixels: for each, its size, where it sits from the pen, how far the pen moves, and its coverage.\n')
        f.write('#pragma once\n#include <cstdint>\nnamespace BakedFont {\n')
        f.write(f'constexpr int kBase = {BASE};\n')
        f.write('struct Glyph { std::uint32_t cp; std::uint8_t w, h; std::int8_t left, top; std::uint8_t advance; std::uint32_t at; };\n')
        f.write(f'constexpr int kCount = {len(glyphs)};\n')
        f.write('inline constexpr Glyph kGlyphs[kCount] = {\n')
        for g in glyphs:
            f.write('    {%d, %d, %d, %d, %d, %d, %d},\n' % g)
        f.write('};\n')
        f.write(f'inline constexpr std::uint8_t kCoverage[{len(blob)}] = {{\n')
        for k in range(0, len(blob), 32):
            f.write('    ' + ','.join(str(b) for b in blob[k:k + 32]) + ',\n')
        f.write('};\n}  // namespace BakedFont\n')
    print(f'{len(glyphs)} glyphs, {len(blob)} bytes of coverage -> {os.path.normpath(out)}')


if __name__ == '__main__':
    main()
