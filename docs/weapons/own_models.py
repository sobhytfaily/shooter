# Our own attachments, built from exact numbers: muzzle devices, sights, grips, lights, magazines, things on the stock, charms.
#   python docs/weapons/own_models.py       writes own_models.json (geometry) and own_palette.png (colours) next to this. No Unreal needed.
# make_attachments.py makes meshes of them, attachments.js says what they are and where they go. Nothing in here comes from a bought model.
# Axes like the guns: X left, Y barrel, Z up, cm. Every model starts where it sits on the gun: sights on the rail (z = 0), muzzles on the barrel (y = 0),
# grips under the rail (z = 0, downwards), side things on a rail with z outwards. Magazines and straps are in the axes of their gun.
import json, math, os, struct, zlib
HERE = os.path.dirname(os.path.abspath(__file__))

# ---------------------------------------------------------------- colours: one small sheet, a field for each
PALETTE = dict(
    black=(20, 20, 21), rubber=(29, 30, 32), dark=(37, 39, 42), gun=(45, 47, 50), mid=(58, 61, 66), grey=(76, 81, 88), steel=(112, 119, 130), light=(158, 165, 179),
    tan=(134, 113, 80), tandark=(98, 83, 59), sand=(168, 146, 108), olive=(82, 86, 58), olivedark=(58, 61, 43), leather=(98, 64, 42), wood=(142, 82, 46), wooddark=(104, 58, 34),
    brass=(186, 142, 62), copper=(158, 88, 52), gold=(222, 170, 56), golddark=(168, 120, 38), amber=(222, 138, 34), red=(176, 34, 32), redlight=(255, 40, 32), green=(52, 210, 84),
    lens=(38, 62, 98), lensedge=(62, 100, 142), lamp=(250, 236, 190), bone=(214, 206, 184), bonedark=(158, 148, 124), white=(232, 232, 228), yellow=(250, 204, 48), orange=(236, 120, 32))
NAMES = list(PALETTE); COLS, FIELD = 8, 16
def uv(c): i = NAMES.index(c); rows = math.ceil(len(NAMES) / COLS); return ((i % COLS + .5) / COLS, (i // COLS + .5) / rows)

# ---------------------------------------------------------------- small sums
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def plus(a, b, k=1.): return (a[0] + b[0] * k, a[1] + b[1] * k, a[2] + b[2] * k)
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def unit(a): l = math.sqrt(dot(a, a)) or 1.; return (a[0] / l, a[1] / l, a[2] / l)
def mix(a, b, t): return tuple(x + (y - x) * t for x, y in zip(a, b))
def normal(p):                                   # of a flat face with any number of corners
    n = (0., 0., 0.)
    for i in range(len(p)): n = plus(n, cross(p[i], p[(i + 1) % len(p)]))
    return unit(n)
def volume(faces): return sum(dot(p[0], cross(p[i], p[i + 1])) for p in faces for i in range(1, len(p) - 1)) / 6.
def area2(o): return sum(o[i][0] * o[(i + 1) % len(o)][1] - o[(i + 1) % len(o)][0] * o[i][1] for i in range(len(o))) / 2.
def ccw(o): return list(o) if area2(o) > 0 else list(o)[::-1]
def inset(o, d):                                 # every edge of a counter-clockwise outline moved in by d
    n, out = len(o), []
    if not d: return list(o)
    for i in range(n):
        a, b, c = o[i - 1], o[i], o[(i + 1) % n]; u, v = (b[0] - a[0], b[1] - a[1]), (c[0] - b[0], c[1] - b[1]); lu, lv = math.hypot(*u), math.hypot(*v)
        nu, nv = (-u[1] / lu, u[0] / lu), (-v[1] / lv, v[0] / lv); k = 1 + nu[0] * nv[0] + nu[1] * nv[1]; k = d / max(k, .3)
        out.append((b[0] + (nu[0] + nv[0]) * k, b[1] + (nu[1] + nv[1]) * k))
    return out
def ears(outline, holes=()):                     # triangles of a flat shape, with holes
    def inside(p, a, b, c):
        s = lambda q, r: (r[0] - q[0]) * (p[1] - q[1]) - (r[1] - q[1]) * (p[0] - q[0]); return s(a, b) > -1e-9 and s(b, c) > -1e-9 and s(c, a) > -1e-9
    def meets(a, b, c, d):
        s = lambda p, q, r: (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]); return s(a, b, c) * s(a, b, d) < -1e-12 and s(c, d, a) * s(c, d, b) < -1e-12
    o = ccw(outline)
    for h in sorted((ccw(h)[::-1] for h in holes), key=lambda h: -max(p[0] for p in h)):   # a cut from each hole to the outside
        rest = [g for g in holes]; best = None
        for i, a in enumerate(o):
            for j, b in enumerate(h):
                l = math.dist(a, b)
                if best and l >= best[0]: continue
                if any(meets(a, b, r[k], r[(k + 1) % len(r)]) for r in [o] + rest for k in range(len(r))): continue
                best = (l, i, j)
        _, i, j = best; o = o[:i + 1] + h[j:] + h[:j + 1] + o[i:]
    out = []
    while len(o) > 3:
        pick = None
        for i in range(len(o)):
            a, b, c = o[i - 1], o[i], o[(i + 1) % len(o)]; k = (b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0])
            if k <= 1e-9 or any(inside(p, a, b, c) for p in o if p not in (a, b, c)): continue
            q = min(math.dist(a, b), math.dist(b, c)) / (math.dist(a, c) + 1e-6)
            if pick is None or q > pick[0]: pick = (q, i)
        if pick is None: pick = (0, min(range(len(o)), key=lambda i: abs((o[i][0] - o[i - 1][0]) * (o[(i + 1) % len(o)][1] - o[i][1]) - (o[i][1] - o[i - 1][1]) * (o[(i + 1) % len(o)][0] - o[i][0]))))
        i = pick[1]; t = [o[i - 1], o[i], o[(i + 1) % len(o)]]
        if abs(area2(t)) > 1e-9: out.append(t)
        o = o[:i] + o[i + 1:]
    return out + [o]
AXIS = {'x': lambda u, v, w: (w, u, v), '-x': lambda u, v, w: (-w, u, v), 'y': lambda u, v, w: (u, w, v), '-y': lambda u, v, w: (u, -w, v), 'z': lambda u, v, w: (u, v, w), '-z': lambda u, v, w: (u, v, -w)}
def every(n, share=.5, a=0., b=1.):              # n slots between a and b; share: how much of it is slot
    s = (b - a) / n; return [(a + s * (i + .5 - share / 2), a + s * (i + .5 + share / 2)) for i in range(n)]
def ngon(n, r, cx=0., cy=0., turn=.5, sx=1., sy=1.): return [(cx + sx * r * math.cos((i + turn) * 2 * math.pi / n), cy + sy * r * math.sin((i + turn) * 2 * math.pi / n)) for i in range(n)]
def rect(x0, x1, y0, y1, c=0.): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)] if not c else [(x0 + c, y0), (x1 - c, y0), (x1, y0 + c), (x1, y1 - c), (x1 - c, y1), (x0 + c, y1), (x0, y1 - c), (x0, y0 + c)]

# ---------------------------------------------------------------- a model: flat faces with a colour, corners counter-clockwise seen from outside
class Model:
    def __init__(self): self.faces, self.glass, self.smooth = [], [], 0   # smooth: neighbouring faces that differ by less than so many degrees are shaded as one round surface
    def solid(self, faces, cuts=None):           # faces: [colour, corners, tag]; turned outwards by their volume; cuts: tag -> slots in that face
        s = volume([f[1] for f in faces]); assert abs(s) > 1e-6, 'flat'
        for f in faces:
            slot = (cuts or {}).get(f[2]) if len(f) > 2 else None
            for c, p in (slots(f[0], f[1], s > 0, **slot) if slot else [(f[0], f[1])]):
                if len(p) < 3 or c is None: continue
                self.faces.append((c, list(p) if s > 0 else list(p)[::-1]))
        return self
    def loft(self, loops, cols, closed=False, caps=(None, None), cuts=None, open0=False):
        """Skin over loops with as many corners each. closed: the last one joins the first (a tube). caps: colours of the ends"""
        n, fs, m = len(loops[0]), [], len(loops)
        for k in range(m if closed else m - 1):
            a, b = loops[k], loops[(k + 1) % m]
            for i in range(n):
                j = (i + 1) % n; q = [a[i], a[j], b[j], b[i]]; p = [x for x, y in zip(q, q[1:] + q[:1]) if math.dist(x, y) > 1e-5]
                if len(p) < 3: continue
                if len(p) == 4 and abs(dot(normal(p[:3]), sub(p[3], p[0]))) > .004: fs += [[cols[k], [p[0], p[1], p[2]]], [cols[k], [p[0], p[2], p[3]]]]
                else: fs.append([cols[k], p, (k, i)])
        if not closed:
            for l, c, back in ((loops[0], caps[0] or cols[0], True), (loops[-1], caps[1] or cols[-1], False)):
                p = [x for x, y in zip(l, l[1:] + l[:1]) if math.dist(x, y) > 1e-5]
                if len(p) > 2: fs.append([c, p[::-1] if back else p] + (['open'] if back and open0 else []))
        s = [f for f in fs if len(f) < 3 or f[2] != 'open']
        if open0 and volume([f[1] for f in fs]) < 0: s = [[f[0], f[1][::-1]] for f in s]
        if open0: self.faces += [(f[0], f[1]) for f in s]; return self
        return self.solid(fs, cuts)
    def lathe(self, prof, n=8, axis='y', at=(0, 0, 0), turn=.5, closed=False, cuts=None, sx=1., sy=1., open0=False, end=None):
        """prof: (along, radius[, colour from here on]). Going on outside, back on the inside gives a bore. Several values as radius or along repeat round the ring"""
        c, loops, cols = 'dark', [], []; f = AXIS[axis]
        for p in prof:
            c = p[2] if len(p) > 2 else c; cols.append(c); w, r = p[0], p[1]; pick = lambda q, i: q[i % len(q)] if isinstance(q, tuple) else q
            loops.append([plus(f(pick(r, i) * sx * math.cos((i + turn) * 2 * math.pi / n), pick(r, i) * sy * math.sin((i + turn) * 2 * math.pi / n), pick(w, i)), at) for i in range(n)])
        return self.loft(loops, cols, closed, (cols[0], end or cols[-1]), cuts, open0)
    def prism(self, c, outline, a, b, axis='y', ch=0., holes=(), hole=None, at=(0, 0, 0), ends=None):
        """An outline pushed from a to b, its ends bevelled by ch. axis x: outline (y, z); y: (x, z); z: (x, y)"""
        o = ccw(outline); f = AXIS[axis]; p3 = lambda q, w: plus(f(q[0], q[1], w), at); ch = ch if isinstance(ch, (tuple, list)) else (ch, ch); fs = []
        rings = ([(a, ch[0])] if ch[0] else []) + [(a + ch[0], 0), (b - ch[1], 0)] + ([(b, ch[1])] if ch[1] else [])
        for (w0, d0), (w1, d1) in zip(rings, rings[1:]):
            p, q = inset(o, d0), inset(o, d1)
            for i in range(len(o)): j = (i + 1) % len(o); fs.append([c, [p3(p[i], w0), p3(p[j], w0), p3(q[j], w1), p3(q[i], w1)]])
        for h in holes:
            h = ccw(h)
            for i in range(len(h)): j = (i + 1) % len(h); fs.append([hole or c, [p3(h[j], a), p3(h[i], a), p3(h[i], b), p3(h[j], b)]])
        convex = not holes and all((q[0] - p[0]) * (r[1] - q[1]) - (q[1] - p[1]) * (r[0] - q[0]) >= -1e-9 for p, q, r in zip(o, o[1:] + o[:1], o[2:] + o[:2]))
        for w, d, back in ((a, ch[0], 1), (b, ch[1], 0)):
            i = inset(o, d)
            for t in ([i] if convex else ears(i, holes)): fs.append([ends or c, [p3(q, w) for q in (t[::-1] if back else t)]])
        return self.solid(fs)
    def box(self, c, lo, hi, ch=.12):
        """A block with all edges and corners bevelled"""
        lo, hi = [min(a, b) for a, b in zip(lo, hi)], [max(a, b) for a, b in zip(lo, hi)]; ch = min([ch] + [(b - a) * .45 for a, b in zip(lo, hi)])
        if not ch: return self.prism(c, rect(lo[0], hi[0], lo[2], hi[2]), lo[1], hi[1])
        side = lambda i, s: hi[i] if s > 0 else lo[i]
        def corner(s, full):                     # the corner's point on the face across axis `full`
            return tuple(side(i, s[i]) - (0 if i == full else s[i] * ch) for i in range(3))
        def face(p, out):
            p = list(p); self.faces.append((c, p if dot(normal(p), out) > 0 else p[::-1]))
        for i in range(3):
            j, k = [(1, 2), (2, 0), (0, 1)][i]
            for s in (1, -1):
                q = []
                for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1)): v = [0, 0, 0]; v[i], v[j], v[k] = s, a, b; q.append(corner(v, i))
                out = [0, 0, 0]; out[i] = s; face(q, out)
                for t in (1, -1):                # edges between face i and face j
                    e = []
                    for b, order in ((1, (i, j)), (-1, (j, i))):
                        v = [0, 0, 0]; v[i], v[j], v[k] = s, t, b; e += [corner(v, order[0]), corner(v, order[1])]
                    out = [0, 0, 0]; out[i] = s; out[j] = t; face(e, out)
        for s in [(a, b, d) for a in (1, -1) for b in (1, -1) for d in (1, -1)]: face([corner(s, 0), corner(s, 1), corner(s, 2)], s)
        return self
    def bolt(self, at, axis, r=.42, h=.22, c='steel', n=6, turn=0.):
        """A socket screw: its head stands h out of the face it sits on"""
        return self.lathe([(-.02, r, c), (h, r), (h, r * .52, 'black'), (h - .1, r * .52)], n, axis, at, turn, open0=True)
    def disc(self, c, at, axis, r, n=6, h=.012, turn=.5, sx=1., sy=1.):   # a flat mark on a face
        f = AXIS[axis]; p = [plus(f(*q, h), at) for q in ngon(n, r, turn=turn, sx=sx, sy=sy)]; out = f(0, 0, 1); self.faces.append((c, p if dot(normal(p), out) > 0 else p[::-1])); return self
    def mark(self, c, outline, axis, at=(0, 0, 0), h=.012):               # the same with any outline
        f = AXIS[axis]
        for t in ears(outline): p = [plus(f(*q, h), at) for q in t]; self.faces.append((c, p if dot(normal(p), f(0, 0, 1)) > 0 else p[::-1]))
        return self
    def sweep(self, c, path, r, n=4, closed=False, flat=(1, 0, 0), wide=None):
        """A cord along a path that lies in the plane across `flat`"""
        loops = []; m = len(path)
        for i, p in enumerate(path):
            a, b = path[i - 1] if i or closed else p, path[(i + 1) % m] if i < m - 1 or closed else p; t = unit(plus(unit(sub(p, a)), unit(sub(b, p)))); s = unit(cross(flat, t))
            k = 1 / max(.5, abs(dot(t, unit(sub(b, p) if b != p else sub(p, a)))))
            loops.append([plus(plus(p, s, r * k * math.cos((j + .5) * 2 * math.pi / n) * 1.0), flat, (wide or r) * math.sin((j + .5) * 2 * math.pi / n)) for j in range(n)])
        return self.loft(loops, [c] * m, closed)
    def pane(self, pts): self.glass.append(list(pts)); return self
    def add(self, m, at=(0, 0, 0), rx=0., ry=0., rz=0., size=1., mirror=None):
        """Another model in here: sized, mirrored (x, y or z), turned (degrees, about x, then y, then z), moved"""
        s = size if isinstance(size, (tuple, list)) else (size,) * 3; a, b, g = (math.radians(q) for q in (rx, ry, rz))
        def go(p):
            x, y, z = (p[i] * s[i] * (-1 if mirror == 'xyz'[i] else 1) for i in range(3))
            y, z = y * math.cos(a) - z * math.sin(a), y * math.sin(a) + z * math.cos(a); x, z = x * math.cos(b) + z * math.sin(b), -x * math.sin(b) + z * math.cos(b)
            return plus((x * math.cos(g) - y * math.sin(g), x * math.sin(g) + y * math.cos(g), z), at)
        self.faces += [(c, [go(q) for q in (p[::-1] if mirror else p)]) for c, p in m.faces]; self.glass += [[go(q) for q in p] for p in m.glass]; return self
    def both(self, m): return self.add(m).add(m, mirror='x')
def slots(c, q, outwards, u=((.3, .7),), v=((.2, .8),), depth=.3, floor='black', wall=None, ch=0.):
    """A four-sided face with sunken slots; u, v: from..to in shares of its sides; ch: their corners cut by so much (half the width gives round ends)"""
    n = normal(q); inn = tuple(-k * depth * (1 if outwards else -1) for k in n); P = lambda a, b: mix(mix(q[0], q[1], a), mix(q[3], q[2], a), b); out = []
    def cell(u0, u1, v0, v1, col=c, d=False):
        if u1 - u0 < 1e-6 or v1 - v0 < 1e-6: return None
        p = [P(u0, v0), P(u1, v0), P(u1, v1), P(u0, v1)]
        if d and ch: p = [mix(a, b, min(.499, ch / math.dist(a, b)) if t else 1 - min(.499, ch / math.dist(a, b))) for a, b in zip(p, p[1:] + p[:1]) for t in (1, 0)]   # eight corners
        out.append((col, [plus(x, inn) for x in p] if d else p)); return p
    us = [0.] + [k for s in u for k in s] + [1.]; vs = [0.] + [k for s in v for k in s] + [1.]
    for i in range(len(us) - 1):
        if i % 2 == 0: cell(us[i], us[i + 1], 0, 1); continue
        for j in range(len(vs) - 1):
            p = cell(us[i], us[i + 1], vs[j], vs[j + 1], floor if j % 2 else c, bool(j % 2))
            if j % 2 and p:
                for k, a in enumerate([P(us[i], vs[j]), P(us[i + 1], vs[j]), P(us[i + 1], vs[j + 1]), P(us[i], vs[j + 1])] if len(p) == 8 else ()): out.append((c, [a, p[2 * k], p[2 * k - 1]]))
                for k in range(len(p)):
                    if len(p) == 4 and ((k == 0 and vs[j] == 0) or (k == 2 and vs[j + 1] == 1) or (k == 3 and us[i] == 0) or (k == 1 and us[i + 1] == 1)): continue   # open towards the next face
                    a, b = p[k], p[(k + 1) % len(p)]; out.append((wall or 'black', [a, b, plus(b, inn), plus(a, inn)]))
    return out

MODELS = {}
def model(f): m = Model(); f(m); MODELS['UA_' + f.__name__] = m; return f
def named(n, m): MODELS['UA_' + n] = m; return m

# ================================================================ muzzle: y = 0 slides over the barrel's end, the gun's own muzzle (to y = 5.9, r 1.64) stays inside
BACK = [(.5, 1.0, 'black'), (0, 1.15, 'grey')]
def ring(y, r, c, w=.14, d=.1): return [(y, r, 'black'), (y, r - d), (y + w, r - d), (y + w, r, c)]      # a fine line round a body of colour c
def neck(m, r=1.94, long=1.4, c='grey', n=6): m.lathe(BACK + [(0, r - .14, c), (.14, r), (long, r)], n, turn=0.)    # the end on the barrel, flat for a wrench
def bore(y, r, c='black', deep=1.4, hole=.52): return [(y, r, c), (y - .45, hole + .55, 'mid'), (y - .1, hole + .3, 'grey'), (y - .1, hole, 'black'), (y - deep, hole)]     # a sunken face with a cone round the hole
def pits(m, n, y, r, size=.14, turn=0.):         # a ring of small holes in a front face
    for i in range(n): a = 2 * math.pi * (i + turn) / n; m.disc('black', (r * math.cos(a), y, r * math.sin(a)), 'y', size, 8)
def pills(n, step, u=(.12, .88), v=((.1, .9),), k=2, first=0, **more): return {(k, i): dict(u=(u,), v=v, **more) for i in range(first, n, step)}    # sunken slots with round ends in every step-th side of ring k
@model
def Silencer_02(m):                              # the heavy one: a fat first chamber behind a ratchet, then a slotted sleeve round the second and a deep front cap
    m.smooth = 34; neck(m)
    m.lathe([(1.1, 1.3, 'dark'), (1.1, (2.05, 2.05, 1.9)), (1.3, (2.36, 2.36, 2.08), 'mid'), (2.7, (2.36, 2.36, 2.08)), (2.9, (2.05, 2.05, 1.9), 'black'), (3.2, 1.95)], 36)
    m.lathe([(3.1, 1.6, 'black'), (3.1, 2.4, 'gun'), (3.5, 2.92), (8.15, 2.92, 'copper'), (8.25, 2.88, 'gun'), (8.7, 2.5, 'black'), (9.2, 2.3)], 24, cuts=pills(24, 3, (.0001, .9999), ((.12, .84),), depth=.14, floor='dark', wall='dark'))
    m.lathe([(8.9, 2.2, 'black'), (8.9, 2.5, 'dark'), (9., 2.6), (19.7, 2.6), (19.8, 2.5), (19.8, 2.2, 'black'), (20.4, 2.2)], 24,
        cuts=pills(24, 6, (.14, .86), every(4, .72, .03, .97), depth=.42, ch=.21) | pills(24, 6, (.14, .86), every(3, .64, .12, .88), first=3, depth=.42, ch=.21))
    m.lathe([(20.1, 2., 'black'), (20.1, 2.55, 'mid'), (20.3, 2.78)] + ring(21., 2.78, 'mid') + [(23.2, 2.78), (23.5, 2.5), (23.5, 1.98, 'dark')] + bore(22.6, 1.8, 'black', 2.), 24); pits(m, 6, 23.5, 2.24, .13)
