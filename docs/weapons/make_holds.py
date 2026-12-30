# The first-person hold of every gun, built into the game (Source/Shooter/ShooterComponent/FirstPersonHolds.inl).
# Why: the game learned a hold only while the player stood still; a gun picked up on the run was held with a flat left hand until then.
# Run again after a gun's grip, its finger fit or the idle animation changes:
#   1. a match with the playtest script this file prints with "script" (first person, every gun, standing still on level ground)
#   2. python make_holds.py <log of that match>, then build
# Move Saved/SaveGames/GunSetupsTest.sav away first: a grip that a test put on would be taken for the gun's own hold
# The animation has the trigger finger stretched out beside the gun and the thumb going through it. trigger_hand.json says for every gun which way
# their three joints point instead (gun axes: X left, Y barrel, Z up): finger on the trigger, thumb round the grip.
#   python make_holds.py lay        only puts these two fingers into the holds that are there
#   python make_holds.py move BP_Pistol 0 1.4 2.2      moves the whole right arm on that gun (cm, gun axes), then lay. The game never learns the right hand
#     anew, so a log made later has the moved hand in it already
#   python make_holds.py fit BP_X   writes the hands that fit_fingers.js fitted (Saved/Grips/fit) into the holds: this is how the five-finger hands hold a gun.
#     lay and move are from before that; never use them on a fitted hold
import glob, json, math, os, re, sys
GUNS = ['BP_AK', 'BP_AssualtRifle', 'BP_SMG', 'BP_LMG', 'BP_SniperRifle', 'BP_shotgun', 'BP_Pistol', 'BP_Glock', 'BP_RocketLuncher', 'BP_GranadeLuncher', 'BP_DesertEagle', 'BP_Dragunov']
if sys.argv[1] == 'script':
    print('0.3 calm 1\n1 tp -9000 7900 100\n1.2 look 0 180\n2 tap V\n2.4 giveme BP_AK\n3.2 tap One')   # the first gun goes to the back
    t = 4.6
    for g in GUNS: print('%.1f giveme %s\n%.1f holdlog\n%.1f shot hold_%s' % (t, g, t + 2.4, t + 2.4, g)); t += 2.6
    print('%.1f quit' % t); sys.exit()
HERE = os.path.dirname(os.path.abspath(__file__))
INL = os.path.join(HERE, '..', '..', 'Source', 'Shooter', 'ShooterComponent', 'FirstPersonHolds.inl')
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def unit(a): n = math.sqrt(dot(a, a)); return [x / n for x in a]
def turned(q, v): t = [2 * x for x in cross(q[:3], v)]; return [a + q[3] * b + c for a, b, c in zip(v, t, cross(q[:3], t))]
def after(a, b): return [x * b[3] + y * a[3] + z for x, y, z in zip(a[:3], b[:3], cross(a[:3], b[:3]))] + [a[3] * b[3] - dot(a[:3], b[:3])]   # b first, then a
def between(a, b): a, b = unit(a), unit(b); return unit(cross(a, b) + [1 + dot(a, b)])
def lay(bones, ways):
    """bones: name -> [x y z w, X Y Z]"""
    for finger, three in ways.items():
        names = ['%s_0%d_r' % (finger, i) for i in (1, 2, 3)]
        for i, way in enumerate(three):
            at = bones[names[i]]; pivot = at[4:]
            if i < 2: now = [a - b for a, b in zip(bones[names[i + 1]][4:], pivot)]
            else:   # nothing after it: along its own bone, away from the joint before
                now = turned(at[:4], [1, 0, 0])
                if dot(now, [a - b for a, b in zip(pivot, bones[names[1]][4:])]) < 0: now = [-x for x in now]
            q = between(now, way)
            for n in names[i:]: b = bones[n]; b[:] = unit(after(q, b[:4])) + [p + x for p, x in zip(pivot, turned(q, [x - p for x, p in zip(b[4:], pivot)]))]
