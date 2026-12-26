# Tools the knives are built with: smooth skins over rows of points, plates with holes, turned parts. Plain Python, no Unreal needed.
# Axes: X thickness, Y towards the tip, Z up (the spine), cm. The middle of the hand is at 0.
# Every corner carries a colour: R an edge where paint wears off, G open (1) or down in a groove (0), B across the blade from the spine (0) to the edge (1), A along it.
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from own_models import ears, ccw, inset
TAU = math.tau
def lerp(a, b, t): return a + (b - a) * t
def clamp(x, a=0., b=1.): return a if x < a else b if x > b else x
def step(a, b, x): t = clamp((x - a) / (b - a)); return t * t * (3 - 2 * t)
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b, k=1.): return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def unit(a): l = math.sqrt(dot(a, a)); return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-12 else (0., 0., 0.)

def curve(pts):
    """A smooth line through points (t, value ...): monotone cubic, never swings past a point"""
    t = [p[0] for p in pts]; dims = len(pts[0]) - 1; ms = []
    for d in range(dims):
        y = [p[d + 1] for p in pts]; s = [(y[i + 1] - y[i]) / (t[i + 1] - t[i]) for i in range(len(t) - 1)]
        m = [s[0]] + [0 if s[i - 1] * s[i] <= 0 else 3 * (t[i + 1] - t[i - 1]) / ((2 * (t[i + 1] - t[i]) + t[i] - t[i - 1]) / s[i - 1] + (t[i + 1] - t[i] + 2 * (t[i] - t[i - 1])) / s[i]) for i in range(1, len(s))] + [s[-1]]
        ms.append((y, m))
    def f(x):
        x = clamp(x, t[0], t[-1]); i = 0
        while i < len(t) - 2 and x > t[i + 1]: i += 1
        h = t[i + 1] - t[i]; k = (x - t[i]) / h; out = []
        for y, m in ms: out.append((2 * k ** 3 - 3 * k * k + 1) * y[i] + (k ** 3 - 2 * k * k + k) * h * m[i] + (-2 * k ** 3 + 3 * k * k) * y[i + 1] + (k ** 3 - k * k) * h * m[i + 1])
        return out[0] if dims == 1 else tuple(out)
    return f
def path(pts, n=60):
    """A round line through points in the plane, by length: returns f(0..1) -> point"""
    out = []
    p = [pts[0]] + list(pts) + [pts[-1]]
    for i in range(1, len(p) - 2):
        for k in range(n):
            t = k / n; a, b, c, d = p[i - 1], p[i], p[i + 1], p[i + 2]
            out.append(tuple(.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in range(len(b))))
    out.append(tuple(pts[-1])); l = [0.]
    for a, b in zip(out, out[1:]): l.append(l[-1] + math.dist(a, b))
    def f(s):
        s = clamp(s) * l[-1]; lo, hi = 0, len(l) - 1
        while hi - lo > 1:
            m = (lo + hi) // 2
            if l[m] <= s: lo = m
            else: hi = m
        k = (s - l[lo]) / ((l[hi] - l[lo]) or 1); return tuple(lerp(a, b, k) for a, b in zip(out[lo], out[hi]))
    f.length = l[-1]; return f

