# OilTown: measured results (final map, new game build)

Date: 2026-12-19. Map: `/Game/Maps/OilTown` in `C:\Unreal Projects\Shooter_SearchMap`.
Game build: the one copied from the main project on 2026-12-19 (soldiers attack, first person only, hold-to-plant).
All numbers come from the final dressed map, not from the paper plan. Last changes: doors in every house opening, junk props against the walls, kit wall slabs over every plain box, solid porch posts and dark upper floors (section 7). Sections 1, 3 and 5 and the last column of section 2 were measured after them.

## 1. Balance checks (brief section 4)

Measured inside the editor on the baked navigation mesh and with line traces against the real collision.
Sprint speed 650 cm/s (measured in game). Sightlines from eye to eye at 1.6 m, for first person. Raw output: `final_measure_raw.txt`.

| Check | Target | Measured | Result |
|---|---|---|---|
| Defenders to A | 6–9 s | 7.2 s | pass |
| Attackers to A | 13–18 s | 14.1 s | pass |
| Defenders to B | 6–9 s | 6.1 s | pass |
| Attackers to B | 13–18 s | 13.3 s | pass |
| A gate: defenders there earlier by | 1.5–3 s | 2.1 s | pass |
| Pipe door: defenders earlier by | 1.5–3 s | 2.4 s | pass |
| Arch (mid): defenders earlier by | 1.5–3 s | 2.3 s | pass |
| Tunnel court: defenders earlier by | 1.5–3 s | 2.9 s | pass, near the limit |
| B gate: defenders earlier by | 1.5–3 s | 2.4 s | pass |
| Defenders rotate A to B | 8–11 s | 10.3 s | pass |
| Attackers rotate A gate to B gate (through the south) | 12–18 s | 15.1 s | pass |
| Longest sightline | 55 m or less | 52.8 m | pass |
| Typical longest view (median of 875 places) | 15–35 m | 26.9 m | pass |
| Spawn sees spawn | no | no | pass |
| Spawn sees a site | no | no | pass |
| Site sees site | no | no | pass |

The defenders' times moved by up to half a second against the earlier builds (7.7 s to A, 1.5 s at the A gate, 2.3 s at the arch) although no wall moved. The route finder picks its way over a mesh of polygons, and the new props changed how that mesh is cut up, so it now finds a slightly shorter way west and a slightly longer one through the middle. Read the table as accurate to about half a second.

## 2. Bot matches

One life a round, sides switch every 10 rounds. The test player is killed every second so it does not skew the result.

| | Old build, 71 rounds | New build, 59 rounds | **New build, final map, 57 rounds** |
|---|---|---|---|
| Who attacks | locals (spawn teams swapped for the test) | soldiers, as delivered | soldiers, as delivered |
| Attackers won | 45 % | 80 % (11 bots: 26 of 30; 12 bots: 21 of 29) | **82 %** (47 of 57) |
| Attackers won by elimination / bomb exploded | 31 / 1 | 38 / 9 | 39 / 8 |
| Defenders won by elimination / defuse | 29 / 10 | 9 / 3 | 10 / 0 |
| Bomb planted at A / at B | 13 / 26 | 22 / 26 | 18 / 25 |
| Rounds without a plant | 32 of 71 | 11 of 59 | 14 of 57 |
| Round length, median | 44.5 s | 52 s | 51 s |
| Rounds of 50–90 s | 23 of 71 | 36 of 59 | 30 of 57 |
| Deaths a round, attackers / defenders | 3.8 / 3.3 | 3.1 / 3.6 | 3.0 / 3.7 |
| Bots stuck | 0 | 0 | 0 |
| Hottest 8 m cell, share of deaths | 11.2 % | 11.4 % | 10.7 % |

Heat maps: `pictures/heat_final_57_rounds_new_build.png` (new build, final map), `pictures/heat_doors_junk_54_rounds.png` (the series before the wall slabs: 54 rounds, 80 %, no bot stuck), `pictures/heat_new_build_59_rounds.png` (new build), `pictures/heat_final_71_rounds.png` (old build).

Against the brief, new build, final map (the last column):

| Brief | Result | |
|---|---|---|
| Attackers win 40–60 % | 82 % | **fail** |
| Both sites used | A 18, B 25 | pass |
| No spot with more than about 15 % of deaths | 10.7 % | pass |
| No stuck bots | 0 | pass |
| Rounds last 50–90 s | median 51 s, 30 of 57 in range | pass |