@model
def Silencer_01(m):                              # the standard one: a slim smooth tube of welded chambers, a waist, a small cap
    m.smooth = 34; neck(m, 1.92, 1.4)
    m.lathe([(1.2, 1.3, 'dark'), (1.2, 2.), (1.35, 2.12, 'gun'), (3.2, 2.1, 'dark'), (3.5, 1.85), (4., 1.85), (4.3, 2.1)] + [p for y in (6.6, 8.9, 11.2, 13.5, 15.8) for p in ring(y, 2.1, 'dark', .1, .07)] + [(18.3, 2.1, 'black'), (18.3, 1.95), (18.55, 1.95), (18.55, 2.1, 'mid'), (20.7, 2.1), (21.1, 1.75), (21.1, 1.45, 'dark')] + bore(20.8, 1.35, 'black', 1.6), 20,
        cuts=pills(20, 2, v=((.16, .84),), depth=.16, ch=.12))
@model
def Silencer_Slim(m):                            # thin and long: cooling fins at the back, a bare tube, a small nose
    m.smooth = 34; neck(m, 1.92, 1.1); fin = lambda y: [(y, 1.98), (y + .1, 2.04), (y + .28, 2.04), (y + .38, 1.98, 'black'), (y + .38, 1.7), (y + .72, 1.7), (y + .72, 1.98, 'gun')]
    m.lathe([(1., 1.3, 'gun'), (1., 1.9), (1.15, 1.98)] + [p for i in range(6) for p in fin(1.5 + i * .72)] + [(6., 1.98), (6.6, 1.6, 'dark'), (15.9, 1.6)] + ring(15.9, 1.6, 'mid', .16, .08) + [(16.3, 1.6), (16.6, 1.74), (18.3, 1.74), (19, 1.35), (19, 1.05, 'dark')] + bore(18.75, .98, 'black', 1.2, .5), 20)
def hexed(r, y, c=.62):                          # a six-sided loop with cut corners
    s = [(r / math.cos(math.pi / 6) * math.cos(math.pi / 3 * i), r / math.cos(math.pi / 6) * math.sin(math.pi / 3 * i)) for i in range(6)]; k = c / (r / math.cos(math.pi / 6)); return [(*[a + (b - a) * t for a, b in zip(p, s[(i + d) % 6])][:1], y, p[1] + (s[(i + d) % 6][1] - p[1]) * t) for i, p in enumerate(s) for d, t in ((-1, k), (1, k))]
@model
def Silencer_Hex(m):                             # six flat sides between round black ends
    neck(m, 1.94, 1.4)
    m.lathe([(1.2, 1.2, 'black'), (1.2, 2.05), (1.35, 2.18, 'dark'), (2.5, 2.18)], 24)
    g = lambda y: [(y, 2.42, 'black'), (y, 2.2, 'black'), (y + .3, 2.2, 'black'), (y + .3, 2.42, 'tan')]; at = [(2.4, 2.1, 'tan'), (2.7, 2.42, 'tan')] + g(4.2) + g(5.) + g(18.) + g(18.8) + [(20.5, 2.42, 'tan'), (20.8, 2.1, 'tan')]
    m.loft([hexed(r, y, .62 * r / 2.42) for y, r, _ in at], [c for *_, c in at], cuts={(9, i): dict(u=((.2, .8),), v=((.06, .47), (.53, .94)), depth=.2, floor='black', wall='tandark', ch=.42) for i in range(1, 12, 2)})
    m.lathe([(20.6, 1.2, 'black'), (20.6, 2.05), (20.8, 2.15, 'dark'), (21.8, 2.15), (22.2, 1.8), (22.2, 1.4, 'black')] + bore(21.8, 1.3, 'black', 1.4), 24)
@model
def Silencer_Can(m):                             # short and fat: a grip of flutes, a front face full of holes
    m.smooth = 34; neck(m, 1.94, 1.2)
    m.lathe([(1., 1.3, 'mid'), (1., 2.3), (1.5, 2.9), (2.4, 2.9, 'black'), (2.4, 2.7), (2.7, 2.7)], 36)
    m.lathe([(2.6, 2.4, 'black'), (2.6, (3., 3., 2.9)), (2.9, (3.22, 3.22, 2.98), 'gun'), (8.6, (3.22, 3.22, 2.98)), (8.9, (3., 3., 2.9), 'black'), (9.2, 2.7)], 36)
    m.lathe([(8.9, 2.4, 'black'), (8.9, 3.), (9.1, 3.22, 'mid')] + ring(9.9, 3.22, 'mid') + [(11.9, 3.22), (12.5, 2.75), (12.5, 1.5, 'black'), (12.2, 1.45)] + bore(12.2, 1.4, 'black', 1.8)[1:], 36); pits(m, 10, 12.5, 2.12, .3)
@model
def Silencer_Fluted(m):                          # the long one: flutes that wind round it
    m.smooth = 34; neck(m, 1.94, 1.3)
    m.lathe([(1.1, 1.3, 'mid'), (1.1, 2.0), (1.3, 2.12), (3.5, 2.12, 'brass'), (3.62, 2.12, 'mid'), (3.9, 2.12), (4.1, 1.95, 'black'), (4.4, 1.8)], 24, cuts=pills(24, 3, v=((.2, .8),), depth=.16, ch=.12))
    n, rows = 32, 21; r = lambda i, t: 2.32 - .42 * min(1., t * 14, (1 - t) * 14) * (i % 4 > 1)
    m.loft([[(r(i, t) * math.cos(a), 4.2 + 19.4 * t, r(i, t) * math.sin(a)) for i in range(n) for a in [2 * math.pi * (i + (.0, .1, 0, .1)[i % 4]) / n + t * 2.2]] for t in (k / (rows - 1) for k in range(rows))], ['gun'] * rows, caps=('black', 'black'))
    m.lathe([(23.4, 1.6, 'black'), (23.4, 1.95), (23.7, 2.12, 'mid')] + ring(24.4, 2.12, 'mid') + [(27.3, 2.12), (27.9, 1.65), (27.9, 1.3, 'dark')] + bore(27.6, 1.2, 'black', 1.6), 24)
@model
def MuzzleBrake_01(m):                           # two jaws, two arrow shaped windows through the sides
    neck(m, 1.94, 1.1); m.lathe([(.9, 1.3, 'mid'), (.9, 1.95), (1.05, 2.08), (1.8, 2.08), (2., 1.9), (2., 1.3)], 24).lathe([(1.9, 1.7, 'black'), (6.05, 1.7), (6.05, .6), (5.2, .55)], 20)
    arrow = lambda y: [(y, -1.1), (y + .85, -1.1), (y + 1.35, 0.), (y + .85, 1.1), (y, 1.1), (y + .5, 0.)]
    m.prism('gun', [(1.8, -1.65), (2.25, -2.1), (6.5, -2.1), (8.5, -2.3), (8.8, -2.1), (8.35, -1.5), (7.1, -1.15), (6.35, 0.), (7.1, 1.15), (8.35, 1.5), (8.8, 2.1), (8.5, 2.3), (6.5, 2.1), (2.25, 2.1), (1.8, 1.65)], -1.98, 1.98, 'x', .3, [arrow(2.5), arrow(4.25)], 'dark')
    for y in (3.0, 4.2, 5.4):
        for s, a in ((1, 'z'), (-1, '-z')): m.mark('black', rect(-.85, .85, y - .19, y + .19, .15), a, (0, 0, s * 2.1))
@model
def MuzzleBrake_02(m):                           # six fingers that wind round the bore
    m.smooth = 34; neck(m, 1.92, .9); m.lathe([(.7, 1.3, 'mid'), (.7, 1.88), (.85, 2.02), (1.7, 2.02)] + ring(1.7, 2.02, 'mid', .12, .08) + [(2.1, 2.02), (2.25, 1.9, 'black'), (2.25, 1.7), (6.05, 1.7), (6.05, .6), (5.2, .55)], 24)
    for k in range(6):
        w = lambda y: 60 * k + (y - 2.) * 8; at = lambda r, d, y: (r * math.cos(math.radians(w(y) + d)), y + (.0 if y < 7 else -.012 * (d + 20)), r * math.sin(math.radians(w(y) + d)))
        m.loft([[at(r, d, y) for r, d in ((2.05 - e, -21), (2.08 - e, 0), (2.05 - e, 21), (1.55, 18), (1.55, -18))] for y, e in ((2., 0), (3.1, 0), (4.2, 0), (5.3, 0), (6.4, 0), (7.35, 0), (7.6, .16))], ['gun'] * 5 + ['mid'] * 2, caps=('gun', 'mid'))
@model
def MuzzleBrake_04(m):                           # a long cage with slots
    m.smooth = 34; m.lathe([(.3, .9, 'black'), (-.5, .95, 'grey'), (-.5, 1.46), (-.36, 1.58), (.6, 1.58)], 6, turn=0.)
    m.lathe([(.4, 1.0, 'mid'), (.4, 1.44), (.55, 1.54), (1.3, 1.54)] + ring(1.3, 1.54, 'gun', .12, .07) + [(1.6, 1.54), (8.9, 1.54, 'mid'), (9.25, 1.34), (9.5, 1.34), (10., 1.56), (10.55, 1.56), (10.8, 1.38), (10.8, 1.0, 'black'), (9.4, .55), (8.4, .5)], 20, cuts=pills(20, 4, (.02, .98), ((.05, .66), (.74, .95)), 8, depth=.17, ch=.2))
@model
def Comp_Linear(m):                              # a wide sleeve that throws everything forward
    m.smooth = 34; neck(m, 1.92, 1.1)
    m.lathe([(.9, 1.3, 'mid'), (.9, 1.8), (1.05, 1.94)] + ring(1.9, 1.94, 'mid', .12, .08) + [(2.7, 1.94), (3.5, 2.48, 'gun'), (3.9, 2.55), (8.1, 2.55, 'mid'), (8.4, 2.62), (8.6, 2.62), (8.7, 2.5), (8.7, 2.2, 'dark'), (6.1, 2.04, 'black'), (6.1, 1.25, 'grey'), (7.7, .98), (7.8, .9), (7.8, .62, 'black'), (6.8, .55)], 24, cuts=pills(24, 3, (.06, .94), every(3, .66, .07, .93), 9, depth=.24, ch=.18))
@model
def Brake_Ported(m):                             # a block with three slanted chambers
    neck(m, 1.92, 1.2); m.lathe([(1., 1.3, 'mid'), (1., 1.8), (1.15, 1.95), (2., 1.95), (2.2, 1.8), (2.2, 1.3)], 24).lathe([(2.1, 1.7, 'black'), (6.05, 1.7), (6.05, .9), (9., .9)], 20)
    slant = lambda y: [(y - .28, -1.12), (y + .82, -1.12), (y + 1.46, 1.12), (y + .36, 1.12)]
    m.prism('gun', [(2.1, -1.3), (2.6, -1.85), (8.9, -1.85), (9.1, -1.65), (9.1, 1.65), (8.9, 1.85), (2.6, 1.85), (2.1, 1.3)], -2.05, 2.05, 'x', .32, [slant(2.9), slant(4.75), slant(6.6)], 'dark')
    m.prism('mid', rect(-1.95, 1.95, -1.75, 1.75, .5), 9., 9.6, 'y', (.05, .22)).lathe([(9.5, 1.25, 'grey'), (9.9, 1.05), (9.9, .7, 'black'), (9.2, .62)], 20, open0=True)
    for x in (-1.45, 1.45):
        for z in (-1.25, 1.25): m.disc('black', (x, 9.6, z), 'y', .16, 8)
    for y in (3.6, 5.45, 7.3): m.mark('black', rect(-.95, .95, y - .2, y + .2, .16), 'z', (0, 0, 1.85))
@model
def Breacher(m):                                 # teeth to stand it against a door
    m.smooth = 30; neck(m, 1.94, 1.2)
    m.lathe([(1., 1.3, 'mid'), (1., 1.94), (1.2, 2.06), (2.5, 2.06)] + ring(2.5, 2.06, 'mid') + [(2.9, 2.06), (3.4, 2.5, 'gun'), (8.5, 2.5, 'mid'), ((8.8, 9.3, 9.3, 8.8), 2.5), ((8.9, 10.6, 10.6, 8.9), 2.4, 'grey'), ((8.9, 10.6, 10.6, 8.9), 2.12, 'dark'), (7.2, 1.95, 'black'), (7.2, 1.1, 'mid'), (6.9, .8), (6.9, .6, 'black'), (6., .55)], 32,
        cuts=pills(32, 4, (.0001, .9999), ((.1, .5), (.62, .84)), 9, first=1, depth=.24))
@model
def Hider_Prong(m):
    m.lathe(BACK + [(0, 1.45, 'mid'), (.2, 1.6), (1.1, 1.6), (1.2, 1.5, 'dark'), (3.4, 1.5), (3.5, 1.62, 'mid'), (4.6, 1.62), (5.3, 1.35, 'dark'), (5.3, .8, 'black'), (4.6, .75)], 12,
        cuts={(5, i): dict(u=((.001, .999),), v=((.12, .88),), depth=.14, floor='grey', wall='grey') for i in (2, 8)})
    for k in range(3):
        a = 90 + 120 * k; at = lambda r, d: (r * math.cos(math.radians(a + d)), r * math.sin(math.radians(a + d)))
        m.loft([[(*at(r, d)[:1], y + (.5 if d < 0 else -.1) * (y > 9) * (1 if abs(d) > 20 else .6), at(r, d)[1]) for r, d in ((1.62, -33), (1.7, -11), (1.7, 11), (1.62, 33), (.98, 30), (.98, -30))] for y in (4.4, 9.2, 10.3)], ['gun', 'steel'], caps=('gun', 'steel'))
@model
def Shroud(m):
    m.lathe([(.6, 1.0, 'black'), (0, 1.2, 'dark'), (0, 2.1), (.35, 2.4), (1.9, 2.4, 'black'), (1.9, 2.25), (2.3, 2.25), (2.3, 2.4, 'gun'), (15.7, 2.4, 'black'), (15.7, 2.25), (16.1, 2.25), (16.1, 2.4, 'dark'), (17.2, 2.4), (17.6, 2.15, 'grey'), (17.6, 1.8, 'black'), (16.6, 1.75, 'mid'), (16.6, 1.15, 'steel'), (17.3, 1.05), (17.3, .7, 'black'), (16.6, .6)], 10,
        cuts={(7, i): dict(u=((.2, .8),), v=every(5, .68, .02, .98) if i % 2 else every(4, .68, .1, .9), depth=.35) for i in range(10)})
@model
def Brake_Cone(m):
    rib = lambda y: [(y, 2.1), (y + .55, 2.1, 'black'), (y + .55, 1.8), (y + .95, 1.8, 'gun')]
    m.lathe(BACK + [(0, 1.5, 'mid'), (.2, 1.65), (1.4, 1.65), (1.6, 1.5, 'gun')] + rib(1.9) + rib(2.85) + rib(3.8) + [(4.75, 2.1), (5.9, 2.1), (6.3, 1.7, 'dark'), (9.6, 2.85), (10.4, 2.85, 'grey'), (10.7, 2.7), (10.7, 2.4, 'dark'), (7.4, 1.1, 'black'), (6.8, .7)], 10)
    for s in (1, -1): m.box('mid', (s * 1.9, 4.9, -.35), (s * 2.35, 5.8, .35), .08)

# ================================================================ sights: z = 0 on the rail
def foot(m, y0, y1, c='dark', top=1.1, w=2.0, bolts=(), nut=None):
    """Claws round the rail and a block on it"""
    m.prism(c, [(-w + .1, -.72), (-1.25, -.72), (-1.1, -.45), (-1.1, .05), (1.1, .05), (1.1, -.45), (1.25, -.72), (w - .1, -.72), (w, -.5), (w, top - .3), (w - .3, top), (-w + .3, top), (-w, top - .3), (-w, -.5)], y0, y1, 'y', .12)
    for y in bolts: m.bolt((-w, y, .15), '-x', .46, .2, 'grey', 12)
    if nut is not None: m.lathe([(-.05, .62, 'mid'), (.12, (.8, .74)), (.5, (.8, .74)), (.62, .62), (.62, .24, 'black'), (.48, .24)], 36, 'x', (w, nut, .15), open0=True)
def window(m, c, outer, inner, y0, y1, ch=.14, inside=None, lean=0., brow=0.):
    """A frame to look through: both outlines (x, z) with as many corners; lean: the top further forward; brow: the front top edge reaches further"""
    o, i = ccw(outer), ccw(inner); zs = [p[1] for p in o]; lo, hi = min(zs), max(zs); at = lambda p, y, f: (p[0], y + lean * (p[1] - lo) / (hi - lo) + (brow * max(0., (p[1] - lo) / (hi - lo) - .5) * 2 if f else 0), p[1])
    a, b = inset(o, ch), inset(i, -ch); g = inside or c
    m.loft([[at(p, y0 + ch, 0) for p in o], [at(p, y1 - ch, 1) for p in o], [at(p, y1, 1) for p in a], [at(p, y1, 1) for p in b], [at(p, y1 - ch, 1) for p in i], [at(p, y0 + ch, 0) for p in i], [at(p, y0, 0) for p in b], [at(p, y0, 0) for p in a]], [c, c, c, g, g, g, c, c], closed=True)
    y = (y0 + y1) / 2; m.pane([(p[0], y + lean * (p[1] - lo) / (hi - lo), p[1]) for p in i])
def rounded(x0, x1, z0, z1, r, n=3, low=None):   # a frame's outline with round corners; low: the lower corners have their own radius
    o = []
    for cx, cz, a, q in ((x1, z0, -90, low), (x1, z1, 0, None), (x0, z1, 90, None), (x0, z0, 180, low)):
        k = r if q is None else q
        o += [(cx + (-k if cx == x1 else k) + k * math.cos(math.radians(a + 90 * i / n)), cz + (-k if cz == z1 else k) + k * math.sin(math.radians(a + 90 * i / n))) for i in range(n + 1)]
    return o
def dial(m, at, axis, r, h, c='mid', n=36, mark='grey'):     # a knob with a ribbed rim and a slot for a coin
    m.lathe([(-.3, r * .86, c), (.06, r * .86, 'black'), (.12, r * .86, c), (.12, (r, r * .94)), (h - .1, (r, r * .94)), (h, r * .86)], n, axis, at, open0=True)
    f = AXIS[axis]; q = [plus(f(u, v, h + .012), at) for u, v in rect(-r * .55, r * .55, -.07, .07)]; m.faces.append((mark, q if dot(normal(q), f(0, 0, 1)) > 0 else q[::-1]))
@model
def Reddot_01(m):                                # the small closed tube on a slim riser
    m.smooth = 33; foot(m, -3.0, 3.0, 'dark', 1.0, 1.9, (-1.7, 1.7), 0.); c = (0, 0, 4.65)
    m.prism('gun', [(-1.5, .9), (1.5, .9), (1.35, 1.5), (.95, 2.2), (1.05, 3.2), (-1.05, 3.2), (-.95, 2.2), (-1.35, 1.5)], -2.4, 2.4, 'y', .2, [], None)
    for s, a in ((-1, '-x'), (1, 'x')): m.mark('black', rect(-1.5, 1.5, 1.72, 2.1, .16), a, (s * 1.24, 0, 0))
    m.lathe([(-3.4, 1.42, 'black'), (-3.4, 1.62, 'mid'), (-3.26, 1.76), (-2.7, 1.76)] + ring(-2.7, 1.76, 'gun', .14, .08) + [(2.5, 1.76)] + ring(2.5, 1.76, 'mid', .14, .08) + [(3.26, 1.76), (3.4, 1.62), (3.4, 1.42, 'black'), (3., 1.36), (-3., 1.36)], 36, 'y', c, closed=True)
    m.prism('gun', rounded(-1.15, 1.15, -1.3, 1.3, .35, 2), 1.5, 1.92, 'z', (0, .12), at=(0, 0, 4.65)); dial(m, (0, 0, 6.5), 'z', .72, .42)
    m.prism('gun', rounded(-1.15, 1.15, -1.0, 1.0, .35, 2), 1.45, 1.95, '-x', (0, .12), at=(0, 0, 4.65)); dial(m, (-1.88, 0, 4.65), '-x', .98, .72)
    m.prism('gun', rounded(-.9, .9, -.8, .8, .3, 2), 1.45, 1.85, 'x', (0, .1), at=(0, 0, 4.65)); dial(m, (1.8, 0, 4.65), 'x', .6, .3)
    for y in (-2.9, 2.9): m.pane([(p[0], y, p[1] + 4.65) for p in ngon(24, 1.37)])
