# Counts what "bot.Spread 1 alone" wrote (Source/Shooter/Dev/BotSpreadTest.cpp): python bot_spread.py <log> [<log> ...]
# middle = the 15 % of the walkable ground nearest to its centre: bots that spread evenly spend about 15 % of their time there
import sys, re, math, collections, os

CELL = 1500.0

def read(path):
    ground, rows, starts, sites = [], [], [], []
    for line in open(path, encoding='utf-8', errors='replace'):
        if '[MAP] ' in line:
            p = line.split('[MAP] ')[1].split()
            at = tuple(map(float, p[1:4]))
            if p[0] == 'ground': ground.append(at)
            if p[0] == 'start': starts.append((at, int(p[4])))
            if p[0] == 'site': sites.append(at)
        elif '[AT] ' in line:
            p = line.split('[AT] ')[1].split(None, 8)
            if p[7] == '1': continue
            rows.append((float(p[0]), p[1], int(p[2]), float(p[3]), float(p[4]), float(p[5]), float(p[6]), p[8].strip()))
    return ground, rows, starts, sites

def pct(a, b): return 100.0 * a / b if b else 0.0

def main(path, detail):
    ground, rows, starts, sites = read(path)
    if not rows or not ground: print(path, 'nothing'); return
    # the engine finds more places near the point it starts from: every cell counts the same
    cells = collections.defaultdict(list)
    for g in ground: cells[(math.floor(g[0] / CELL), math.floor(g[1] / CELL))].append(g)
    ground = [v[i % len(v)] for v in cells.values() for i in range(20)]
    cx = sum(g[0] for g in ground) / len(ground); cy = sum(g[1] for g in ground) / len(ground)
    far = sorted(math.hypot(g[0] - cx, g[1] - cy) for g in ground)
    R = far[int(len(far) * 0.15)]
    cell = lambda x, y: (math.floor(x / CELL), math.floor(y / CELL))
    share = collections.Counter(cell(g[0], g[1]) for g in ground)
    low = {}
    for c, v in cells.items(): low[c] = min(g[2] for g in v)
    n = len(rows)
    mid = still = midstill = high = crowd = mates = 0
    seen = collections.Counter(); states = collections.Counter(); sst = collections.Counter()
    at = collections.defaultdict(list); lives = collections.defaultdict(list)
    for r in rows:
        at[r[0]].append(r); lives[r[1]].append(r)
        c = cell(r[3], r[4]); seen[c] += 1
        m = math.hypot(r[3] - cx, r[4] - cy) < R
        s = r[6] < 30
        mid += m; still += s; midstill += m and s
        high += r[5] - 90 > low.get(c, r[5]) + 250
        w = r[7]; states[w] += 1; sst[w] += s
    apart = []
    for group in at.values():
        for r in group:
            near = [o for o in group if o is not r and math.hypot(o[3] - r[3], o[4] - r[4]) < 1200 and abs(o[5] - r[5]) < 400]
            crowd += len(near) >= 3
            mates += r[2] < 2 and sum(o[2] == r[2] and math.hypot(o[3] - r[3], o[4] - r[4]) < 900 for o in near) >= 2
            if r[2] < 2:
                d = [math.hypot(o[3] - r[3], o[4] - r[4]) for o in group if o is not r and o[2] == r[2]]
                if d: apart.append(sum(d) / len(d))
    # waits: standing within 1.5 m for more than 5 s
    waits = midwaits = 0; longest = 0
    for life in lives.values():
        i = 0
        while i < len(life):
            j = i
            while j + 1 < len(life) and life[j + 1][0] - life[j][0] < 3 and math.dist(life[j + 1][3:6], life[i][3:6]) < 150: j += 1
            d = life[j][0] - life[i][0]
            if d > 5:
                waits += 1; longest = max(longest, d)
                midwaits += math.hypot(life[i][3] - cx, life[i][4] - cy) < R
            i = j + 1
    mins = n / 60.0 * (sorted(at)[1] - sorted(at)[0] if len(at) > 1 else 1)
    H = -sum(v / n * math.log(v / n) for v in seen.values())
    G = -sum(v / len(ground) * math.log(v / len(ground)) for v in share.values())
    big = [c for c in share if share[c] >= 5]
    # lanes: across the line between the bases (or the long side of the map), thirds of the ground
    lane = ''
    base = [[s[0] for s in starts if s[1] == t] for t in (0, 1)]
    if base[0] and base[1]:
        a = [sum(p[k] for p in base[0]) / len(base[0]) for k in (0, 1)]; b = [sum(p[k] for p in base[1]) / len(base[1]) for k in (0, 1)]
    else:
        sx = sum((g[0] - cx) ** 2 for g in ground); sy = sum((g[1] - cy) ** 2 for g in ground); sxy = sum((g[0] - cx) * (g[1] - cy) for g in ground)
        t = 0.5 * math.atan2(2 * sxy, sx - sy); a = [cx - math.cos(t), cy - math.sin(t)]; b = [cx + math.cos(t), cy + math.sin(t)]
    L = math.hypot(b[0] - a[0], b[1] - a[1]); ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
    side = lambda x, y: (x - cx) * -uy + (y - cy) * ux
    along = lambda x, y: (x - cx) * ux + (y - cy) * uy
    q = sorted(side(g[0], g[1]) for g in ground); lo, hi = q[len(q) // 3], q[2 * len(q) // 3]
    e = sorted(along(g[0], g[1]) for g in ground); e0, e1 = e[len(e) // 4], e[3 * len(e) // 4]
    which = lambda r: 0 if side(r[3], r[4]) < lo else 2 if side(r[3], r[4]) > hi else 1
    L3 = collections.Counter(which(r) for r in rows)
    # which third a life first enters the inner half of the map by, by bot name order of lives
    ways = collections.Counter()
    for life in lives.values():
        for r in life:
            if e0 < along(r[3], r[4]) < e1: ways[which(r)] += 1; break
    k = sum(ways.values())
    print(f"{os.path.basename(path)[:-4]:28s} {mins:4.0f} bot-min | middle {pct(mid, n):4.1f}% waits there {midwaits / mins:4.2f}/min | still {pct(still, n):4.1f}% waits>5s {waits / mins:4.2f}/min longest {longest:3.0f}s | "
          f"3+ within 12 m {pct(crowd, n):4.1f}% mates {pct(mates, n):4.1f}% apart {sum(apart) / len(apart) / 100 if apart else 0:3.0f} m | ground seen {pct(sum(seen[c] > 0 for c in big), len(big)):3.0f}% even {100 * math.exp(H - G):3.0f}% high {pct(high, n):4.1f}% | "
          f"thirds {pct(L3[0], n):2.0f}/{pct(L3[1], n):2.0f}/{pct(L3[2], n):2.0f} ways in {pct(ways[0], k):2.0f}/{pct(ways[1], k):2.0f}/{pct(ways[2], k):2.0f} lives {len(lives)}")
    if detail:
        print(f"   centre {cx:.0f} {cy:.0f} radius {R:.0f}")
        for w, v in states.most_common(12): print(f"   {w:28s} {pct(v, n):5.1f}%  still {pct(sst[w], v):5.1f}%")
        X = sorted({c[0] for c in share}); Y = sorted({c[1] for c in share})
        for y in range(Y[-1], Y[0] - 1, -1):
            print('   ' + ''.join(f"{round(1000 * seen[(x, y)] / n):4d}" if share[(x, y)] or seen[(x, y)] else '   .' for x in range(X[0], X[-1] + 1)))

if __name__ == '__main__':
    logs = [a for a in sys.argv[1:] if a != '-v']
    for l in logs: main(l, '-v' in sys.argv)