**About the 80 %.** The map between the two series is the same except for two cover crates added at site A (asked for, see section 4) and a few closed gaps. With the old build the same layout gave 45 %. What changed is the game: attackers now get the bomb down in 48 of 59 rounds (before 39 of 71), and defenders almost never win the opening fight any more (9 rounds, before 29). I did not find out whether that comes from the new planting, from the rifles (soldiers carry `BP_AssualtRifle`, locals `BP_AK`) or from bot behaviour. I have not retuned the map to it, because the cause is not known and a map change would hide a weapon or bot difference. If the cause is the map, the levers are: remove the two new crates at A, take attacker cover away at the two gates, or move the defender starts 2–3 m south.

## 3. Frame time

Same test on both maps: 11 bots, whole map in view from straight above, 1280×720, normal graphics, 900 frames.

| | Teams | OilTown |
|---|---|---|
| Old build, before doors and junk (run twice) | 11.3 ms | 7.5 and 9.1 ms |
| New build, with doors and junk (run once, other programs running) | 14.5 ms | 9.7 ms |
| New build, final map with wall slabs (run once) | not run again | 6.4 ms |
| New build, final map with solid posts and dark upper floors (run once) | not run again | 6.4 ms |

Only this one camera was timed.

## 4. Planting, first person, spectator camera

**Cover to plant behind.** Checked by program: places inside each site circle where a kneeling player has cover at least 1.15 m high within 1.3 m, over at least 67 degrees.

| Site | Separate covered spots (2 m apart) | Covered from |
|---|---|---|
| A | 6 | north (gas tank), south and north (east crate), south and west (west crate) |
| B | 3 | the pump island (two spots), the station wall |

A had only 2 before, both at the gas tank, so I added two crates inside the circle: `A_box_E` and `A_box_W`.

**First person.** Low cover is 1.0–1.3 m, so a standing player sees and shoots over it. Head cover is 1.9 m and up. Parapets on the bridge and roofs are 1.1 m. The sightline table above is measured from the eye. Pictures from the eye: `pictures/final_first_person.png`.

**Spectator helmet camera.** Scenery (houses, cloth roofs, string lights, pipeline, fence, rocks, grass) has collision switched off completely, so it cannot block the camera. There is no passage lower than 1.2 m. Places with less than 1.85 m overhead that a player can reach: 58 half-metre cells, almost all under the derrick's cross beams (1.39–1.69 m) and under one stall roof edge (1.36 m); the lowest are two cells at each gas pump (1.20 m).

## 5. Can a player get out, onto the roofs, or stuck?

Checked by program (`MapTools\reach.py`, runs at the end of every build). It samples the whole map every half metre, finds every surface a player could stand on, and tries every move from both spawns: walking, stepping, jumping up 1.45 m (measured jump 1.43 m), dropping, sprint jumps across gaps, the two ladders. For every place reached it also asks whether there is a way back.

What it found and what I did:

| Found | Fix |
|---|---|
| All roofs reachable. The derrick at A has real stairs; from its top a player could jump onto the roofs and cross the whole town. | Invisible barrier inside the derrick from 2.3 m up, for bodies only. Tested in the game. |
| Two crate stacks open on top. | Swapped for solid crates. |
| Pocket inside each truck wreck. | Filled up to 1.3 m (bodies only). |
| Stall interiors: a player could get in over the side but not out. | Stalls closed to bodies, as they were in the greybox. |
| Slots 40–60 cm wide beside both bridge stairs. | Closed with plaster. |

Final map:

| Question | Result |
|---|---|
| Any place outside the play area reachable | none |
| Any roof (5.5 m and up) reachable | none |
| Wall tops reachable | none (2 cells at 4.8 m are the top of the sniper rack on the bridge) |
| Places with no way back | 26 half-metre cells in 14 places, the biggest four cells: inside crates and wrecks, behind two weapon racks, in slots between the added junk and a wall, and five new single cells beside a solid porch post that stands on a wall. None is wide enough for a body. |
| Falling out of the world | not possible: the ground runs 300 m past the town on every side |

Still possible, left in: standing on crates, wrecks, stall roofs and the added junk (1047 cells), and one trick route from the clock square over the wreck and the stall onto the bridge.

Limits: the check moves a point with a 50 cm width test, not a full body, and is generous with jumps. It knows only walking, jumping, dropping and ladders; if explosions throw players, that is not covered. No person has tried to break the map.

## 6. What is not good

