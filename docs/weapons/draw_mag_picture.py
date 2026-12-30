"""The body of a magazine for the ammo display (T_Mag_<gun>), as an SVG: draw_mag_picture.py out.svg width length lean bend [straight]
The numbers are HudMagSize, HudMagLean, HudMagBend and HudMagStraight of the gun, so the rounds the game draws (MatchHudWidget.cpp, bCurved) lie inside. Make it a PNG with a browser
(chrome --headless --default-background-color=00000000 --window-size=<as printed> --screenshot=...), put it in Art/WeaponIcons; make_weapon_icons.py brings it in."""
import math, sys
out, (W, L, LEAN, BEND, *more) = sys.argv[1], map(float, sys.argv[2:]); STR = more[0] if more else .38; N, K, PAD = 24, 8, 16
lean = lambda t: math.radians(LEAN + BEND * max(0, (t - STR) / (1 - STR)))
spine = [(0., 0.)]
for i in range(N): a = lean((i + .5) / N); spine.append((spine[-1][0] + math.sin(a) * L / N, spine[-1][1] + math.cos(a) * L / N))
half = [(abs(math.cos(lean(i / N))) * W / 2, abs(math.sin(lean(i / N))) * W / 2) for i in range(N + 1)]
lo = [min(0, *(p[k] - h[k] for p, h in zip(spine, half))) for k in (0, 1)]; hi = [max(0, *(p[k] + h[k] for p, h in zip(spine, half))) for k in (0, 1)]
def at(t, side):
    f = min(max(t, 0), 1) * N; i = min(int(f), N - 1); a = lean(min(max(t, 0), 1)); x, y = [spine[i][k] + (spine[i + 1][k] - spine[i][k]) * (f - i) for k in (0, 1)]; past = (t - min(max(t, 0), 1)) * L
    return (x + math.sin(a) * past + math.cos(a) * side - lo[0] + PAD) * K, (y + math.cos(a) * past - math.sin(a) * side - lo[1] + PAD) * K
P = lambda pts: ' '.join('%.1f,%.1f' % at(t, s) for t, s in pts)
down = lambda a, b, s: [(a + (b - a) * i / 40, s) for i in range(41)]
h, u = W / 2, 1 / L      # u: one unit along it
body = [(-3.5 * u, -h + 7), (-3.5 * u, h - 4)] + [(4 * u, h - 3), (5 * u, h + 2.5), (11 * u, h + 2.5), (12.5 * u, h)] + down(13 * u, 1, h) + down(1, 9 * u, -h) + [(8 * u, -h - 2), (3 * u, -h - 2), (1.5 * u, -h + 4)]
base = [(1 - 1 * u, -h - 1.5), (1 - 1 * u, h + 1.5), (1 + 3.5 * u, h + 1.5), (1 + 4.5 * u, h + .5), (1 + 4.5 * u, -h - .5), (1 + 3.5 * u, -h - 1.5)]
win = down(6.5 * u, 1 - 5 * u, h - 5) + down(1 - 5 * u, 6.5 * u, -h + 5)
line = lambda s, a, b, c, w: '<polyline points="%s" fill="none" stroke="%s" stroke-width="%s" stroke-linecap="round"/>' % (P(down(a, b, s)), c, w)
w, H = [round((hi[k] - lo[k] + PAD * 2) * K) for k in (0, 1)]
open(out, 'w').write(f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{H}"><defs><linearGradient id="g" x1="0" x2="1"><stop offset="0" stop-color="#262d34"/><stop offset=".5" stop-color="#1d2027"/><stop offset="1" stop-color="#2c303c"/></linearGradient></defs>
<g opacity=".35" transform="translate(18,6)"><polygon points="{P(body)}"/><polygon points="{P(base)}"/></g>
<polygon points="{P(body)}" fill="url(#g)" stroke="#a9b2c0" stroke-width="8" stroke-linejoin="round"/>
<polygon points="{P(win)}" fill="#06080b" stroke="#0b0c10" stroke-width="6" stroke-linejoin="round"/>
{line(-h + 2.6, 16 * u, 1 - 6 * u, '#0b0d11', 9)}{line(h - 2.6, 18 * u, 1 - 6 * u, '#0b0d11', 9)}
<polygon points="{P(base)}" fill="#2a2e37" stroke="#b9bfcc" stroke-width="8" stroke-linejoin="round"/>
<polyline points="{P([(1 + 1 * u, -h + .5), (1 + 1 * u, h - .5)])}" stroke="#7d8086" stroke-width="5"/></svg>'''); print(w, H)