class Part:
    """One piece that moves by itself: corners (place, normal, colour, uv) and triangles for each material"""
    def __init__(self): self.v, self.t = [], {}
    def corner(self, p, n, c=(0, 1, 0, 0), uv=(0, 0)): self.v.append((p, n, c, uv)); return len(self.v) - 1
    def tri(self, mat, a, b, c): self.t.setdefault(mat, []).append((a, b, c))
    def grid(self, mat, P, C=None, UV=None, loop_i=False, loop_j=False, flip=False, side=0, away=None):
        """A smooth skin over P[i][j]. loop: the last row / column goes on in the first one. side: which way it looks, 1 to the right, -1 to the left, instead of flip; away: the same for any direction"""
        if side: away = (side, 0, 0)
        if away:                                 # seen from inside a blade is drawn as its own far side: nobody notices until it is turned over
            x = 0.
            for r, q in zip(P, P[1:]):
                for a, b, c, d in zip(r, q, q[1:], r[1:]): x += dot(cross(sub(c, a), sub(d, b)), away)
            flip = x < 0
        ni, nj = len(P), len(P[0]); N = [[(0., 0., 0.)] * nj for _ in range(ni)]; quads = []
        for i in range(ni if loop_i else ni - 1):
            for j in range(nj if loop_j else nj - 1):
                k, l = (i + 1) % ni, (j + 1) % nj; a, b, c, d = P[i][j], P[k][j], P[k][l], P[i][l]; n = cross(sub(c, a), sub(d, b))
                if dot(n, n) < 1e-18: continue
                quads.append((i, j, k, l))
                for x, y in ((i, j), (k, j), (k, l), (i, l)): N[x][y] = add(N[x][y], n)
        s = -1. if flip else 1.; ids = {}
        def at(i, j):
            if (i, j) not in ids:
                n = unit(N[i][j]); ids[(i, j)] = self.corner(P[i][j], (n[0] * s, n[1] * s, n[2] * s), C[i][j] if C else (0, 1, 0, 0), UV[i][j] if UV else (P[i][j][1] / 10, P[i][j][2] / 10))
            return ids[(i, j)]
        for i, j, k, l in quads:
            a, b, c, d = at(i, j), at(k, j), at(k, l), at(i, l); pa, pb, pc, pd = P[i][j], P[k][j], P[k][l], P[i][l]
            for x, y, z, px, py, pz in ((a, b, c, pa, pb, pc), (a, c, d, pa, pc, pd)):
                if px == py or py == pz or px == pz: continue
                self.tri(mat, *((x, z, y) if flip else (x, y, z)))
        return self
    def face(self, mat, pts, n=None, c=(0, 1, 0, 0)):
        n = n or unit(cross(sub(pts[1], pts[0]), sub(pts[2], pts[0]))); ids = [self.corner(p, n, c, (p[1] / 10, p[2] / 10)) for p in pts]
        for i in range(1, len(ids) - 1): self.tri(mat, ids[0], ids[i], ids[i + 1])
    def plate(self, mat, outline, x0, x1, holes=(), ch=.05, wall=None, soft=35., rnd=2):
        """An outline in (y, z) from x0 to x1 with rounded edges, also round its holes"""
        o = ccw(outline); hs = [ccw(h)[::-1] for h in holes]
        full = [(x0 + ch * (1 - math.cos(math.pi / 2 * k / rnd)), ch * (1 - math.sin(math.pi / 2 * k / rnd))) for k in range(rnd + 1)]
        full += [(x1 - (x - x0), d) for x, d in full[::-1]]
        for line, inside in [(o, False)] + [(h, True) for h in hs]:
            sharp = []
            for i in range(len(line)):
                a, b, c = line[i - 1], line[i], line[(i + 1) % len(line)]; t = abs(math.degrees(math.atan2((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]), (b[0] - a[0]) * (c[0] - b[0]) + (b[1] - a[1]) * (c[1] - b[1])))); sharp.append(t > soft)
            rings = [(x, inset(line, d)) for x, d in full]; starts = [i for i, s in enumerate(sharp) if s]
            runs = [list(range(a, (b if b > a else b + len(line)) + 1)) for a, b in zip(starts, starts[1:] + starts[:1])] if starts else [list(range(len(line) + 1))]
            for run in runs:
                P = [[(x, ring[i % len(line)][0], ring[i % len(line)][1]) for x, ring in rings] for i in run]; m = len(rings)
                C = [[(1. if 0 < j < m - 1 and (j < rnd + 1 or j > m - rnd - 2) else 0., .55 if inside else 1., 0, 0) for j in range(m)] for _ in run]
                self.grid(wall or mat, P, C, None)
        for x, s in ((x0, -1), (x1, 1)):
            e = inset(o, ch); hh = [inset(h, ch) for h in hs]
            for t in ears(e, [h for h in hh]):
                t = ccw(t); p = [(x, a, b) for a, b in t]; self.face(mat, p if s > 0 else p[::-1], (s, 0, 0))
        return self
    def lathe(self, mat, prof, n=40, at=(0, 0, 0), axis='y', sx=1., sy=1., bump=None, soft=30., cav=None):
        """prof: (along, radius) or (along, radius, material); going up on the outside. sx, sy: oval. bump(along, turn) moves the skin out"""
        ax = {'x': lambda u, v, w: (w, u, v), '-x': lambda u, v, w: (-w, v, u), 'y': lambda u, v, w: (v, w, u), '-y': lambda u, v, w: (u, -w, v), 'z': lambda u, v, w: (u, v, w)}[axis]
        seg, cur = [], mat; runs = []
        for i, p in enumerate(prof):
            if i and i < len(prof) - 1:
                a, b, c = prof[i - 1], p, prof[i + 1]; t = abs(math.degrees(math.atan2((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]), (b[0] - a[0]) * (c[0] - b[0]) + (b[1] - a[1]) * (c[1] - b[1]))))
            else: t = 0
            seg.append(p)
            m = p[2] if len(p) > 2 else cur
            if i and (t > soft or m != cur) and i < len(prof) - 1: runs.append((cur, seg)); seg = [p]
            cur = m
        runs.append((cur, seg))
        for m, s in runs:
            if len(s) < 2: continue
            P, C = [], []
            for q in s:
                w, r = q[0], q[1]; row, col = [], []
                for k in range(n):
                    a = TAU * k / n; e = r + (bump(w, k / n) if bump else 0.); row.append(add(ax(e * sx * math.cos(a), e * sy * math.sin(a), w), at)); col.append((0, cav(w, k / n) if cav else 1, 0, 0))
                P.append(row); C.append(col)
            self.grid(m, P, C, [[(k / n * 2, q[0] / 10) for k in range(n)] for q in s], loop_j=True, flip=True)
        return self
    def torus(self, mat, at, r, sec, n=64, sx=1., sz=1., arc=(0., 1.), soft=30.):
        """A ring about the X axis. sec: its section as (outwards, sideways) points, closed"""
        a0, a1 = arc; full = a1 - a0 >= 1; m = len(sec); creases = []
        for i in range(m):
            a, b, c = sec[i - 1], sec[i], sec[(i + 1) % m]; t = abs(math.degrees(math.atan2((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]), (b[0] - a[0]) * (c[0] - b[0]) + (b[1] - a[1]) * (c[1] - b[1]))))
            if t > soft: creases.append(i)
        pts = [[(at[0] + s[1], at[1] + (r + s[0]) * sx * math.cos(TAU * lerp(a0, a1, k / n)), at[2] + (r + s[0]) * sz * math.sin(TAU * lerp(a0, a1, k / n))) for s in sec] for k in range(n if full else n + 1)]
        runs = [list(range(a, (b if b > a else b + m) + 1)) for a, b in zip(creases, creases[1:] + creases[:1])] if creases else [list(range(m + 1))]
        for run in runs: self.grid(mat, [[row[i % m] for i in run] for row in pts], None, None, loop_i=full)
        return self
    def merge(self, o, f=lambda p: p, g=None, flip=False):
        b = len(self.v); g = g or f; z = g((0, 0, 0))
        for p, n, c, uv in o.v: self.v.append((f(p), unit(sub(g(n), z)), c, uv))
        for m, ts in o.t.items(): self.t.setdefault(m, []).extend([(a + b, d + b, c + b) if flip else (a + b, c + b, d + b) for a, c, d in ts])
        return self
    def both(self, o): self.merge(o); return self.merge(o, lambda p: (-p[0], p[1], p[2]), flip=True)
    def fix(self):
        """Triangles are wound the way their normals point"""
        for m, ts in self.t.items():
            for i, (a, b, c) in enumerate(ts):
                n = cross(sub(self.v[b][0], self.v[a][0]), sub(self.v[c][0], self.v[a][0])); s = add(add(self.v[a][1], self.v[b][1]), self.v[c][1])
                if dot(n, s) < 0: ts[i] = (a, c, b)
        return self

