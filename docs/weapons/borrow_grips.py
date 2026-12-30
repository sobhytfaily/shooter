# The left hand on the Dragunov's front grips: the AK's fitted hands, moved to where the same grip sits on this rifle. Both guns are drawn at 0.9 and
# carry the grips at 0.85, so the fit is the same to the hair. Run again after the "Grip" line of either gun in attachments.js changes, then build.
import json, os, re
HERE = os.path.dirname(os.path.abspath(__file__)); INL = os.path.join(HERE, '..', '..', 'Source', 'Shooter', 'ShooterComponent', 'FirstPersonHolds.inl')
FROM, TO, DRAWN = 'BP_AK', 'BP_Dragunov', .9 * .95
G = json.loads(open(os.path.join(HERE, 'attachments.js'), encoding='utf-8').read().split('module.exports =', 1)[1])
at = {g: next(m['at'] for m in G['guns'][g]['mounts'] if m['slot'] == 'Grip') for g in (FROM, TO)}; step = [(b - a) * DRAWN for a, b in zip(at[FROM], at[TO])]
raw = open(INL, 'rb').read().decode('utf-8-sig'); nl = '\r\n' if '\r\n' in raw else '\n'; L = raw.split(nl); head = re.compile(r'TEXT\("(\w+)_C"\), TEXT\("(\w*)"\), \{\s*$')
blocks, i = [], 0
starts = [k for k, l in enumerate(L) if head.search(l)]; size = starts[1] - starts[0]
rows = {head.search(L[k]).groups(): L[k:k + size] for k in starts}
def moved(l):
    m = re.match(r'(.*\}, \{ )(.*?)( \}.*)', l); p = [float(x.strip(' f')) + d for x, d in zip(m[2].split(','), step)]; return m[1] + ', '.join('%.3ff' % x for x in p) + m[3]
new = []
for (gun, kind), block in rows.items():
    if gun != FROM or not kind.startswith('DA_') or kind[3:] == 'Grip_Broom': continue
    mine = rows[(TO, '')]; assert len(mine) == len(block)
    new += [mine[0].replace('TEXT("")', 'TEXT("%s")' % kind)] + [moved(a) if '_l")' in b else b for a, b in zip(block[1:], mine[1:])]
    for a, b in zip(block, mine): assert re.findall(r'TEXT\("\w+_[lr]"\)', a) == re.findall(r'TEXT\("\w+_[lr]"\)', b)
keep = [l for k, l in enumerate(L) if not any(s <= k < s + size and head.search(L[s])[1] == TO and head.search(L[s])[2] for s in starts)]
at_ = next(k for k, l in enumerate(keep) if head.search(l) and head.search(l)[1] == TO) + size
open(INL, 'wb').write(((b'\xef\xbb\xbf' if open(INL, 'rb').read(3) == b'\xef\xbb\xbf' else b'')) + nl.join(keep[:at_] + new + keep[at_:]).encode())
print('grips', len(new) // size, 'step', [round(x, 2) for x in step])