@model
def Reddot_02(m):                                # a long low deck, one wide round window at its front
    m.smooth = 33; foot(m, -6.0, 5.0, 'dark', 1.1, 2., (-4.4, 3.4), -.6)
    m.prism('gun', [(-7.87, 1.75), (-7.4, 1.15), (4.9, 1.05), (5.2, 1.4), (5.2, 2.6), (3.6, 2.75), (2.6, 2.3), (-3.4, 2.2), (-4.2, 2.75), (-7.2, 2.75), (-7.87, 2.3)], -2.35, 2.35, 'x', .34)
    window(m, 'gun', rounded(-2.72, 2.72, 1.6, 6.45, 1.35, 4, .7), rounded(-2.35, 2.35, 3.0, 6.08, 1.15, 4, .6), 3.5, 5.0, .12, 'dark', .2)
    m.both(Model().prism('dark', [(-3.2, 2.0), (3.9, 2.0), (3.9, 5.1), (3.6, 5.2)], 2.3, 2.62, 'x', .1))
    dial(m, (0, -5.6, 2.75), 'z', 1.15, .42); m.box('black', (-.9, -2.6, 2.1), (.9, 1.4, 2.3), .06).disc('redlight', (0, .6, 2.31), 'z', .16, 10)
    for y in (-1.8, -1.1, -.4): m.mark('dark', rect(-.6, .6, y - .12, y + .12), 'z', (0, 0, 2.31))
    for s, a in ((-1, '-x'), (1, 'x')): m.mark('black', rect(-6.9, -4.4, 1.85, 2.05, .09), a, (s * 2.35, 0, 0)).bolt((s * 2.35, 2.6, 1.7), a, .3, .08, 'grey', 12)
@model
def Reddot_03(m):                                # a square window under a hood, the battery in front, buttons behind
    m.smooth = 30; foot(m, -5.6, 8.0, 'dark', 1.15, 2.05, (-3.4, 6.2), 1.4)
    m.prism('dark', [(-6.4, 1.5), (-6.1, 1.05), (9., 1.05), (9.4, 1.5), (9.4, 3.0), (8.9, 3.6), (4.6, 3.6), (4., 3.0), (-5.2, 3.0), (-6.1, 3.0), (-6.4, 2.7)], -2.45, 2.45, 'x', .32)
    window(m, 'gun', rounded(-3.1, 3.1, 1.6, 8.5, .95, 3, .5), rounded(-2.42, 2.42, 3.45, 7.72, .55, 3, .4), -4.6, 2.6, .18, 'dark', .3, 1.1)
    side = Model().prism('gun', [(-4.4, 1.5), (4.4, 1.5), (4.6, 2.2), (3.7, 4.2), (3., 6.9), (2.4, 7.5), (-3.2, 7.5), (-4., 6.9), (-4.4, 5.)], 3.0, 3.3, 'x', .14)
    side.mark('black', [(-3.4, 6.5), (-3.4, 5.9), (2.2, 5.9), (2.0, 6.5)], 'x', (3.3, 0, 0)).mark('dark', [(-3.4, 5.4), (-3.4, 4.8), (2.5, 4.8), (2.32, 5.4)], 'x', (3.3, 0, 0))
    for y, z in ((-3.5, 2.4), (3.4, 2.4)): side.bolt((3.3, y, z), 'x', .32, .1, 'grey', 12)
    m.both(side); m.lathe([(-.1, 1.05, 'mid'), (.15, 1.05), (.25, .95)], 24, 'y', (0, 9.4, 2.3), open0=True).box('black', (-.6, 9.6, 2.22), (.6, 9.66, 2.38), 0)
    for x in (-1.1, 1.1): m.lathe([(-.1, .62, 'mid'), (.14, .62), (.22, .52)], 16, '-y', (x, -6.4, 2.25), open0=True)
    for y in (5.4, 6.2, 7., 7.8): m.mark('black', rect(-1.5, 1.5, y - .13, y + .13, .1), 'z', (0, 0, 3.6))
@model
def Reddot_04(m):                                # an open reflex with a cut hood that runs back in two wings
    m.smooth = 30; foot(m, -4.4, 4.2, 'dark', 1.0, 1.95, (-2.8, 2.8), 0.)
    m.prism('gun', [(-5.94, 1.35), (-5.6, .95), (4.2, .95), (4.5, 1.3), (4.5, 2.2), (1.4, 2.2), (.6, 1.8), (-1.6, 1.75), (-2.4, 2.3), (-5.4, 2.3), (-5.94, 1.9)], -2.3, 2.3, 'x', .3)
    o = [(-1.9, 1.2), (1.9, 1.2), (2.72, 1.9), (2.72, 4.6), (2.3, 5.45), (1.6, 5.87), (1.1, 5.87), (.8, 5.62), (-.8, 5.62), (-1.1, 5.87), (-1.6, 5.87), (-2.3, 5.45), (-2.72, 4.6), (-2.72, 1.9)]; i = [(-1.7, 2.35), (1.7, 2.35), (2.25, 2.8), (2.25, 4.45), (1.9, 5.05), (1.5, 5.3), (1.1, 5.32), (.8, 5.32), (-.8, 5.32), (-1.1, 5.32), (-1.5, 5.3), (-1.9, 5.05), (-2.25, 4.45), (-2.25, 2.8)]
    window(m, 'gun', o, i, 2.0, 4.2, .12, 'dark', .15, .2)
    m.both(Model().prism('gun', [(-4.4, 1.5), (3.2, 1.5), (3.2, 4.3), (2.3, 4.3), (-.6, 2.7), (-3.6, 2.45)], 2.2, 2.6, 'x', .12))
    dial(m, (0, -3.9, 2.3), 'z', .95, .3); m.box('black', (-.5, -.9, 1.7), (.5, .5, 1.86), .05).disc('redlight', (0, .1, 1.87), 'z', .15, 10)
    for y in (-3.4, -2.6): m.mark('black', rect(y - .24, y + .24, 1.72, 2.1, .1), 'x', (2.6, 0, 0)).mark('black', rect(y - .24, y + .24, 1.72, 2.1, .1), '-x', (-2.6, 0, 0))
@model
def Reddot_05(m):                                # tiny, for a slide
    m.smooth = 30; m.prism('dark', [(-2.75, -.26), (2.75, -.26), (2.75, .5), (-2.75, .5)], -1.55, 1.55, 'x', .1)
    m.prism('gun', [(-2.8, .75), (-2.6, .4), (2.6, .4), (2.8, .7), (2.8, 1.9), (1.2, 1.9), (.7, 1.45), (-.6, 1.4), (-1.1, 1.75), (-2.4, 1.75), (-2.8, 1.4)], -1.68, 1.68, 'x', .2)
    o = [(-1.2, .9), (1.2, .9), (1.79, 1.4), (1.79, 4.45), (1.5, 5.), (1.12, 5.29), (.8, 5.29), (.6, 5.12), (-.6, 5.12), (-.8, 5.29), (-1.12, 5.29), (-1.5, 5.), (-1.79, 4.45), (-1.79, 1.4)]; i = [(-1.0, 2.35), (1.0, 2.35), (1.42, 2.7), (1.42, 4.3), (1.2, 4.68), (1.0, 4.82), (.8, 4.84), (.6, 4.84), (-.6, 4.84), (-.8, 4.84), (-1.0, 4.82), (-1.2, 4.68), (-1.42, 4.3), (-1.42, 2.7)]
    window(m, 'gun', o, i, 1.5, 2.72, .1, 'dark', 0., .08)
    m.both(Model().prism('gun', [(-1.9, 1.0), (2.2, 1.0), (2.2, 4.1), (1.6, 4.1), (.2, 2.4), (-1.6, 1.75)], 1.55, 1.79, 'x', .08))
    m.lathe([(-.1, .62, 'mid'), (.1, .62), (.16, .54)], 18, 'z', (0, -1.75, 1.75), open0=True).box('black', (-.36, -1.8, 1.9), (.36, -1.7, 1.93), 0).box('black', (-.35, -.4, 1.35), (.35, .45, 1.5), .04).disc('redlight', (0, .1, 1.51), 'z', .11, 10)
    for s, a in ((-1, '-x'), (1, 'x')): m.lathe([(-.05, .3, 'mid'), (.06, .3), (.1, .24)], 12, a, (s * 1.79, -.3, 1.4), open0=True)
@model
def Scope_07(m):                                 # a long low body with a short tube on its nose
    m.smooth = 33; foot(m, -6.4, 6.2, 'dark', 1.3, 1.95, (-4.6, 4.2), -.4)
    m.loft([[(x, y, z) for x, z in [(-w, 1.2), (w, 1.2), (w, h - .5), (w - .45, h), (-w + .45, h), (-w, h - .5)]] for y, w, h in ((-8.3, 1.3, 2.6), (-8., 1.55, 2.9), (-.5, 1.75, 3.3), (2., 1.75, 4.6), (7.2, 1.75, 5.), (7.6, 1.6, 4.8))], ['gun'] * 6)
    c = (0, 0, 5.3); m.lathe([(.6, 1.4, 'black'), (.6, 1.58, 'mid'), (.75, 1.7), (1.5, 1.7)] + ring(1.5, 1.7, 'gun', .14, .08) + [(6.6, 1.7), (6.9, 1.85, 'mid'), (9., 1.85), (9.3, 1.65), (9.3, 1.42, 'black'), (8.8, 1.38), (1., 1.38)], 36, 'y', c, closed=True)
    m.box('dark', (-.5, -7.2, 2.7), (.5, -1.6, 3.35), .14).box('amber', (-.14, -6.6, 3.28), (.14, -2.4, 3.42), .03)
    dial(m, (1.7, 4.2, 3.4), 'x', .95, .62); dial(m, (0, 4.2, 6.95), 'z', .8, .3); m.lathe([(-.2, .8, 'mid'), (.2, .8), (.32, .68)], 18, '-y', (0, -8.3, 2.05), open0=True)
    for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 1.75, 6.3, 3.), a, .3, .1, 'grey', 12).mark('black', [(-6.8, 1.95), (-6.8, 1.75), (1.6, 1.75), (1.6, 1.95)], a, (s * 1.76, 0, 0))
    for y in (1.02, 8.82): m.pane([(p[0], y, p[1] + 5.3) for p in ngon(24, 1.39)])
@model
def Magnifier(m):                                # a short scope on a post that folds to the side
    m.smooth = 33; foot(m, -4.3, 2.3, 'dark', 1.2, 2., (-3.,), None); c = (0, 0, 6.35); y0 = -1.
    m.prism('gun', [(-1.4, 1.1), (1.9, 1.1), (1.9, 2.2), (1.2, 2.9), (1.0, 4.4), (-1.0, 4.4), (-1.0, 2.9), (-1.4, 2.4)], -2.6, .9, 'y', .2)
    m.lathe([(-3.1, .62, 'mid'), (-2.95, .74), (1.25, .74), (1.4, .62)], 18, 'y', (1.75, 0, 1.75)).box('mid', (1.9, -1.5, .4), (2.35, .1, 2.0), .12)
    m.lathe([(-9., 1.96, 'rubber'), (-9., 2.2), (-8.8, 2.4), (-7.9, 2.4), (-7.75, 2.28, 'black'), (-7.5, 2.28), (-7.4, 2.45, 'mid'), (-6.2, 2.45), (-6.1, 2.3, 'gun')] + ring(-4.6, 2.3, 'gun', .14, .08) + [(-.2, 2.3)] + ring(-.2, 2.3, 'gun', .14, .08) + [(.8, 2.3), (1.2, 2.45, 'mid'), (2.7, 2.45), (3.09, 2.25), (3.09, 1.98, 'black'), (2.4, 1.94), (-8.6, 1.94)], 24, 'y', c, closed=True, cuts=pills(24, 2, (.1, .9), ((.14, .86),), 7, depth=.1, floor='dark', wall='dark'))
    m.lathe([(-1.5, 2.25, 'mid'), (-1.5, 2.5), (-1.35, 2.62), (1.35, 2.62), (1.5, 2.5), (1.5, 2.25)], 24, 'y', (0, -1.2, 6.35), closed=True); dial(m, (2.55, -1.2, 6.35), 'x', .85, .7); dial(m, (0, -1.2, 8.9), 'z', .7, .22)
    m.lathe([(-9.03, 1.9, 'rubber'), (-9.03, 2.22), (-8.82, 2.44), (-7.88, 2.44), (-7.74, 2.32, 'black'), (3.0, 2.0), (3.0, 1.9)], 48, 'y', c, closed=True)   # this is seen from close when aiming
    for y in (-7.6, 2.3): m.pane([(p[0], y, p[1] + 6.35) for p in ngon(24, 1.95)])
@model
def Reflex_Wide(m):
    m.smooth = 30
    foot(m, -4.6, 4.6, 'dark', 1.1, bolts=(-3.2, 3.2), nut=0.)
    m.prism('gun', [(-5.4, 1.35), (-5.1, 1.0), (5.2, 1.0), (5.5, 1.3), (5.5, 2.3), (5.2, 2.55), (1.2, 2.55), (.4, 2.15), (-1.2, 2.15), (-1.7, 2.6), (-5., 2.6), (-5.4, 2.2)], -2.7, 2.7, 'x', .3)
    window(m, 'gun', [(-3.0, 1.75), (3.0, 1.75), (4.0, 2.7), (4.0, 6.0), (2.9, 7.1), (-2.9, 7.1), (-4.0, 6.0), (-4.0, 2.7)], [(-2.7, 2.5), (2.7, 2.5), (3.45, 3.2), (3.45, 5.7), (2.65, 6.55), (-2.65, 6.55), (-3.45, 5.7), (-3.45, 3.2)], 2.6, 4.4, .13, 'dark', .5, .5)
    m.both(Model().prism('mid', [(-1.4, 2.3), (2.9, 2.3), (3.3, 5.6), (2.7, 5.4)], 3.5, 3.85, 'x', .08).prism('dark', [(-1.6, 2.4), (-1.2, 1.2), (3.4, 1.2), (3.4, 2.5)], 2.6, 3.75, 'x', .12))
    dial(m, (0, -3.35, 2.6), 'z', 1.1, .36)
    m.box('amber', (-1.9, -5.55, 1.5), (-.9, -5.35, 1.95), .05).box('grey', (.7, -5.55, 1.45), (2.0, -5.35, 2.05), .06)
    m.disc('redlight', (0, 1.75, 2.55), 'z', .16, 10)
@model
def Holo_Armor(m):
    foot(m, -5., 6.6, 'dark', 1.2, bolts=(-3.6, 5.2), nut=4.6)
    m.prism('gun', [(-5.6, 1.4), (-5.3, 1.1), (8.6, 1.1), (9., 1.5), (9., 2.6), (8.3, 3.2), (4., 3.2), (3.4, 2.5), (-3.6, 2.5), (-4., 3.), (-5.3, 3.), (-5.6, 2.7)], -2.5, 2.5, 'x', .3)
    window(m, 'gun', [(-2.7, 2.0), (2.7, 2.0), (3.45, 2.8), (3.45, 7.), (2.6, 7.9), (-2.6, 7.9), (-3.45, 7.), (-3.45, 2.8)], [(-2.35, 2.75), (2.35, 2.75), (2.8, 3.2), (2.8, 6.5), (2.2, 7.1), (-2.2, 7.1), (-2.8, 6.5), (-2.8, 3.2)], -2.6, 3.2, .15, 'dark', .3, 1.5)
    side = Model().prism('tan', [(-3.4, 1.7), (3.6, 1.7), (4.6, 3.), (4.7, 6.2), (3.9, 7.), (-1.8, 7.), (-3.4, 5.4)], 3.4, 3.95, 'x', .18)
    for y, z in ((-2.5, 2.5), (3.3, 2.5), (3.4, 6.1)): side.bolt((3.95, y, z), 'x', .38, .12, 'dark', 12)
    side.mark('tandark', rect(-.9, 1.9, 3.6, 4., .12), 'x', (3.95, 0, 0)).mark('tandark', rect(-.9, 1.9, 4.4, 4.8, .12), 'x', (3.95, 0, 0))
    m.both(side); m.prism('tan', [(-2.3, 7.75), (2.3, 7.75), (2.3, 8.1), (1.9, 8.35), (-1.9, 8.35), (-2.3, 8.1)], -2., 4.4, 'y', .16)
    for y in (-1., .4, 1.8, 3.2): m.box('tandark', (-1.5, y, 8.3), (1.5, y + .6, 8.46), .05)
    for x, c in ((-1.4, 'mid'), (0, 'mid'), (1.4, 'red')): m.box(c, (x - .5, -5.8, 1.7), (x + .5, -5.5, 2.5), .08)
@model
def Dot_Tube(m):
    m.smooth = 34
    foot(m, -3.4, 3.4, 'dark', 1.2, bolts=(-2.1, 2.1), nut=0.)
    c = (0, 0, 5.1); m.lathe([(-4.3, 2.35, 'dark'), (-4.3, 2.65, 'mid'), (-4., 2.85), (-3., 2.85), (-2.8, 2.65, 'gun'), (2.4, 2.65), (2.6, 2.85, 'mid'), (3.1, 2.85, 'black'), (3.1, 2.68), (3.4, 2.68), (3.4, 2.85, 'mid'), (4.6, 2.85), (4.8, 2.7), (4.8, 2.35, 'dark')], 36, 'y', c, closed=True)
    m.lathe([(-1.1, 2.4, 'dark'), (-1.1, 2.95), (-.9, 3.05), (1.1, 3.05), (1.3, 2.95), (1.3, 2.4)], 36, 'y', c, closed=True)
    m.prism('dark', [(-1.5, .9), (1.5, .9), (1.15, 2.7), (-1.15, 2.7)], -1.7, 1.9, 'y', .2)
    for s in (-1, 1): m.box('mid', (s * 1.05, -.7, 2.0), (s * 2.0, .9, 2.55), .1)
    m.lathe([(-.3, 1.15, 'gun'), (.7, 1.15)], 24, '-x', (-2.5, .1, 5.1)); dial(m, (-3.15, .1, 5.1), '-x', 1.3, .95)
    dial(m, (0, .1, 8.1), 'z', .95, .5)
    for y in (-3.6, 3.9): m.pane([(p[0], y, p[1] + 5.1) for p in ngon(24, 2.36)])
@model
def Dot_Closed(m):
    m.prism('dark', [(-1.75, -.35), (-1.3, -.35), (-1.15, 0), (1.15, 0), (1.3, -.35), (1.75, -.35), (2., 0), (2., .8), (1.7, 1.1), (-1.7, 1.1), (-2., .8), (-2., 0)], -2.9, 2.9, 'y', .14)
    window(m, 'gun', [(-1.9, .85), (1.9, .85), (2.3, 1.3), (2.3, 4.2), (1.7, 4.85), (-1.7, 4.85), (-2.3, 4.2), (-2.3, 1.3)], [(-1.6, 1.3), (1.6, 1.3), (1.8, 1.5), (1.8, 4.), (1.4, 4.42), (-1.4, 4.42), (-1.8, 4.), (-1.8, 1.5)], -2.7, 2.7, .12, 'dark', 0., .5)
    for y in (-1.5, -.7, .1): m.box('mid', (-1.3, y, 4.8), (1.3, y + .4, 4.94), .04)
    dial(m, (-2.3, .6, 2.8), '-x', .8, .4)
    m.box('mid', (2.25, -1.5, 2.), (2.42, -.6, 2.7), .05).box('mid', (2.25, .2, 2.), (2.42, 1.1, 2.7), .05).bolt((2.0, 2.1, .5), 'x', .3, .12, 'grey', 12).bolt((-2.0, -2., .5), '-x', .3, .12, 'grey', 12)
@model
def Scope_LPVO(m):
    m.smooth = 34
    foot(m, -5.2, 4.2, 'dark', 1.2, bolts=(-4., 3.), nut=-1.8)
    c = (0, 0, 5.2); m.prism('dark', [(-5., 1.1), (4., 1.1), (6.2, 2.3), (6.2, 2.9), (4.6, 2.9), (3.2, 2.), (-3.6, 2.), (-4.4, 2.9), (-6., 2.9), (-6., 2.3)], -1.35, 1.35, 'x', .25)
    m.lathe([(-12.3, 1.7, 'lens'), (-13., 1.75, 'rubber'), (-13., 2.1), (-12.6, 2.3), (-10.4, 2.3), (-10.2, 2.1, 'gun'), (-9.8, 2.1), (-9.7, 2.3, 'mid'), (-7.9, 2.3), (-7.8, 1.95, 'gun'), (-7., 1.85), (-6.2, 1.5), (6.4, 1.5), (8.2, 2.05), (12.4, 2.05, 'mid'), (12.5, 2.15), (13.1, 2.15), (13.2, 2.05), (13.2, 1.75, 'black'), (12.4, 1.7, 'lens')], 24, 'y', c, end='lens',
        cuts=pills(24, 2, (.1, .9), ((.12, .88),), 7, depth=.1))
    for y in (-12.31, 12.41): m.disc('lensedge', (.35, y, 5.6), 'y' if y > 0 else '-y', .62, 14)
    m.add(Model().prism('mid', [(-.75, 0), (.75, 0), (.55, 1.3), (-.35, 1.5)], -.32, .32, 'x', .1).box('amber', (-.36, -.42, 1.2), (.36, .52, 1.62), .1), (1.45, -8.8, 7.0), ry=42)
    for y in (-5.2, 5.4):
        m.lathe([(-.75, 1.45, 'mid'), (-.75, 1.85), (-.6, 1.98), (.6, 1.98), (.75, 1.85), (.75, 1.45)], 24, 'y', (0, y, 5.2), closed=True).prism('mid', [(-1.3, 2.4), (1.3, 2.4), (1.1, 3.9), (-1.1, 3.9)], y - .72, y + .72, 'y', .14)
        for s in (1, -1): m.box('dark', (s * 1.6, y - .6, 4.85), (s * 2.35, y + .6, 5.55), .1)
    m.box('gun', (-1.7, -1.5, 3.5), (1.7, 1.3, 6.8), .45)
    tur = lambda k: [(-.3, 1.2, 'gun'), (.35, 1.2), (.45, 1.35, 'dark'), (.45 + k, 1.35), (.6 + k, 1.15)]
    m.lathe(tur(1.3), 24, 'z', (0, -.1, 6.7), cuts=pills(24, 2, (.1, .9), ((.1, .85),), 3, depth=.09)).lathe(tur(.9), 24, '-x', (-1.6, -.1, 5.2), cuts=pills(24, 2, (.1, .9), ((.1, .85),), 3, depth=.09)).lathe(tur(.4), 24, 'x', (1.6, -.1, 5.2))
    m.disc('amber', (0, -.1, 8.6), 'z', .3, 14).disc('black', (2.6, -.1, 5.2), 'x', .4, 6)