def rounded(w, h, r, n=4):
    """A bar's section for torus and frames"""
    out = []
    for cx, cy, a in ((w - r, h - r, 0), (-w + r, h - r, 1), (-w + r, -h + r, 2), (w - r, -h + r, 3)):
        for k in range(n + 1): t = math.pi / 2 * (a + k / n); out.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return out
def ring(cy, cz, r, n=40, sy=1., sz=1.): return [(cy + r * sy * math.cos(TAU * i / n), cz + r * sz * math.sin(TAU * i / n)) for i in range(n)]
def slot(y0, y1, z0, z1, n=8):
    """A long hole with round ends"""
    r = (z1 - z0) / 2; c = (z0 + z1) / 2; return [(y1 - r + r * math.cos(math.pi * (k / n - .5)), c + r * math.sin(math.pi * (k / n - .5))) for k in range(n + 1)] + [(y0 + r + r * math.cos(math.pi * (k / n + .5)), c + r * math.sin(math.pi * (k / n + .5))) for k in range(n + 1)]

def blade(part, top, low, thick, grind, u0=0., u1=1., n=150, steel='blade', bevel='bevel', edge='edge', double=False, fuller=None, micro=.10, hollow=0., taper=(.55, 1.), us=None, topbevel=None, saw=None, end=True):
    """top(u), low(u): the spine and the cutting edge, (y, z). thick: half of it. grind(u): where the bevel starts, 0 spine .. 1 edge.
    fuller: (u0, u1, v0, v1, depth). micro: width of the honed edge in cm. hollow: how far the bevel is sunk in. topbevel(u): width of a swedge ground on the back, cm
    saw(u): how deep the back is cut away, cm, only within the swedge
    double: two edges, the ridge at grind"""
    us = us or [lerp(u0, u1, i / n) for i in range(n + 1)]
    us = sorted(set([round(u, 6) for u in us] + [round(u1 - (u1 - u0) * .06 * (k / 12) ** 2, 6) for k in range(13)]))
    def rows(u):
        T, B = top(u), low(u); w = max(math.dist(T, B), 1e-6); h = min(thick * (1 - (1 - taper[0]) * step(taper[1] * .35, 1., u) ** 1.2), w * .30); g = grind(u); m = min(micro / w, .45 * (1 - g)); blunt = 0 if double else clamp((g - .88) / .09); e = lerp(min(.045, h * .5), h * .96, blunt); z = lerp(0., h * .8, blunt)
        if double:
            half = [(0., 0., 'e'), (m, e, 'e'), (m, e, 'b'), (lerp(m, g, .5), lerp(e, h, .5) - hollow * .5, 'b'), (g - .004 / w, h, 'b')]
            return T, B, w, half + [(g + .004 / w, h, 'c'), (lerp(g, 1 - m, .5), lerp(h, e, .5) - hollow * .5, 'c'), (1 - m, e, 'c'), (1 - m, e, 'f'), (1., 0., 'f')]
        c = min(.05 / w, .1); tb = min(max(topbevel(u) / w, c), g * .9) if topbevel else c; cut = saw(u) / w if saw else 0.; h0 = lerp(h - .045 if h > .09 else h * .5, h * .3, clamp((tb - c) * w / .35))
        out = [(cut, 0., 't'), (cut, h0, 't'), (cut, h0, 'k'), (tb, h, 'k'), (tb, h, 'f')]
        a0 = out[-1][0]; depth = 0
        if fuller:
            f0, f1, v0, v1, deep = fuller; depth = deep * step(f0, f0 + .03, u) * step(f1, f1 - .03, u); v0, v1 = max(v0, a0 + .01), min(v1, g - .02)
            for k in range(13):
                a = k / 12; s = math.sin(math.pi * a) ** .6 if 0 < a < 1 else 0.
                out.append((lerp(v0, v1, a), h - depth * s, 'f'))
        out += [(max(g - .002, out[-1][0]), h, 'f'), (max(g - .002, out[-1][0]), h, 'b')]
        for k in range(1, 6): a = k / 6; out.append((lerp(g, 1 - m, a), lerp(h, e, a) - hollow * (1 - blunt) * math.sin(math.pi * a) * (h / thick), 'b'))
        out += [(1 - m, e, 'b'), (1 - m, e, 'e'), (1., z, 'e')]
        return T, B, w, out
    T, B = top(us[len(us) // 3]), low(us[len(us) // 3]); up = (0, T[0] - B[0], T[1] - B[1])      # the back looks away from the edge
    data = [rows(u) for u in us]; kinds = [r[2] for r in data[0][3]]; i = 0
    while i < len(kinds):
        j = i
        while j + 1 < len(kinds) and kinds[j + 1] == kinds[i]: j += 1
        if j > i:
            mat = {'e': edge, 'f': edge if double else steel, 'b': bevel, 'c': bevel, 'k': bevel if topbevel else steel}.get(kinds[i], steel)
            for s in (1, -1):
                P = [[(s * r[1], lerp(T[0], B[0], r[0]), lerp(T[1], B[1], r[0])) for r in rs[i:j + 1]] for T, B, w, rs in data]
                C = [[(1. if kinds[i] == 'k' else 0., 1. - (.35 * clamp((thick - r[1]) / .1) if fuller and kinds[i] == 'f' and not double else 0.), r[0], u) for r in rs[i:j + 1]] for u, (T, B, w, rs) in zip(us, data)]
                part.grid(mat, P, C, None, side=0 if kinds[i] == 't' else s, away=up)
        i = j + 1
    if end:                                      # the closed end inside the handle
        T, B, w, rs = data[0]; line = [(r[1], lerp(T[0], B[0], r[0]), lerp(T[1], B[1], r[0])) for r in rs]
        part.face(steel, line + [(-x, y, z) for x, y, z in line[::-1]], (0, -1, 0))
    return part

def grip(part, mat, mid, top, low, wide, n=120, m=48, power=2.4, bump=None, cav=None, a0=0., a1=1., ends=(True, True), side=None, s0=0., s1=1., wear=None):
    """A handle: mid(s) its line in (y, z), top/low/wide(s) how far it goes up, down and out. power: 2 round, 4 nearly square. bump(s, a, y, z) moves the skin out (a: 0..1 round it, 0 on the right side, .25 top)"""
    P, C, UV = [], [], []
    for i in range(n + 1):
        s = lerp(s0, s1, i / n); y, z = mid(s); y1, z1 = mid(min(s + .005, 1.)); y0, z0 = mid(max(s - .005, 0.)); d = math.hypot(y1 - y0, z1 - z0) or 1; ty, tz = (y1 - y0) / d, (z1 - z0) / d; ny, nz = -tz, ty
        row, col, uv = [], [], []
        for k in range(m + (0 if a1 - a0 >= 1 else 1)):
            a = lerp(a0, a1, k / m); c, q = math.cos(TAU * a), math.sin(TAU * a); up = top(s) if q > 0 else low(s); r = (abs(c) ** power + abs(q) ** power) ** (-1 / power); x, h = wide(s) * r * c, up * r * q
            e = bump(s, a, x, h) if bump else 0.; l = math.hypot(x, h) or 1; x += e * x / l; h += e * h / l
            row.append((x, y + ny * h, z + nz * h)); col.append((wear(s, a) if wear else 0., cav(s, a, x, h) if cav else 1., 0., s)); uv.append((k / m * 1.0, s))
        P.append(row); C.append(col); UV.append(uv)
    full = a1 - a0 >= 1; part.grid(mat, P, C, UV, loop_j=full, flip=False)
    for e, row in ((0, P[0]), (1, P[-1])):
        if ends[e] and full:
            y, z = mid(s1 if e else s0); y1, z1 = mid(s0 if e else s1); part.grid(mat, [row, [(0, y, z)] * len(row)], [[(0, .8, 0, 0)] * len(row)] * 2, None, loop_j=True, away=(0, y - y1, z - z1))
    return part

def scale(part, mat, up, low, x0, wall, thick, n=220, m=44, power=2.6, bump=None, cav=None, end=.06):
    """One side of a handle, carved: between two lines up(u), low(u) in (y, z) it stands wall high at its rim and swells by thick(u). bump(y, z, u, v) carves it"""
    P, C = [], []
    for i in range(n + 1):
        u = i / n; a, b = low(u), up(u); e = math.sqrt(max(0., 1 - (1 - min(1., min(u, 1 - u) / end)) ** 2)); row, col = [(x0, *a), (x0 + wall * e, *a)], [(0, .5, 0, u)] * 2
        for j in range(1, m):
            t = .5 - .5 * math.cos(math.pi * j / m); y, z = lerp(a[0], b[0], t), lerp(a[1], b[1], t); d = (1 - abs(2 * t - 1) ** power) ** (1 / 2.2); rim = step(0., .16, min(t, 1 - t)) * step(0., .05, min(u, 1 - u))
            c = bump(y, z, u, t) * rim if bump else 0.; row.append((x0 + (wall + thick(u) * d) * e + c, y, z)); col.append((0, clamp(1 + c * (cav or 10)), 0, u))
        row += [(x0 + wall * e, *b), (x0, *b)]; col += [(0, .5, 0, u)] * 2; P.append(row); C.append(col)
    one = Part().grid(mat, [r[1:-1] for r in P], [r[1:-1] for r in C]).grid(mat, [r[:2] for r in P], [r[:2] for r in C]).grid(mat, [r[-2:] for r in P], [r[-2:] for r in C])
    for i, v in enumerate(one.v):                # outwards, whichever way the lines ran
        if v[1][0] < -.05: one.v[i] = (v[0], (-v[1][0], -v[1][1], -v[1][2]), v[2], v[3])
    k = len(one.v); return part.both(one)
