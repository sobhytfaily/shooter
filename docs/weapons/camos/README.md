# Camos: how a paint is made

Every camo is a few lines of shader code in `looks.txt`, no picture files. `make_camos.py` puts each one between a common beginning and a common end and makes the material `/Game/BluePrints/Weapon/Camos/M_Camo_<key>`.

`== key | NAME | group | 1.5`, then the code. The number is how much smaller the whole pattern is drawn (without one: 1). **Judge that in the hand, not on the page**: there one sees a small piece of the gun, and three shapes on it look like a blown-up picture. Groups: `grind` (earned with the gun), `pack common|rare|epic|legendary`, `only <gun>` (earned, on that gun alone). Which guns do without a camo stands in `docs/levels/make_unlocks.py`.

## What a look can use

| Name | Is |
|---|---|
| `p`, `n` | The place on the gun in cm (y along the barrel, z up), and which way it faces |
| `q` | The place on the paint as if it were wrapped round the gun: over the top and round the back it goes on where the side ended. Use this, not `p.yz`: in the hand one mostly sees the top |
| `u`, `w`, `Frame`, `Size` | 0 to 1 along the gun and upwards, the gun's measures, and how much smaller guns are blown up |
| `Heart` | The middle of the gun's body, for looks with one centre |
| `look`, `f`, `t` | Where the eye is, how flat it looks onto the surface, time |
| `Heat`, `Streak`, `Rounds`, `Health`, `Head`, `Kill`, `Frost`, `Beat` | What happens in the match, 0 to 1: `GunPaint.cpp`. `Heat` comes from the damage this gun deals, never from shooting alone (130 is as hot as it gets, it lasts two seconds and then fades). `Streak` is all the damage dealt since the gun was picked up, 1 for every 100, up to 10. `Kill` and `Head` jump to 1 with a hit and fade within a second or so: old names, kills and headshots change nothing (the user, 2026-12-24). `Rounds` is only for Last Drop and Honeycomb |
| `g.` | Helpers: `helpers.hlsl`. `cut(v, limit)` is 1 above the limit, `under(v, limit)` below it, both with a soft edge. **The first one must be what changes from pixel to pixel, never a plain number**: `cut(.05, d)` falls apart into dots, `under(d, .05)` is right |

Lines finer than a pixel turn into dots as well: fade fine rings and grain out with `fwidth`, as SERAPH does.

It sets `C` colour, `R` roughness, `M` metal, `E` glow, `l` how much of the gun's own light and dark stays away, and `Hgt`, relief in cm.

Names with `st` in front belong to the common end. A name used twice does not stop the script: the game then shows the engine's grey chequers. So **after every change let the game show each camo once and search its log for `Failed to compile Material`**.

## The light

A painted gun carries its own studio light: a long soft lamp above, one from the side, a bright edge, a dark underside. Without it a gun is flat in the hand, because no map lights it that way. The map's exposure is taken out again, so it looks the same in the sun and in a cellar. `ST_KEY`, `ST_LONG` and `ST_EDGE` (environment) try other strengths. `Show` says how much of it there is: 1 in one's own hands, 0.30 on everybody else's gun and on the weapons page, which has real lamps. **A camo never helps to see somebody**, and never changes how a gun shoots.

## Sharp in the hand

Every pixel is painted three times, a little beside itself each time, and averaged (`make_camos.py`, START). The relief comes from those three as well: with `ddx(Hgt)` it was known for four pixels at once only, and every raised edge turned into a row of beads, twice as big with DLSS. Look at camos at 4K with DLSS on and at full size; a picture made smaller hides all of this.

## Small pictures

`T_Camo_<key>` are photographs of the paint on the M1911, brought in by `../make_camo_swatches.py`. Unreal takes blue pictures for bump maps and turns them green; that script goes round it.

## Preview without the editor
`python docs/weapons/camos/preview.py . docs/weapons/camos/looks.txt out/index.html [key,key]` (from the project folder) writes a page that draws the looks in the browser: at rest, active, close up. Serve the folder locally to open it. The light is only close to the real one: glow is stronger on the gun.
