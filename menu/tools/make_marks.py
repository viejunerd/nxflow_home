#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The styles of the place drawn on a game's HOME icon (the microSD card, a USB drive or a PC, in its corner): each cut from
menu/tools/marks.png (a column for each style in LOOKS' order, a row for each place, with its see-through parts), made a picture
of 66 x 66 pixels and written as PNG files in a C header, the same for nx2-flow (menu/source/home_marks.h: the example in
Settings) and for nx2-home (nx2-home/seedswap/source/marks.h: the icon itself). Needs Pillow. Run from the repository's root:

    python3 menu/tools/make_marks.py [a picture of them all to look at.png]
"""
import io
import os
import sys
from PIL import Image

B, M = 66, 10
DRAWN = 2
SHEET = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'marks.png')).convert('RGBA')

# (in the order of the menu's list: the first is the default; the keys are menu.cfg's home_marks= and nx2-home's marks=)
LOOKS = ['default', 'classic', 'pixel', 'lcd', 'neon', 'dual', 'cartridge', 'holo', 'red3d', 'crt']
T = SHEET.width // len(LOOKS)  # (a picture's side in marks.png)
assert SHEET.size == (T * len(LOOKS), T * 3), SHEET.size


def look(style, place):  # (Pillow weighs each colour by how much of it is seen: no dark edge from the see-through parts)
    return SHEET.crop((style * T, place * T, (style + 1) * T, (place + 1) * T)).resize((B, B), Image.LANCZOS)


def header(guard):
    lines = ['// Made by menu/tools/make_marks.py: the styles of the place drawn on a HOME icon, as PNG files. Not to be changed by hand.',
             '#ifndef ' + guard, '#define ' + guard, '', '#define MARK_SIZE %d' % B, '#define MARK_MARGIN %d' % M,
             '#define MARK_STYLES %d' % len(LOOKS),
             '#define MARK_DRAWN "%d"  // (raised when the pictures change: the icons on HOME with earlier ones are offered to be redone)' % DRAWN, '',
             'static const char *const mark_keys[MARK_STYLES] = {%s};' % ', '.join('"%s"' % k for k in LOOKS), '']
    table = []
    for i, key in enumerate(LOOKS):
        for place in range(3):
            im = look(i, place)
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
        size = (20 + len(LOOKS) * (B * z + 16), 20 + 3 * (B * z + 10))
        sheet = Image.linear_gradient('L').resize(size).convert('RGB')  # (dark to light: how they look over any picture)
        for i in range(len(LOOKS)):
            for p in range(3):
                b = look(i, p).resize((B * z, B * z), Image.NEAREST)
                sheet.paste(b, (10 + i * (B * z + 16), 10 + p * (B * z + 10)), b)
        sheet.save(sys.argv[1])


main()
