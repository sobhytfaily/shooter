# minimap_airfield.py (plain python, run in the project folder): the old minimap picture with the two changed parts of the woods.
# Needs Saved/Playtest/top_lit.png and top_unlit.png, 2048 x 2048, test command "top -8950 800 6000 21000". Then minimap_airfield_import.py in the editor.
import struct, zlib
def read(p):
    d = open(p, 'rb').read(); i = 8; idat = b''
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i + 8]); b = d[i + 8:i + 8 + n]; i += 12 + n
        if t == b'IHDR': w, h, _, kind = struct.unpack('>IIBB', b[:10])
        if t == b'IDAT': idat += b
    c = 4 if kind == 6 else 3; raw = zlib.decompress(idat); s = w * c; prev = bytearray(s); rows = []; k = 0
    for y in range(h):
        f = raw[k]; r = bytearray(raw[k + 1:k + 1 + s]); k += 1 + s
        for x in range(s) if f else ():
            a = r[x - c] if x >= c else 0; b = prev[x]; q = prev[x - c] if x >= c else 0
            if f == 1: v = a
            elif f == 2: v = b
            elif f == 3: v = (a + b) >> 1
            else:
                e = a + b - q; pa, pb, pc = abs(e - a), abs(e - b), abs(e - q); v = a if pa <= pb and pa <= pc else b if pb <= pc else q
            r[x] = (r[x] + v) & 255
        prev = r; rows.append(r)
    return w, h, c, rows
N, SPAN, CX, CY = 1024, 21000., -8950., 800.
col, row = lambda y: (y - CY) / SPAN * N + N / 2, lambda x: N / 2 - (x - CX) / SPAN * N
_, _, co, old = read('docs/wave_0.5.0/T_Minimap_Town.png')
_, _, ca, lit = read('Saved/Playtest/top_lit.png')
_, _, cb, flat = read('Saved/Playtest/top_unlit.png')
def new(x, y):
    out = []
    for k in range(3):
        l = sum(lit[2 * y + j][(2 * x + i) * ca + k] for i in (0, 1) for j in (0, 1)) / 4.
        u = sum(flat[2 * y + j][(2 * x + i) * cb + k] for i in (0, 1) for j in (0, 1)) / 4.
        out.append(.5 * l + .5 * u)
    return out
# changed parts in cm: x from, x to, y from, y to
PARTS = [(-6450, -4150, -1150, 2250), (-13450, -11350, -1150, 3350)]
boxes = [(col(p[2]), col(p[3]), row(p[1]), row(p[0])) for p in PARTS]
inside = lambda x, y: max(min(1., max(0., min(x - a, b - x, y - c, d - y) / 7.)) for a, b, c, d in boxes)
# the colours of the new picture are brought to those of the old one: same mean and spread over the woods that did not change
A, B = [], []
for y in range(230, 830, 2):
    for x in range(440, 620, 2):
        if inside(x, y) == 0: A.append(new(x, y)); B.append([old[y][x * co + k] for k in range(3)])
mean = lambda L, k: sum(v[k] for v in L) / len(L)
fit = []
for k in range(3):
    ma, mb = mean(A, k), mean(B, k)
    sa, sb = [(sum((v[k] - m) ** 2 for v in L) / len(L)) ** .5 for L, m in ((A, ma), (B, mb))]
    fit.append((ma, mb, sb / sa))
print('fit', [tuple(round(q, 2) for q in f) for f in fit])
out = bytearray()
for y in range(N):
    out.append(0)
    for x in range(N):
        o, w = [old[y][x * co + k] for k in range(3)], inside(x, y)
        if w > 0:
            n = new(x, y); n = [(n[k] - fit[k][0]) * fit[k][2] + fit[k][1] for k in range(3)]; g = .3 * n[0] + .59 * n[1] + .11 * n[2]; n = [g + (v - g) * .72 for v in n]
            o = [o[k] + (max(0., min(255., n[k])) - o[k]) * w for k in range(3)]
        out += bytes(int(v) for v in o)
chunk = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b))
open('docs/maps/T_Minimap_Airfield.png', 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', N, N, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(bytes(out), 9)) + chunk(b'IEND', b''))