- **Attackers win about 80 % with the new build** (section 2). Not solved.
- **Houses are still closed boxes.** No house can be entered. What changed (section 7): every doorway and garage now has a door or roller shutter in it, the visible wall stands on the invisible one, and the inside is dark, so nothing looks open. Porch posts, awning legs and the pillars on the shop fronts are solid now (section 7). Porch roofs and balconies above head height are still scenery without collision.
- **Junk props are placed by program.** 135 groups stand against walls with at least 2.7 m of free passage beside them, and away from spawns, sites, chokes, stairs, ladders and racks. Nobody has walked past each one. Things lower than 0.5 m (rubble, bricks, papers, tyres) have no collision and are walked through.
- **Invisible barriers.** The derrick's stairs stop at 2.3 m, the stalls cannot be entered, the truck wrecks have an invisible floor at 1.3 m. Whether shots pass them was not fired at.
- **Wall slabs are a skin.** Walls, bridge, decks, parapets and stairs are still boxes for collision; 163 kit wall slabs and 32 floor slabs cover them, 4 cm in front of each face. Each slab now runs from the bottom of a wall to its top, so the tall ones are stretched in height; where two slabs meet side by side a vertical joint shows. The sand is flat, as on Teams (the kit ground tile looks the same as the sand colour used). No power poles or cables.
- **Some house fronts are stretched** (0.6 to 1.4 times) to fill their lot.
- **A gate margin is at the limit** (defenders there 1.5 s earlier; target 1.5–3).
- **No person has played it.** Bots, my own walk-through and the two programs only.

## 7. Doors, junk and wall slabs (last changes)

Asked for by the user: houses with open doorways that cannot be entered looked like ways through, the streets looked empty, and the plain plaster boxes looked out of place.

- **Walls of the houses.** Each house model was measured (`MapTools\house_walls.py`): where its ground-floor walls really are, and every opening in them. Houses are now fitted so the visible wall stands on the invisible one; before, the invisible wall stood up to 2.5 m in front of it at porches.
- **Doors.** 266 openings on 102 houses and the station got a wooden door or a roller shutter from the kit, sized to the opening. About a quarter hang crooked. No glass doors, because dark glass reads as a hole. One house model with a two-storey open corner (`SM_Bld_Shop_07`) is no longer used.
- **Dark inside.** A dark box fills each ground floor, so nothing can be seen through a gap or window at street level.
- **Junk.** 135 groups (about 475 pieces) of crates, barrels, sacks, pallets, rubble, rubbish and tables against walls and in corners, and more small rubble on the sand. Rules: at least 2.7 m of free passage beside a group (2.3 m for the thin ones), nothing within 2.6–3.4 m of spawns, sites, chokes, stairs, ladders and racks, nothing within 1.7 m of an open wall end.
- **No plain boxes.** Every plain box (6 walls, 7 decks, the bridge, 13 parapets, 4 stairs with their steps) is covered with the kit's stained plaster wall slabs (`SM_Bld_Village_Wall_01` and `_02`): 163 on the sides, one slab from bottom to top so no ledge runs across a wall, 30 laid flat as the floors of the bridge and roof decks and 2 under the bridge. On them hang 42 rugs, posters, signs and power boxes, and 9 rugs lie on the deck floors. Scenery only: the boxes underneath still do the collision.
- **Checked after it:** the 16 balance checks (section 1) and the reach check (section 5) on the final build; one bot match of 26 rounds on it with no bot stuck (attackers 73 %, plants A 12 / B 8, median 59 s; one cell at the tunnel court had 15.2 % of deaths, at the limit, in this small sample). The working copy still has the old bot code, so its win rates say little: the main session found the defending bots were the cause and fixed them in the main project. Frame time on the final build: 6.4 ms a frame, the same as before these fixes. The dark fill stops 30 cm under each roof (`MapTools\house_roof.py`); a first version reached through the roofs and showed black from above. Pictures: `pictures/final_fixes.png` (the four fixed spots), `pictures/final_walls_1.png`, `final_walls_2.png`, `final_doors_and_junk_1.png`, `_2.png`, `final_first_person.png`, `final_first_person_2.png`.
- **Solid posts.** The whole map was swept with rays at five heights against the scenery's own triangles (`MapTools\posts.py`) to find everything that stands in walkable space at body height without collision. 83 places: the posts of the 8 cloth roofs in the market, and the pillars and awning legs on the fronts of three shop models. Each got an invisible solid block (folder `OilTown/Grey/posts`), which stops players, bullets, bots' sight and smoke. The junk was placed again around them.
- **Dark upper floors.** The dark fill now goes up to the top of each house, with a second block in the two house models whose upper floor is narrower (`MapTools\house_upper.py`, `house_upper2.py`), so no sky shows through upper windows.
- **Not good:** the tall wall slabs are stretched in height and show vertical joints. The clock tower is the kit's own plain piece (left as is, the user is fine with it). Porch roofs and balconies above head height have no collision, so a jumping player's head can pass into one.
