# Brief: a purpose-built Search and Destroy map for Urban Assault

You are the level designer and environment artist for **Urban Assault**, a stylised low-poly military shooter in Unreal
Engine 5.7 (C++ listen server, Steam). Design and build one new map made only for Search and Destroy: cool to look at,
fair for both sides, and planned like a professional competitive map. Nothing is placed at random; every wall, crate and
sightline has a reason you can state.

## 1. Where you work

| | |
|---|---|
| Your project (work here) | `C:\Unreal Projects\Shooter_SearchMap` |
| Main project (read only, others work there) | `C:\Unreal Projects\Shooter - Copy 5.7` |
| Your notes and pictures for the user | `C:\Unreal Projects\Shooter - Copy 5.7\docs\search_map\` |
| Your tools | `C:\Unreal Projects\Shooter_SearchMap\MapTools\` |
| Never open or edit | `C:\Unreal Projects\Shooter` (old copy) |

- New map: `/Game/Maps/OilTown` (change the name if you find a better one, and say so).
- New assets of your own (materials, merged meshes, decals): only in `/Game/BluePrints/Maps/OilTown/`.
- Do not change any existing asset or map. Marketplace folders (`MilitaryPolygon`, `LearningKit_Games`, `Quixel`,
  `MilitaryWeapSilver`, ...) are read only. Using their meshes in your map is the whole point; editing them is not allowed.
- No C++ and no Config changes. If the map needs one, write it down for the main session.
- No commits, no uploads, no downloads, no new marketplace assets.
- The user often has the editor open on the main project. Never close an Unreal process you did not start.
- The PC has 31 GB of memory and the user's editor takes about 8. Run one Unreal process of yours at a time.

## 2. The theme (keep it exactly)

Same world as the existing maps: a war-torn desert oil town at sunset. Sand ground, sun-bleached plaster houses, market
stalls with cloth covers, wrecked vehicles, pipelines, power lines, string lights, rock walls round the edge, warm orange
sun, purple-blue sky. Low-poly, flat-shaded, strong colour blocks.

Look first, build second: load `/Game/Maps/Teams` (read only) in your copy and take pictures. Top view of it:
`docs/wave_0.5.0/T_Minimap_Town.png`. Copy its sky, sun, fog, post process and ground treatment so both maps clearly
belong together.

**Building kit:** `/Game/MilitaryPolygon` (POLYGON Military). What matters most:
`SM_Bld_Village_*` (houses, walls, stairs, archways, archway bridges, cloth covers), `SM_Bld_Shop_01..13` with destroyed
versions, `SM_Bld_OilTower_01`, `SM_Bld_GasTower_*`, `SM_Bld_GasStation_01`, `SM_Prop_Pipeline_*`, `SM_Bld_Ruins_*`,
`SM_Bld_Hangar_*`, `SM_Bld_GuardTower_*`, `SM_Bld_WaterTank_01`, `SM_Prop_Barrier_*`, `SM_Prop_Crate_*`, tanks, APCs, trucks.
Measure every piece you use (bounds, doorway width and height, whether the collision lets a player in) before you plan with it.

**Reuse:** the town quarter of the Teams map (left third of the picture, roughly 70 x 130 m) is the right size and mood. You
may copy a cluster of it as a starting point, such as the market street. The layout itself must be new and made for this mode.

Use the oil theme for the objectives, for example A = the oil pump yard, B = the fuel station in the market. A mosque may
stand in the skyline as a landmark, but it must not be a bomb site, a spawn or a place people fight inside.

## 3. The mode the map is for

- Up to 6 v 6, one life per round, bots fill empty places. First to 4 rounds wins; sides switch after round 3.
- **Attackers: the soldiers** (green team), they carry one bomb. **Defenders: the locals** (grey team), it is their oil.
- 7 s frozen at the start, 120 s per round, bomb 45 s after planting. Planting takes 4 s, defusing 6 s.
- Everybody starts with a pistol and a rifle (AK or assault rifle), 2 frags and smokes.

**Careful:** the program in your copy still has the roles the other way round (grey attacks, green defends). The main session is
changing that now. Keep the two teams in ONE variable of your build script, test with the old roles, and deliver with
green = attackers, grey = defenders.

### What the game needs in the map

| Actor | Rule |
|---|---|
| `TeamPlayerStart` (C++ `ATeamPlayerStart`) | `team`: `ET_GreenTeam` / `ET_GreyTeam`. At least 6 per team, 150 cm or more apart, facing the way out |
| `BombSite` (C++ `ABombSite`) | Exactly two: `index` 0 = A, 1 = B; `radius` 420 cm. Flat, reachable ground. It paints its own letter |
| `NavMeshBoundsVolume` | Bots walk on it. The map is useless with a bad navmesh |
| `BotHintPoint` (C++ `ABotHintPoint`) | `hint_type` Cover / SniperSpot / Ambush / PatrolPoint / Overlook, arrow = where to look, `team`, `weight`, `b_crouch` |
| Weapon racks | Copy the way ShooterMap does it: gun rack mesh plus real weapon blueprints (`BP_AK`, `BP_AssualtRifle`, `BP_shotgun`, `BP_SMG`, `BP_SniperRifle`). At most one sniper, on a contested spot |
| `KillZ`, blocking volumes | Nobody leaves the map or falls through it |

Study how `Teams` places nav links, ladders, pickups and lights, and how
`Source/Shooter/Search/` and `Source/Shooter/AI/BotBrainTeam.cpp` (`EvaluateSearch`) use the map.

### Numbers to design with

- Walk 600 cm/s, sprint 750, so 10 m is about 1.5 s. Aimed and crouched movement is slower: read it in code and measure it.
- Measure capsule size, step height, jump height and how high a crouched and a standing player can see and shoot. Make a table
  of low cover, head cover and full cover from it and use only those heights.

## 4. What "balanced" means here (check these, do not guess)

1. **Three lanes** (A, middle, B) with at least two links between them. No lane is the only good one. Middle control helps
   both sites without being required.
2. **Timing from the spawns, sprinting along the navmesh:** defenders reach a site in 6-9 s, attackers in 13-18 s. At
   each choke the defenders arrive 1.5-3 s earlier. Turning from A to B takes defenders 8-11 s, attackers 12-18 s.
3. **Every site has** 2-3 entrances from the attackers' side, 2 retake routes for the defenders, at least two sensible places to plant,
   cover near the bomb for planting and defusing, and no corner that cannot be cleared by a frag or from a second angle.
4. **Sightlines:** mostly 15-35 m for rifles, one or two long ones up to about 55 m for the sniper, and close areas for shotgun
   and SMG. No line from one spawn to the other or into a site from a spawn. Every strong spot has two ways to be challenged.
5. **Verticality** in two or three places (a roof, a bridge over the middle lane, an upper floor), each with at least two ways up.
   At most three levels of height. Never a roof that sees both sites.
6. **Readability:** a player knows where they are from one look. Each lane and site has its own landmark and main colour. Doors,
   stairs and ladders that look usable are usable; the rest is clearly closed.
7. **Size:** about 80 x 100 m of playable space. A round should usually end in 50-90 s.
8. No pixel gaps, no climbing spots that were not planned, no getting stuck, no prop that a head fits behind but a bullet does not pass.

## 5. How to work

Build with **Python editor scripts** that create the whole map from a plan: one data file with the layout in metres and one
builder that clears and rebuilds only its own actors. Then every balance change is a number, not handwork. Use folders in the
outliner and clear names (`A_Cover_03`). Merge or instance repeated dressing.

Work in these steps and write each result into `docs/search_map/`:

1. **Look and measure.** Pictures of the Teams map, a table of useful kit pieces, the player numbers.
2. **Design on paper.** Two or three different layouts as top-down drawings (SVG or PNG) with lanes, sites, spawns, chokes, cover,
   heights and timings. Compare them against section 4, choose the best and say why in a few lines. `LAYOUT.md` + `layout.png`.
   Show the chosen drawing to the user, then go on without waiting. If they ask for changes, take them in.
3. **Greybox.** Simple boxes at true size, spawns, sites, navmesh, hints. Measure all timings and sightlines from section 4 with a
   script and put them in a table: target, measured, pass or fail.
4. **Play it with bots.** At least 40 rounds (20 at each setting below). Record who won, how, round length, which site, and where people
   died. Draw a death heat map over the top view. Change the layout until: attackers win 40-60 %, A and B are each chosen and won
   a fair share, no single spot has more than about 15 % of the deaths, and no bot gets stuck.
5. **Art pass.** Replace the boxes with kit pieces at the same sizes, then landmarks, then dressing in clusters that tell a story
   (a market that closed in a hurry, an oil spill with a burnt truck), then light. Keep fight areas calm and edges rich. Props never
   change the cover heights of the greybox.
6. **Test again.** Repeat the timings and 40 rounds after the art pass. Fly through every lane at eye height and look at the
   pictures critically: floating props, z-fighting, gaps, dark corners, missing collision, ugly repeats. Fix and look again.
7. **Speed.** Compare frame time with the Teams map from the same kind of view. It must not be slower.

Use your strength: look at your own pictures honestly, like an art director. If a view is dull or messy, redo it. The measure
is "a player stops and takes a screenshot", with fights that stay clean.

## 6. Tools that already work

Run these in Git Bash. Paths in them already point to your copy.

- `bash MapTools/ed.sh "C:/Unreal Projects/Shooter_SearchMap/MapTools/x.py" [-render]` runs an editor Python script without a window.
  Print with `unreal.log('[LK] ...')`. **Always use `-render` when you save a map or spawn weapons**: without it the engine crashes.
- `bash MapTools/pt1.sh script.txt '?bots=11' "<map string>" <seconds> "-PlaytestBots=11"` plays a real match without a window in front.
  Map string: `/Game/Maps/OilTown?game=/Game/BluePrints/GameModes/BP_SearchGameMode.BP_SearchGameMode_C`.
  Log: `Saved/Logs/Pt1.log` (lines `[PT]`, and one line per round event). Pictures: `Saved/Playtest/<name>.png`.
  `INTRO=" "` in front keeps the opening camera. `RX` / `RY` set the picture size.
  `bots=11` fills up round one idle player; `bots=12` makes both sides equal with the player idle.
- The script file has one step per line, `<second> <command>`: `shot name`, `top x y z width` (straight down, for overview pictures), `cam dx dy dz lx ly lz`,
  `tp x y z`, `look pitch yaw`, `press/release/tap KEY`, `where` (all soldiers), `bombme`, `tobomb dx dy`, `calm 1|0` (freeze bots), `navgrid step file`
  (walking distances; its scan area is fixed to the old town, so write your own with the navigation system if you need it), `quit`.
  All commands: `Source/Shooter/Dev/PlaytestSubsystem.cpp`.
- Faster rounds for testing: `con set SearchGameMode RoundSeconds 60`, and `-SearchWins= -SearchHalf= -SearchTime=` on the command line.
- `bash MapTools/sheet.sh out.png <columns> name1 name2 ...` makes a contact sheet of playtest pictures.
- `unreal.ShooterEditorUtils.sample_top_down(...)` gives heights from above (for a minimap picture).
- Plain Python (no numpy, no PIL): `"/c/Program Files/Epic Games/UE_5.7/Engine/Binaries/ThirdParty/Python3/Win64/python.exe"`.
- Use full paths in scripts. `/tmp` is not shared with Windows programs.

## 7. Done means

1. `/Game/Maps/OilTown` opens without errors, builds its navmesh and runs full matches with bots from the first round to the last.
2. The table from section 4 with targets, measured values and pass or fail, after the art pass.
3. Results of the last 40 rounds and the heat map.
4. A folder of pictures: top view, both sites, middle, both spawns, the two best views.
5. `docs/search_map/HANDOVER.md`: list of new files (map, `_BuiltData`, own assets) to copy into the main project, centre and size
   for the minimap with a top-down picture like `T_Minimap_Town.png`, the camera position for the opening, and what is not tested.
6. Say plainly what is not good yet. Never report something as working that you did not see working.

Do not copy files into the main project yourself. The main session does that, connects the mode to the new map and adds the minimap.
