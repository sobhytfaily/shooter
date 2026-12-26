# Carved handles: a flat drawing with heights, like a relief. The big shapes become the mesh, everything finer a picture of normals (red, green: across and up; blue: grooves dark, edges light).
# Plain Python, a few seconds for one handle.
import math, struct, zlib
from shapes import Part, clamp, step, lerp, unit

def line(pts, n=10):
    """A closed line through points; the ones with a third value are corners, the rest is round"""
    out = []; m = len(pts); P = [p[:2] for p in pts]; sharp = [len(p) > 2 for p in pts]
    for i in range(m):
        b, c = P[i], P[(i + 1) % m]; a = P[i - 1] if not sharp[i] else (2 * b[0] - c[0], 2 * b[1] - c[1]); d = P[(i + 2) % m] if not sharp[(i + 1) % m] else (2 * c[0] - b[0], 2 * c[1] - b[1])
        if sharp[i] and sharp[(i + 1) % m]: out.append(b); continue
        ta = math.dist(a, b) ** .5 or 1e-6; tb = math.dist(b, c) ** .5 or 1e-6; tc = math.dist(c, d) ** .5 or 1e-6
        m1 = [(c[k] - b[k]) + tb * ((b[k] - a[k]) / ta - (c[k] - a[k]) / (ta + tb)) for k in (0, 1)]; m2 = [(c[k] - b[k]) + tb * ((d[k] - c[k]) / tc - (d[k] - b[k]) / (tb + tc)) for k in (0, 1)]
        for j in range(n):
            t = j / n; h = (2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, -2 * t ** 3 + 3 * t * t, t ** 3 - t * t); out.append(tuple(h[0] * b[k] + h[1] * m1[k] + h[2] * c[k] + h[3] * m2[k] for k in (0, 1)))
    return out