@model
def Scope_Prism(m):
    m.smooth = 34
    foot(m, -4., 5.4, 'dark', 1.2, bolts=(-2.6, 4.), nut=1.)
    c = (0, 0, 5.2); fold = lambda y: [(y, 2.75), (y + .35, 2.75), (y + .5, 2.45), (y + .75, 2.45)]
    m.lathe([(-8., 2.1, 'rubber'), (-8., 2.7)] + fold(-7.85) + fold(-7.) + fold(-6.15) + [(-5.3, 2.75), (-4.9, 2.75), (-4.8, 2.4, 'dark'), (-4.3, 2.4), (-4.2, 2.1)], 48, 'y', c, closed=True).lathe([(-4.5, 2.1, 'black'), (-4.5, 2.3), (8.32, 2.3, 'dark'), (8.32, 2.1, 'black')], 48, 'y', c, closed=True)
    m.loft([[(p[0], y, p[1] + 5.2) for p in ngon(8, r)] for y, r in ((-4.4, 2.35), (-4.4, 2.7), (-3.9, 3.05), (4.4, 3.05), (5., 2.8), (7.8, 2.95), (8.3, 2.95), (8.5, 2.8), (8.5, 2.45), (4., 2.5))], ['gun', 'gun', 'gun', 'gun', 'gun', 'mid', 'mid', 'dark', 'black', 'black'], closed=True, cuts={(2, i): dict(u=((.2, .8),), v=((.1, .42), (.56, .9)), depth=.14, floor='dark', wall='dark') for i in (3, 7)})
    m.prism('dark', [(-3.6, 1.), (5., 1.), (4.2, 2.9), (-3., 2.9)], -1.5, 1.5, 'x', .25)
    m.prism('mid', [(-1.0, 7.9), (1.0, 7.9), (.75, 8.5), (-.75, 8.5)], -3.4, 4., 'y', .15).box('redlight', (-.2, -2.4, 8.4), (.2, 3.2, 8.62), .06)
    m.lathe([(-.3, 1.25, 'dark'), (.7, 1.25), (.85, 1.4, 'mid'), (1.6, 1.4), (1.75, 1.2)], 24, '-x', (-2.7, .6, 5.2), cuts=pills(24, 2, (.1, .9), ((.1, .85),), 3, depth=.09)); dial(m, (2.95, .6, 5.2), 'x', 1.05, .5)
    m.pane([(p[0], -7.2, p[1] + 5.2) for p in ngon(24, 2.12)]).pane([(p[0], 7.4, p[1] + 5.2) for p in ngon(8, 2.45)])

# ================================================================ grips: z = 0 under the rail, down from there
def clamp(m, y0=-2.9, y1=2.9, c='dark', bolts=(0,), h=1.3):
    m.prism(c, [(-1.95, .5), (-1.3, .5), (-1.12, .25), (-1.12, -.1), (1.12, -.1), (1.12, .25), (1.3, .5), (1.95, .5), (2.05, .3), (2.05, -h + .45), (1.6, -h), (-1.6, -h), (-2.05, -h + .45), (-2.05, .3)], y0, y1, 'y', .15)
    for y in bolts:
        for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 2.05, y, -.3), a, .42, .16, 'grey', 10)
    for s, a in ((-1, '-x'), (1, 'x')): m.mark('black', rect(y0 + .5, y1 - .5, -h + .5, -h + .58), a, (s * 2.05, 0, 0))      # the line between its two halves
def arc(cy, cz, r, a, b, n): return [(cy + r * math.cos(math.radians(a + (b - a) * i / n)), cz + r * math.sin(math.radians(a + (b - a) * i / n))) for i in range(n + 1)]
@model
def ForeGrip_01(m):                              # straight and round: fluted rubber between two rings, a screw cap
    m.smooth = 33; clamp(m)
    m.lathe([(1.1, 1.72, 'mid'), (1.7, 1.72), (1.95, 1.5, 'black'), (2.15, 1.5, 'gun'), (2.3, 1.58), (3.7, 1.68)] + ring(3.7, 1.68, 'gun', .14, .08) + [(4.3, 1.72, 'black'), (4.3, (1.6, 1.6, 1.56)), (4.45, (1.78, 1.78, 1.6), 'rubber'), (9.5, (1.8, 1.8, 1.62)), (9.65, (1.62, 1.62, 1.58), 'black'), (9.65, 1.74, 'gun')] + ring(10.3, 1.74, 'gun', .14, .08) + [(11.2, 1.74), (11.35, 1.62, 'black'), (11.5, 1.62), (11.5, 1.7, 'mid'), (12.6, 1.7), (12.9, 1.4)], 36, '-z', sx=.96)
    m.box('black', (-.95, -.14, -12.93), (.95, .14, -12.8), 0)
@model
def ForeGrip_03(m):                              # the angled one: a foot along the rail, a post and a ribbed slope
    m.prism('dark', [(-1.95, .5), (-1.3, .5), (-1.12, .25), (-1.12, -.1), (1.12, -.1), (1.12, .25), (1.3, .5), (1.95, .5), (2.05, .3), (2.05, -.55), (1.6, -1.), (-1.6, -1.), (-2.05, -.55), (-2.05, .3)], -7.02, 7.06, 'y', .18)
    for y in (-5.6, 5.6):
        for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 2.05, y, -.25), a, .4, .14, 'grey', 10)
    for y in range(-3, 4):
        for s, a in ((-1, '-x'), (1, 'x')): m.mark('black', rect(y * 1.15 - .3, y * 1.15 + .3, -.42, -.12, .1), a, (s * 2.05, 0, 0))
    m.prism('gun', [(-6.95, -.8), (-6.5, -2.), (-4.95, -5.2), (-4.2, -6.4), (-3.5, -6.88), (-2.85, -6.6), (-2.75, -5.8), (-2.55, -4.75), (.45, -1.75), (1.7, -.8)], -1.25, 1.25, 'x', .34, [[(-5.1, -1.5), (-3.75, -4.1), (-3.3, -4.2), (-.95, -1.85), (-1.1, -1.5)]], 'dark')
    for i in range(5): m.add(Model().box('rubber', (-1.0, -.2, -.12), (1.0, .2, .14), .08), (0, -2.35 + i * .56, -4.6 + i * .56), rx=-45)
    m.prism('gun', [(5.35, -.8), (5.7, -2.1), (5.95, -2.3), (6.6, -2.3), (6.85, -2.1), (7., -.8)], -1.0, 1.0, 'x', .22)
    for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 1.25, -3.75, -5.55), a, .42, .1, 'mid', 12)
@model
def ForeGrip_06(m):                              # folds: a fork with a pin and a button, finger grooves, inlays in its sides
    clamp(m)
    for s in (-1, 1): m.prism('mid', [(-1.9, -1.1), (1.9, -1.1), (1.5, -2.6)] + arc(.2, -2.55, 1.0, -10, -170, 6) + [(-1.2, -2.4)], s * 1.05, s * 1.62, 'x', .12)
    m.lathe([(-1.72, .5, 'grey'), (-1.64, .6), (1.64, .6), (1.72, .5)], 14, 'x', (0, .2, -2.45)).disc('black', (1.72, .2, -2.45), 'x', .26, 6).disc('black', (-1.72, .2, -2.45), '-x', .26, 6)
    m.box('mid', (-.45, -1.7, -3.1), (.45, -.8, -2.2), .14)
    front = [(1.75, -3.1), (1.9, -3.7), (1.5, -4.6), (1.5, -5.1), (1.85, -5.8), (1.45, -6.7), (1.45, -7.2), (1.8, -7.9), (1.42, -8.8), (1.42, -9.3), (1.75, -10.1), (1.45, -10.9), (1.45, -11.4)]
    o = [(-.85, -1.75), (.2, -1.35), (1.2, -1.75)] + front + [(-1.05, -11.4), (-1.15, -8.), (-1.25, -5.4), (-1.1, -3.4)]
    m.prism('gun', o, -1.2, 1.2, 'x', .36)
    for s, a in ((-1, '-x'), (1, 'x')):
        m.prism('rubber', [(-.7, -4.), (.95, -4.), (1.0, -10.2), (.7, -10.7), (-.5, -10.7), (-.75, -10.2)], s * 1.15, s * 1.28, 'x', .06)
        for i in range(6): m.mark('black', [(-.55, -4.9 - i), (.85, -4.5 - i), (.85, -4.68 - i), (-.55, -5.08 - i)], a, (s * 1.28, 0, 0))
    m.prism('mid', rect(-1.42, 1.42, -1.2, 1.76, .4), -12.46, -11.35, 'z', .2)
@model
def Grip_Stop(m):                                # a small hook for the hand
    m.smooth = 33; clamp(m, -3.4, 3.4, 'dark', (-2.2, 2.2), 1.0)
    m.prism('gun', [(-2.7, -.8), (2.7, -.8), (2.2, -1.25), (1.65, -2.1), (1.5, -3.2)] + arc(.05, -3.15, 1.4, 0, -180, 9)[1:-1] + [(-1.5, -3.2), (-1.75, -2.1), (-2.2, -1.25)], -1.3, 1.3, 'x', .3, [ngon(16, .82, 0, -2.75)], 'mid')
    for s, a in ((-1, '-x'), (1, 'x')): m.lathe([(-.05, 1.12, 'mid'), (.08, 1.12), (.08, .84), (-.05, .84)], 20, a, (s * 1.3, 0, -2.75), closed=True)
    for z in (-1.75, -2.35, -2.95): m.box('rubber', (-.95, 1.45 + (z + 1.7) * .12, z - .17), (.95, 1.78 + (z + 1.7) * .12, z + .17), .08)
@model
def Grip_Skeleton(m):                            # a light truss
    clamp(m, c='dark')
    m.prism('mid', [(-2.4, -1.2), (2.4, -1.2), (1.8, -2.9), (1.55, -5.), (1.5, -9.4), (1.95, -11.), (1.7, -11.9), (-1.6, -11.9), (-1.85, -11.), (-1.5, -9.4), (-1.55, -5.), (-1.8, -2.9)], -1.15, 1.15, 'x', .26,
        [[(-1.2, -2.1), (1.15, -2.1), (-1.02, -4.7)], [(1.05, -2.95), (1.0, -7.0), (-.85, -5.2)], [(-1.0, -5.9), (.85, -7.7), (-1.0, -9.3)], [(1.0, -8.4), (1.0, -9.6), (1.3, -10.9), (-1.2, -10.9), (-1.05, -10.2)]], 'black')
    for y, z in ((1.45, -2.3), (-1.3, -5.3), (1.27, -7.65)):
        for s, a in ((-1, '-x'), (1, 'x')): m.disc('black', (s * 1.15, y, z), a, .15, 8)
    m.box('dark', (-1.35, -1.95, -12.6), (1.35, 1.95, -11.78), .25).box('red', (-1.2, -1.8, -11.86), (1.2, 1.8, -11.74), .02)
@model
def Grip_Stub(m):                                # short: four rubber bands on a core
    m.smooth = 34; clamp(m, c='dark'); rib = lambda z: [(z, 1.68), (z + .1, 1.84, 'rubber'), (z + .2, 1.9), (z + .86, 1.9), (z + .96, 1.84), (z + .96, 1.68, 'black')]
    m.lathe([(1.1, 1.75, 'mid'), (1.35, 1.75), (1.5, 1.62, 'black')] + rib(1.65) + rib(2.85) + rib(4.05) + rib(5.25) + [(6.45, 1.66, 'mid'), (6.55, 1.86)] + ring(6.8, 1.88, 'mid', .12, .08) + [(7.5, 1.88), (7.9, 1.5)], 24, '-z', sx=.88, sy=1.05)
    m.disc('black', (0, 0, -7.9), '-z', .75, 16).disc('grey', (0, 0, -7.915), '-z', .55, 16)
@model
def Grip_Broom(m):                               # turned walnut between two steel rings
    m.smooth = 34; clamp(m, c='dark'); line = lambda z, r: [(z, r, 'black'), (z + .06, r - .07), (z + .14, r - .07), (z + .2, r, 'wooddark')]
    m.lathe([(1.1, 1.78, 'mid'), (1.8, 1.78), (2., 1.6), (2.2, 1.6, 'wooddark'), (2.4, 1.52), (3.4, 1.46)] + line(3.4, 1.46) + line(3.9, 1.47) + [(5.2, 1.55), (6.8, 1.76), (8.4, 1.97), (9.8, 2.08)] + line(9.9, 2.08) + line(10.4, 2.09) + [(11.4, 2.06), (12.1, 1.86), (12.3, 1.7, 'mid'), (12.5, 1.72), (12.9, 1.62), (13.2, 1.2)], 24, '-z', sx=.82, sy=.98)
    m.disc('black', (0, 0, -13.2), '-z', .5, 6)
@model
def Grip_Wedge(m):
    clamp(m, -6.2, 6.2, 'dark', (-4.6, 4.6), 1.1)
    m.prism('tan', [(6., -.9), (5.6, -1.7), (1.6, -3.0), (-1.4, -4.9), (-3.6, -5.8), (-5.2, -5.6), (-6., -4.6), (-5.6, -.9)], -1.6, 1.6, 'x', .4)
    for y, z, a in ((3.7, -2.4, 18), (2.2, -2.95, 22), (.8, -3.75, 32), (-.6, -4.6, 32), (-2., -5.3, 24)): m.add(Model().box('tandark', (-1.2, -.42, -.2), (1.2, .42, .12), .1), (0, y, z), rx=a)
    for s, a in ((-1, '-x'), (1, 'x')): m.mark('tandark', [(-4.6, -1.7), (-4.9, -4.3), (-3.6, -4.7), (-1.2, -3.6), (1., -2.2), (1., -1.7)], a, (s * 1.6, 0, 0)).bolt((s * 1.6, -3.4, -2.9), a, .5, .12, 'dark')
@model
def Grip_Ported(m):
    clamp(m, c='dark')
    m.prism('tan', [(-2.5, -1.2), (2.4, -1.2), (2.0, -2.2), (1.5, -3.0), (1.95, -4.1), (1.5, -5.1), (1.95, -6.2), (1.5, -7.2), (1.9, -8.2), (1.7, -9.3), (2.1, -10.4), (-1.9, -10.4), (-1.7, -9.), (-1.7, -3.2), (-2.0, -2.1)], -1.45, 1.45, 'x', .42,
        [[(-.95, -2.9), (.55, -2.3), (.55, -3.3), (-.95, -3.9)], [(-.95, -4.9), (.55, -4.3), (.55, -5.3), (-.95, -5.9)], [(-.95, -6.9), (.55, -6.3), (.55, -7.3), (-.95, -7.9)]], 'black')
    m.box('dark', (-1.6, -2.3, -11.4), (1.6, 2.4, -10.3), .3).box('mid', (-.7, -2.45, -11.0), (.7, -2.2, -10.7), .06)
    for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 1.45, -.2, -9.1), a, .4, .12, 'steel')

# ================================================================ lights and lasers: on a rail with z outwards. On the left side of a gun -x points up
def sideclamp(m, y0, y1, c='dark', bolt=0.):
    m.prism(c, [(-1.6, -.6), (-1.15, -.6), (-1.0, -.35), (-1.0, .05), (1.0, .05), (1.0, -.35), (1.15, -.6), (1.6, -.6), (1.75, -.35), (1.75, .7), (1.45, 1.), (-1.45, 1.), (-1.75, .7), (-1.75, -.35)], y0, y1, 'y', .12)
    m.lathe([(-.05, .62, 'mid'), (.1, .7), (.4, .7), (.5, .58), (.5, .24, 'black'), (.36, .24)], 16, 'x', (1.75, bolt, .1), open0=True).bolt((-1.75, bolt, .1), '-x', .36, .1, 'mid', 10)
def eye(m, at, r, c, body='mid', long=1.1, n=20):      # a small tube with a bright lens
    m.lathe([(-.3, r, body), (long * .45, r, 'black'), (long * .45, r - .07), (long * .45 + .12, r - .07), (long * .45 + .12, r, body), (long - .12, r), (long, r - .12), (long, r * .66, 'black'), (long - .3, r * .5, c)], n, 'y', at, open0=True, end=c)
def lamp(m, at, r, n=24):                        # the glass of a light: a bowl, a bright middle
    b = Model().lathe([(-.55, r * .45, 'lamp'), (-.3, r * .8, 'grey'), (0, r)], n, 'y', at, open0=True); m.faces += [(c, p[::-1]) for c, p in b.faces if c != 'grey' or abs(normal(p)[1]) < .99]; m.disc('lamp', plus(at, (0, -.55, 0)), 'y', r * .46, n).disc('white', plus(at, (0, -.53, 0)), 'y', r * .3, 12)
@model
def Laser_02(m):                                 # a round red laser in a cradle
    m.smooth = 34; sideclamp(m, -2.7, 2.7, 'dark', .0); c = (0, 0, 2.35)
    m.prism('dark', [(-1.45, .9), (1.45, .9), (1.3, 1.5), (1.2, 2.2), (-1.2, 2.2), (-1.3, 1.5)], -2.4, 2.4, 'y', .2)
    m.lathe([(-4.48, .75, 'mid'), (-4.36, .9)] + [p for i in range(4) for p in ((-4.2 + i * .3, .98, 'mid'), (-4.05 + i * .3, .98, 'black'), (-4.05 + i * .3, .88), (-3.9 + i * .3, .88))] + [(-3., 1.02, 'gun'), (-2.8, 1.12), (3.3, 1.12)] + ring(3.3, 1.12, 'mid', .14, .08) + [(3.6, 1.24), (4.5, 1.24), (4.72, 1.06), (4.72, .72, 'black'), (4.3, .56, 'redlight')], 20, 'y', c, end='redlight')
    for y in (-1.7, 1.7): m.lathe([(-.5, 1.1, 'mid'), (-.5, 1.3), (-.38, 1.38), (.38, 1.38), (.5, 1.3), (.5, 1.1)], 24, 'y', (0, y, 2.35), closed=True)
    for x, a in ((-1.38, '-x'), (1.38, 'x')): m.bolt((x, 1.7, 2.35), a, .24, .1, 'grey', 10)
    m.lathe([(-.1, .5, 'dark'), (.2, .5), (.28, .42)], 14, 'z', (0, 0, 3.4), open0=True).disc('red', (0, 0, 3.68), 'z', .2, 10)
@model
def Flashlight_02(m):                            # a long light with a wide head on a slim arm
    m.smooth = 34; sideclamp(m, -2.2, 1.8, 'dark', -.2); c = (-.4, 0, 3.1)
    m.prism('dark', [(-1.3, .9), (1.3, .9), (.5, 1.75), (.25, 2.6), (-1.05, 2.6), (-1.3, 1.75)], -1.7, 1.3, 'y', .2)
    m.lathe([(-5.83, .62, 'rubber'), (-5.7, .74), (-5.35, .8), (-5.35, 1.0, 'mid'), (-5.2, 1.14)] + [p for i in range(4) for p in ((-5. + i * .3, 1.14, 'mid'), (-4.86 + i * .3, 1.14, 'black'), (-4.86 + i * .3, 1.04), (-4.7 + i * .3, 1.04))] + [(-3.8, 1.14, 'gun'), (-3.6, 1.08), (.9, 1.08), (1.1, 1.2)] + ring(1.3, 1.2, 'gun', .14, .08) + [(1.6, 1.2), (2.3, 1.55, 'mid'), (3.5, 1.55), ((4.0, 4.0, 3.75, 3.75), 1.55), ((4.24, 4.24, 3.95, 3.95), 1.42), ((4.24, 4.24, 3.95, 3.95), 1.24, 'black'), (2.7, 1.2)], 24, 'y', c, cuts=pills(24, 3, (.06, .94), ((.18, .86),), 28, depth=.12, ch=.12))
    lamp(m, (-.4, 3.42, 3.1), 1.2)
    m.lathe([(-.9, 1.05, 'mid'), (-.9, 1.24), (-.78, 1.32), (.6, 1.32), (.72, 1.24), (.72, 1.05)], 24, 'y', (-.4, -.1, 3.1), closed=True)
