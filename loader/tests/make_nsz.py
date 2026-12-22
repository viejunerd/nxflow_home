#!/usr/bin/env python3
"""A made-up game, its update and its DLC as NSPs, and the same as NSZs in blocks and solid, by the nsz tool itself: for nsz_test.c and
menu/preview/nsz_test.cpp. Nothing of any game or console is here: the files are noise and words, the keys are made up.
    pip install nsz;  python3 make_nsz.py <folder>       -> prod.keys, nsp/, block/, block14/, solid/"""
import hashlib, os, random, struct, sys
from Crypto.Cipher import AES
from Crypto.Util import Counter

out = sys.argv[1]
rng = random.Random(7)
TITLE = 0x0100ABCD00010000
hexs = lambda b: b.hex()
ecb = lambda k: AES.new(k, AES.MODE_ECB)

KEYS = {k: rng.randbytes(16) for k in ('master_key_00', 'aes_kek_generation_source', 'aes_key_generation_source', 'titlekek_source',
        'key_area_key_application_source', 'key_area_key_ocean_source', 'key_area_key_system_source')}
KEYS['header_key'] = rng.randbytes(32)
kek = ecb(KEYS['master_key_00']).decrypt(KEYS['aes_kek_generation_source'])
kaek = ecb(ecb(kek).decrypt(KEYS['key_area_key_application_source'])).decrypt(KEYS['aes_key_generation_source'])
titlekek = ecb(KEYS['master_key_00']).decrypt(KEYS['titlekek_source'])
KEYS['key_area_key_application_00'], KEYS['titlekek_00'] = kaek, titlekek


def pad(b, n):
    return b + bytes(-len(b) % n)


def ctr(key, upper, at, data):
    return AES.new(key, AES.MODE_CTR, counter=Counter.new(64, prefix=upper, initial_value=at >> 4)).encrypt(data)


