# The knives, each built from exact shapes. Nothing in here comes from a bought model.
#   python docs/weapons/knives/knife_models.py [folder]      writes one .glb for every piece (no Unreal needed)
# make_knives.py brings them into the game. A piece turns about its own 0: pieces that move have their pivot there, PLACES says where that is on the knife.
import json, math, struct, sys, os
from shapes import *
from sculpt import Sheet, line, carve, noise
KNIVES, PLACES = {}, {}
def knife(name, **places):
    def add_(f): KNIVES[name] = f; PLACES[name] = places; return f
    return add_
def across(o): return Part().merge(o, lambda p: (p[1], p[0], p[2]), flip=True)            # a plate that stands across the knife: its outline was (x, z)
def screw(p, y, z, x, r=.24, mat='screw', star=6):
    """A flat round screw with a star in it, on both sides"""
    s = Part().lathe(mat, [(x - .12, r), (x + .035, r), (x + .06, r - .025), (x + .06, r * .62)], 28, (0, y, z), 'x', soft=20)
    n = 36; star_ = lambda k: r * (.44 + .10 * math.cos(star * TAU * k / n))
    s.grid(mat, [[(x + .06, y + r * .62 * math.cos(TAU * k / n), z + r * .62 * math.sin(TAU * k / n)) for k in range(n)], [(x + .06, y + star_(k) * math.cos(TAU * k / n), z + star_(k) * math.sin(TAU * k / n)) for k in range(n)]], loop_j=True, side=1)
    s.grid('dark', [[(x + .06, y + star_(k) * math.cos(TAU * k / n), z + star_(k) * math.sin(TAU * k / n)) for k in range(n)], [(x - .02, y + star_(k) * .96 * math.cos(TAU * k / n), z + star_(k) * .96 * math.sin(TAU * k / n)) for k in range(n)], [(x - .02, y, z)] * n], [[(0, .5, 0, 0)] * n, [(0, .1, 0, 0)] * n, [(0, .1, 0, 0)] * n], loop_j=True, side=1)
    return p.both(s)
def pin(p, y, z, x, r, mat='steel', hole=0.):
    prof = [(x - .1, r), (x, r), (x + .03, r - .03)] + ([(x + .03, hole + .03), (x, hole, mat), (x - .25, hole, 'dark'), (x - .25, 0)] if hole else [(x + .03, 0)])
    return p.both(Part().lathe(mat, prof, 28, (0, y, z), 'x', soft=20))
def smooth(pts, n=12, closed=True):
    """A round line through corner points, as an outline"""
    out = []; m = len(pts)
    for i in range(m if closed else m - 1):
        a, b, c, d = (pts[(i + k) % m] if closed else pts[clamp(i + k, 0, m - 1)] for k in (-1, 0, 1, 2))
        for k in range(n):
            t = k / n; out.append(tuple(.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)))
    return out if closed else out + [pts[-1]]
def between(f, a, b, n): return [lerp(a, b, i / n) for i in range(n + 1)] if f is None else [f(lerp(a, b, i / n)) for i in range(n + 1)]

