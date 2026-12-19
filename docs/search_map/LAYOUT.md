> Written at the paper stage. Final measured numbers, bot results and the reach check are in `RESULTS.md`.

# OilTown: the layout on paper

![chosen layout](layout.png)

The drawing and every number below come from one data file (`MapTools/plan.py` in the search-map copy, metres). The same file builds the greybox, so drawing and map cannot drift apart. The numbers here are a paper check on a 0.5 m grid at sprint speed 6.5 m/s; the greybox table repeats them on the real navigation mesh.

## The idea

A desert oil town at sunset, 80 x 112 m. Attackers (soldiers) start in a walled court in the south, defenders (locals) in the north.

- **A, the oil pump yard** (west). Landmarks: the oil derrick and the pump. Reached by **A long**, the one long lane of the map (about 50 m, the sniper lane).
- **B, the fuel station** (east). Landmarks: the station building and the pump canopy. Reached by the **market street**, a slalom between cloth-covered stalls, all close range.
- **Mid**: lower mid, a junction with a burnt tanker, upper mid, then under a **bridge arch** into the **clock square**. From the square a street leads into each site.
- **Side links**: the pipe alley (junction to A long and to a side door of A) and the bazaar with the tunnel court (junction to the market street and a side door of B).
- **Upper level** (3.5 m) in three places, each with two ways up: the bridge over mid (stairs from both sides, holds the only sniper rifle), the A terrace (defenders' side), the B market roof (attackers' side). No high place sees both sites.

## The three layouts compared

| Check (target) | 1 compact 80 x 100 | **2 chosen 80 x 112** | 3 no side links |
|---|---|---|---|
| Defenders to A (6-9 s) | 6.3 | **7.0** | 7.0 |
| Attackers to A (13-18 s) | 12.5 fail | **13.3** | 13.3 |
| Defenders to B (6-9 s) | 5.4 fail | **6.1** | 6.1 |
| Attackers to B (13-18 s) | 10.4 fail | **13.1** | 13.3 |
| Defenders earlier at A gate (1.5-3 s) | 1.6 | **2.0** | 2.0 |
| ... at pipe door | 3.9 fail | **2.0** | closed |
| ... at the arch | 3.2 fail | **2.5** | 2.5 |
| ... at the tunnel | 2.0 | **2.9** | closed |
| ... at B gate | 2.4 | **2.4** | 2.5 |
| Defenders rotate A to B (8-11 s) | 7.9 fail | **10.0** | 10.0 |
| Attackers rotate gate to gate (12-18 s) | 16.0 | **16.4** | 23.4 fail |
| Longest sightline (up to 55 m) | 73.5 fail | **52.8** | 52.8 |
| Typical longest view (15-35 m) | 40.8 fail | **28.5** | 28.0 |
| Spawn sees spawn or a site | no | **no** | no |

Pictures of the two rejected ones: `pictures/layout_1_compact.png`, `pictures/layout_3_no_links.png`.

- **Layout 1** was the first draft at the size the brief suggests. At the real sprint speed it is too small: attackers reach B in 10 s, defenders rotate in under 8 s, and the roads gave 74 m sightlines.
- **Layout 3** is the chosen one with the pipe alley and the tunnel closed. The timings hold, but attackers need 23 s to change sites, so a rush on one site could not be answered by a fake, and each site has only two attacker entrances.
- **Layout 2** passes every check. It is 12 m longer than the brief's "about 80 x 100", because the timing targets need it at 6.5 m/s.

## How each site works

**A, oil pump yard**
- Attackers come in three ways: the A gate (from A long), the pipe door (from the pipe alley), the west street (from mid through the square).
- Defenders retake two ways: the north gate from the back alley, and the west street from the square. The terrace gives them a high view of the plant spot; it has stairs from the yard and a ladder from the back alley.
- Plant spots: behind the oil pump (safe from the gate), beside the oil tank (safe from the north gate), in the open centre (fast, exposed).

**B, fuel station**
- Attackers come in three ways: the B gate (from the market street), the tunnel court door, the east street (from mid through the square).
- Defenders retake two ways: the north gate, and the east street. The market roof belongs to the attackers: stairs from the tunnel court, a ladder from inside B.
- Plant spots: between the fuel pumps, behind the tanker lorry, behind the lorry at the gate.

## Sightlines

- One long lane on purpose: A long, about 50 m, with cover every 12 to 14 m on alternating sides. The oil pump stands right behind the A gate, so the line ends there and does not reach into the site.
- Lower mid to the arch is the second long line (about 52 m), broken for walking by the tanker and two pieces of cover.
- Everything else is 15 to 35 m. The market street has no straight line over 25 m.
- The clock tower, a stall and a wreck in the square cut every line from the defenders' streets through the arch.

## Known weak points to watch in the bot matches

- Attackers reach both sites near the lower end of the target (13.1 to 13.3 s). If defenders win too often, the first lever is moving the defender spawn 3 m north.
- The shortest attacker way to A runs through mid and the square, not along A long. That is intended (mid control is rewarded), but if every round goes through mid the square needs more defender cover.
- The numbers assume sprinting the whole way. Bots do not always sprint.
