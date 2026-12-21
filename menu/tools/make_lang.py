#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The menu's Spanish catalogue: lang/es.txt, and source/lang_es.h made from it.

    python tools/make_lang.py            gathers the text in _() and N_() from the sources into lang/es.txt (each new one
                                         with an empty translation), then writes source/lang_es.h
    python tools/make_lang.py --check    says what has no translation, or one whose %s, %d... differ from the English

lang/es.txt holds pairs of lines, a C string each: `en "..."` then `es "..."` ("" for none yet, which shows the English).
"""
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MENU = os.path.join(HERE, '..')
SOURCES = ['source']
CATALOGUE = os.path.join(MENU, 'lang', 'es.txt')
HEADER = os.path.join(MENU, 'source', 'lang_es.h')
ESC = {'n': '\n', 't': '\t', 'r': '\r', '"': '"', '\\': '\\', "'": "'", '?': '?', 'a': '\a', 'b': '\b', 'f': '\f', 'v': '\v', '0': '\0'}


def decode(lit):
    """A C string's text (between its quotes) as the bytes it stands for."""
    out, i = bytearray(), 0
    while i < len(lit):
        c = lit[i]
        if c != '\\':
            out += c.encode('utf-8')
            i += 1
            continue
        n = lit[i + 1]
        if n == 'x':
            j = i + 2
            while j < len(lit) and lit[j] in '0123456789abcdefABCDEF':
                j += 1
            out.append(int(lit[i + 2:j], 16) & 0xFF)
            i = j
        elif n in '01234567':
            j = i + 1
            while j < len(lit) and j < i + 4 and lit[j] in '01234567':
                j += 1
            out.append(int(lit[i + 1:j], 8) & 0xFF)
            i = j
        else:
            out += ESC[n].encode()
            i += 2
    return bytes(out)


def encode(data):
    """Bytes as a C string's text: UTF-8 as it is, the rest in octal (which can't run into the next character)."""
    text = data.decode('utf-8', errors='surrogateescape')
    out = []
    for ch in text:
        o = ord(ch)
        if ch == '"' or ch == '\\':
            out.append('\\' + ch)
        elif ch == '\n':
            out.append('\\n')
        elif ch == '\t':
            out.append('\\t')
        elif o < 0x20 or o == 0x7F or 0xDC80 <= o <= 0xDCFF:
            out.append('\\%03o' % ((o - 0xDC00) if o >= 0xDC80 else o))
        else:
            out.append(ch)
    return ''.join(out)


def literal_runs(src):
    """Each _( or N_( followed by string literals (side by side) and its ): the bytes they make."""
    found = []
    for m in re.finditer(r'(?<![A-Za-z0-9_])N?_\(', src):
        i, parts = m.end(), []
        while True:
            while i < len(src) and src[i].isspace():
                i += 1
            if src.startswith('//', i):
                i = src.index('\n', i)
                continue
            if i < len(src) and src[i] == '"':
                j = i + 1
                while src[j] != '"':
                    j += 2 if src[j] == '\\' else 1
                parts.append(decode(src[i + 1:j]))
                i = j + 1
                continue
            break
        if parts and i < len(src) and src[i] == ')':
            found.append(b''.join(parts))
    return found


def gather():
    seen, order = set(), []
    for d in SOURCES:
        folder = os.path.join(MENU, d)
        for name in sorted(os.listdir(folder)):
            if not name.endswith(('.cpp', '.h')) or name.startswith(('lang', 'stb_', 'font_')):
                continue
            src = open(os.path.join(folder, name), encoding='utf-8').read()
            for text in literal_runs(src):
                if text not in seen:
                    seen.add(text)
                    order.append(text)
    # (and the built-in styles' descriptions, shown in Settings through _())
    for path in sorted(glob.glob(os.path.join(MENU, 'styles', '*', 'style.json'))):
        text = json.load(open(path, encoding='utf-8')).get('description', '').encode('utf-8')
        if text and text not in seen:
            seen.add(text)
            order.append(text)
    return order


def read_catalogue():
    pairs = []
    if not os.path.exists(CATALOGUE):
        return pairs
    en = None
    for line in open(CATALOGUE, encoding='utf-8'):
        line = line.rstrip('\n')
        if line.startswith('en "'):
            en = decode(line[4:-1])
        elif line.startswith('es "') and en is not None:
            pairs.append((en, decode(line[4:-1])))
            en = None
    return pairs


def write_catalogue(pairs):
    os.makedirs(os.path.dirname(CATALOGUE), exist_ok=True)
    with open(CATALOGUE, 'w', encoding='utf-8', newline='\n') as f:
        f.write('# nx2-flow in Spanish: each English text of the menu, then its translation ("" shows the English).\n')
        f.write('# The order is the sources\'; tools/make_lang.py adds what is new and makes source/lang_es.h.\n\n')
        for en, es in pairs:
            f.write(f'en "{encode(en)}"\nes "{encode(es)}"\n\n')


def specs(b):
    return re.findall(rb'%[-+ #0-9.]*(?:hh|h|ll|l|z|j|t)?[a-zA-Z%]', b)


def main():
    check = '--check' in sys.argv
    old = dict(read_catalogue())
    texts = gather()
    pairs = [(t, old.get(t, b'')) for t in texts]
    missing = [t for t, es in pairs if not es]
    bad = [t for t, es in pairs if es and specs(t) != specs(es)]
    if check:
        for t in bad:
            print('format differs:', encode(t))
        print(f'{len(pairs)} texts, {len(missing)} without translation, {len(bad)} with other format')
        return 1 if bad else 0
    write_catalogue(pairs)
    with open(HEADER, 'w', encoding='utf-8', newline='\n') as f:
        f.write('// SPDX-License-Identifier: GPL-2.0-or-later\n')
        f.write('// Made by tools/make_lang.py from lang/es.txt: not to be edited. Included by lang.h.\n')
        for en, es in pairs:
            if es and specs(en) == specs(es):
                f.write(f'{{"{encode(en)}", "{encode(es)}"}},\n')
        f.write('{"", ""},\n')
    print(f'{len(pairs)} texts, {len(missing)} without translation, {len(bad)} left out for their format')
    return 0


if __name__ == '__main__':
    sys.exit(main())