def ground(p, back, low, grind, swedge, us, thick=.24, hollow=.92, flat='blade', bevel='bevel', saw=None, fuller=(0, 0, .4, 0)):
    """A blade between two lines, back(u) and low(u) in (y, z), with its hollow up to the line grind and its false edge down to the line swedge. saw(u): how much of the back is cut away, 0..1
    fuller: from u to u, its width as a part of the flat, its depth"""
    f0, f1, fw, fd = fuller
    def cut(line_, T, B, none):                  # where the line from the back to the edge meets it: 0 back, 1 edge
        dy, dz = B[0] - T[0], B[1] - T[1]; w = dy * dy + dz * dz; side = lambda q: (q[0] - T[0]) * dz - (q[1] - T[1]) * dy; best = none; a = side(line_[0])
        for q0, q1 in zip(line_, line_[1:]):
            b = side(q1)
            if (a > 0) != (b > 0):
                t = a / (a - b); y, z = lerp(q0[0], q1[0], t), lerp(q0[1], q1[1], t); v = ((y - T[0]) * dy + (z - T[1]) * dz) / w
                if 0 <= v <= 1: best = v
            a = b
        return best
    rows = []
    for u in us:
        T, B = back(u), low(u); T0 = T; T = (lerp(T[0], B[0], saw(u)), lerp(T[1], B[1], saw(u))) if saw else T; w = math.dist(T, B); h = min(thick * (1 - .375 * step(.3, 1., u)), w * .24); m = min(.055 / w, .2); g = min(cut(grind, T, B, 1.), 1 - m * 1.02); s = min(max(cut(swedge, T, B, 0.), .045 / w), g); e = min(.030, h * .5); k = clamp((s * w - .04) / .30); hb = lerp(h - .03, h * .30, k)
        deep = clamp((1 - m - g) * w / .8); r = [(0., 0., 't'), (0., hb, 't'), (0., hb, 'k'), (s, h, 'k'), (s, h, 'f')] + [(lerp(s, g, .5 + .5 * k / 6 * fw), h - (fd * step(f0, f0 + .035, u) * step(f1, f1 - .035, u) * math.cos(math.pi / 2 * k / 6) ** .7 if abs(k) < 6 else 0.), 'f') for k in range(-6, 7)] + [(g, h, 'f'), (g, h, 'b')]
        for i in range(1, 13): t = i / 12; r.append((lerp(g, 1 - m, t), e + (h - e) * lerp(1 - t, (1 - t) ** 2.8, hollow), 'b'))
        rows.append((T, B, r + [(1 - m, e, 'e'), (1., 0., 'e')], u))
    names = [x[2] for x in rows[0][2]]
    for kind, mat in (('t', flat), ('k', flat if flat != 'blade' else 'bevel'), ('f', flat), ('b', bevel), ('e', 'edge')):
        js = [i for i, x in enumerate(names) if x == kind]; P = [[(r[j][1], lerp(T[0], B[0], r[j][0]), lerp(T[1], B[1], r[j][0])) for j in js] for T, B, r, u in rows]; p.both(Part().grid(mat, P, [[(0, 1, r[j][0], u) for j in js] for T, B, r, u in rows], side=0 if kind == 't' else 1, away=(0, rows[len(rows) // 3][0][0] - rows[len(rows) // 3][1][0], rows[len(rows) // 3][0][1] - rows[len(rows) // 3][1][1])))
    # closed at the end inside the handle: a skin from the one side to the other
    (T, B, r, u), (T1, B1, _, _) = rows[0], rows[1]; pt = lambda s, q: (s * q[1], lerp(T[0], B[0], q[0]), lerp(T[1], B[1], q[0]))
    p.grid(flat, [[pt(1, q) for q in r], [pt(-1, q) for q in r]], away=(0, T[0] + B[0] - T1[0] - B1[0], T[1] + B[1] - T1[1] - B1[1]))
def opened(pts, n=500): c = path(pts); return [c(i / n) for i in range(n + 1)]
def frame_of(ox, oy, k, dy=0., dz=0.): return lambda q: (dy + (ox - q[0]) / k, dz + (oy - q[1]) / k) + tuple(q[2:])       # pixels of a picture where the tip points left

@knife('field')
def field():                                     # the one everybody carries: a fighting knife with a leather handle, its lines read off a photograph
    p = Part(); I = 1; at = frame_of(1650, 246, 68.8); P = lambda pts: [at(q) for q in pts]
    belly = [(30, 183), (62, 214), (100, 252), (150, 296), (200, 324), (250, 343), (310, 354), (380, 359), (600, 361), (900, 363), (1100, 365), (1152, 368)]; clip_ = [(30, 183), (100, 185), (200, 184), (300, 176), (400, 165), (470, 161), (560, 160)]; false = [(30, 183), (70, 199), (120, 217), (180, 229), (240, 233), (310, 229), (400, 212), (480, 191), (560, 160)]; up = [(30, 183), (70, 199), (120, 217), (180, 232), (250, 246), (340, 254), (440, 256), (1158, 256)]
    c = lambda q: opened(P(q), 120); belly, clip_, false, up = c(belly), c(clip_), c(false), c(up)
    S = Sheet(4.9, -2.9, 19.6); out = clip_ + P([(1300, 160), (1300, 374), (1153, 374)]) + belly[::-1][:-1]; D = S.field(out, .12)
    low_ = S.field(belly + up[::-1], .6); top_ = S.field(clip_ + false[::-1], .6); E, G, Bk, Sw = (S.field(q, 1.9, False) for q in (belly, up, clip_, false)); Fu = S.field(line([at(q) + (1,) for q in ((655, 183), (1090, 183))] + [at(q) for q in ((1110, 192), (1120, 219), (1110, 246))] + [at(q) + (1,) for q in ((1090, 255), (655, 255))] + [at(q) for q in ((632, 246), (620, 219), (632, 192))], 8), .60)
    n = S.W * S.H; H = [0.] * n; ink = [0.] * n; heel = at((1152, 0))[0]
    for i in range(n):
        if D[i] < -.14: continue
        y, z = S.at(i % S.W, i // S.W); full = .245 - .085 * step(13., 23.4, y); h = full
        if low_[i] > 0:
            e, k = abs(E[i]), abs(G[i]); v = e / (e + k + 1e-6); g = lerp(.040, full, v ** 1.22); g = g if e > .11 else lerp(.004, g, e / .11); m = step(heel - .02, heel + .30, y); h = lerp(full, g, m); ink[i] = step(.125, .105, e) * step(heel + .02, heel + .12, y)
        elif top_[i] > 0: e, k = abs(Bk[i]), abs(Sw[i]); h = lerp(full * .30, full, (e / (e + k + 1e-6)) ** .9)
        if Fu[i] > 0: t = clamp(Fu[i] / .50); h -= .125 * math.sqrt(1 - (1 - t) ** 2)
        H[i] = max(.004, h)
    S.solid(p, D, H, 'coat_t', 'coat'); SHEETS['field'] = lambda file: S.picture(D, H, file, ink)
    # the guard: thin steel, its ends bent back a little
    g = across(Part().plate('coat', smooth([(-.62, -2.2), (-.80, -1.2), (-.84, 0), (-.80, 1.1), (-.62, 2.0), (-.40, 2.72), (0, 2.80), (.40, 2.72), (.62, 2.0), (.80, 1.1), (.84, 0), (.80, -1.2), (.62, -2.2), (.44, -2.85), (0, -3.10), (-.44, -2.85)], 8), 5.50, 5.72, ch=.07, rnd=3)); p.merge(g, lambda q: (q[0], q[1] - .034 * max(0., abs(q[2] + .3) - 1.5) ** 2, q[2]))
    r = lambda y: curve([(-6.4, 1.36), (-5.2, 1.47), (-2.6, 1.585), (.2, 1.625), (3.0, 1.55), (4.6, 1.50), (5.5, 1.49)])(y); thin = .84; mz = -.03
    grip(p, 'coat', lambda s: (lerp(5.22, 5.51, s), mz), lambda s: 1.60 - .10 * abs(2 * s - 1) ** 6, lambda s: 1.60 - .10 * abs(2 * s - 1) ** 6, lambda s: (1.60 - .10 * abs(2 * s - 1) ** 6) * thin, 14, 72, 2.12)
    core = lambda s: r(lerp(-6.3, 5.3, s)) - .27; grip(p, 'black', lambda s: (lerp(-6.3, 5.3, s), mz), core, core, lambda s: core(s) * thin, 60, 72, 2.12, ends=(False, False))
    for x0, x1 in ((1290, 1403), (1417, 1537), (1555, 1674), (1692, 1813), (1831, 1949), (1967, 2077)):
        a, b = at((x1, 0))[0], at((x0, 0))[0]; Y = lambda s, a=a, b=b: lerp(a, b, .5 - .5 * math.cos(math.pi * s))         # rows close together where it rounds off
        def R(s, k=1.): y = Y(s); e = clamp(min(y - a, b - y) / .13); return (r(y) - .20 * (1 - math.sqrt(1 - (1 - e) ** 2)) - .008 * (.5 + .5 * math.cos(y * TAU / .235))) * k
        grip(p, 'leather', lambda s: (Y(s), mz), R, R, lambda s: R(s, thin), 64, 84, 2.12, None, lambda s, q, x, z: step(0., .10, min(Y(s) - a, b - Y(s))) * .75 + .25)
    prof = [(-7.62, 0), (-7.62, 1.10), (-7.585, 1.30), (-7.47, 1.50), (-7.28, 1.66), (-7.02, 1.745), (-6.78, 1.73), (-6.58, 1.62), (-6.46, 1.50), (-6.38, 1.46), (-6.22, 1.45), (-6.20, 1.2)]
    p.merge(Part().lathe('coat', prof, 80, soft=50), lambda q: (q[0] * .90, q[1], q[2] + mz)); p.merge(Part().lathe('steel', [(-7.66, 0), (-7.655, .25), (-7.62, .31), (-7.58, .32)], 32, soft=40), lambda q: (q[0], q[1], q[2] + mz)); p.both(Part().lathe('steel', [(1.44, .17), (1.565, .17), (1.585, .13), (1.59, 0)], 24, (0, -7.0, mz), 'x', soft=30))
    return dict(Body=p)

@knife('bayonet')
def bayonet():                                   # saw on the back, a hole for the wire cutter, ring for the muzzle
    p = Part(); at = frame_of(1140, 236, 46.5); P = lambda pts: [at(q) for q in pts]; I = 1; saw = []
    for k in range(7): x = 762 - 48.5 * k; saw += [(x, 163), (x - 27, 163), (x - 36, 186), (x - 44, 186)]
    out = P([(905, 160), (800, 159), (780, 163)] + saw + [(418, 163), (404, 163)]) + line([at(q) for q in [(400, 163, I), (300, 187), (180, 215), (34, 237, I), (80, 264), (130, 287), (190, 307), (255, 318), (300, 319, I), (738, 319, I), (756, 311), (766, 304, I), (905, 304, I)]], 14)[:-1] + P([(905, 304)])
    hole = [(at((317, 229))[0] + .58 * math.cos(TAU * i / 48), at((317, 229))[1] + .40 * math.sin(TAU * i / 48)) for i in range(48)]
    S = Sheet(4.2, -3.6, 20.6); edge = P([(766, 319), (300, 319), (255, 318), (190, 307), (130, 287), (80, 264), (34, 237)]); up = P([(758, 266), (300, 266), (230, 262), (150, 250), (80, 241), (34, 237)]); back = P([(905, 163), (404, 163), (300, 187), (180, 215), (34, 237)]); sw = P([(905, 163), (440, 163), (400, 184), (300, 206), (180, 226), (34, 237)]); clip = P([(768, 163), (404, 163), (404, 188), (430, 193), (768, 193)])
    D = S.field(out, .12); Hh = S.field(hole, .3); E, G, Bk, Sw = (S.field(q, 2.2, False) for q in (edge, up, back, sw)); low_ = S.field(P([(758, 266), (300, 266), (230, 262), (150, 250), (80, 241), (34, 237), (34, 340), (775, 340)]), .3); false = S.field(back + sw[::-1][1:], .3); teeth = S.field(clip, .2); Fu = S.field(line([at(q) for q in [(392, 208, I), (690, 208), (704, 213), (709, 226), (704, 239), (690, 244), (392, 244, I)]], 6), .16)
    n = S.W * S.H; big, fine = [0.] * n, [0.] * n; D = [a if a < -b else -b for a, b in zip(D, Hh)]
    for i in range(n):
        if D[i] < -.14: continue
        y, z = S.at(i % S.W, i // S.W); h = .29 * step(24.6, 17., y) + .16 * step(17., 24.6, y)
        if low_[i] > 0: e, k = abs(E[i]), abs(G[i]); v = e / (e + k + 1e-6); h = lerp(.035, h, v ** 1.15) if e > .07 else h * .1 + (.035 - h * .1) * 1. - .3 * (.07 - e) * .3
        elif false[i] > 0: e, k = abs(Bk[i]), abs(Sw[i]); h = lerp(h * .35, h, e / (e + k + 1e-6))
        q = -.16 * math.sqrt(1 - (1 - clamp(Fu[i] / .14)) ** 2) if Fu[i] > 0 else 0.
        if teeth[i] > 0: q -= .16 * clamp((at((0, 189))[1] * -1 + z) / .5)
        big[i] = max(.012, h + q - (.03 * (1 - clamp(-Hh[i] / .05)) if Hh[i] > -.05 else 0)); fine[i] = big[i]
    S.solid(p, D, big, 'blade_t', 'blade'); SHEETS['bayonet'] = lambda file: S.picture(D, fine, file)
    p.merge(across(Part().plate('dark', smooth([(-.42, -3.5), (0, -3.75), (.42, -3.5), (.66, -2.6), (1.05, -1.2), (1.15, 0), (1.12, 1.1), (.9, 1.8), (0, 2.0), (-.9, 1.8), (-1.12, 1.1), (-1.15, 0), (-1.05, -1.2), (-.66, -2.6)], 6), 5.35, 5.92, ch=.12, rnd=4)))
    p.merge(Part().torus('dark', (0, 0, 0), 1.22, rounded(.22, .29, .10), 72), lambda q: (q[1], q[0] + 5.63, q[2] + 2.95), flip=True)
    marks = [at((x, 0))[0] for x in (972, 1040, 1107, 1175, 1243)]; near = lambda y: min(abs(y - m) for m in marks)
    def cuts(s, a, x, z):
        y = lerp(-5.95, 5.35, s); g_ = -.135 * step(.13, .055, near(y)); c = abs(math.cos(TAU * a)); inside = step(marks[-1] - .02, marks[-1] + .02, y) * step(marks[0] + .02, marks[0] - .02, y); side = -.06 * step(.06, .025, abs(z)) * inside * (1 if c > .5 else 0)
        flute = -.035 * step(.55, .30, abs((a * 40) % 1 - .5) * 2) * (1 if y < marks[-1] - .25 and y > -4.9 else 0); return g_ + side + flute
    radius = curve([(0, 1.50), (.03, 1.58), (.09, 1.60), (.115, 1.46), (.30, 1.40), (.62, 1.45), (.93, 1.42), (1, 1.46)])
    grip(p, 'olive', lambda s: (lerp(-5.95, 5.35, s), 0.), radius, radius, lambda s: radius(s) * .90, 420, 160, 2.1, cuts, lambda s, a, x, z: clamp(1 + cuts(s, a, x, z) * 6))
    p.lathe('dark', [(-6.45, 0), (-6.45, 1.18), (-6.41, 1.33), (-6.32, 1.43), (-6.18, 1.475), (-5.98, 1.475), (-5.93, 1.44), (-5.80, 1.30)], 80, sx=.90, soft=40); p.plate('dark', rect_(-6.62, -5.80, .55, 1.42), -.42, .42, ch=.08, rnd=3); p.lathe('screw', [(-6.52, 0), (-6.52, .40), (-6.46, .46), (-6.4, .46)], 32, soft=30)
    return dict(Body=p)
def rect_(y0, y1, z0, z1): return [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]

SHEETS = {}                                      # pictures of normals the carved handles need, written next to the models
@knife('karambit')
def karambit():                                  # after the picture the user gave: every line below was read off it, in its pixels
    p = Part(); CX, CY, K = 700., 805., 1 / 56.; at = lambda q: ((CY - q[1]) * K, (q[0] - CX) * K) + tuple(q[2:]); L = lambda pts, n=10: line([at(q) for q in pts], n); I = 1
    back = path([at(q) for q in [(702, 546), (706, 512), (700, 473), (660, 398), (620, 349), (570, 297), (520, 254), (470, 222), (420, 199), (370, 183), (320, 171), (275, 166), (236, 167)]]); low = path([at(q) for q in [(541, 589), (539, 545), (527, 485), (509, 433), (477, 372), (433, 317), (380, 262), (320, 217), (278, 192), (236, 168)]])
    opened = lambda pts: [path([at(q) for q in pts])(i / 500) for i in range(501)]
    grind = opened([(543, 564), (562, 551), (583, 534), (602, 508), (611, 482), (608, 450), (594, 408), (564, 357), (529, 316), (503, 292), (453, 251), (420, 231), (370, 206), (320, 188), (277, 176), (238, 168)]); swedge = opened([(686, 447), (657, 407), (620, 373), (570, 335), (530, 309), (503, 292), (453, 251), (420, 231), (370, 206), (320, 188), (277, 176), (238, 168)])
    ground(p, back, low, grind, swedge, us=[.10 * (i / 70) for i in range(70)] + [lerp(.10, .995, i / 200) for i in range(201)] + [.998])
    # the ring and its spike, one piece of steel with the blade
    c, R = (670.5, 1105.), 97.; ang = lambda q: math.atan2(q[1] - c[1], q[0] - c[0]); on = lambda a: at((c[0] + R * math.cos(a), c[1] + R * math.sin(a))); a0, a1 = ang((640, 1198)), math.tau + ang((764, 1120))
    p.plate('steel', [on(lerp(a0, a1, i / 90)) for i in range(91)] + [at(q) for q in [(753, 1163), (730, 1184), (693, 1232), (686, 1232), (657, 1205)]], -.27, .27, [ring(*at(c), 76 * K, 72)], ch=.085, rnd=4, soft=30)
    # the handle
    S = Sheet(-5.9, -3.35, 12.6); outline = L([(633, 455, I), (650, 453, I), (667, 470), (686, 478), (702, 476), (718, 470, I), (728, 490, I), (717, 517), (712, 540), (712, 552, I), (717, 557), (713, 562, I), (715, 574, I), (720, 580), (716, 585, I), (719, 596, I), (725, 602), (721, 608, I), (726, 619, I), (733, 625), (730, 632, I), (738, 643, I), (745, 648), (743, 655, I), (763, 674), (784, 687, I), (787, 693, I), (793, 757), (800, 812), (804, 867), (806, 925), (805, 966, I),
        (803, 978, I), (788, 984, I), (793, 992), (801, 1004, I), (784, 1009, I), (789, 1017), (799, 1028, I), (783, 1033, I), (788, 1040), (797, 1051, I), (785, 1056, I), (790, 1063), (795, 1070, I), (792, 1098, I), (773, 1121, I), (766, 1098), (750, 1055), (727, 1029), (700, 1014), (670, 1008), (640, 1010, I), (615, 1004, I), (614, 996, I), (630, 974, I), (640, 947), (640, 922), (633, 903), (622, 886, I), (623, 877, I), (637, 857, I), (640, 832), (639, 802), (635, 782), (626, 765), (615, 753, I), (617, 744, I), (633, 728, I), (637, 690), (630, 660), (613, 641), (587, 629), (558, 624), (534, 628, I), (525, 616), (526, 598), (535, 584, I), (550, 584), (577, 576), (600, 560), (617, 536), (627, 507), (630, 480)], 9)
    scoops = [L([(520, 672, I), (537, 634), (560, 613), (598, 606), (640, 615), (673, 627), (703, 643), (721, 664), (732, 692), (734, 717), (728, 738), (716, 750), (698, 752), (667, 747), (638, 737), (600, 728, I)]), L([(590, 757, I), (647, 765), (673, 768), (700, 778), (721, 793), (737, 813), (742, 830), (738, 852), (727, 869), (713, 880), (694, 882), (670, 877), (645, 867), (600, 860, I)]), L([(590, 888, I), (647, 895), (680, 897), (707, 907), (726, 922), (737, 946), (739, 968), (731, 987), (714, 997), (693, 999), (668, 994), (642, 982), (600, 972, I)])]
    tri_ = L([(588, 585, I), (595, 604, I), (640, 611), (680, 630), (719, 651, I), (723, 647, I), (712, 590), (704, 545), (705, 516), (699, 508), (650, 541)]); strip = L([(763, 698, I), (784, 690, I), (795, 757), (805, 867), (808, 975, I), (781, 936, I), (779, 900), (773, 817)])
    plate_ = L([(722, 661, I), (749, 673, I), (757, 682, I), (760, 733), (768, 817), (774, 900), (774, 940, I), (760, 952, I), (715, 899, I), (714, 886, I), (734, 868), (748, 830), (741, 803), (724, 784), (708, 771, I), (708, 760, I), (725, 751), (740, 727), (740, 698), (731, 672)]); block = L([(560, 785, I), (671, 784, I), (678, 864, I), (560, 860, I)])
    D = S.field(outline, .5); A = [S.field(q, .5) for q in scoops]; Tr, St, Pl, Bl = (S.field(q, .16) for q in (tri_, strip, plate_, block)); n = S.W * S.H; big, fine = [.0] * n, [.0] * n; ramp = step
    for i in range(n):
        d = D[i]
        if d < -.14: continue
        y, z = S.at(i % S.W, i // S.W); h = .70 - .14 * ramp(2.6, 5.4, y) - .05 * ramp(-3.4, -5.4, y) - .030 * (z - .6) ** 2; q = 0.; deep = 0.
        for a in A:
            if a[i] > 0: t = min(1., a[i] / .40); deep = max(deep, .27 * (1 - (1 - t) ** 2))
        if A[1][i] > 0 and Bl[i] > -.02: q += .045 * ramp(-.02, .02, Bl[i])
        if Tr[i] > 0: v = (y * .27 + z * .963) / .118 ; r = abs(v - math.floor(v) - .5) * 2; q += -.075 * ramp(0, .03, Tr[i]) + .075 * ramp(.62, .36, r) * ramp(.035, .06, Tr[i])
        f = abs(Pl[i]); q -= .050 * ramp(.034, .006, f)
        q += .018 * ramp(0, .03, Pl[i])
        f = abs(St[i]); q -= .070 * ramp(.042, .008, f)
        q -= .022 * ramp(0, .03, St[i])
        full = h - deep; low_ = full - .17; t = clamp((d + .012) / .212); rim = math.sqrt(1 - (1 - t) ** 2); big[i] = low_ + .17 * rim; fine[i] = big[i] + q * ramp(0, .05, d)
    S.solid(p, D, big, 'poly_t', 'poly'); SHEETS['karambit'] = lambda file: S.picture(D, fine, file)
    return dict(Body=p)

@knife('butterfly', HandleA=(0, 6.1, .74), HandleB=(0, 6.1, -.74))
def butterfly():                                 # two handles that swing round the blade
    b = Part(); at = lambda q: (6.1 + (1126 - q[0]) / 80., (604 - q[1]) / 88.); P = lambda pts: [at(q) for q in pts]          # the blade after a photograph of a mirror polished one, in its pixels
    top = path(P([(1226, 512), (1130, 500), (1085, 492), (1062, 484), (1044, 481), (1024, 486), (1004, 496), (980, 500), (900, 499), (760, 496), (652, 498), (500, 505), (380, 512), (260, 525), (150, 540), (30, 559)])); low = path(P([(1226, 696), (1130, 708), (1085, 718), (1062, 726), (1044, 729), (1024, 722), (1004, 704), (980, 692), (940, 682), (900, 675), (760, 671), (640, 673), (520, 677), (440, 676), (340, 667), (250, 649), (170, 626), (100, 598), (30, 560)]))
    lo, hi = 0., 1.; notch = at((654, 0))[0]
    for _ in range(40): m = (lo + hi) / 2; lo, hi = (m, hi) if top(m)[0] < notch else (lo, m)
    us = sorted([i / 260 for i in range(260)] + [.9985, .9995] + [lo + d for d in (-.010, -.004, -.0015, -.0006, .0006, .0015, .004, .010)])
    ground(b, top, low, opened(P([(934, 700), (930, 672), (922, 636), (908, 602), (880, 578), (840, 567), (760, 565), (520, 567), (360, 567), (200, 564), (30, 559.6)])), opened(P([(662, 480), (657, 499), (654, 530), (650, 566), (520, 566), (360, 566), (200, 563), (30, 559.4)])), us=us, thick=.215, hollow=.80, flat='mirror', bevel='mirror')
    for z in (.50, -.50): pin(b, 7.0, z, .205, .16, 'steel')
    def handle(latch):
        h = Part(); I = 1; k = 1 if latch else -1; m = lambda pts: [(y, z * -k) + tuple(q) for y, z, *q in pts]             # drawn for the upper one, its outer side up
        out = line(m([(.66, .10), (.52, .52), (.15, .70), (-.35, .66), (-.9, .52), (-1.5, .56), (-4.0, .66), (-7.5, .66), (-10.2, .70), (-11.6, .82, I), (-12.2, .80, I), (-12.55, .45), (-12.55, -.35), (-12.2, -.62, I), (-11.4, -.62), (-7.5, -.54), (-3.8, -.54), (-1.2, -.56), (-.5, -.62), (.2, -.62), (.55, -.40)]), 9)
        holes = [m([(y + a_ * math.cos(TAU * i / 44), .05 + c_ * math.sin(TAU * i / 44)) for i in range(44)]) for y, a_, c_ in ((-1.85, .52, .30), (-3.35, .52, .32), (-4.85, .52, .33), (-6.35, .52, .33), (-7.85, .52, .33), (-9.35, .52, .32))]
        rims = [(m([(y + (a_ + .13) * math.cos(TAU * i / 44), .05 + (c_ + .11) * math.sin(TAU * i / 44)) for i in range(44)]), .05, .13) for y, a_, c_ in ((-1.85, .52, .30), (-3.35, .52, .32), (-4.85, .52, .33), (-6.35, .52, .33), (-7.85, .52, .33), (-9.35, .52, .32))]
        S, H, pic = carve(h, (-12.9, -3.45, 13.8), [dict(line=out, mat='steel', h=lambda y, z: .60 + .06 * step(-.9, -.3, y) + .03 * step(-10.2, -11.6, y), r=.17, drop=.14, holes=holes, inner=.235)], scoops=rims, grooves=[(m([(-10.25, -.30), (-10.6, .40)]), .05, .06, False), (m([(-10.55, -.30), (-10.9, .42)]), .05, .06, False)])
        SHEETS['butterfly_a' if not latch else 'butterfly_b'] = pic
        h.plate('dark', m([(-12.3, .62), (-12.3, .30), (-9.9, .26), (-9.9, .55)]), -.235, .235, ch=.02, rnd=1)
        screw(h, 0, 0, .64, .40); screw(h, -11.55, .08 * -k, .60, .24)
        if latch: h.plate('steel', smooth(m([(-12.0, .14), (-12.6, .18), (-13.3, .20), (-13.7, -.30), (-14.0, -.24), (-13.95, .50), (-13.55, .62), (-12.6, .55), (-12.0, .50)]), 5), -.16, .16, ch=.05, rnd=3)
        return h
    return dict(Blade=b, HandleA=handle(False), HandleB=handle(True))

@knife('kukri')
def kukri():                                     # the heavy bent one
    p = Part(); I = 1; bl = frame_of(972, 148, 47., 5.9, 0.); B = lambda pts: [bl(q) for q in pts]; ha = frame_of(972, 148, 38.5, 5.6, 0.)
    edge = path(B([(985, 200), (930, 199), (870, 184), (800, 172), (700, 195), (600, 245), (500, 305), (400, 352), (300, 384), (200, 403), (120, 405), (60, 397)]))
    def low(u): y, z = edge(u); c = .092; return y, z + .36 * math.exp(-((u - c) / .012) ** 2) - .14 * math.exp(-((u - c) / .004) ** 2)
    ground(p, path(B([(985, 82), (850, 77), (720, 84), (620, 98), (500, 140), (360, 205), (200, 292), (110, 358), (60, 396)])), low, opened(B([(842, 178), (826, 160), (800, 146), (740, 146), (660, 168), (560, 216), (460, 268), (340, 322), (220, 360), (120, 388), (62, 397)])), opened(B([(640, 92), (560, 128), (430, 190), (300, 262), (190, 325), (110, 375), (62, 396.5)])), us=sorted([i / 260 for i in range(260)] + [.999] + [.092 + (k - 20) * .0021 for k in range(41)]), thick=.30, hollow=.45, flat='mirror', fuller=(.13, .36, .34, .10))
    p.merge(across(Part().plate('steel', smooth([(-.50, -3.0), (0, -3.2), (.50, -3.0), (.72, -2.0), (.98, -.8), (1.02, .3), (.92, 1.3), (.60, 2.3), (0, 2.6), (-.60, 2.3), (-.92, 1.3), (-1.02, .3), (-.98, -.8), (-.72, -2.0)], 6), 5.15, 5.62, ch=.12, rnd=4)), lambda q: (q[0], q[1] + q[2] * .16, q[2]))
    wood = line([ha(q) for q in [(976, 92, I), (1040, 94), (1100, 97), (1200, 106), (1300, 122), (1392, 144, I), (1390, 190), (1386, 236, I), (1330, 242), (1240, 243), (1150, 235), (1070, 214), (976, 200, I)]], 10); cap = line([ha(q) for q in [(1396, 142, I), (1462, 150, I), (1472, 190), (1456, 236), (1420, 262), (1384, 272), (1366, 256), (1372, 244, I), (1392, 236, I), (1395, 190)]], 9)
    S, H, SHEETS['kukri'] = carve(p, (-8.4, -4.2, 15.), [dict(line=wood, mat='wood', h=lambda y, z: 1.12 + .14 * math.sin(math.pi * clamp((y + 5.4) / 10.6)) , r=1.05, drop=.92), dict(line=cap, mat='steel', h=lambda y, z: 1.02, r=.42, drop=.40)], grooves=[([ha(q) for q in ((1376, 100), (1372, 260))], .04, .08, False), ([ha(q) for q in ((1364, 100), (1360, 260))], .04, .08, False), ([ha(q) for q in ((1000, 60), (1000, 260))], .04, .08, False)])
    for q in ((1085, 152), (1290, 184)): y, z = ha(q); pin(p, y, z, 1.18, .24, 'brass', .10)
    return dict(Body=p)

@knife('stiletto', Blade=(0, 5.35, 0.))
def stiletto():                                  # the blade jumps out of the handle
    b = Part(); I = 1
    ground(b, curve([(0, -.55, .42), (.05, 0, .58), (.10, .8, .60), (.55, 6.4, .62), (.8, 9.4, .36), (1, 11.6, -.04)]), curve([(0, -.55, -.42), (.05, 0, -.58), (.10, .8, -.60), (.55, 6.4, -.60), (.8, 9.4, -.40), (1, 11.6, -.05)]), opened([(1.35, -.62), (1.40, -.30), (1.55, -.06), (1.9, .02), (5.0, .04), (8.4, .02), (11.5, -.045)]), opened([(1.5, .62), (1.75, .36), (2.2, .24), (5.0, .20), (8.4, .10), (11.5, -.04)]), us=[i / 220 for i in range(220)] + [.999], thick=.17, hollow=.5)
    h = Part(); both = lambda pts: pts + [(y, -z) + tuple(q) for y, z, *q in pts[::-1]]
    front = line(both([(6.45, .10), (6.38, .46), (6.02, .80), (5.35, .92), (4.4, .88), (3.45, .92, I)]), 9); mid_ = line(both([(3.41, .92, I), (1.0, 1.00), (-2.0, .97), (-4.45, .86, I)]), 9); tail = line(both([(-4.49, .86, I), (-5.2, .88), (-5.9, 1.06), (-6.5, 1.40, I), (-6.72, 1.30, I), (-6.50, .70), (-6.42, .10)]), 9)
    S, H, SHEETS['stiletto'] = carve(h, (-7.2, -3.6, 14.4), [dict(line=front, mat='polish', h=lambda y, z: .74, r=.44, drop=.44), dict(line=mid_, mat='rosewood', h=lambda y, z: .80, r=.62, drop=.50), dict(line=tail, mat='polish', h=lambda y, z: .76 + .06 * step(-5., -6.5, y), r=.44, drop=.44)], grooves=[([(3.62, -1.4), (3.62, 1.4)], .055, .045, False), ([(3.78, -1.4), (3.78, 1.4)], .055, .045, False), ([(-4.68, -1.4), (-4.68, 1.4)], .055, .045, False), ([(-4.84, -1.4), (-4.84, 1.4)], .055, .045, False)])
    for s in (1, -1): h.plate('polish', smooth([(5.0, s * .70), (5.02, s * 1.15), (5.24, s * 1.62), (5.62, s * 1.98), (6.02, s * 2.05), (6.22, s * 1.86), (6.12, s * 1.62), (5.86, s * 1.52), (5.72, s * 1.22), (5.72, s * .70)], 7), -.30, .30, ch=.13, rnd=5)
    pin(h, 5.35, 0, .72, .27, 'polish'); pin(h, -5.55, 0, .74, .11, 'brass')
    for y, z in ((2.9, .45), (2.9, -.45), (-3.95, .0), (-.9, 0.)): pin(h, y, z, .74 if z else .80, .09, 'brass')
    h.both(Part().lathe('polish', [(.70, .36), (.84, .36), (.87, .33), (.87, .28), (.80, .25), (.80, .22), (.98, .20), (1.03, .14), (1.04, 0)], 40, (0, 1.75, 0), 'x', soft=24)); h.both(Part().plate('dark', slot(-.05, 1.0, -.11, .11), .74, .815, ch=.02, rnd=1)); h.both(Part().lathe('polish', [(.78, .20), (.92, .19), (.96, .14), (.97, 0)], 28, (0, .72, 0), 'x', soft=24))
    return dict(Body=h, Blade=b)

@knife('tanto')
def tanto():                                     # short Japanese blade, ray skin and silk
    p = Part(); top = path([(6.6, 1.22), (11, 1.24), (16, 1.42), (21, 1.86), (24.6, 2.40)]); low = curve([(0, 6.6, -1.42), (.22, 10.6, -1.42), (.55, 16.5, -1.22), (.82, 21.4, -.55), (.89, 22.6, -.18), (.95, 23.7, .82), (1, 24.6, 2.38)])
    blade(p, lambda u: top(u), low, .27, lambda u: .40, n=170, steel='mirror', bevel='hamon', micro=.10, taper=(.62, 1.), hollow=-.045, fuller=(.14, .62, .10, .26, .07))
    grip(p, 'brass', lambda s: (lerp(6.35, 8.5, s), -.10), lambda s: 1.40 - .03 * s, lambda s: 1.40 - .05 * s, lambda s: .39 - .07 * s, 12, 48, 7., ends=(False, True))
    lobes = [((1.95 + .30 * abs(math.cos(TAU * k / 96 * 2 + 0)) ** .7) * .86 * math.cos(TAU * k / 96), (1.95 + .30 * abs(math.cos(TAU * k / 96 * 2)) ** .7) * 1.08 * math.sin(TAU * k / 96)) for k in range(96)]
    cuts = [[(s * a, b) for a, b in smooth([(.92, .95), (1.42, .72), (1.50, 0), (1.42, -.72), (.92, -.95), (1.12, 0)], 6)] for s in (1, -1)]
    p.merge(across(Part().plate('iron', lobes, 5.75, 6.18, cuts, ch=.10, rnd=4)));
    grip(p, 'brass', lambda s: (lerp(6.18, 6.36, s), 0.), lambda s: 1.62 - .1 * s, lambda s: 1.62 - .1 * s, lambda s: .82 - .1 * s, 6, 48, 2.6); grip(p, 'brass', lambda s: (lerp(5.57, 5.76, s), 0.), lambda s: 1.60, lambda s: 1.60, lambda s: 1.12, 4, 48, 2.4)
    H = lambda s: 1.42 - .12 * math.sin(math.pi * s); W = lambda s: 1.02 - .09 * math.sin(math.pi * s); Y0, Y1 = -5.6, 5.0
    def skin(s, a, x, z):                        # the grain of ray skin
        u, v = s * (Y1 - Y0) / .22, a * 34; r = math.floor(v); fu = (u + .5 * (r % 2)) % 1 - .5; fv = v % 1 - .5; return .035 * max(0., 1 - 4.4 * (fu * fu + fv * fv))
    grip(p, 'skin', lambda s: (lerp(Y0, Y1, s), 0.), H, H, W, 300, 136, 2.3, skin, lambda s, a, x, z: clamp(.35 + skin(s, a, x, z) * 22), ends=(False, False))
    def at(s, a, out):
        c, q = math.cos(TAU * a), math.sin(TAU * a); r = (abs(c) ** 2.3 + abs(q) ** 2.3) ** (-1 / 2.3); x, z = (W(s)) * r * c, (H(s)) * r * q; l = math.hypot(x, z); return (x * (1 + out / l), lerp(Y0, Y1, s), z * (1 + out / l))
    turns = 4.5; wide = .37
    for way in (1, -1):
        for phase in (0, .5):
            P, C = [], []
            for i in range(420):
                s = i / 419; a = phase + way * s * turns / 1.; row, col = [], []; k = s * turns * 2; over = math.cos(math.pi * (k * 2)) * way * (1 if phase == 0 else 1)
                lift = .10 + .055 * over; l = math.hypot((Y1 - Y0) / 419 , 7.6 * turns / 419); dy, da = (7.6 * turns / 419) / l, -way * ((Y1 - Y0) / 419) / l / 7.6
                for j in range(13):
                    t = (j - 6) / 6; s2 = clamp(s + t * wide * dy / (Y1 - Y0)); fold = .5 + .5 * math.cos(math.pi * t * 5); row.append(at(s2, a + t * wide * da, lift + .055 * math.sqrt(max(0, 1 - t ** 4)) - .012 * fold - (.10 if abs(t) == 1 else 0))); col.append((0, .55 + .45 * (1 - abs(t) ** 3) - .12 * fold, abs(t), s))
                P.append(row); C.append(col)
            p.grid('silk', P, C, [[(j / 12, i / 419 * 30) for j in range(13)] for i in range(420)], flip=way > 0)
    grip(p, 'iron', lambda s: (lerp(4.75, 5.57, s), 0.), lambda s: 1.56, lambda s: 1.56, lambda s: 1.13, 10, 48, 2.4, lambda s, a, x, z: -.04 * math.exp(-((s - .5) / .1) ** 2))
    grip(p, 'iron', lambda s: (lerp(-6.35, -5.35, s), 0.), lambda s: 1.10 + .50 * math.sin(math.pi / 2 * clamp(s * 1.7)) ** .7, lambda s: 1.10 + .50 * math.sin(math.pi / 2 * clamp(s * 1.7)) ** .7, lambda s: .72 + .44 * math.sin(math.pi / 2 * clamp(s * 1.7)) ** .7, 24, 48, 2.4)
    for s, y in ((1, 1.6), (-1, -.6)): p.merge(Part().lathe('brass', [(0, .52), (.10, .50), (.20, .38), (.25, .15), (.26, 0)], 20, (0, 0, 0), 'x', sx=1.9, sy=.55), lambda q, s=s, y=y: (s * (q[0] + 1.10), q[1] + y, q[2]), flip=s < 0)
    return dict(Body=p)

@knife('dagger')
def dagger():                                    # two edges, black, milled handle
    p = Part(); I = 1; half = curve([(0, 1.36), (.07, 1.42), (.35, 1.50), (.60, 1.34), (.82, .82), (1, .0)]); rows = []; us = [i / 200 for i in range(200)] + [.999]
    for u in us:
        w, y = max(half(u), .004), lerp(6.4, 22.6, u); h = min(.26 * (1 - .4 * step(.3, 1, u)), w * .4); m = min(.06, w * .2); g = w * .40; fz, fd = min(.21, w * .22), .10 * step(.70, .60, u); e = min(.028, h * .4)
        r = [(fz * k / 6, h - fd * math.sqrt(max(0., 1 - (k / 6) ** 2)), 'f') for k in range(7)] + [(g, h, 'f'), (g, h, 'b')] + [(lerp(g, w - m, t / 8), e + (h - e) * lerp(1 - t / 8, (1 - t / 8) ** 2.2, .6), 'b') for t in range(1, 9)] + [(w - m, e, 'e'), (w, 0., 'e')]; rows.append((y, r, u))
    for kind, mat in (('f', 'black'), ('b', 'blackbevel'), ('e', 'edge')):
        js = [i for i, x in enumerate(rows[0][1]) if x[2] == kind]
        for s in (1, -1): p.both(Part().grid(mat, [[(r[j][1], y, s * r[j][0]) for j in js] for y, r, u in rows], [[(0, 1, .5 + s * .5 * r[j][0] / 1.5, u) for j in js] for y, r, u in rows], side=1))
    both = lambda pts: pts + [(y, -z) + tuple(q) for y, z, *q in pts[::-1]]
    out = line(both([(6.75, .30), (6.72, 1.10, I), (6.98, 1.90), (6.92, 2.62), (6.70, 2.86, I), (6.42, 2.74, I), (6.05, 2.05), (5.55, 1.42), (4.80, 1.10), (3.80, 1.02), (2.40, 1.14), (.40, 1.24), (-1.4, 1.12), (-3.2, 1.06), (-4.6, 1.14), (-5.6, 1.34), (-6.05, 1.24, I), (-6.30, .50)]), 9)
    crest = line([(6.86, .72, I), (6.10, 1.02, I), (5.30, .46, I), (5.30, -.46, I), (6.10, -1.02, I), (6.86, -.72, I)], 4); inner_ = line([(6.62, .50, I), (6.08, .72, I), (5.52, .32, I), (5.52, -.32, I), (6.08, -.72, I), (6.62, -.50, I)], 4)
    def milled(y, z):                            # contour lines, like a map
        v = (y * .55 + .9 * math.sin(y * .75 + z * .9) + 1.3 * noise(y * .55 + 3, z * .9 + 8)) * 3.1; d = abs(v % 1 - .5) * 2; return -.055 * step(.62, .30, d) * step(5.0, 4.6, y) * step(-5.4, -5.0, y)
    S, H, SHEETS['dagger'] = carve(p, (-7.2, -3.7, 14.8), [dict(line=out, mat='poly', h=lambda y, z: .86 + .12 * math.exp(-((y - .3) / 2.6) ** 2) - .12 * z * z * step(5.4, 4.2, y) - .20 * step(4.6, 6.2, y), r=.40, drop=.36)], grooves=[(crest, .05, .07, True)], plates=[(crest, .035, None, 1), (inner_, -.07, None, 0)], touch=milled)
    for y in (4.05, .30, -4.35): x = float(.90 + .12 * math.exp(-((y - .3) / 2.6) ** 2)); p.both(Part().lathe('dark', [(x - .1, .42), (x + .04, .42), (x + .07, .39), (x + .07, .28), (x - .02, .26)], 36, (0, y, 0), 'x', soft=20)); screw(p, y, 0, x - .05, .26)
    p.plate('black', [(-5.7, -.85), (-5.7, .85), (-6.45, .80), (-7.2, .26), (-7.2, -.26), (-6.45, -.80)], -.24, .24, ch=.08, rnd=4)
    return dict(Body=p)

def glb(part, name):
    part.fix(); mats = sorted(part.t); buf, views, acc = bytearray(), [], []
    def put(fmt, data, kind, comp, count, target, lo=None, hi=None, norm=False):
        while len(buf) % 4: buf.append(0)
        views.append(dict(buffer=0, byteOffset=len(buf), byteLength=struct.calcsize('<' + fmt) * len(data) // 1, target=target)); buf.extend(struct.pack('<%d%s' % (len(data), fmt), *data)); a = dict(bufferView=len(views) - 1, componentType=comp, count=count, type=kind)
        if lo: a.update(min=lo, max=hi)
        if norm: a['normalized'] = True
        acc.append(a); return len(acc) - 1
    prims = []
    for m in mats:                               # glTF: metres, Y up. Unreal's (x, y, z) is written as (x, z, y)
        ids = {}; idx = []
        for t in part.t[m]:
            for i in t:
                if i not in ids: ids[i] = len(ids)
            idx += [ids[t[0]], ids[t[2]], ids[t[1]]]
        vs = [part.v[i] for i in ids]; P = [c for v in vs for c in (v[0][0] / 100, v[0][2] / 100, v[0][1] / 100)]
        pos = put('f', P, 'VEC3', 5126, len(vs), 34962, [min(P[k::3]) for k in range(3)], [max(P[k::3]) for k in range(3)])
        nor = put('f', [c for v in vs for c in (v[1][0], v[1][2], v[1][1])], 'VEC3', 5126, len(vs), 34962); uv = put('f', [c for v in vs for c in v[3]], 'VEC2', 5126, len(vs), 34962)
        col = put('B', [int(clamp(c) * 255 + .5) for v in vs for c in v[2]], 'VEC4', 5121, len(vs), 34962, norm=True); ix = put('I', idx, 'SCALAR', 5125, len(idx), 34963)
        prims.append(dict(attributes=dict(POSITION=pos, NORMAL=nor, TEXCOORD_0=uv, COLOR_0=col), indices=ix, material=mats.index(m)))
    while len(buf) % 4: buf.append(0)
    j = json.dumps(dict(asset=dict(version='2.0'), scene=0, scenes=[dict(nodes=[0])], nodes=[dict(mesh=0, name=name)], meshes=[dict(name=name, primitives=prims)], materials=[dict(name='K_' + m) for m in mats], buffers=[dict(byteLength=len(buf))], bufferViews=views, accessors=acc)).encode()
    j += b' ' * (-len(j) % 4); return struct.pack('<III', 0x46546C67, 2, 28 + len(j) + len(buf)) + struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(buf), 0x004E4942) + bytes(buf)

def mesh(part):
    """The same for FillMesh in ShooterEditorUtils.cpp"""
    part.fix(); out = [struct.pack('<4sI', b'KMSH', len(part.t))]
    for m in sorted(part.t):
        ids = {}; idx = []
        for a, b, c in part.t[m]:
            for i in (a, c, b):                  # Unreal looks at them the other way round
                if i not in ids: ids[i] = len(ids)
                idx.append(ids[i])
        out.append(struct.pack('<I', len(m)) + m.encode() + struct.pack('<II', len(ids), len(idx) // 3))
        for i in ids: p, n, c, uv = part.v[i]; out.append(struct.pack('<6f4B2f', *p, *n, *(int(clamp(q) * 255 + .5) for q in c), *uv))
        out.append(struct.pack('<%dI' % len(idx), *idx))
    return b''.join(out)

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else '.'; only = sys.argv[2].split(',') if len(sys.argv) > 2 else KNIVES; os.makedirs(out, exist_ok=True); every = {}
    for k in only:
        parts = KNIVES[k]()
        for n, p in parts.items():
            name = 'SM_Knife_%s_%s' % (k.capitalize(), n); open(os.path.join(out, name + '.glb'), 'wb').write(glb(p, name)); open(os.path.join(out, name + '.mesh'), 'wb').write(mesh(p)); print(name, len(p.v), 'corners', sum(map(len, p.t.values())), 'triangles', sorted(p.t))
        for n in [n for n in SHEETS if n.split('_')[0] == k]: SHEETS[n](os.path.join(out, 'T_Knife_%s.png' % '_'.join(q.capitalize() for q in n.split('_'))))
    json.dump({k: {n: p for n, p in PLACES[k].items()} for k in KNIVES}, open(os.path.join(out, 'places.json'), 'w'))