@model
def Combo_Light(m):                              # a light with a slim laser box beside it
    m.smooth = 34; sideclamp(m, -2.6, 2.4); c = (.75, 0, 2.5)
    m.lathe([(-4.6, 1.1, 'rubber'), (-4.45, 1.25), (-4.1, 1.25), (-4.1, 1.2, 'black'), (-3.9, 1.2), (-3.9, 1.32, 'mid'), (-3.2, 1.32), (-3.1, 1.2, 'black'), (-2.9, 1.2), (-2.8, 1.4, 'gun'), (1.6, 1.4)] + ring(1.6, 1.4, 'gun', .14, .08) + [(2., 1.4), (3.0, 1.95, 'mid'), (5.2, 1.95), (5.5, 1.8), (5.5, 1.5, 'black'), (4.3, 1.47)], 24, 'y', c, cuts=pills(24, 3, (.06, .94), ((.16, .84),), 17, depth=.14, ch=.14))
    lamp(m, (.75, 4.95, 2.5), 1.46)
    m.prism('dark', rect(-2.35, -.55, 1.1, 3.6, .35), -3.2, 2.6, 'y', .2); eye(m, (-1.45, 2.6, 2.4), .72, 'redlight', 'mid', .9)
    m.prism('gun', rect(-2.6, 1.9, 1.55, 3.15, .25), -2.47, -2.3, 'x', .05); m.bolt((-2.47, 1.3, 2.35), '-x', .24, .08, 'grey', 10).bolt((-2.47, -2., 2.35), '-x', .24, .08, 'grey', 10).lathe([(-.03, .5, 'rubber'), (.14, .5), (.2, .42)], 14, '-x', (-2.47, -.4, 2.35), open0=True)
@model
def Light_Mini(m):                               # short, with cooling fins and a wide head
    m.smooth = 34; sideclamp(m, -2., 1.6); c = (0, 0, 2.55); fin = lambda y: [(y, 1.42, 'gun'), (y + .06, 1.48), (y + .24, 1.48), (y + .3, 1.42, 'black'), (y + .3, 1.22), (y + .55, 1.22)]
    m.prism('dark', [(-1.3, .9), (1.3, .9), (1., 1.8), (-1., 1.8)], -1.8, 1.4, 'y', .15)
    m.lathe([(-3.4, .8, 'rubber'), (-3.25, .95), (-3., .95), (-3., 1.2, 'mid'), (-2.85, 1.35), (-1.95, 1.35), (-1.85, 1.22, 'black')] + fin(-1.7) + fin(-1.15) + fin(-.6) + [(-.05, 1.42, 'gun'), (.05, 1.48), (1.0, 1.48), (1.8, 1.88, 'mid')] + ring(2.3, 1.88, 'mid', .12, .08) + [(3.45, 1.88), (3.7, 1.7), (3.7, 1.45, 'black'), (2.6, 1.42)], 24, 'y', c)
    lamp(m, (0, 3.25, 2.55), 1.41)
@model
def Laser_Green(m):                              # a wedge of a box with a hood over the lens
    m.smooth = 26; sideclamp(m, -2.8, 2.)
    m.prism('gun', [(-1.5, .9), (1.5, .9), (1.8, 1.3), (1.8, 2.4), (1.05, 3.5), (-1.05, 3.5), (-1.8, 2.4), (-1.8, 1.3)], -4.2, 3.4, 'y', .3)
    m.prism('dark', [(-1.75, .85), (1.75, .85), (1.98, 1.2), (1.98, 2.5), (1.15, 3.7), (-1.15, 3.7), (-1.98, 2.5), (-1.98, 1.2)], 1.5, 2.9, 'y', .16); eye(m, (0, 3.4, 2.15), .98, 'green', 'mid', 1.)
    m.prism('dark', rect(-.72, .72, -3.3, .9, .22), 3.44, 3.62, 'z', (0, .06)).box('green', (-.09, -1.0, 3.56), (.09, .5, 3.66), .02).lathe([(-.03, .4, 'rubber'), (.12, .4), (.18, .33)], 14, 'z', (0, -2.2, 3.62), open0=True)
    for i in range(5):
        for s in (1, -1): m.add(Model().box('black', (-.62, -.1, -.02), (.62, .1, .035), .0), (s * 1.425, -3.3 + i * .55, 2.95), ry=s * 55.7)
    m.lathe([(-.1, .95, 'mid'), (.1, 1.02), (.45, 1.02), (.6, .9)], 20, '-y', (0, -4.2, 2.1), open0=True).box('black', (-.6, -4.82, 2.02), (.6, -4.7, 2.18), 0)
@model
def Laser_Twin(m):
    sideclamp(m, -3.2, 2.2); m.prism('gun', rect(-2.0, 2.0, .9, 3.6, .5), -4.4, 3.6, 'y', .25)
    eye(m, (-.95, 3.6, 2.3), .82, 'redlight'); eye(m, (.95, 3.6, 2.3), .82, 'green')
    m.prism('mid', rect(-1.35, 1.35, -2.9, 2.2, .3), 3.5, 3.78, 'z', (0, .1)).box('amber', (-.75, .3, 3.72), (.75, 1.5, 3.84), .04)
    for x, y in ((-.95, -2.4), (.95, -2.4)): m.bolt((x, y, 3.78), 'z', .28, .1)
    m.lathe([(-.05, .55, 'dark'), (.18, .55), (.26, .45)], 8, 'z', (0, -1., 3.78), open0=True)
    m.lathe([(-.1, 1.0, 'dark'), (.7, 1.0), (.85, .85)], 8, '-y', (.75, -4.4, 2.25), open0=True).box('steel', (.65, -5.34, 1.6), (.85, -5.2, 2.9), .03).box('dark', (-1.5, -4.9, 1.7), (-.5, -4.3, 2.8), .12)
    for y in (-3.4, -2.9, -2.4): m.box('dark', (-2.12, y, 1.5), (-1.95, y + .25, 3.), .03).box('dark', (1.95, y, 1.5), (2.12, y + .25, 3.), .03)

# ================================================================ bipods: z = 0 under the rail, legs folded away along the barrel. Head and legs are parts of their own: the hand grip goes between them
def tubeleg(m, x, z, a, b, c, foot_, spring=False):    # a leg of two tubes: thick from a to b, thin on to c, a rubber foot
    m.lathe([(a, .52, 'mid'), (a + .1, .64), (a + 1.3, .64), (a + 1.4, .5, 'gun'), (b - 1.6, .5), (b - 1.5, .62, 'mid')] + ring(b - .9, .62, 'mid', .12, .08) + [(b, .62), (b + .1, .5), (b + .1, .36, 'grey')] + [p for i in range(5) for p in ((b + 1.2 + i * 1.3, .36, 'black'), (b + 1.2 + i * 1.3, .28), (b + 1.45 + i * 1.3, .28), (b + 1.45 + i * 1.3, .36, 'grey'))] + [(c, .36, 'black')], 12, 'y', (x, 0, z))
    m.lathe([(c - .2, .42, 'mid'), (c, .52), (c + .3, .52, 'rubber'), (c + .5, .74), (c + foot_ - .5, .82)] + ring(c + foot_ - .5, .82, 'rubber', .14, .1) + [(c + foot_ - .14, .8), (c + foot_, .6)], 12, 'y', (x, 0, z))
    if spring: m.lathe([p for i in range(9) for p in ((a + 1.5 + i * .6, .16, 'grey'), (a + 1.8 + i * .6, .3))], 6, 'y', (x * .6, 0, z + .1))
def pivot(m, x, y, z, r=.62, out=.3):            # the round joint of a leg, seen from the side
    s = 1 if x > 0 else -1; a = 'x' if s > 0 else '-x'
    m.lathe([(-.4, r, 'mid'), (out - .1, r), (out, r - .1), (out, r * .42, 'black'), (out - .16, r * .42)], 18, a, (x, y, z), open0=True)
@model
def Bipod_01(m):                                 # the classic: two tubes with springs under a swivel
    m.smooth = 34; clamp(m, -2., 2., 'dark', (0,), 1.2)
    m.lathe([(1.1, 1.3, 'mid'), (1.5, 1.42), (1.9, 1.42), (2.1, 1.25, 'black'), (2.3, 1.25)], 24, '-z')
    m.prism('gun', [(-2.6, -4.6), (-2.6, -5.9), (-1.9, -6.5), (1.9, -6.5), (2.6, -5.9), (2.6, -4.6), (1.5, -2.7), (.9, -2.2), (-.9, -2.2), (-1.5, -2.7)], -1.3, 1.3, 'y', .22)
    m.bolt((0, 1.3, -3.6), 'y', .5, .14, 'grey', 12).mark('black', rect(-1.3, 1.3, -5.6, -4.7, .3), 'y', (0, 1.3, 0)).mark('black', rect(-1.3, 1.3, -5.6, -4.7, .3), '-y', (0, -1.3, 0))
    m.lathe([(-.2, .5, 'mid'), (.2, .5), (.35, .75, 'rubber'), (.95, .75), (1.05, .62)], 16, '-y', (0, -1.3, -3.5), open0=True)
def leg_01(m, s): m.smooth = 34; tubeleg(m, s * 2.6, -6.1, -.9, 14.4, 22.6, 3., True); pivot(m, s * 2.62, 0, -5.4, .7, .45)
@model
def Bipod_02(m):                                 # the heavy one: pressed steel channels that fold back, wide feet
    m.smooth = 34; clamp(m, -1.8, 1.8, 'dark', (0,), 1.3)
    m.prism('gun', [(-1.6, -1.1), (1.6, -1.1), (1.75, -2.), (1.75, -5.), (1.1, -5.4), (-1.1, -5.4), (-1.75, -5.), (-1.75, -2.)], -1.3, 1.3, 'y', .2, [rect(-.75, .75, -3.3, -1.9, .3)], 'black')
    m.lathe([(-1.97, .3, 'grey'), (1.97, .3)], 12, 'x', (0, .4, -4.45)).box('mid', (-.7, 1.2, -4.9), (.7, 1.7, -4.), .14)
def leg_02(m, s):
    m.smooth = 34; leg = Model(); leg.prism('gun', [(1.6, -3.55), (1.75, -4.4), (1.35, -5.3), (.4, -5.45), (-31.6, -5.3), (-32., -5.), (-32., -3.95), (-31.6, -3.7), (-.8, -3.55)], 1.95, 3.05, 'x', .14)
    for i in range(8):
        for x, a in ((3.05, 'x'), (1.95, '-x')): leg.mark('black', rect(-6.2 - i * 3.2, -4. - i * 3.2, -4.75, -4.2, .26), a, (x, 0, 0))
    leg.prism('mid', [(-31.4, -3.4), (-30.8, -3.6), (-30.8, -5.4), (-31.4, -5.6)], 1.82, 3.18, 'x', .1)
    leg.prism('dark', [(-32., -3.2), (-32.6, -2.7), (-33.3, -2.5), (-33.9, -2.8), (-33.9, -3.1), (-33.3, -3.4), (-33.1, -4.5), (-33.3, -5.7), (-33.9, -6.), (-33.9, -6.3), (-33.3, -6.5), (-32.6, -6.3), (-32., -5.8)], 1.3, 3.7, 'x', .2)
    m.add(leg, mirror=None if s > 0 else 'x'); pivot(m, s * 3.05, .4, -4.45, .78, .35)
@model
def Bipod_03(m):                                 # short and milled: square legs with windows, a sprung foot
    clamp(m, -2., 2., 'dark', (0,), 1.2)
    m.prism('mid', [(-2.2, -1.1), (2.2, -1.1), (2.45, -1.6), (2.45, -2.2), (1.9, -2.7), (-1.9, -2.7), (-2.45, -2.2), (-2.45, -1.6)], -1.6, 1.6, 'y', .22)
    m.prism('gun', [(-1.5, -2.6), (1.5, -2.6), (1.7, -3.6), (1.7, -5.9), (1.2, -6.4), (-1.2, -6.4), (-1.7, -5.9), (-1.7, -3.6)], -1.4, 1.4, 'y', .24, [rect(-.8, .8, -5.6, -4.1, .3)], 'black')
    m.lathe([(-3.2, .34, 'grey'), (3.2, .34)], 12, 'x', (0, -.2, -6.05)); m.bolt((0, 1.4, -3.3), 'y', .42, .12, 'grey', 12)
    m.box('mid', (-.3, -3.3, -2.35), (.3, -1.5, -1.95), .1).lathe([(-.35, .5, 'rubber'), (.35, .5)], 14, 'z', (0, -3.3, -2.15))
def leg_03(m, s):
    leg = Model(); w = lambda y: [(y, -5.7), (y + .7, -6.3), (y + 2.1, -6.3), (y + 1.4, -5.7)]
    leg.prism('gun', [(-1.5, -5.5), (-1., -5.), (11.5, -5.25), (11.9, -5.6), (11.9, -6.6), (11.5, -6.95), (-1., -7.1), (-1.5, -6.6)], 2.0, 3.2, 'x', .2, [w(1.6), w(4.3), w(7.)], 'black')
    leg.prism('mid', rect(1.9, 3.3, -6.9, -5.3, .3), 11.2, 12.8, 'y', .14).prism('grey', rect(2.1, 3.1, -6.6, -5.6, .2), 12.7, 15.9, 'y', .05)
    for i in range(4): leg.mark('black', rect(2.35, 2.85, 13.2 + i * .65, 13.5 + i * .65), 'z', (0, 0, -5.6)); leg.mark('black', rect(13.2 + i * .65, 13.5 + i * .65, -6.35, -5.85), 'x', (3.1, 0, 0)); leg.mark('black', rect(13.2 + i * .65, 13.5 + i * .65, -6.35, -5.85), '-x', (2.1, 0, 0))
    leg.box('mid', (1.95, 15.6, -6.8), (3.25, 16.4, -5.4), .16).prism('rubber', [(16.3, -5.0), (17.6, -4.75), (18.3, -5.2), (18.4, -6.1), (18.3, -7.), (17.6, -7.45), (16.3, -7.2)], 1.75, 3.45, 'x', .24)
    m.add(leg, mirror=None if s > 0 else 'x'); pivot(m, s * 3.2, -.2, -6.05, .72, .3)
@model
def Bipod_01_L(m): leg_01(m, 1)
@model
def Bipod_01_R(m): leg_01(m, -1)
@model
def Bipod_02_L(m): leg_02(m, 1)
@model
def Bipod_02_R(m): leg_02(m, -1)
@model
def Bipod_03_L(m): leg_03(m, 1)
@model
def Bipod_03_R(m): leg_03(m, -1)

# ================================================================ magazines, in the axes of their gun, over the magazine that is there
def tower(m, st, cols, ch=.3, grow=0., cuts=None, cx=0., caps=(None, None)):
    """Cross-sections of a magazine from top to bottom: rear (y, z), front (y, z), half its width"""
    loops = []
    for ry, rz, fy, fz, hx in st:
        l = math.hypot(fy - ry, fz - rz); d = ((fy - ry) / l, (fz - rz) / l); l += 2 * grow; o = (ry - d[0] * grow, rz - d[1] * grow); hx += grow
        loops.append([(cx + x, o[0] + d[0] * t, o[1] + d[1] * t) for x, t in ((hx, ch), (hx, l - ch), (hx - ch, l), (-hx + ch, l), (-hx, l - ch), (-hx, ch), (-hx + ch, 0), (hx - ch, 0))])
    return m.loft(loops, cols, caps=caps, cuts=cuts)
SIDES = (0, 4)                                   # the flat sides of such a loop
def grooves(k, u, v, floor='black', depth=.12, wall=None): return {(k, i): dict(u=u, v=v, depth=depth, floor=floor, wall=wall or floor) for i in SIDES}
def drum(m, y, z, r, hy, n=14, c='gun', rim='dark', hub='mid', accent='amber', spokes=6, turn=.5, tilt=0., sink=.5):
    """A drum whose round face looks along the barrel: seen from the side of the gun it is a narrow edge, half of it hy. Ribs round the edge, sunken faces with spokes,
    a winding key. sink: how deep the faces lie, less where the gun's own magazine needs the room. tilt: degrees, the front face looks up, for a drum that hangs on a curved magazine"""
    o = Model(); o.lathe([(-hy + sink, r * .8, rim), (-hy + sink, r * .82), (-hy, r * .84), (-hy, r * .95), (-hy + .35, r, 'mid'), (-hy + .9, r, 'black'), (-hy + .9, r * .955), (-hy + 1.15, r * .955), (-hy + 1.15, r, c), (-.3, r, 'black'), (-.3, r * .955), (.3, r * .955), (.3, r, c),
        (hy - 1.15, r, 'black'), (hy - 1.15, r * .955), (hy - .9, r * .955), (hy - .9, r, 'mid'), (hy - .35, r, rim), (hy, r * .95), (hy, r * .84), (hy - sink, r * .82)], n, 'y', (0, 0, 0), turn)
    for s, a in ((1, 'y'), (-1, '-y')):
        o.lathe([(hy - sink - .05, r * .3, hub), (hy - .05, r * .3), (hy + .12, r * .25)], 8, a, open0=True).lathe([(hy + .1, r * .13, 'steel'), (hy + .3, r * .1)], 6, a, open0=True)
        for i in range(spokes):
            t = 2 * math.pi * (i + .5) / spokes; d, e = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t)); p = lambda q, w: (d[0] * q[0] + e[0] * q[1], s * w, d[1] * q[0] + e[1] * q[1])
            k4 = [(r * .27, -r * .055), (r * .82, -r * .075), (r * .82, r * .075), (r * .27, r * .055)]; o.solid([[c, [p(q, hy - sink - .02) for q in k4][::-1]], [c, [p(q, hy - sink + min(.28, sink * .6)) for q in k4]]] + [[c, [p(k4[k], hy - sink - .02), p(k4[(k + 1) % 4], hy - sink - .02), p(k4[(k + 1) % 4], hy - sink + min(.28, sink * .6)), p(k4[k], hy - sink + min(.28, sink * .6))]] for k in range(4)])
        o.disc(accent, (-r * .19, s * (hy + .12), 0), a, r * .045, 6)
    m.add(o, (0, y, z), rx=tilt)
R3 = every(3, .42, .1, .9)
@model
def Mag_AR_Ext(m):
    st = [(11.93, 5.4, 19.17, 5.4, 1.31), (12.1, 1.8, 19.4, 1.8, 1.31), (12.5, -1.6, 19.9, -1.2, 1.31), (13.15, -4.6, 20.9, -3.8, 1.31), (14.1, -7.35, 21.75, -5.9, 1.31), (15.9, -10.6, 23.1, -8.6, 1.31), (18.0, -13.3, 24.6, -11., 1.31)]
    cuts = {}; [cuts.update(grooves(k, every(3, .4, .08, .92), ((0, 1),), 'dark', .1)) for k in range(6)]; [cuts.update({(k, 0): dict(u=((.12, .3), (.42, .58), (.7, .88)), v=((0, 1),), depth=.1, floor='dark', wall='dark')}) for k in range(6)]
    tower(m, st, ['gun'] * 6, .28, .16, cuts)
    tower(m, [(17.75, -12.9, 24.4, -10.6, 1.55), (18.2, -13.6, 24.75, -11.35, 1.62), (18.65, -14.4, 25.15, -12.1, 1.55)], ['mid', 'dark'], .3, .22)
    for s, a in ((1, 'x'), (-1, '-x')):          # rounds seen through a window
        m.prism('amber', [(15.55, -7.0), (17.0, -6.65), (18.6, -9.55), (17.2, -10.05)], 1.38, 1.56, a, (0, .06))
        for k in range(3): m.prism('brass', [(15.75 + k * .6, -7.55 - k * .95), (16.95 + k * .6, -7.2 - k * .95), (17.1 + k * .6, -7.65 - k * .95), (15.95 + k * .6, -8. - k * .95)], 1.5, 1.62, a)
@model
def Mag_AR_Drum(m):
    tower(m, [(11.93, 5.4, 19.17, 5.4, 1.31), (12.1, 1.8, 19.4, 1.8, 1.31), (12.6, -2.6, 20., -2.2, 1.31)], ['gun', 'gun'], .28, .17, grooves(1, every(3, .4, .1, .9), ((.1, .7),), 'dark', .1))
    tower(m, [(12.1, 1.1, 19.4, 1.1, 1.65), (12.2, -.4, 19.6, -.4, 1.75)], ['mid'], .35, .3); drum(m, 17.52, -7.0, 6.3, 4.3, tilt=12, sink=.28)
AK_CURVE = [(13.72, 7.8, 21.32, 7.8, 1.17), (14.2, 4.3, 21.85, 4.6, 1.17), (15.0, .95, 23.2, 1.3, 1.17), (16.9, -3.0, 25.5, -2.0, 1.17), (19.8, -7.2, 28.2, -4.5, 1.17), (23.75, -10.85, 30.3, -6.35, 1.17)]
@model
def Mag_AK_Ext(m):
    cuts = {}; [cuts.update(grooves(k, every(2, .3, .12, .88), ((0, 1),), 'dark', .1)) for k in range(7)]
    tower(m, AK_CURVE + [(27.9, -13.5, 33.6, -8.0, 1.17), (31.6, -15.1, 36.2, -9.2, 1.17)], ['wood' if k < 5 else 'wood' for k in range(7)], .26, .17, cuts)
    tower(m, [(31.1, -14.95, 35.9, -8.95, 1.42), (31.9, -15.35, 36.6, -9.25, 1.48), (32.7, -15.75, 37.3, -9.6, 1.42)], ['mid', 'dark'], .28, .2)
    for a in ('x', '-x'):
        for y, z, t in ((22.6, -4.2, -40), (17.9, 3.6, -14)): m.add(Model().prism('wooddark', rect(-2.2, 2.2, -.3, .3, .2), 1.3, 1.46, a, (0, .06)), (0, y, z), rx=t + (0 if a == 'x' else 0))