if sys.argv[1] == 'fit':
    head, gun, rows, order = r'TEXT\("(\w+)_C"\), (?:TEXT\("(\w*)"\), )?\{\s*$', None, {}, []
    for l in open(INL):
        m = re.search(head, l)
        if m: gun = (m[1], m[2] or ''); rows[gun] = {}; order.append(gun)
        m = re.search(r'TEXT\("(\w+)"\), \{ (.*?) \}, \{ (.*?) \}', l)
        if m: rows[gun][m[1]] = [float(x.strip(' f')) for x in (m[2] + ',' + m[3]).split(',')]
    done = 0
    ONLY = sys.argv[2:]   # names: only these guns. The others were made smaller after their fit (resize_hold.js): without names their approved holds are lost
    if not ONLY: sys.exit('say which guns: make_holds.py fit BP_X ...')
    for f in sorted(glob.glob(os.path.join(HERE, '..', '..', 'Saved', 'Grips', 'fit', '*.json'))):
        if os.path.basename(f)[:-5].split('@')[0] not in ONLY: continue
        for fit in json.load(open(f)).values():
            gun = (fit['gun'][:-2], '' if fit['kind'] == 'None' else fit['kind']); base = rows[(gun[0], '')]; new = {b: v[:] for b, v in base.items()}
            for side in 'lr':   # the arm goes along with its hand; the game bends the elbow itself
                step = [a - b for a, b in zip(fit['bones']['hand_' + side]['p'], base['hand_' + side][4:])] if 'hand_' + side in fit['bones'] else [0, 0, 0]
                for b, v in new.items():
                    if b.endswith('_' + side): v[4:] = [a + d for a, d in zip(v[4:], step)]
            for b, at in fit['bones'].items(): new[b] = list(at['q']) + list(at['p'])
            if gun not in rows: order.append(gun)
            rows[gun] = new; done += 1
    out = ['// Made by docs/weapons/make_holds.py fit: where the arm bones are in the axes of each gun, standing still', 'static const TArray<FGun>& All()', '{', '\tstatic const TArray<FGun> Guns = {']
    for g in sorted(order, key=lambda g: (GUNS.index(g[0]), g[1])):
        out.append('\t\t{ TEXT("%s_C"), TEXT("%s"), {' % g)
        out += ['\t\t\t{ TEXT("%s"), { %s }, { %s } },' % (b, ', '.join('%.5ff' % x for x in v[:4]), ', '.join('%.3ff' % x for x in v[4:])) for b, v in rows[g].items()]
        out.append('\t\t} },')
    open(INL, 'w', newline='\n').write('\n'.join(out + ['\t};', '\treturn Guns;', '}', ''])); print(done, 'fits written,', len(rows), 'holds'); sys.exit()
WAYS = json.load(open(os.path.join(HERE, 'trigger_hand.json')))
if sys.argv[1] in ('lay', 'move'):
    lines = open(INL).read().split('\n'); gun, rows = None, {}
    for i, l in enumerate(lines):
        m = re.search(r'TEXT\("(\w+)_C"\), \{\s*$', l)
        if m: gun = m[1]
        m = re.search(r'TEXT\("(\w+)"\), \{ (.*?) \}, \{ (.*?) \}', l)
        if m: rows.setdefault(gun, {})[m[1]] = (i, [float(x.strip(' f')) for x in (m[2] + ',' + m[3]).split(',')])
    if sys.argv[1] == 'move':
        for b, (i, v) in rows[sys.argv[2]].items():
            if b.endswith('_r'): v[4:] = [a + float(d) for a, d in zip(v[4:], sys.argv[3:6])]
    for gun, bones in rows.items():
        now = {b: v for b, (i, v) in bones.items()}; lay(now, WAYS[gun])
        for b, (i, v) in bones.items(): lines[i] = '\t\t\t{ TEXT("%s"), { %s }, { %s } },' % (b, ', '.join('%.5ff' % x for x in now[b][:4]), ', '.join('%.3ff' % x for x in now[b][4:]))
    open(INL, 'w', newline='\n').write('\n'.join(lines)); print('fingers laid for', len(rows), 'guns'); sys.exit()
guns, now = {}, None
for l in open(sys.argv[1], encoding='utf-8', errors='ignore'):
    m = re.search(r'\[Hold\] gun (\S+) on (\S+), still (\S+)', l)
    if m:
        now = guns.setdefault(m[1], []); del now[:]
        if float(m[3]) < .99: print('NOT STANDING STILL:', m[1], m[3])
        continue
    m = re.search(r'\[Hold\] (\w+) ' + r'(-?[\d.]+) ' * 7 + r'size ([\d.]+)', l)
    if m and now is not None:
        if abs(float(m[9]) - 1) > .02: print('scaled bone', m[1], m[9])
        now.append((m[1], [float(m[i]) for i in range(2, 9)]))
missing = [g for g in GUNS if len(guns.get(g + '_C', [])) < 20]
print(len(guns), 'guns, bones each:', sorted({len(v) for v in guns.values()}), 'missing:', missing)
if missing: sys.exit(1)
for g in GUNS: bones = dict(guns[g + '_C']); lay(bones, WAYS[g])   # the lists in it are the same ones
out = ['// Made by docs/weapons/make_holds.py: where the arm bones are in the axes of each gun, standing still', 'static const TArray<FGun>& All()', '{', '\tstatic const TArray<FGun> Guns = {']
for g in GUNS:
    out.append('\t\t{ TEXT("%s_C"), {' % g)
    out += ['\t\t\t{ TEXT("%s"), { %s }, { %s } },' % (b, ', '.join('%.5ff' % x for x in v[:4]), ', '.join('%.3ff' % x for x in v[4:])) for b, v in guns[g + '_C']]
    out.append('\t\t} },')
out += ['\t};', '\treturn Guns;', '}', '']
open(INL, 'w', newline='\n').write('\n'.join(out)); print('written', len(out), 'lines')
