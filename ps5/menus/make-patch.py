#!/usr/bin/env python3
"""make-patch.py <originals> <new-menus folder> <base folder> <out>: the changed menus as a patch over the disc's own files.
<originals>: PAK/, UI_IMAGES/LOADING/, compress.toc.xen of the disc. <base>: qs.pak.xen changed for the PS5.
Little endian: 'GHMENUS1', u32 crc32 of all after it, u32 files; per file: u8 kind, str path in the pack, u32 crc32, u32 size, then
 kind 0 (whole): u32 packed size, deflated bytes
 kind 1 (CHNK pak; crc32 and size are of the unpacked file): str source, u32 source crc32, u32 toc key, u32 runs,
        runs of (u32 from, u32 length; from 0xffffffff: new bytes), u32 new bytes, u32 packed size, deflated new bytes
 kind 2 (the table of sizes; crc32 0): str source, u32 source crc32. str: u16 length, bytes. The applier: src/ps5/menu_patch.cpp"""
import os, struct, sys, zlib
orig, pack, base, out = sys.argv[1:5]
DC = 'data/compressed/'
def unchnk(d):
    assert d[:4] == b'CHNK'; o = bytearray(); p = 0
    while True:
        h, cs, nx, _, us, uo = struct.unpack_from('>6I', d, p + 4); assert uo == len(o)
        o += zlib.decompressobj(-15).decompress(d[p + h:p + h + cs]); assert len(o) == uo + us
        if nx == 0xffffffff: return bytes(o)
        p += nx
def key(s): return zlib.crc32(s.lower().replace('/', '\\').encode()) ^ 0xffffffff
def deflate(b): o = zlib.compressobj(9, zlib.DEFLATED, -15, 9); return o.compress(b) + o.flush()
def s(t): t = t.encode(); return struct.pack('<H', len(t)) + t
N, STEP = 32, 16
def common(a, i, b, j, most):
    n = 0
    while n < most:
        k = min(4096, most - n)
        if a[i + n:i + n + k] == b[j + n:j + n + k]: n += k; continue
        while a[i + n] == b[j + n]: n += 1
        break
    return n
def diff(a, b):
    """Runs that build b from a. The same place first, then the last place that continued, then an index."""
    index = {}
    for i in range(0, len(a) - N, STEP): index.setdefault(a[i:i + N], i)
    runs, new, j, lit = [], bytearray(), 0, 0; shift = 0
    def flush(e):
        if e > lit: runs.append((0xffffffff, e - lit)); new.extend(b[lit:e])
    while j + N <= len(b):
        w = b[j:j + N]; at = None
        for i in (j, j + shift):
            if 0 <= i and a[i:i + N] == w: at = i; break
        if at is None: at = index.get(w)
        if at is None: j += 4; continue
        while j > lit and at > 0 and a[at - 1] == b[j - 1]: j -= 1; at -= 1
        n = common(a, at, b, j, min(len(a) - at, len(b) - j)); flush(j); runs.append((at, n)); shift = at - j; j += n; lit = j
        j += -j % 4
    flush(len(b)); return runs, bytes(new)
files = []; rows = {}; total = 0
toc0 = open(f'{orig}/compress.toc.xen', 'rb').read(); mine = open(f'{pack}/files/{DC}compress.toc.xen', 'rb').read()
names = sorted(['PAK/' + f for f in os.listdir(f'{pack}/files/{DC}PAK')] + ['PAK/qs.pak.xen'] + ['UI_IMAGES/LOADING/' + f for f in os.listdir(f'{pack}/files/{DC}UI_IMAGES/LOADING')])
want = bytearray(toc0)
for n in names:
    a = unchnk(open(f'{orig}/{n}', 'rb').read()); d = open(f'{base}/qs.pak.xen' if n == 'PAK/qs.pak.xen' else f'{pack}/files/{DC}{n}', 'rb').read(); b = unchnk(d)
    k = key(n); at = toc0.find(struct.pack('>2I', k, len(a))); assert at > 0, n
    assert toc0.count(struct.pack('>2I', k, len(a))) == 1, n
    want[at:at + 20] = mine[at:at + 20]; assert struct.unpack_from('>2I', mine, at) == (k, len(b)), n
    runs, new = diff(a, b); z = deflate(new)
    files.append(b'\1' + s('files/' + DC + n) + struct.pack('<2I', zlib.crc32(b), len(b)) + s(DC + n) + struct.pack('<3I', zlib.crc32(a), k, len(runs)) +
                 b''.join(struct.pack('<2I', *r) for r in runs) + struct.pack('<2I', len(new), len(z)) + z)
    print(f'{n:52s} {len(a):9d} -> {len(b):9d}  new {len(new):9d}  runs {len(runs):6d}  packed {len(z):8d}'); total += len(new)
print('table rows equal to the installed one:', bytes(want) == mine, sum(1 for i in range(len(mine)) if want[i] != mine[i]) if len(want) == len(mine) else (len(want), len(mine)))
for f in ('mod.toml', 'songlist_sources.txt', 'panel-120.png', 'panel-60.png', 'burn-120.png', 'burn-60.png'):
    d = open(f'{pack}/{f}', 'rb').read(); z = deflate(d); files.append(b'\0' + s(f) + struct.pack('<3I', zlib.crc32(d), len(d), len(z)) + z)
files.append(b'\2' + s('files/' + DC + 'compress.toc.xen') + struct.pack('<2I', 0, len(toc0)) + s(DC + 'compress.toc.xen') + struct.pack('<I', zlib.crc32(toc0)))
d = struct.pack('<I', len(files)) + b''.join(files); d = b'GHMENUS1' + struct.pack('<I', zlib.crc32(d)) + d; open(out, 'wb').write(d); print('new bytes', total, 'patch', len(d))