@model
def Mag_AK_Drum(m):
    tower(m, AK_CURVE[:5], ['gun'] * 4, .26, .17, grooves(1, every(2, .34, .1, .9), ((.1, .9),), 'dark', .1)); drum(m, 25.88, -7.88, 6.6, 4.75, 14, 'gun', 'dark', 'mid', 'red', 8, tilt=35, sink=.28)
@model
def Mag_SMG_Ext(m):
    q = lambda z, h=1.06: (-1.59, z, 1.88, z, h); holes = lambda k, n: {(k, i): dict(u=((.6, .76),) if i == 0 else ((.24, .4),), v=every(n, .34, .02, .98), depth=.1, floor='brass', wall='black', ch=.17) for i in SIDES}
    tower(m, [q(-6.75, 1.25), q(-7.6, 1.25), q(-7.8), q(-17.4), q(-17.6, 1.32), q(-18.9, 1.32), q(-19.1), q(-24.4)], ['mid', 'mid', 'gun', 'mid', 'mid', 'mid', 'gun'], .25, .17, holes(2, 7) | holes(6, 3))
    tower(m, [q(-24.2, 1.3), q(-24.8, 1.35), q(-25.5, 1.25)], ['mid', 'dark'], .25, .3)
@model
def Mag_SMG_Drum(m):
    q = lambda z, h=1.06: (-1.59, z, 1.88, z, h); tower(m, [q(-6.75, 1.25), q(-7.6, 1.25), q(-7.8), q(-11.5)], ['mid', 'mid', 'gun'], .25, .17); drum(m, .15, -14.7, 5.5, 2.7, 14)
def pistolmag(m, top, hx, lean, foot_, long, y0, y1, c='gun'):
    st = [(y0 - lean * k, top - k, y1 - lean * k, top - k + .15, hx) for k in (0, 1.3, 1.5, long)]
    st[2] = (st[2][0] + .3, st[2][1], st[2][2] - .3, st[2][3], hx - .22); st[3] = (st[3][0] + .3, st[3][1], st[3][2] - .3, st[3][3], hx - .22)
    tower(m, st, ['mid', 'mid', c], .3, 0., {(2, i): dict(u=((.62, .7),) if i == 0 else ((.3, .38),), v=every(5, .36, .05, .95), depth=.1, floor='brass', wall='black', ch=.16) for i in SIDES})
    for s, a in ((1, 'x'), (-1, '-x')):          # a long shallow line beside the holes
        w = lambda k, d: y0 - lean * k + (y1 - y0) * .26 + d; m.mark('black', [(w(2.1, 0), top - 2.1), (w(2.1, .16), top - 2.1), (w(long - .5, .16), top - long + .5), (w(long - .5, 0), top - long + .5)], a, (s * (hx - .22), 0, 0))
    b = long; tower(m, [(y0 - lean * b - .1, top - b + .2, y1 - lean * b + .1, top - b + .35, hx), (y0 - lean * b - .15, top - b - .5, y1 - lean * b + .25, top - b - .3, hx + .06), (y0 - lean * b + .1, top - b - 1.1, y1 - lean * b + .1, top - b - .95, hx - .1)], ['mid', 'dark'], .35)
@model
def Mag_Pistol_Ext(m): pistolmag(m, -3.55, 1.36, .28, 0, 8.4, -4.5, 2.52)
@model
def Mag_Pistol_Drum(m):
    tower(m, [(-4.5, -3.55, 2.52, -3.4, 1.36), (-4.86, -4.95, 2.2, -4.8, 1.36), (-4.7, -5.2, 1.7, -5.05, 1.15), (-4.95, -7.0, 1.2, -6.85, 1.15)], ['mid', 'mid', 'gun'], .3); drum(m, -1.95, -10.9, 4.7, 3.2, 12, accent='red')
@model
def Mag_Glock_Ext(m): pistolmag(m, -5.6, 1.74, .236, 0, 8., -4.4, 3.1)
@model
def Mag_Glock_Drum(m):
    tower(m, [(-4.4, -5.6, 3.1, -5.45, 1.74), (-4.7, -6.9, 2.8, -6.75, 1.74), (-4.4, -7.15, 2.3, -7., 1.3), (-4.75, -9.0, 1.9, -8.8, 1.3)], ['mid', 'mid', 'gun'], .3); drum(m, -1.5, -13.1, 4.9, 3.45, 12, accent='amber')
@model
def Mag_LMG_Box(m):
    m.prism('olive', [(8.55, -8.6), (8.55, 6.9), (-4.4, 6.9), (-6.95, 3.3), (-6.95, -8.6)], 10.72, 17.9, 'y', .4)
    m.prism('olive', [(8.2, -8.4), (8.2, 4.7), (-5.4, 4.7), (-6.6, 3.), (-6.6, -8.4)], 17.7, 22.6, 'y', (0, .5)).prism('olivedark', [(8.4, 3.4), (8.4, 5.3), (-5.2, 5.3), (-6.8, 3.4)], 17.6, 22.9, 'y', .2)
    for x in (-4.6, -1.6, 1.4, 4.4, 7.): m.box('olivedark', (x - .35, 22.4, -7.4), (x + .35, 22.85, 2.8), .12)
    for x in (-4.6, 7.): m.box('olivedark', (x - .35, 10.45, -7.4), (x + .35, 10.85, 2.4), .12)
    for s, x, a in ((1, 8.55, 'x'), (-1, -6.95, '-x')):
        for y in (12.2, 16.6): m.box('olivedark', (x - s * .3, y - .35, -7.6), (x + s * .3, y + .35, 2.6 if s < 0 else 5.6), .12)
        m.mark('yellow', rect(13.2, 15.6, -1.3, -.8), a, (x, 0, 0)).mark('yellow', rect(13.2, 15.0, -2.2, -1.7), a, (x, 0, 0)).mark('yellow', rect(13.2, 15.3, -3.1, -2.6), a, (x, 0, 0))
        m.box('steel', (x - s * .2, 18.9, 1.4), (x + s * .15, 20.7, 4.2), .1).box('dark', (x - s * .2, 19.3, 1.7), (x + s * .3, 20.3, 2.6), .08)
    m.sweep('leather', [(-3.5, 20.2, 5.2), (-2.6, 20.2, 5.75), (3.6, 20.2, 5.75), (4.5, 20.2, 5.2)], .22, 4, flat=(0, 1, 0), wide=.7)
    m.box('olivedark', (-6.4, 11.2, -9.), (8., 22.2, -8.4), .25)
@model
def Mag_Shotgun_Tube(m):
    m.smooth = 34
    c = (0, 0, 8.62)
    m.lathe([(46.2, 1.0, 'mid'), (46.2, 1.35), (46.5, 1.5), (48.2, 1.5), (48.4, 1.35, 'gun'), (66.6, 1.35), (66.8, 1.5, 'mid'), (68., 1.5), (68.2, 1.35), (68.2, 1.)], 20, 'y', c, cuts={(4, i): dict(u=((.04, .96),), v=every(6, .56, .06, .94), depth=.12, floor='red', wall='black', ch=.14) for i in (9, 19)})
    for y in (49.6, 64.4):
        m.box('dark', (-1.0, y - .7, 9.3), (1.0, y + .7, 11.4), .15)
        m.lathe([(-.8, 1.3, 'dark'), (-.8, 1.62), (.8, 1.62), (.8, 1.3)], 20, 'y', (0, y, 8.62), closed=True)
        for s, a in ((-1, '-x'), (1, 'x')): m.bolt((s * 1.0, y, 10.3), a, .32, .12, 'grey', 12)
@model
def Mag_Sniper_Ext(m):                           # goes on below the L96A1's own magazine: a band round its foot, then the same box with the same grooves
    k = {(0, i): dict(u=((.10, .20), (.68, .80)), v=((.05, .94),), depth=.2, floor='dark', wall='dark') for i in SIDES}
    tower(m, [(12.77, 1.1, 20.44, 2.05, 1.19), (12.77, -4.1, 20.44, -3.15, 1.19)], ['gun'], .2, 0., k)
    tower(m, [(12.2, 1.05, 21.05, 2.15, 1.62), (12.2, .15, 21.05, 1.25, 1.62)], ['mid'], .35)
    tower(m, [(12.45, -3.9, 20.8, -2.87, 1.4), (12.34, -4.2, 20.91, -3.14, 1.52), (12.34, -4.65, 20.91, -3.59, 1.52)], ['mid', 'dark'], .3)

# ================================================================ on the stock. The straps are made for each gun and go under whatever is tied on
def strap(m, y0, y1, at, t=.17, c='rubber', buckle=None):
    """A band round the stock; at(y): half width, bottom, top, middle x there"""
    def loop(y, d): hx, lo, hi, cx = at(y); k = min(.45, hx * .4); return [(cx + p[0], y, p[1]) for p in rect(-hx - d, hx + d, lo - d, hi + d, k)]
    m.loft([loop(y0, .02), loop(y0, t), loop(y1, t), loop(y1, .02)], [c] * 4, closed=True)
    if buckle:
        y, z = (y0 + y1) / 2, buckle; hx, lo, hi, cx = at(y)
        for s in (1, -1): x = cx + s * (hx + t); m.box('mid', (x - .05, y - .95, z - .75), (x + s * .16, y + .95, z + .75), .07).mark('black', rect(y - .6, y + .6, z - .4, z + .4), 'x' if s > 0 else '-x', (x + s * .16, 0, 0))
def line(a, b): return lambda y: tuple(p + (q - p) * (y - a[0]) / (b[0] - a[0]) for p, q in zip(a[1:], b[1:]))
STRAPS = dict(AR=((-20.6, -10.6), line((-20.6, 2.06, 3.77, 14.12, 0), (-10.6, 2.06, 6.17, 14.12, 0)), 7.6), AK=((-24.9, -14.9), line((-24.9, 1.64, -2.8, 8.76, 0), (-14.9, 1.64, 1.91, 10.42, 0)), 1.2),
    LMG=((-34., -28.), line((-34.7, 1.48, .26, 13.92, 0), (-28.7, 1.48, .67, 13.86, 0)), 4.), Shotgun=((-22.4, -14.4), line((-23.4, 2.98, 3.44, 10.8, 0), (-13.4, 2.98, 4.5, 11.0, 0)), 5.2), Sniper=((-24.6, -14.), line((-25.8, 1.4, 3.7, 14.56, .08), (-13.8, 1.4, 8.62, 14.58, .08)), 10.4))
for g, (ys, f, z) in STRAPS.items():
    m = named('Straps_' + g, Model())
    for y in ys: strap(m, y - .8, y + .8, f, buckle=f(y)[1] + 1.6)
@model
def Stock_Cheek(m):                              # z = 0 on the comb, 13 long
    m.prism('tandark', [(-2.5, -3.4), (-2.12, -3.4), (-2.12, .02), (2.12, .02), (2.12, -3.4), (2.5, -3.4), (2.6, -3.1), (2.6, -.1), (2., .55), (-2., .55), (-2.6, -.1), (-2.6, -3.1)], -6.6, 6.6, 'y', .1)
    m.prism('tan', [(-2.8, -2.5), (-2.3, -2.5), (-2.3, .2), (2.3, .2), (2.3, -2.5), (2.8, -2.5), (3., -2.2), (3., .3), (2.1, 1.35), (-2.1, 1.35), (-3., .3), (-3., -2.2)], -5.7, 5.7, 'y', .2)
    for y in (-1.95, 1.95): m.prism('tandark', [(-3.07, -2.1), (-2.9, -2.1), (-2.9, .2), (-2.0, 1.25), (2.0, 1.25), (2.9, .2), (2.9, -2.1), (3.07, -2.1), (3.07, .34), (2.13, 1.42), (-2.13, 1.42), (-3.07, .34)], y - .14, y + .14)
@model
def Stock_Pad(m):                                # y = 0 on the butt's end, z = 0 its middle, 13 high
    o = lambda k, h: rect(-2.1 + k, 2.1 - k, -h, h, .7 - k * .3)
    m.loft([[(p[0], y, p[1]) for p in o(k, h)] for y, k, h in ((1.1, .02, 6.75), (-.5, 0, 6.8), (-.7, .28, 6.5), (-1.0, .28, 6.5), (-1.2, 0, 6.8), (-2.2, 0, 6.8), (-2.8, .45, 6.3))], ['dark', 'dark', 'mid', 'rubber', 'rubber', 'rubber'])
    for z in (-5., -3., -1., 1., 3., 5.): m.box('rubber', (-1.4, -3.1, z - .55), (1.4, -2.6, z + .55), .2)
    for s, a in ((1, 'x'), (-1, '-x')):
        for z in (-3.9, -1.3, 1.3, 3.9): m.prism('black', rect(-2.0, -1.4, z - .8, z + .8, .2), 2.0, 2.06, a, at=(s * .06, 0, 0))
        m.bolt((s * 2.1, .4, 4.6), a, .34, .14).bolt((s * 2.1, .4, -4.6), a, .34, .14)
def shell(m, y, c, r=.86, long=5.4, x=-.95):     # a shotgun shell, brass down
    m.lathe([(-2.75, r * 1.12, 'brass'), (-2.5, r * 1.12), (-2.45, r), (-1.2, r, c), (long - 3.0, r), (long - 2.75, r * .8), (long - 2.75, r * .45, 'black'), (long - 2.95, r * .3)], 8, 'z', (x, y, 0))
def cartridge(m, y, r=.72, x=-.85):              # a rifle round, tip up
    m.lathe([(-3.0, r * .9, 'brass'), (-2.8, r), (-2.7, r * .8), (-2.55, r), (1.2, r * .94), (1.9, r * .56), (2.4, r * .56, 'copper'), (3.3, r * .42), (4.0, r * .1)], 8, 'z', (x, y, 0))
def holder(m, n, put, step, thick):              # x = 0 on the stock's right side, z = 0 its middle
    l = n * step / 2 + .5; m.box('olivedark', (-.34, -l, -2.5), (.0, l, 2.0), .12)
    for z0, z1 in ((-1.7, -.5), (.35, 1.25)):    # an elastic band waving round them
        o = [(0.05, -l + .1)]; i = []
        for k in range(n):
            y = -n * step / 2 + step * (k + .5); a = thick; o += [(-a * .55, y - step * .47), (-a - .02, y - step * .24), (-a - .02, y + step * .24), (-a * .55, y + step * .47)]
        m.prism('olive', o + [(0.05, l - .1)], z0, z1, 'z')
    for k in range(n): put(-n * step / 2 + step * (k + .5))
@model
def Stock_Shells(m): holder(m, 5, lambda y: shell(m, y, 'red'), 2.05, 1.92)
@model
def Stock_Rounds(m): holder(m, 6, lambda y: cartridge(m, y), 1.7, 1.68)
@model
def Stock_Bag(m):                                # x = 0 on the stock's right side
    m.box('tan', (-2.5, -4.6, -2.9), (0., 4.6, 2.3), .35).prism('sand', [(.02, 2.0), (.02, 2.65), (-2.4, 2.65), (-2.85, 2.2), (-2.85, -.3), (-2.6, -.6), (-2.45, -.3), (-2.45, 2.)], -4.75, 4.75, 'y', .16)
    for y in (-2.4, 2.4): m.box('leather', (-3.0, y - .5, -1.7), (-2.6, y + .5, 2.3), .1).box('steel', (-3.12, y - .62, -.6), (-2.92, y + .62, .3), .06).box('black', (-3.16, y - .35, -.38), (-3.06, y + .35, .08), .03)
    m.box('tandark', (-2.62, -4.0, -2.6), (-2.4, 4.0, -1.9), .08).box('tandark', (-2.0, -4.75, -2.3), (-.5, -4.5, 1.5), .08).box('tandark', (-2.0, 4.5, -2.3), (-.5, 4.75, 1.5), .08)
    m.prism('olivedark', rect(-.75, .75, .75, 1.5, .12), 2.84, 2.92, '-x').prism('amber', [(-.5, .9), (0, 1.35), (.5, .9), (.5, 1.05), (0, 1.5), (-.5, 1.05)], 2.9, 2.95, '-x', at=(0, 0, -.05))

# ================================================================ whole stocks, in the axes of their gun; the gun's own one is hidden (slot OwnStock)
def side(m, c, o, hx, ch=.3, holes=(), hole='black', x=0.): return m.prism(c, o, x - hx, x + hx, 'x', ch if not holes else min(ch, .22), holes, hole)
def pad(m, o, hx, ribs=(), c='rubber', x=0.):    # the rubber end; ribs: (y0, z0, y1, z1) grooves across its back
    side(m, c, o, hx, .35, x=x)
    for y0, z0, y1, z1 in ribs: m.prism('black', [(y0 - .06, z0), (y0 + .3, z0), (y1 + .3, z1), (y1 - .06, z1)], x - hx + .45, x + hx - .45, 'x')
def ribsof(a, b, n, w=.35):                      # n grooves on the line from a to b (y, z)
    out = []
    for i in range(n):
        t = (i + 1) / (n + 1); y, z = a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t; k = (b[0] - a[0]) / (b[1] - a[1]) * w / 2; out.append((y - k, z - w / 2, y + k, z + w / 2))
    return out
def tube(m, y0, y1, z, r=1.36, c='dark', n=12): m.lathe([(y1, r * .82, c), (y1 + .3, r), (y0, r)], n, 'y', (0, 0, z))
ART = 12.06                                      # the middle of the AR's buffer tube; its own ends at y -16.1
@model
def Stock_AR_None(m):                            # the bare tube
    tube(m, -5.5, -10.4, ART, 1.36, 'mid'); m.lathe([(-8., 1.5, 'grey'), (-7.7, 1.62), (-6.7, 1.62), (-6.4, 1.5)], 12, 'y', (0, 0, ART))
    m.lathe([(-19.4, 1.25, 'dark'), (-19., 1.72), (-10.5, 1.72, 'dark'), (-10.1, 1.5)], 12, 'y', (0, 0, ART)); m.lathe([(-17.9, 1.725, 'black'), (-17.88, 1.75), (-17.42, 1.75), (-17.4, 1.725)], 12, 'y', (0, 0, ART))
    m.lathe([(-19.5, .5, 'black'), (-19.35, .7)], 8, 'y', (0, 0, ART))
@model
def Stock_AR_Crane(m):                           # tan, two fat sides, a lower strut in a triangle, rubber end
    tube(m, -5.5, -10.2, ART, 1.36, 'dark')
    m.prism('tan', [(-1.15, 14.25), (1.15, 14.25), (1.75, 13.7), (2.42, 12.1), (2.42, 11.), (1.85, 10.1), (-1.85, 10.1), (-2.42, 11.), (-2.42, 12.1), (-1.75, 13.7)], -23.2, -9.1, 'y', (.12, .5))
    side(m, 'tan', [(-10.3, 10.4), (-23.3, 10.4), (-23.3, 2.5), (-21.9, 2.5), (-14.6, 8.2), (-10.7, 8.9)], 1.05, holes=[[(-22.2, 8.9), (-22.2, 4.7), (-17., 8.9)]], hole='tandark')
    side(m, 'dark', [(-10.9, 8.95), (-14.4, 8.35), (-14.2, 7.75), (-12.2, 7.6), (-10.9, 8.2)], .75, .15)
    for s in (1, -1): m.mark('tandark', [(-21.8, 11.15), (-10.4, 11.15), (-10.4, 11.55), (-21.8, 11.55)], 'x' if s > 0 else '-x', (s * 2.42, 0, 0)); m.bolt((s * 1.05, -20.3, 9.55), 'x' if s > 0 else '-x', .5, .18, 'dark')
    o = [(-23.1, 14.35), (-24.2, 14.3), (-24.95, 13.4), (-24.75, 7.5), (-24.35, 2.3), (-23.1, 2.2)]; pad(m, o, 1.85, ribsof((-24.95, 13.), (-24.75, 7.5), 5) + ribsof((-24.75, 7.5), (-24.35, 2.3), 4))
@model
def Stock_AR_Skeleton(m):                        # a light frame with nothing in it
    tube(m, -5.5, -9., ART, 1.36, 'dark'); m.lathe([(-10.6, 1.8, 'steel'), (-10.3, 1.95), (-8.7, 1.95), (-8.4, 1.8)], 10, 'y', (0, 0, ART))
    m.prism('grey', [(-1., 14.), (1., 14.), (1.7, 13.2), (1.7, 11.1), (1.1, 10.3), (-1.1, 10.3), (-1.7, 11.1), (-1.7, 13.2)], -17.2, -10.2, 'y', .3)
    side(m, 'grey', [(-16.4, 13.7), (-24.1, 13.7), (-23.9, 2.6), (-22.2, 2.6), (-10.9, 10.4), (-10.9, 11.4), (-16.4, 11.4)], .62, holes=[[(-17.6, 12.6), (-22.8, 12.6), (-22.8, 5.), (-15.6, 9.9), (-17.6, 10.6)]], hole='mid')
    for s in (1, -1):
        for y in (-11.9, -13.7, -15.5): m.disc('black', (s * 1.7, y, 12.15), 'x' if s > 0 else '-x', .5, 8)
    side(m, 'mid', [(-23.6, 13.9), (-24.3, 13.9), (-24.1, 2.4), (-23.4, 2.4)], 1.5, .15); pad(m, [(-24.2, 13.9), (-24.75, 13.5), (-24.55, 2.9), (-24., 2.4)], 1.6)