class Sheet:
    def __init__(self, y0, z0, wide, W=2048, H=1024):
        self.y0, self.z0, self.r, self.W, self.H = y0, z0, W / wide, W, H; self.wide, self.high = wide, wide * H / W
    def field(self, poly, reach, closed=True):
        """How deep inside a line every point is (outside below 0), true up to reach"""
        W, H, r = self.W, self.H, self.r; far = (reach * r) ** 2; D = [far] * (W * H); P = [((y - self.y0) * r, (z - self.z0) * r) for y, z in poly]; R = reach * r; rows = [[] for _ in range(H)]
        for (ax, ay), (bx, by) in zip(P, P[1:] + (P[:1] if closed else [])):
            dx, dy = bx - ax, by - ay; L = dx * dx + dy * dy
            if L < 1e-9: continue
            x0, x1 = max(0, int(min(ax, bx) - R)), min(W - 1, int(max(ax, bx) + R) + 1)
            for j in range(max(0, int(min(ay, by) - R)), min(H - 1, int(max(ay, by) + R) + 1) + 1):
                qy = j - ay; o = j * W; k0 = qy * dy
                for i in range(x0, x1 + 1):
                    qx = i - ax; t = (qx * dx + k0) / L; t = 0. if t < 0 else 1. if t > 1 else t; ex = qx - t * dx; ey = qy - t * dy; e = ex * ex + ey * ey
                    if e < D[o + i]: D[o + i] = e
            if not closed: continue
            lo, hi = (ay, by) if ay < by else (by, ay)
            for j in range(max(0, math.ceil(lo)), min(H, math.ceil(hi))): rows[j].append(ax + (j - ay) / dy * dx)
        out = [0.] * (W * H); s = 1 / r; sq = math.sqrt
        for j in range(H):
            o = j * W; c = sorted(rows[j]); inside = bytearray(W)
            for a, b in zip(c[::2], c[1::2]):
                a, b = max(0, math.ceil(a)), min(W, math.ceil(b))
                if b > a: inside[a:b] = b'\1' * (b - a)
            for i in range(W): d = sq(D[o + i]) * s; out[o + i] = d if inside[i] else -d
        return out
    def at(self, i, j): return self.y0 + i / self.r, self.z0 + j / self.r
    def picture(self, D, F, file, inlay=None):
        """The normals of heights F (true sizes) and what lies deep; in its fourth channel where an inlay sits"""
        W, H = self.W, self.H; k = self.r / 2; rad = 9; raw = bytearray()
        def blur(A):
            B = [0.] * (W * H); w = 2 * rad + 1
            for j in range(H):
                o = j * W; s = sum(A[o:o + rad]) + A[o] * (rad + 1)
                for i in range(W): s += A[o + min(W - 1, i + rad)] - A[o + max(0, i - rad - 1)]; B[o + i] = s / w
            C = [0.] * (W * H); s = [A * (rad + 1) + sum(B[jj * W + i] for jj in range(rad)) for i, A in enumerate(B[:W])]
            for j in range(H):
                a, b = min(H - 1, j + rad) * W, max(0, j - rad - 1) * W; s = [x + y - z for x, y, z in zip(s, B[a:a + W], B[b:b + W])]; C[j * W:(j + 1) * W] = [x / w for x in s]
            return C
        G = blur(F); sq = math.sqrt
        for j in range(H - 1, -1, -1):               # the first row of the picture is the top
            raw.append(0); o = j * W; up = W if j < H - 1 else 0; dn = W if j else 0
            for i in range(W):
                p = o + i
                if D[p] < -.12: raw += b'\x80\x80\x80\0'; continue
                a = (F[p + (1 if i < W - 1 else 0)] - F[p - (1 if i else 0)]) * k; b = (F[p + up] - F[p - dn]) * k; l = 1 / sq(a * a + b * b + 1); c = 128 + (F[p] - G[p]) * 2600; raw += bytes((int(127.5 - a * l * 127), int(127.5 - b * l * 127), 0 if c < 0 else 255 if c > 255 else int(c), int(inlay[p] * 255) if inlay else 0))
        ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        def save(name, rows, n, kind): open(name, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, kind, 0, 0, 0)) + ch(b'IDAT', zlib.compress(rows, 6)) + ch(b'IEND', b''))
        save(file, bytes(raw), 4, 6)
        # The same for Unreal: normals the way its tangents lie (across the picture and down it), and a second one with what is deep and what is inlaid
        N, M = bytearray(), bytearray(); line_ = W * 4 + 1
        for j in range(H):
            row = raw[j * line_ + 1:(j + 1) * line_]; a, b, c, d = row[0::4], row[1::4], row[2::4], row[3::4]; n = bytearray(W * 3); m = bytearray(W * 3); n[0::3] = a; n[1::3] = bytes(255 - x for x in b)
            n[2::3] = bytes(int(127.5 + 127.5 * math.sqrt(max(0., 1 - ((x - 127.5) ** 2 + (y - 127.5) ** 2) / 16129))) for x, y in zip(a, b)); m[0::3] = c; m[1::3] = d; N += b'\0' + n; M += b'\0' + m
        save(file[:-4] + '_N.png', bytes(N), 3, 2); save(file[:-4] + '_M.png', bytes(M), 3, 2)
    def solid(self, part, D, B, mat, wall, every=6, inner=None):
        """Both sides over the big heights B, cut exactly at the line, and the wall between them"""
        W, H, r = self.W, self.H, self.r; one = Part(); ids = {}; rim = Part(); rids = {}
        def grad(A, i, j): i, j = clamp(i, 1, W - 2), clamp(j, 1, H - 2); i, j = int(i), int(j); p = j * W + i; return (A[p + 1] - A[p - 1]) * r / 2, (A[p + W] - A[p - W]) * r / 2
        def val(A, x, y): i, j = min(W - 2, int(x)), min(H - 2, int(y)); a, b = x - i, y - j; p = j * W + i; return (A[p] * (1 - a) + A[p + 1] * a) * (1 - b) + (A[p + W] * (1 - a) + A[p + W + 1] * a) * b
        def corner(x, y, cut):
            k = (round(x, 2), round(y, 2))
            if k not in ids:
                qx, qy = x, y
                if cut: g = unit((0, *grad(D, x, y))); qx, qy = x + g[1] * 1.6, y + g[2] * 1.6
                h = val(B, qx, qy); Y, Z = self.at(x, y); ids[k] = one.corner((h, Y, Z), (1., 0., 0.), (0, 1, 0, 0), ((Y - self.y0) / self.wide, 1 - (Z - self.z0) / self.high)); rids[k] = (h, Y, Z, unit((0, *[-q for q in grad(D, x, y)])))
            return k
        for j in range(0, H - every, every):
            for i in range(0, W - every, every):
                c = [(i, j), (i + every, j), (i + every, j + every), (i, j + every)]; d = [D[y * W + x] for x, y in c]
                if max(d) <= 0: continue
                poly = []
                for k in range(4):
                    a, b = d[k], d[(k + 1) % 4]; p, q = c[k], c[(k + 1) % 4]
                    if a > 0: poly.append((corner(*p, False), False))
                    if (a > 0) != (b > 0):
                        lo, hi = 0., 1.
                        for _ in range(9):
                            m = (lo + hi) / 2; e = val(D, min(W - 2, p[0] + (q[0] - p[0]) * m), min(H - 2, p[1] + (q[1] - p[1]) * m))
                            if (e > 0) == (a > 0): lo = m
                            else: hi = m
                        poly.append((corner(p[0] + (q[0] - p[0]) * lo, p[1] + (q[1] - p[1]) * lo, True), True))
                for k in range(1, len(poly) - 1): one.tri(mat, *(ids[poly[q][0]] for q in (0, k, k + 1)))
                for k in range(len(poly)):
                    (a, ca), (b, cb) = poly[k], poly[(k + 1) % len(poly)]
                    if ca and cb and a != b:
                        A, B_ = rids[a], rids[b]; v = [rim.corner((x, q[1], q[2]), q[3]) for q in (A, B_) for x in (q[0], -q[0] if inner is None else inner)]; rim.tri(wall, v[0], v[1], v[3]); rim.tri(wall, v[0], v[3], v[2])
        part.both(one)
        if inner is None: return part.merge(rim)
        back = Part(); back.v = [((inner, v[0][1], v[0][2]), (-1., 0., 0.), (0, .4, 0, 0), v[3]) for v in one.v]; back.t = {wall: [(a, c, b) for a, b, c in one.t[mat]]}
        return part.both(rim).both(back)

