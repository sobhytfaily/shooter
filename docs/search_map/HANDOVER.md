# OilTown: handover

Search and Destroy map, built in `C:\Unreal Projects\Shooter_SearchMap`. Nothing was copied into the main project; only this `docs\search_map\` folder was written there.
Built and tested last with the game build copied from the main project on 2026-12-19 (soldiers attack, first person, hold-to-plant). Results and what is not good: `RESULTS.md`. Layout idea and the two rejected layouts: `LAYOUT.md` (its numbers are from the paper stage; `RESULTS.md` has the final ones).

## Files to copy into the main project

From `C:\Unreal Projects\Shooter_SearchMap\Content\` to the same place under the main project's `Content\`:

| Path | What | Size |
|---|---|---|
| `Maps\OilTown.umap` | the map, navigation baked in | 5.2 MB |
| `BluePrints\Maps\OilTown\Kit\` | 108 copies of kit meshes with collision that follows the mesh | together 11 MB |
| `BluePrints\Maps\OilTown\Grey\` | `M_Grey` and 14 flat-colour material instances (sand, plaster, greybox colours) | |

Everything else the map uses is already in the main project (`MilitaryPolygon`, `LearningKit_Games`, the weapon and rack blueprints, `BP_Ladder`, `BombSite`, `BotHintPoint`, `ShooterNavLinkProxy`, the two team start blueprints). No existing asset or map was changed.

## What is in the map

- Play area 80 × 112 m. World X from −4000 to 4000, Y from −5600 to 5600, ground at Z 0. North is +Y, west is +X.
- Roles as in the brief: soldiers (green) attack from the south, locals (grey) defend in the north. 8 `TeamPlayerStart` per team.
- `BombSite` index 0 = A at (2600, 1950), index 1 = B at (−2250, 1800), radius 420.
- Three ways in: A long along the pipeline (west), mid under the bridge into the clock square, market street and tunnel to B (east). Two cross links in the south for rotating.
- Weapon racks: one sniper rifle on the bridge (contested), two shotguns in the tunnel court, two SMGs in the pipe court.
- 51 `BotHintPoint`s (cover behind every low and head-high piece, two sniper spots on the bridge, two overlooks), two ladders with nav links, one `NavMeshBoundsVolume`.
- Invisible barriers for bodies only (collision profile `InvisibleWall`, folder `OilTown/Grey/clip`): inside the derrick from 2.3 m up, inside each truck wreck up to 1.3 m, and the four market stalls completely. Why: `RESULTS.md` section 5.
- Two cover crates inside site A (`A_box_E`, `A_box_W`) so a kneeling player can plant behind cover; B has the pump island and the station wall.
- Houses: 102 kit shop houses as scenery, each fitted so its ground-floor wall stands on the hidden collision box. 266 doors and roller shutters close every doorway and garage (folder `OilTown/Art/Doors`, no collision; about a quarter hang crooked), and a dark box inside each house, up to its top, stops any view through doors and windows (folder `OilTown/Grey/dark`, no collision).
- Solid posts: 83 invisible solid blocks (folder `OilTown/Grey/posts`, hidden in game, default collision) stand on the porch posts, awning legs and shop-front pillars of the scenery, so players, bullets, bots' sight and smoke stop at them. They must come over with the map; they are part of `OilTown.umap`.
- Junk: 135 groups of crates, barrels, sacks, pallets, rubble, rubbish and tables against the walls and in the corners (folder `OilTown/Art/Junk`). Pieces 0.5 m and taller are solid with the kit's own collision; lower ones are scenery. 42 rugs, posters, signs and power boxes on the walls, 9 rugs on the deck floors.
- Wall slabs: every plain box (walls, decks, bridge, parapets, stairs) is covered with the kit's stained plaster slabs, 163 on the sides (one slab from bottom to top), 30 as deck floors and 2 under the bridge (folder `OilTown/Art/Clad`, no collision). The boxes underneath (`OilTown/Grey/...`) still do the collision and must stay.
- Sky, sun, fog and post process are the Teams actors, kept as they were. Default game mode in the map's world settings: `BP_SearchGameMode`.

## Minimap

- Centre: world (0, 0). Size: 8000 (X) × 11200 (Y).
- Picture to draw it from: `pictures/final_minimap_source.png`, taken straight down from above (0, 0), which is the middle pixel (640, 360). 12000 units fill the 720 px height, so 16.67 units a pixel; the play area is 672 × 480 px in it (checked against the town's edges in the picture). In the picture west (+X) is up and north (+Y) is right; attackers start on the left.
- Wider top-down picture: `pictures/final_top_down.png`.

## Opening camera

Values for `MatchIntro.cpp`, tested as a still picture with the same geometry (`pictures/overview_shot.png`; my test camera has 60 degrees, the intro 58):

| | Value |
|---|---|
| Middle | (0, 0, 0) |
| Distance | 17000 |
| Pitch | −55 |
| Yaw | 180 |

That puts the camera at world (9751, 0, 13926), west of the town with the sun behind it, looking east. Defenders' side is on the left, attackers' on the right, site A near the camera, the mosque on the skyline. The whole town stays in the frame from yaw 165 to 198; for a longer turn use Distance 17500. Not tested: the real intro with its turn, and the 180 degree flip the code does for players facing away.

## Needs the main session (code, config, UI)

1. Opening camera values per map (above). Code.
2. OilTown in the map and mode lists, lobby and server browser, with its name and picture. UI.
3. Minimap picture and its centre and size (above). UI.
4. `OilTown` in the list of maps to cook for the packaged build. Config.
5. **Balance with the new build: attackers win about 80 % of bot rounds (82 % in the last 57)** (old build, same layout: 45 %). See `RESULTS.md` section 2. Someone has to decide whether that is the weapons, the bots, the new planting or the map before the map is retuned.

## Not tested

- People playing it, and real clients over the network. Only bots and my own walk-through.
- The real opening sequence, a packaged build, sound (tests ran without sound).
- Bots climbing the two ladders: the nav links are valid, but I did not watch a bot use one.
- Whether weapons' shots pass the invisible barriers. The profile lets visibility traces through; I did not fire through one.
- The sniper rifle on the bridge in human hands. Its longest view is 52.8 m.
- Frame time anywhere except one top-down camera on this PC.

## Notes for whoever tests with bots

- An idle human player gets the bomb three times as often as a bot, which ruins the statistics. My series kills the test player every second (`MapTools\botrun.sh`).
- Sprint speed in the game is 650 cm/s; the timing table uses that.

## Test runs and the graphics card

`MapTools\pt1.sh` starts every test game at the lowest graphics settings (set on the command line, no config file changed). `GFX=none` draws nothing at all and is what `botrun.sh` uses: a bot match then takes 2 GB of memory instead of 4.6 and no graphics card time. `GFX=full` is only for pictures that go into the notes and for the frame-time test. The game writes the settings it ran with into the working copy's `Saved\Config\WindowsEditor\GameUserSettings.ini`, so `GFX=full` sets every quality group back to 3 on the command line.

## Rebuilding or changing the map

The map is generated. `MapTools\plan.py` holds every block as numbers in metres, `MapTools\dress.py` the art pass, and `MapTools\build.py` builds the map, bakes navigation, measures the table and saves:

```
bash MapTools/ed.sh "C:/Unreal Projects/Shooter_SearchMap/MapTools/build.py" -render
```

The junk is placed from `MapTools\out\walk_base.json`, the walkable cells of a build without junk. After changing the layout in `plan.py`: build once with the environment variable `OT_NOJUNK=1` set, copy `out\reach.json` to `out\walk_base.json`, then build again without it. The solid posts are found by `MapTools\posts.py` during every build. The dark fill of the upper floors uses `out\house_upper.json` (`house_upper.py`) and `UPPER_BLOCKS` in `dress.py` (`house_upper2.py`). It stops 30 cm under each roof (`out\house_roof.json`, `house_roof.py`). The list of files to copy, with checksums, is in `IMPORT.md`. House wall positions come from `MapTools\house_walls.py` (`out\house_walls.json`); run it again only if another house model is added.

`DRESS = False` in `plan.py` gives the plain greybox again. Every build also runs the reach check (`reach.py`) and prints what a player can get to. Bot series: `bash MapTools/botrun.sh <tag> <bots> <seconds>`, then `heat.py`. Live top-down match in a window for filming: `bash MapTools/live.sh`.

## One mistake to know about

Early on I overwrote `Content\Maps\Teams.umap` in the working copy by accident. I restored it from the main project and compared the two byte for byte, again after the dressed build: identical. I never wrote to the main project's file. At the very end the two differ again, because the main project's `Teams.umap` was changed on 2026-12-19 at 15:28 by someone else; the working copy's file is unchanged since the restore.