@model
def Stock_AR_Wire(m):                            # two thin rods and a small end, short tube between them
    m.prism('gun', [(-1.4, 13.75), (1.4, 13.75), (2.35, 13.), (2.35, 11.1), (1.4, 10.4), (-1.4, 10.4), (-2.35, 11.1), (-2.35, 13.)], -8.6, -5.5, 'y', .3)
    for s in (1, -1): m.lathe([(-24., .4, 'steel'), (-8.4, .4)], 8, 'y', (s * 1.78, 0, ART)); m.bolt((s * 2.35, -7.05, ART), 'x' if s > 0 else '-x', .5, .2, 'steel')
    m.prism('gun', [(-1.3, 13.3), (1.3, 13.3), (2.35, 12.8), (2.35, 11.3), (1.3, 10.8), (-1.3, 10.8), (-2.35, 11.3), (-2.35, 12.8)], -23.7, -22.3, 'y', .2)
    pad(m, [(-23.2, 13.6), (-23.9, 13.6), (-24.5, 12.6), (-24.2, 9.4), (-24.6, 6.2), (-24.1, 5.4), (-23.3, 5.8), (-23.1, 9.4)], 2., ribsof((-24.5, 12.6), (-24.2, 9.4), 3))
@model
def Stock_AR_Heavy(m):                           # solid, with a cheek piece on posts and an end on a wheel
    tube(m, -5.5, -9.2, ART, 1.4, 'dark')
    m.prism('gun', [(-1.4, 13.6), (1.4, 13.6), (2.1, 12.8), (2.1, 10.2), (1.5, 9.3), (-1.5, 9.3), (-2.1, 10.2), (-2.1, 12.8)], -22.6, -8.4, 'y', .4)
    side(m, 'gun', [(-9.6, 9.8), (-22.6, 9.8), (-22.6, 1.4), (-18.9, 1.4), (-17.6, 3.6), (-14.4, 4.4), (-12.6, 7.4), (-9.6, 8.3)], 1.45, holes=[[(-20.6, 7.6), (-20.6, 5.4), (-15.4, 5.6), (-14.4, 7.6)]], hole='black')
    m.prism('tandark', [(-1.1, 15.3), (1.1, 15.3), (1.8, 14.6), (2.05, 13.2), (1.6, 12.9), (-1.6, 12.9), (-2.05, 13.2), (-1.8, 14.6)], -20.8, -11., 'y', .4)
    for s in (1, -1):
        a = 'x' if s > 0 else '-x'; m.bolt((s * 2.1, -16., 11.6), a, .95, .5, 'steel', 8); m.bolt((s * 1.45, -21.6, 3.2), a, .5, .2, 'steel')
        for y in (-12.4, -13.2, -14.): m.mark('black', rect(y - .18, y + .18, 9.95, 11.9), a, (s * 2.1, 0, 0))
    for z in (11.6, 4.): m.lathe([(-24.4, .45, 'steel'), (-22.4, .45)], 8, 'y', (0, 0, z))
    m.lathe([(-23.75, .95, 'steel'), (-23.55, 1.15), (-23.05, 1.15), (-22.85, .95)], 10, 'y', (0, 0, 7.8))
    side(m, 'gun', [(-23.8, 14.), (-24.4, 14.), (-24.4, 1.), (-23.8, 1.)], 1.75, .15); o = [(-24.3, 14.2), (-25.3, 14.1), (-26., 13.2), (-25.6, 7.2), (-25.9, 1.4), (-25.2, .8), (-24.3, .8)]; pad(m, o, 1.95, ribsof((-26., 13.), (-25.6, 7.2), 5) + ribsof((-25.6, 7.2), (-25.9, 1.4), 5))

@model
def Stock_AK_None(m):                            # a cap on the back of the receiver, with a sling ring
    side(m, 'gun', [(-3.7, 12.1), (-4.5, 11.7), (-4.9, 10.8), (-4.9, 8.5), (-4.4, 7.6), (-3.3, 7.3)], 1.55, .25)
    m.lathe([(-5.35, .75, 'steel'), (-5.2, .95), (-4.7, .95)], 8, 'y', (0, 0, 9.7)); m.sweep('steel', [(0, -5.75 + .85 * math.cos(a), 9.7 + .85 * math.sin(a)) for a in (i * math.pi / 4 for i in range(8))], .16, 4, True)
    for s in (1, -1): m.bolt((s * 1.55, -4.2, 9.7), 'x' if s > 0 else '-x', .42, .16, 'steel')
@model
def Stock_AK_Wire(m):                            # the folding triangle of steel
    side(m, 'gun', [(-3.6, 11.6), (-5.9, 11.1), (-6.4, 10.4), (-6.4, 7.2), (-5.6, 6.7), (-3.1, 7.)], 1.5, .25); m.lathe([(6., .7, 'steel'), (6.2, .9), (11.6, .9), (11.8, .7)], 8, 'z', (0, -6.3, 0))
    m.sweep('mid', [(0, -5.7, 10.3), (0, -27.9, 7.9), (0, -29., 7.2), (0, -27.5, -3.3), (0, -26.3, -3.4), (0, -7.4, 7.2), (0, -5.7, 7.7)], .62, 6)
    m.sweep('mid', [(0, -21.6, 8.6), (0, -20.6, .1)], .42, 6)
    side(m, 'gun', [(-28.6, 8.6), (-29.4, 8.4), (-29.8, 7.2), (-28.4, -3.2), (-27.6, -4.), (-27., -3.8), (-28.1, 2.6)], 1.45, .2)
@model
def Stock_AK_Poly(m):                            # black plastic with a hole
    side(m, 'gun', [(-3.6, 11.3), (-6., 10.9), (-6., 7.2), (-3.2, 7.4)], 1.35, .2)
    o = [(-5., 11.5), (-13., 10.6), (-28.4, 9.), (-27.2, -3.6), (-24.6, -3.6), (-14.6, 4.6), (-9.2, 6.5), (-5., 6.9)]; side(m, 'dark', o, 1.5, holes=[[(-25.4, 5.6), (-24.6, -.4), (-23.6, -.5), (-15.6, 5.9), (-16.4, 6.9)]], hole='black')
    for s in (1, -1):
        a = 'x' if s > 0 else '-x'
        for k in range(4): y = -9. - k * 1.5; m.mark('black', [(y, 7.6 - k * .15), (y - .5, 7.6 - k * .15), (y - .8, 9.7 - k * .15), (y - .3, 9.7 - k * .15)], a, (s * 1.5, 0, 0))
        m.bolt((s * 1.5, -26.3, 7.1), a, .5, .16, 'steel')
    o = [(-28., 9.3), (-29.2, 9.1), (-30., 8.2), (-29.3, 2.8), (-28.6, -3.2), (-28., -3.9), (-26.9, -3.9)]; pad(m, o, 1.7, ribsof((-30., 8.), (-29.3, 2.8), 5) + ribsof((-29.3, 2.8), (-28.6, -3.2), 5))
@model
def Stock_AK_Heavy(m):                           # thick wood with a leather cheek and a thick end
    side(m, 'gun', [(-3.6, 11.5), (-6.4, 11.), (-6.4, 6.9), (-3.2, 7.2)], 1.45, .2)
    o = [(-5.4, 11.7), (-9., 11.), (-12., 11.4), (-28., 9.4), (-26.6, -5.), (-21.6, -5.), (-12.4, 2.6), (-9.4, 5.6), (-5.4, 6.4)]; side(m, 'leather', o, 1.95, holes=[[(-22.4, 4.), (-21.4, -1.2), (-20.2, -1.4), (-13.8, 3.9), (-14.6, 5.4)]], hole='wooddark')
    c = Model(); c.prism('dark', [(-1.3, 1.1), (1.3, 1.1), (2.2, .3), (2.2, -2.6), (-2.2, -2.6), (-2.2, .3)], -5.2, 5.2, 'y', .4); m.add(c, (0, -19.2, 10.7), 7.1)
    for s in (1, -1): m.bolt((s * 1.95, -7., 8.8), 'x' if s > 0 else '-x', .55, .2, 'steel')
    side(m, 'black', [(-27.4, 9.5), (-28.2, 9.4), (-26.8, -5.1), (-26., -5.1)], 1.97, .12); o = [(-28., 9.7), (-29.8, 9.4), (-30.6, 8.4), (-29.6, 2.2), (-28.9, -4.4), (-28.2, -5.3), (-26.6, -5.3)]; pad(m, o, 2.05, ribsof((-30.6, 8.2), (-29.6, 2.2), 5) + ribsof((-29.6, 2.2), (-28.9, -4.2), 5))

SMR = -9.22                                      # the SMG's flat back
@model
def Stock_SMG_Wire(m):                           # wire that slides out of the back
    m.box('gun', (-1.9, SMR - .9, 5.2), (1.9, SMR + .1, 7.1), .2)
    for s in (1, -1): m.sweep('steel', [(s * 1.35, SMR - .5, 6.2), (s * 1.35, -23.2, 6.2)], .34, 6)
    pad(m, [(-22.7, 10.2), (-23.6, 10.2), (-24.1, 9.2), (-23.7, 5.4), (-24.1, 1.6), (-23.6, .8), (-22.8, 1.2), (-22.7, 5.4)], 1.75, ribsof((-24.1, 9.2), (-23.7, 5.4), 4) + ribsof((-23.7, 5.4), (-24.1, 1.6), 4))
    m.box('gun', (-1.75, -22.9, 5.4), (1.75, -21.9, 7.), .2)
@model
def Stock_SMG_Brace(m):                          # short and solid; slim and low, as it is close to the eye
    m.box('gun', (-1.7, SMR - .8, 4.9), (1.7, SMR + .1, 8.9), .25)
    side(m, 'dark', [(SMR - .6, 8.7), (-16.1, 8.2), (-16.1, .2), (-14.6, .2), (-12.4, 3.9), (SMR - .6, 5.1)], .85, holes=[[(-15.1, 6.7), (-15.1, 3.4), (-14., 3.4), (-11.8, 5.6), (-11.8, 6.9)]], hole='black')
    for s in (1, -1): m.bolt((s * .85, -10.9, 7.7), 'x' if s > 0 else '-x', .4, .16, 'steel')
    pad(m, [(-15.9, 8.5), (-16.7, 8.4), (-17.2, 7.6), (-16.9, 4.4), (-17.1, .8), (-16.6, 0.), (-15.9, 0.)], 1.2, ribsof((-17.2, 7.5), (-16.9, 4.4), 3) + ribsof((-16.9, 4.4), (-17.1, .8), 3))

@model
def Stock_SG_None(m):                            # the pistol grip stays alone: a cap and a ring
    side(m, 'gun', [(2.6, 10.1), (.9, 10.), (.1, 9.2), (.1, 7.6), (.7, 6.9), (1.4, 7.)], 1.2, .2); m.sweep('steel', [(0, -.6 + .8 * math.cos(a), 8.4 + .8 * math.sin(a)) for a in (i * math.pi / 4 for i in range(8))], .16, 4, True)
    for s in (1, -1): m.bolt((s * 1.2, 1., 8.4), 'x' if s > 0 else '-x', .4, .5, 'steel')
@model
def Stock_SG_Collapse(m):                        # a round tube, the end slides on it
    side(m, 'gun', [(2.7, 10.4), (-1.6, 10.6), (-2.2, 9.9), (-2.2, 7.4), (-1.5, 6.9), (1.4, 6.9)], 1.45, .25); tube(m, -1.8, -20., 8.75, 1.3, 'mid')
    for k in range(5): m.lathe([(-6.6 - k * 1.7, 1.31, 'black'), (-6.58 - k * 1.7, 1.33), (-6.22 - k * 1.7, 1.33), (-6.2 - k * 1.7, 1.31)], 12, 'y', (0, 0, 8.75))
    m.prism('tandark', [(-1.1, 10.7), (1.1, 10.7), (1.9, 9.9), (1.9, 7.6), (1.3, 6.8), (-1.3, 6.8), (-1.9, 7.6), (-1.9, 9.9)], -27.2, -15.4, 'y', .4)
    side(m, 'tandark', [(-16.4, 7.2), (-27.2, 7.2), (-27.2, -1.2), (-24.6, -1.2), (-20.2, 4.6), (-16.4, 5.6)], 1.15, .2)
    side(m, 'dark', [(-17., 5.9), (-20.2, 5.1), (-20., 4.4), (-18.4, 4.2), (-17., 4.9)], .7, .15)
    for s in (1, -1): m.mark('black', [(-25.8, 1.), (-25.2, 1.), (-23., 5.6), (-25.8, 5.6)], 'x' if s > 0 else '-x', (s * 1.15, 0, 0))
    o = [(-26.9, 10.9), (-28.1, 10.8), (-28.8, 9.8), (-28.4, 4.4), (-28.4, -.8), (-27.8, -1.6), (-26.9, -1.6)]; pad(m, o, 1.9, ribsof((-28.8, 9.6), (-28.4, 4.4), 5) + ribsof((-28.4, 4.4), (-28.4, -.8), 4))
@model
def Stock_SG_Heavy(m):                           # full, with a thick red pad
    o = [(2.8, 10.5), (-2.4, 10.7), (-6., 10.), (-26.8, 9.2), (-26., -2.8), (-22.4, -2.8), (-8.6, 4.2), (-3.4, 6.3), (1.2, 6.9)]; side(m, 'dark', o, 1.5, .4)
    side(m, 'mid', [(-7.6, 10.3), (-24.6, 9.7), (-24.2, 6.4), (-10.4, 6.9)], 1.85, .45)
    for s in (1, -1): m.mark('black', [(-24., .2), (-23.8, -1.6), (-22.6, -1.6), (-14.6, 2.7), (-15.6, 4.6)], 'x' if s > 0 else '-x', (s * 1.5, 0, 0))
    side(m, 'bone', [(-26.2, 9.4), (-26.9, 9.4), (-26.2, -3.), (-25.5, -3.)], 1.62, .1); o = [(-26.7, 9.7), (-28.8, 9.5), (-29.6, 8.5), (-29., 3.2), (-28.6, -2.4), (-27.9, -3.2), (-26., -3.2)]; pad(m, o, 1.85, ribsof((-29.6, 8.4), (-29., 3.2), 5) + ribsof((-29., 3.2), (-28.6, -2.3), 5), 'leather')

@model
def Stock_LMG_Skeleton(m):                       # tubes and plates, open
    m.prism('gun', [(-1.3, 15.2), (1.3, 15.2), (1.9, 14.4), (1.9, 9.2), (1.3, 8.4), (-1.3, 8.4), (-1.9, 9.2), (-1.9, 14.4)], -11.9, -9.2, 'y', .35)
    for s in (1, -1): m.sweep('mid', [(s * 1.05, -11., 13.2), (s * 1.05, -35.4, 13.2)], .52, 6)
    m.sweep('mid', [(0, -11., 9.8), (0, -17., 9.4), (0, -34.6, 2.6)], .62, 6); m.sweep('mid', [(0, -22.4, 13.), (0, -24.8, 6.6)], .5, 6)
    side(m, 'grey', [(-22.6, 14.3), (-32.8, 14.3), (-32.8, 13.2), (-22., 13.2)], 1.75, .3)
    side(m, 'gun', [(-34.6, 14.6), (-35.6, 14.6), (-35.6, 1.4), (-34.6, 1.4)], 1.5, .2)
    pad(m, [(-35.5, 14.7), (-36.3, 14.6), (-36.9, 13.6), (-36.5, 8.), (-36.7, 2.2), (-36.2, 1.3), (-35.5, 1.3)], 1.75, ribsof((-36.9, 13.4), (-36.5, 8.), 5) + ribsof((-36.5, 8.), (-36.7, 2.2), 5))
@model
def Stock_LMG_Heavy(m):                          # a big block with a cheek, a hand hook under it and a thick end
    m.prism('gun', [(-1.4, 15.4), (1.4, 15.4), (2., 14.6), (2., 8.8), (1.4, 8.), (-1.4, 8.), (-2., 8.8), (-2., 14.6)], -12.2, -8.8, 'y', .35)
    o = [(-11.4, 15.), (-15., 14.6), (-34.6, 14.6), (-34.6, -.4), (-31., -.4), (-29.6, 2.4), (-25.2, 2.4), (-23.4, 5.4), (-17.4, 7.6), (-11.4, 8.4)]; side(m, 'mid', o, 1.8, holes=[[(-32.4, 7.8), (-32.4, 5.2), (-25.4, 5.), (-22.6, 7.8)]], hole='black')
    m.prism('dark', [(-1.2, 16.1), (1.2, 16.1), (2.05, 15.3), (2.15, 12.6), (-2.15, 12.6), (-2.05, 15.3)], -30.6, -19.4, 'y', .4)
    for s in (1, -1):
        a = 'x' if s > 0 else '-x'; m.bolt((s * 1.8, -14., 11.4), a, .7, .25, 'steel')
        for y in (-27.6, -25., -22.4): m.mark('black', rect(y - .9, y + .9, 9.6, 10.2), a, (s * 1.8, 0, 0))
    side(m, 'black', [(-34.4, 14.7), (-35., 14.7), (-35., -.5), (-34.4, -.5)], 1.82, .1); o = [(-34.9, 15.), (-36.5, 14.9), (-37.3, 13.8), (-36.8, 7.2), (-37.1, .4), (-36.4, -.7), (-34.9, -.7)]; pad(m, o, 2.05, ribsof((-37.3, 13.6), (-36.8, 7.2), 6) + ribsof((-36.8, 7.2), (-37.1, .4), 6))

# The sniper (L96A1) is cut straight through behind its grip hole at y -9.6. Every stock starts with a plate a little bigger than that face.
def l96(d, top=0., low=0.): return [(-2.09 - d, -.1), (-1.5 - d * .5, -1.05 - d - low), (1.5 + d * .5, -1.05 - d - low), (2.09 + d, -.1), (2.09 + d, 10.13), (.92 + d * .6, 11.55 + d + top), (-.92 - d * .6, 11.55 + d + top), (-2.09 - d, 10.13)]
@model
def Stock_SR_Light(m):                           # folds: a hinge, one bar, one strut, a small end
    m.prism('gun', l96(.16), -10.5, -9.35, 'y', (.3, 0)); m.prism('grey', [(-1.45, 3.4), (1.45, 3.4), (1.45, 10.6), (1., 11.05), (-1., 11.05), (-1.45, 10.6)], -12.4, -10.4, 'y', (.3, 0))
    m.lathe([(2.9, .5, 'steel'), (3.1, .74), (10.4, .74), (10.6, .5)], 8, 'z', (1.75, -11.3, 0))
    for z in (5., 8.4): m.lathe([(z, .76, 'black'), (z + .02, .8), (z + .28, .8), (z + .3, .76)], 8, 'z', (1.75, -11.3, 0))
    side(m, 'grey', [(-12., 10.9), (-29.2, 10.9), (-29.2, -1.4), (-27.6, -1.6), (-12., 3.8)], .8, holes=[[(-14.2, 8.9), (-14.2, 5.6), (-27.2, 1.1), (-27.2, 8.9)]], hole='mid')
    m.prism('dark', [(-.9, 12.9), (.9, 12.9), (1.5, 12.2), (1.6, 10.2), (-1.6, 10.2), (-1.5, 12.2)], -25.4, -15.6, 'y', .4)
    for s in (1, -1): m.bolt((s * .8, -28.2, 9.4), 'x' if s > 0 else '-x', .45, .2, 'steel')
    o = [(-28.9, 11.4), (-30.1, 11.3), (-30.8, 10.3), (-30.3, 5.), (-30.5, -1.), (-30., -1.9), (-28.9, -1.9)]; pad(m, o, 1.45, ribsof((-30.8, 10.1), (-30.3, 5.), 5) + ribsof((-30.3, 5.), (-30.5, -.8), 5))