def carve(part, frame, pieces, scoops=(), grooves=(), plates=(), touch=None):
    """A handle out of flat drawings. pieces: dict(line, mat, h(y, z) half its thickness, r how far its edge is rounded, drop how deep that goes, holes, inner)
    scoops: (line, depth, width of the slope). grooves: (line, width, depth, closed). plates: (line, raised by, pattern(y, z) or None, 1 for an inlay). Gives back the function that writes its picture"""
    S = Sheet(*frame); n = S.W * S.H; big, fine, inlay, union = [0.] * n, [0.] * n, [0.] * n, [-1.] * n
    sc = [(S.field(l, w + .06), d, w) for l, d, w in scoops]; gr = [(S.field(l, w * 2 + .02, c), w, d) for l, w, d, c in grooves]; pl = [(S.field(l, .10), up, f, i) for l, up, f, i in plates]
    for one in pieces:
        R = one['r']; D = S.field(one['line'], R + .06)
        for hole in one.get('holes', ()): h = S.field(hole, R + .06); D = [a if a < -b else -b for a, b in zip(D, h)]
        for i in range(n):
            d = D[i]
            if d < -.14: continue
            if d > union[i]: union[i] = d
            elif d <= 0: continue
            y, z = S.at(i % S.W, i // S.W); full = one['h'](y, z)
            for a, deep, w in sc:
                if a[i] > 0: t = min(1., a[i] / w); full -= deep * (1 - (1 - t) ** 2)
            drop = min(one['drop'], full * .9); t = clamp((d + .012) / (R + .012)); big[i] = full - drop + drop * math.sqrt(max(0., 1 - (1 - t) ** 2)); q = 0.
            for a, up, f, mark in pl:
                e = a[i]
                if e > -.03: k = step(-.012, .018, e); q += up * k + (f(y, z) * step(.02, .07, e) if f else 0.); inlay[i] = max(inlay[i], mark * step(-.01, .01, e))
            for a, w, deep in gr: q -= deep * step(w, w * .15, abs(a[i]))
            if touch: q += touch(y, z)
            fine[i] = big[i] + q * step(0, .05, d)
        S.solid(part, D, big, one['mat'] + '_t', one['mat'], inner=one.get('inner'))
    return S, big, lambda file: S.picture(union, fine, file, inlay)

def noise(y, z):
    def h(a, b): v = math.sin(a * 127.1 + b * 311.7) * 43758.5453; return v - math.floor(v)
    i, j = math.floor(y), math.floor(z); f, g = y - i, z - j; f, g = f * f * (3 - 2 * f), g * g * (3 - 2 * g); return lerp(lerp(h(i, j), h(i + 1, j), f), lerp(h(i, j + 1), h(i + 1, j + 1), f), g)