def xts(data):
    a, b, res = ecb(KEYS['header_key'][:16]), ecb(KEYS['header_key'][16:]), b''
    for s in range(len(data) // 0x200):
        t = int.from_bytes(b.encrypt(s.to_bytes(16, 'big')), 'little')
        for k in range(0, 0x200, 16):
            tw = t.to_bytes(16, 'little')
            x = bytes(p ^ q for p, q in zip(data[s * 0x200 + k:s * 0x200 + k + 16], tw))
            res += bytes(p ^ q for p, q in zip(a.encrypt(x), tw))
            t = (t << 1) ^ (0x87 if t >> 127 else 0)
            t &= (1 << 128) - 1
    return res


def pfs0(files):
    names, rows, at = b'', b'', 0
    for n, d in files:
        rows += struct.pack('<QQII', at, len(d), len(names), 0)
        names += n.encode() + b'\0'
        at += len(d)
    names = pad(names, 0x20)
    return b'PFS0' + struct.pack('<III', len(files), len(names), 0) + rows + names + b''.join(d for _, d in files)


def romfs(files):  # (all in its root)
    table, data = b'', b''
    for k, (n, d) in enumerate(files):
        data = pad(data, 16)
        name = pad(n.encode(), 4)
        here = len(table)
        row = 32 + len(name)
        table += struct.pack('<IIQQII', 0, 0xFFFFFFFF if k == len(files) - 1 else here + row, len(data), len(d), 0xFFFFFFFF, len(n)) + name
        data += d
    dirs = struct.pack('<IIIIII', 0, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0xFFFFFFFF, 0)
    at = 0x200 + len(data)
    d_at = at + (-at % 16)
    f_at = d_at + len(dirs)
    head = struct.pack('<10Q', 0x50, d_at, 0, d_at, len(dirs), f_at, 0, f_at, len(table), 0x200)
    return pad(pad(head, 0x200) + data, 16) + dirs + table


def sec_pfs(files):
    d = pfs0(files)
    fh = bytearray(0x200)
    fh[0], fh[2], fh[3], fh[4] = 2, 1, 2, 3
    struct.pack_into('<QQ', fh, 0x40, 0x200, len(d))
    return fh, pad(bytes(0x200) + d, 0x200)


def sec_rom(files):
    d = romfs(files)
    fh = bytearray(0x200)
    fh[0], fh[2], fh[3], fh[4] = 2, 0, 3, 3
    fh[8:12] = b'IVFC'
    struct.pack_into('<III', fh, 12, 0x20000, 0x20, 7)
    for lv in range(5):
        struct.pack_into('<QQII', fh, 0x18 + 0x18 * lv, 0x200 * lv, 0x200, 14, 0)
    struct.pack_into('<QQII', fh, 0x18 + 0x18 * 5, 0x4000, len(d), 14, 0)
    return fh, pad(bytes(0x4000) + d, 0x4000)


def sec_patch(old, fh, new):
    """The section `new` as a patch over `old` (both plain): what changed, in stretches of two generations, then the two tables."""
    step, relocs, phys, last = 0x4000, [], b'', None
    for at in range(0, len(new), step):
        same = new[at:at + step] == old[at:at + step]
        if same != last:
            relocs.append((at, at if same else len(phys), 0 if same else 1))
            last = same
        if not same:
            phys += new[at:at + step]
    half = len(phys) // 2 & ~0x1FF
    gens = [(0, 5), (half, 9)]

    def table(total, rows):
        b = b''.join(rows)
        return pad(struct.pack('<IIQ', 0, 1, total), 0x4000) + pad(struct.pack('<IIQ', 0, len(rows), total) + b, 0x4000)
    r = table(len(new), [struct.pack('<QQI', *e) for e in relocs])
    s = table(len(phys), [struct.pack('<QII', a, 0, g) for a, g in gens])
    fh = bytearray(fh)
    fh[4] = 4
    struct.pack_into('<QQ4sIII', fh, 0x100, len(phys), len(r), b'BKTR', 1, len(relocs), 0)
    struct.pack_into('<QQ4sIII', fh, 0x120, len(phys) + len(r), len(s), b'BKTR', 1, len(gens), 0)
    return fh, phys + r + s, [(0, half, 5), (half, len(phys), 9), (len(phys), len(phys) + len(r) + len(s), None)]


def nca(kind, title, secs, rights=None):
    key = rng.randbytes(16)
    h, body, at = bytearray(0xC00), b'', 0xC00
    h[0x200:0x204] = b'NCA3'
    h[0x205] = kind
    struct.pack_into('<Q', h, 0x210, title)
    if rights:
        h[0x230:0x240] = rights
    h[0x300:0x340] = ecb(kaek).encrypt(bytes(32) + key + bytes(16))
    for i, sec in enumerate(secs):
        fh, plain = bytearray(sec[0]), sec[1]
        upper = struct.pack('>II', 0x01020300 + i, 3)
        fh[0x140:0x148] = upper[::-1]
        for a, b, gen in sec[2] if len(sec) > 2 else [(0, len(plain), None)]:
            up = upper if gen is None else upper[:4] + struct.pack('>I', gen)
            body += ctr(key, up, at + a, plain[a:b])
        struct.pack_into('<II', h, 0x240 + 16 * i, at // 0x200, (at + len(plain)) // 0x200)
        h[0x400 + 0x200 * i:0x600 + 0x200 * i] = fh
        at += len(plain)
    struct.pack_into('<Q', h, 0x208, at)
    whole = xts(bytes(h)) + body
    return hashlib.sha256(whole).hexdigest()[:32], whole, key


def cnmt(title, version, kind, ncas):  # (kinds of content: 1 program, 2 data, 3 control)
    b = struct.pack('<QIBBHHH', title, version, kind, 0, 0x10, len(ncas), 0) + bytes(0x20 - 20) + bytes(0x10)
    for name, size, t in ncas:
        b += bytes(32) + bytes.fromhex(name) + size.to_bytes(6, 'little') + bytes([t, 0])
    return nca(1, title, [sec_pfs([('Application.cnmt', b + bytes(32))])])


def words(n):
    w = [rng.randbytes(rng.randint(3, 9)) for _ in range(300)]
    b = b''
    while len(b) < n:
        b += b''.join(rng.choice(w) for _ in range(2000))
    return b[:n]


def nacp(name, version):
    b = bytearray(0x4000)
    for k in range(16):
        b[k * 0x300:k * 0x300 + len(name)] = name
        b[k * 0x300 + 0x200:k * 0x300 + 0x204] = b'Test'
    b[0x3060:0x3060 + len(version)] = version
    return bytes(b)


def exefs(seed):
    npdm = bytearray(0x200)
    npdm[0:4], npdm[12] = b'META', 7
    return sec_pfs([('main', b'NSO0' + rng.randbytes(700001) + words(900000)), ('main.npdm', bytes(npdm)), ('rtld', words(5000))])


def nsp(folder, name, files):
    os.makedirs(folder, exist_ok=True)
    with open(f'{folder}/{name}', 'wb') as f:
        f.write(pfs0(files))


# the game: with a title key and its ticket
rights = struct.pack('>QQ', TITLE, 0)
files = [(f'file{k:02}.bin', words(rng.randint(1000, 1500000)) if k % 3 else rng.randbytes(rng.randint(1, 900000))) for k in range(18)]
rom = sec_rom(files)
pid, prog, area_key = nca(0, TITLE, [exefs(1), rom], rights)
ticket = bytearray(0x2C0)
struct.pack_into('<I', ticket, 0, 0x10004)
ticket[0x140:0x15A] = b'Root-CA00000003-XS00000020'
ticket[0x180:0x190], ticket[0x2A0:0x2B0] = ecb(titlekek).encrypt(area_key), rights
icon = rng.randbytes(30000)
cid, ctrl, _ = nca(2, TITLE, [sec_rom([('control.nacp', nacp(b'Made-up Game', b'1.0.0')), ('icon_AmericanEnglish.dat', icon)])])
mid, meta, _ = cnmt(TITLE, 0, 0x80, [(pid, len(prog), 1), (cid, len(ctrl), 3)])
os.makedirs(out, exist_ok=True)
nsp(f'{out}/nsp', f'Made-up [{TITLE:016X}][v0].nsp', [(pid + '.nca', prog), (cid + '.nca', ctrl), (mid + '.cnmt.nca', meta), (rights.hex() + '.tik', bytes(ticket))])
# its update: two files changed
files2 = list(files)
for k in (4, 11):
    n, d = files2[k]
    files2[k] = (n, d[:len(d) // 3] + words(200000)[:len(d) - len(d) // 3 - 7] + d[len(d) // 3 + min(200000, len(d) - len(d) // 3 - 7):])
rom2 = sec_rom(files2)
upd = sec_patch(rom[1], rom2[0], rom2[1])
uid, uprog, _ = nca(0, TITLE, [exefs(2), upd])
ucid, uctrl, _ = nca(2, TITLE, [sec_rom([('control.nacp', nacp(b'Made-up Game', b'1.1.0')), ('icon_AmericanEnglish.dat', icon)])])
umid, umeta, _ = cnmt(TITLE | 0x800, 65536, 0x81, [(uid, len(uprog), 1), (ucid, len(uctrl), 3)])
nsp(f'{out}/nsp', f'Made-up [{TITLE | 0x800:016X}][v65536].nsp', [(uid + '.nca', uprog), (ucid + '.nca', uctrl), (umid + '.cnmt.nca', umeta)])
# its DLC
DLC = TITLE + 0x1001
did, dlc, _ = nca(5, DLC, [sec_rom([('extra.bin', words(3000000)), ('more.bin', rng.randbytes(12345))])])
dmid, dmeta, _ = cnmt(DLC, 0, 0x82, [(did, len(dlc), 2)])
nsp(f'{out}/nsp', f'Made-up DLC [{DLC:016X}][v0].nsp', [(did + '.nca', dlc), (dmid + '.cnmt.nca', dmeta)])
with open(f'{out}/prod.keys', 'w') as f:
    f.writelines(f'{k} = {hexs(v)}\n' for k, v in KEYS.items())

# the tool, told not to compare the made-up keys with the real ones' checksums
import subprocess
# (its own processes forked, for the made-up keys to be taken there too: Python 3.14 starts them anew)
run = "import sys, multiprocessing; multiprocessing.set_start_method('fork'); from nsz.nut import Keys; Keys.crc32_checksum.clear(); import nsz; sys.argv[0] = 'nsz'; nsz.main()"
for folder, how in (('block', ['-B']), ('block14', ['-B', '-s', '14']), ('solid', ['-S'])):
    os.makedirs(f'{out}/{folder}', exist_ok=True)
    said = subprocess.run([sys.executable, '-c', run, '-C', '-l', '3', *how, '-t', '2', '--keys', f'{out}/prod.keys', '-o', f'{out}/{folder}', f'{out}/nsp'],
                          capture_output=True, text=True)
    made = sorted(os.listdir(f'{out}/{folder}'))
    print(folder, made)
    if len(made) != 3:
        print(said.stdout[-3000:], said.stderr[-3000:])
        sys.exit(1)