@model
def Stock_SR_Heavy(m):                           # a chassis: cheek piece on posts, end on two rods and a wheel, a hook for the free hand
    m.prism('gun', l96(.16), -11.2, -9.35, 'y', (.3, 0))
    o = [(-10.6, 11.2), (-26.4, 11.2), (-26.4, -2.8), (-21.4, -2.8), (-21., -1.6), (-23., -.8), (-23.4, 1.6), (-16.4, 2.4), (-13.2, -.4), (-10.6, -.7)]
    side(m, 'tandark', o, 1.7, holes=[[(-23.6, 8.8), (-23.6, 4.6), (-16.2, 5.2), (-13.4, 7.2), (-13.4, 8.8)]], hole='black')
    m.prism('dark', [(-1., 15.1), (1., 15.1), (1.9, 14.2), (2.05, 12.4), (-2.05, 12.4), (-1.9, 14.2)], -24.4, -12.8, 'y', .45)
    for y in (-15.4, -21.8): m.lathe([(10.8, .52, 'steel'), (12.8, .52)], 8, 'z', (0, y, 0))
    for s in (1, -1): a = 'x' if s > 0 else '-x'; m.bolt((s * 1.7, -18.6, 10.1), a, .95, .5, 'steel', 8); m.bolt((s * 1.7, -25., 3.), a, .5, .2, 'steel'); m.bolt((s * 1.7, -12.1, 10.), a, .5, .2, 'steel'); m.bolt((s * 1.7, -12.1, 1.), a, .5, .2, 'steel')
    for z in (9.2, .4): m.lathe([(-29., .5, 'steel'), (-26.2, .5)], 8, 'y', (0, 0, z))
    m.lathe([(-28.1, 1.05, 'steel'), (-27.9, 1.3), (-27., 1.3), (-26.8, 1.05)], 10, 'y', (0, 0, 4.9)); side(m, 'gun', [(-28.2, 11.7), (-28.9, 11.7), (-28.9, -3.2), (-28.2, -3.2)], 1.8, .15)
    o = [(-28.8, 12.), (-30., 11.9), (-30.9, 10.8), (-30.3, 5.), (-30.6, -2.6), (-30., -3.5), (-28.8, -3.5)]; pad(m, o, 2., ribsof((-30.9, 10.6), (-30.3, 5.), 5) + ribsof((-30.3, 5.), (-30.6, -2.4), 6))
@model
def Stock_SR_Wood(m):                            # one piece of dark wood with a raised comb, a light line and a rubber end
    m.prism('gun', l96(.16), -10., -9.35, 'y', (.15, 0))
    st = [(-9.8, 2.1, -1.0, 11.6), (-12.2, 2.0, .3, 11.5), (-14.4, 2.1, 1.5, 12.0), (-16., 2.15, 1.2, 13.2), (-23.6, 2.15, -.9, 13.2), (-25.4, 2.1, -1.4, 12.), (-28.6, 2.1, -2.3, 11.9)]
    m.loft([[(x, y, z) for x, z in rect(-hx, hx, lo, hi, .85)] for y, hx, lo, hi in st[::-1]], ['leather'] * 6)
    for s in (1, -1): a = 'x' if s > 0 else '-x'; m.prism('leather', [(-16.4, 12.2), (-23.4, 12.2), (-24.2, 9.6), (-22., 7.8), (-17.4, 8.4), (-15.4, 10.2)], min(s * 2., s * 2.5), max(s * 2., s * 2.5), 'x', (.0, .3) if s > 0 else (.3, .0)); m.bolt((s * 2.05, -11.2, 5.4), a, .55, .15, 'steel')
    m.box('steel', (-.35, -24.6, -2.5), (.35, -23., -.8), .1); m.mark('black', ngon(8, .32, -23.8, -1.95), 'x', (.35, 0, 0)); m.mark('black', ngon(8, .32, -23.8, -1.95), '-x', (-.35, 0, 0))
    side(m, 'tandark', [(-28.4, 11.95), (-28.95, 11.95), (-28.95, -2.4), (-28.4, -2.4)], 2.12, .1)
    o = [(-28.8, 12.), (-30.2, 11.9), (-31., 10.8), (-30.4, 5.), (-30.7, -1.6), (-30.1, -2.5), (-28.8, -2.5)]; pad(m, o, 2.1, ribsof((-31., 10.6), (-30.4, 5.), 5) + ribsof((-30.4, 5.), (-30.7, -1.4), 5))

# ================================================================ charms: they hang from the origin; flat sides look left and right
def chain(m, c='steel', links=2, z=0., clip=True):
    """A clip at the top, then links; returns where the next thing hangs"""
    if clip: m.sweep('light', [(0, y, w) for y, w in ((-.22, .12), (0, .3), (.22, .12), (.22, -.42), (0, -.6), (-.22, -.42))], .085, 4, True); z -= .42
    for i in range(links):
        l = [(-.19, 0.), (-.1, .14), (.1, .14), (.19, 0.), (.19, -.42), (.1, -.56), (-.1, -.56), (-.19, -.42)]
        m.sweep(c, [((a, 0, z + w) if i % 2 == 0 else (0, a, z + w)) for a, w in l], .075, 4, True, (0, 1, 0) if i % 2 == 0 else (1, 0, 0)); z -= .43
    return z
def loop(m, z, c='steel', r=.28, flat=(1, 0, 0)): m.sweep(c, [((0, r * math.cos(a), z + r * math.sin(a)) if flat[0] else (r * math.cos(a), 0, z + r * math.sin(a))) for a in (i * math.pi / 3 for i in range(6))], .07, 4, True, flat); return z - r
@model
def Charm_Eye(m):                                # x = 0 on the gun's left side; the charm's place is .42 further out
    m.box('mid', (-.25, -.42, -.36), (.14, .42, .36), .09); m.sweep('steel', [(.12, 0, .2), (.4, 0, .22), (.56, 0, 0), (.4, 0, -.22), (.12, 0, -.2)], .085, 4, flat=(0, 1, 0))
@model
def Charm_Tags(m):
    z = loop(m, chain(m, 'light', 2) - .1, 'light', .3) - .1
    def tag(c, edge):
        t = Model(); o = rect(-.95, .95, -3.2, 0, .42); t.prism(edge, inset(ccw(o), -.09), -.07, .07, 'x', .03, [ngon(6, .2, 0, -.42)]).prism(c, o, -.12, .12, 'x', .04, [ngon(6, .2, 0, -.42)])
        for s, a in ((1, 'x'), (-1, '-x')):
            for k, w in enumerate((.62, .5, .66, .4)): t.mark('mid', rect(-.66, -.66 + w * 2, -1.18 - k * .42, -.98 - k * .42), a, (s * .12, 0, 0))
        return t
    m.add(tag('steel', 'black'), (.16, .12, z + .35), rx=13).add(tag('light', 'rubber'), (-.12, 0, z + .35), rx=-5)
@model
def Charm_Skull(m):
    z = loop(m, chain(m, 'steel', 1) - .05, 'steel', .24) - .05; s = Model()
    ring = lambda w, hy, x0, x1, k=.35: [(p[0], p[1], w) for p in rect(x0, x1, -hy, hy, k)]
    s.loft([ring(1.5, .5, -.6, .4, .25), ring(1.25, 1.0, -1.1, .85, .4), ring(.6, 1.28, -1.35, 1.12, .5), ring(-.2, 1.25, -1.25, 1.2, .5), ring(-.6, 1.05, -.8, 1.15, .4), ring(-.95, .8, -.3, 1.12, .3)], ['bone'] * 5)
    s.loft([ring(-.85, .72, -.1, 1.02, .22), ring(-1.65, .66, 0., .98, .22), ring(-1.8, .5, .15, .85, .2)], ['bone', 'bonedark'])
    for y in (-.55, .55): s.lathe([(0, .02, 'black'), (.06, .44), (-.3, .4)], 6, 'x', (1.18, y, .02), open0=True).disc('red', (1.25, y, .02), 'x', .13, 6)
    s.mark('black', [(-.2, -.62), (.2, -.62), (0, -.2)], 'x', (1.2, 0, 0), .02)
    for y in (-.4, -.13, .14, .41): s.mark('black', rect(y - .035, y + .035, -1.6, -1.0), 'x', (1.02, 0, 0), .012)
    s.mark('black', rect(-.6, .6, -1.33, -1.25), 'x', (1.02, 0, 0), .014)
    m.add(s, (0, 0, z - 1.55))
@model
def Charm_Bullet(m):
    z = loop(m, chain(m, 'gold', 2) - .1, 'gold', .26, (1, 0, 0)); m.box('gold', (-.16, -.12, z - .12), (.16, .12, z + .12), .04)
    m.lathe([(.05, .62, 'golddark'), (.2, .74, 'gold'), (.4, .74), (.45, .58, 'golddark'), (.6, .58), (.65, .72, 'gold'), (2.5, .68), (2.95, .46), (3.3, .46, 'copper'), (3.9, .38), (4.4, .22), (4.6, .04)], 10, '-z', (0, 0, z))
@model
def Charm_Dice(m):
    z = chain(m, 'steel', 2)
    def die(c, pip):
        d = Model().box(c, (-.82, -.82, -.82), (.82, .82, .82), .2); P = {1: [(0, 0)], 2: [(-1, -1), (1, 1)], 3: [(-1, -1), (0, 0), (1, 1)], 4: [(-1, -1), (1, 1), (-1, 1), (1, -1)], 5: [(-1, -1), (1, 1), (-1, 1), (1, -1), (0, 0)], 6: [(-1, -1), (1, 1), (-1, 1), (1, -1), (-1, 0), (1, 0)]}
        for a, n in (('x', 5), ('-x', 2), ('y', 6), ('-y', 1), ('z', 3), ('-z', 4)):
            for u, v in P[n]: q = AXIS[a](u * .4, v * .4, .82); d.disc(pip, q, a, .14, 6)
        return d
    m.sweep('rubber', [(0, 0, z), (.0, .55, z - .8), (0, .95, z - 1.6)], .06, 4).sweep('rubber', [(0, 0, z), (0, -.5, z - 1.2), (0, -.7, z - 2.4)], .06, 4)
    m.add(die('white', 'black'), (.1, 1.0, z - 2.2), rx=24, rz=14).add(die('red', 'white'), (-.1, -.85, z - 3.1), rx=-17, rz=-20)
@model
def Charm_Grenade(m):
    z = chain(m, 'steel', 2); g = lambda a, r: [(a, r, 'olive'), (a + .5, r, 'olivedark'), (a + .55, r - .1), (a + .65, r - .1)]
    m.lathe([(0, .3, 'steel'), (.1, .42), (.7, .42), (.75, .6, 'olivedark'), (.95, .65)] + g(1.0, 1.02) + g(1.7, 1.14) + g(2.4, 1.02) + [(3.1, .85, 'olive'), (3.4, .5)], 8, '-z', (0, 0, z), cuts={(k, i): dict(u=((.0001, .08),), v=((0, 1),), depth=.1, floor='olivedark', wall='olivedark') for k in (5, 9, 13) for i in range(8)})
    m.prism('grey', [(.3, z - .02), (.62, z - .1), (1.2, z - .75), (1.38, z - 2.3), (1.2, z - 2.35), (1.02, z - .85), (.55, z - .35), (.3, z - .3)], -.2, .2, 'x', .04)
    m.sweep('light', [(0, -.75 + .42 * math.cos(a), z - .5 + .42 * math.sin(a)) for a in (i * math.pi / 4 for i in range(8))], .065, 4, True)
@model
def Charm_Ace(m):
    z = chain(m, 'steel', 2); c = rect(-1.35, 1.35, -3.9, 0, .28); m.prism('white', c, -.07, .07, 'x', .02, [ngon(6, .17, 0, -.3)], at=(0, 0, z + .3)).prism('black', inset(ccw(c), .06), -.055, .055, 'x', at=(0, 0, z + .3))
    leaf = [(0, .95), (.3, .5), (.78, .05), (.84, -.3), (.55, -.6), (.2, -.48), (.12, -.62), (.38, -.98), (-.38, -.98), (-.12, -.62), (-.2, -.48), (-.55, -.6), (-.84, -.3), (-.78, .05), (-.3, .5)]
    for s, a in ((1, 'x'), (-1, '-x')):
        m.prism('black', [(p[0], p[1] - 2.0) for p in leaf], .06, .14, a, at=(0, 0, z + .3))
        for y, w, k in ((-1.02, -.75, .3), (1.02, -3.4, -.3)): m.mark('black', [(p[0] * k + y, p[1] * k + w) for p in leaf], a, (s * .07, 0, z + .3))
@model
def Charm_Bolt(m):
    z = chain(m, 'steel', 2) - .02; o = [(.55, 0), (-.62, -2.0), (-.05, -2.0), (-.55, -4.2), (.95, -1.55), (.28, -1.55), (1.15, 0)]
    m.prism('orange', inset(ccw(o), -.13), -.14, .14, 'x', .03, at=(0, -.35, z)).prism('yellow', o, -.26, .26, 'x', .08, at=(0, -.35, z)); loop(m, z + .05, 'steel', .16)
@model
def Charm_Cat(m):
    z = loop(m, chain(m, 'gold', 1) - .05, 'gold', .22) + .02; t = Model(); r = lambda w, hx, hy, k=.4, y=0., x=0.: [(p[0] + x, p[1] + y, w) for p in rect(-hx, hx, -hy, hy, k)]
    t.loft([r(0, .45, .55, .25), r(-.25, .8, 1.0, .4), r(-.85, .92, 1.15, .45), r(-1.4, .8, 1.0, .4), r(-1.65, .5, .65, .25)], ['white'] * 4)                          # head, looks left (+x)
    t.loft([r(-1.55, .5, .62, .25), r(-1.75, .72, .85, .3), r(-2.7, .95, 1.12, .4), r(-3.5, .95, 1.15, .4), r(-3.75, .75, .95, .3)], ['white', 'white', 'white', 'bone'])     # body
    t.lathe([(-.12, .78, 'red'), (.12, .78)], 8, 'z', (0, 0, -1.68), sx=.95, sy=1.05).lathe([(-.2, .1, 'gold'), (-.1, .22), (.1, .22), (.2, .1)], 6, 'z', (.82, 0, -1.95))
    for s in (1, -1):
        t.prism('white', [(s * .35, -.15), (s * 1.0, -.45), (s * .92, .5)], -.22, .22, 'x', .04).mark('orange', [(s * .52, -.12), (s * .88, -.25), (s * .82, .28)], 'x', (.22, 0, 0))
        t.mark('black', [(s * .34, -.68), (s * .52, -.58), (s * .7, -.68), (s * .7, -.78), (s * .52, -.7), (s * .34, -.78)], 'x', (.92, 0, 0)); t.box('white', (.55, s * .55 - .3, -3.75), (1.15, s * .55 + .3, -3.4), .12)
        for w in (-.98, -1.12): t.mark('mid', [(s * .5, w), (s * .5, w - .05), (s * .98, w - .02 * s), (s * .98, w + .03)], 'x', (.85, 0, 0), .06)
    t.mark('orange', [(-.12, -.88), (.12, -.88), (0, -1.02)], 'x', (.92, 0, 0), .015)
    t.box('white', (-.1, .95, -2.4), (.5, 1.5, -.6), .18).box('bone', (-.15, .9, -.75), (.62, 1.55, -.1), .2)                                                              # the waving paw
    t.box('white', (.3, -1.35, -2.7), (.95, -.85, -2.1), .15); t.prism('gold', ngon(8, .62, .05, -2.75), .92, 1.12, 'x', .05).prism('golddark', rect(-.09, .2, -3.05, -2.45), 1.1, 1.16, 'x')
    m.add(t, (0, 0, z - .1))
@model
def Charm_Duck(m):
    z = loop(m, chain(m, 'steel', 1) - .05, 'steel', .22) + .02; t = Model(); r = lambda w, hx, y0, y1, k=.35: [(p[0], p[1], w) for p in rect(-hx, hx, y0, y1, k)]
    t.loft([r(0, .4, -.45, .35, .2), r(-.3, .75, -.8, .7, .35), r(-.9, .85, -.9, .8, .38), r(-1.4, .6, -.65, .6, .3)], ['yellow'] * 3)
    t.loft([r(-1.25, .5, -.9, .55, .25), r(-1.6, .95, -1.55, .95, .4), r(-2.3, 1.15, -1.7, 1.15, .45), r(-2.85, .95, -1.35, .95, .4), r(-3.0, .6, -.9, .6, .3)], ['yellow', 'yellow', 'yellow', 'orange'])
    t.loft([[(x, -1.35, w) for x, w in ((-.5, -2.0), (.5, -2.0), (.5, -1.75), (-.5, -1.75))], [(x, -2.2, w) for x, w in ((-.2, -1.35), (.2, -1.35), (.2, -1.15), (-.2, -1.15))]], ['yellow'])   # tail
    t.loft([[(x, .7, w) for x, w in ((-.45, -1.0), (.45, -1.0), (.45, -.7), (-.45, -.7))], [(x, 1.35, w) for x, w in ((-.32, -.98), (.32, -.98), (.32, -.84), (-.32, -.84))]], ['orange'])
    for s, a in ((1, 'x'), (-1, '-x')):
        t.disc('black', (s * .83, .3, -.62), a, .16, 6, .03).disc('white', (s * .83, .35, -.56), a, .05, 4, .045)
        t.prism('gold', [(-1.3, -1.75), (.35, -1.9), (.5, -2.2), (-.2, -2.55), (-1.1, -2.3)], .95, 1.22, a, (0, .08))
    m.add(t, (0, 0, z))
@model
def Charm_Star(m):
    z = chain(m, 'steel', 2); R = 1.6; o = [((R if i % 2 == 0 else R * .5) * math.sin(i * math.pi / 5), (R if i % 2 == 0 else R * .5) * math.cos(i * math.pi / 5)) for i in range(10)]; c = (0, 0, z - R + .12)
    for s in (1, -1):
        for i in range(10): a, b = o[i], o[(i + 1) % 10]; p = [plus(q, c) for q in ((s * .1, a[0], a[1]), (s * .1, b[0], b[1]), (s * .42, 0, 0))]; m.faces.append(('gold' if i % 2 else 'golddark', p if normal(p)[0] * s > 0 else p[::-1]))
    m.prism('golddark', o, -.1, .1, 'x', at=c)
    for i in range(0, 10, 2): m.lathe([(-.17, .1, 'gold'), (-.13, .2), (.13, .2), (.17, .1)], 6, 'x', plus(c, (0, o[i][0] * 1.02, o[i][1] * 1.02)))
    m.lathe([(-.5, .4, 'gold'), (-.42, .5), (.42, .5), (.5, .4)], 8, 'x', c).disc('red', plus(c, (.5, 0, 0)), 'x', .3, 8).disc('red', plus(c, (-.5, 0, 0)), '-x', .3, 8)
@model
def Charm_Eight(m):
    z = loop(m, chain(m, 'steel', 1) - .05, 'steel', .24) + .05; R = 1.45; c = (0, 0, z - R)
    m.lathe([(-R * math.cos(a), R * math.sin(a), 'black' if 1 else '') for a in [math.radians(k) for k in (22, 45, 68, 90, 112, 135, 158)]], 12, 'x', c)
    for s, a in ((1, 'x'), (-1, '-x')):
        m.lathe([(R * .9, .62, 'white'), (R * .965, .6)], 10, a, c, open0=True)
        for w in (.17, -.19): k = .2 if w < 0 else .17; ring = ngon(6, k, 0, w, 0.); m.prism('black', ring, R * .96, R * .985, a, 0, [ngon(6, k * .45, 0, w, 0.)], at=c)

# ---------------------------------------------------------------- out
def png(path):
    rows = math.ceil(len(NAMES) / COLS); w, h = COLS * FIELD, rows * FIELD; raw = b''
    for y in range(h): raw += b'\0' + b''.join(bytes(PALETTE[NAMES[min(len(NAMES) - 1, y // FIELD * COLS + x // FIELD)]]) for x in range(w))
    part = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(raw, 9)) + part(b'IEND', b''))
def fan(q, v):                                    # starts the face at the corner from which it can be cut into a fan of triangles
    def cross(a, b, c): e, g = [y - x for x, y in zip(a, b)], [y - x for x, y in zip(a, c)]; return (e[1] * g[2] - e[2] * g[1], e[2] * g[0] - e[0] * g[2], e[0] * g[1] - e[1] * g[0])
    for r in range(len(q)):
        w = q[r:] + q[:r]; p = [v[i * 3:i * 3 + 3] for i in w]; t = [cross(p[0], p[i], p[i + 1]) for i in range(1, len(p) - 1)]; n = [sum(x) for x in zip(*t)]
        if all(sum(a * b for a, b in zip(x, n)) >= -1e-9 for x in t): return w
    return q
def pack(faces):
    ids, v, f = {}, [], []
    for c, p in faces:
        q = [NAMES.index(c)]
        for x in p:
            k = tuple(round(a, 3) + 0. for a in x)
            if k not in ids: ids[k] = len(ids); v.extend(k)
            if ids[k] not in q[1:]: q.append(ids[k])
        if len(q) > 3: f.append(q[:1] + fan(q[1:], v))
    return dict(v=v, f=f)
if __name__ == '__main__':
    out = dict(palette=[dict(name=n, rgb=PALETTE[n], uv=[round(x, 5) for x in uv(n)]) for n in NAMES], models={})
    for n, m in MODELS.items():
        out['models'][n] = pack(m.faces)
        if m.smooth: out['models'][n]['s'] = m.smooth
        if m.glass: out['models'][n]['glass'] = pack([('lens', p) for p in m.glass])
    # one model on each line, so a change is easy to see
    lines = ',\n'.join('%s: %s' % (json.dumps(k), json.dumps(v, separators=(',', ':'))) for k, v in out['models'].items())
    open(os.path.join(HERE, 'own_models.json'), 'w', newline='\n').write('{"palette": %s,\n"models": {\n%s\n}}\n' % (json.dumps(out['palette'], separators=(',', ':')), lines)); png(os.path.join(HERE, 'own_palette.png'))
    for n, m in out['models'].items():
        t = sum(len(f) - 3 for f in m['f']); p = [m['v'][i::3] for i in range(3)]; print('%-22s %4d triangles  x %6.2f..%6.2f  y %6.2f..%6.2f  z %6.2f..%6.2f' % (n, t, *[g(a) for a in p for g in (min, max)]))
    print(len(MODELS), 'models')
