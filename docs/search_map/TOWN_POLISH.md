# Town polish (ShooterMap and Teams) — the user called it finished on 2026-12-20: ready to import

Work copy: `C:\Unreal Projects\Shooter_SearchMap`. Nothing was copied into the main project. Backup of both maps as handed over:
`Shooter_SearchMap\Backups\Town_before_polish_2026-12-20\`.

## What changed (the same in both maps)

Everything added sits in the outliner folder `Polish/...`; nothing that was in the maps before was moved or deleted, except the two shacks.

| Part | Folder | Pieces | What |
|---|---|---|---|
| House interiors | `Polish/Inside/<building>` | 1,156 | Each room gets one purpose (living room, bedroom, kitchen, store room, militia room, bath, hall). Furniture stands against walls with its back to them, rugs and low tables in open middles, heaps in corners, posters and boards on walls, small debris on floors. Doorways, stairs, starts, racks, grenade cases, pickups and ladders are kept clear, with at least 1 m of walkway in front of furniture. |
| Hangars | `Polish/Hangar/Jet`, `.../Drone` | 212 (8 of them lights) | Jet hangar: bombs and missiles on pallets, ladders, work lights, cones, tool wall, briefing board, generator, crew corner, a pickup and a truck. Drone hangar: missiles, a helicopter, an armoured car, briefing wall, radio desk, crew corner. |
| Outdoor junk | `Polish/Junk` | 339 | 25 corner heaps, 67 groups against bare walls (barrels, crates, tires, sacks, rubbish, rocks, bushes), 3 rock groups on open ground, litter around them. Never on roads or the runway; 2.5 m stays free in front of each group. |
| Shacks | (existing actors) | 2 | The two `SM_Bld_Shack_02` at the east edge (about x -4506, y -6283 and -6608) are scaled 1.4 (265×274×285 → 371×383×399 cm) and moved 55 and 163 cm towards -y so they do not touch. No start or pickup is near them. |

Scale finding: the character is about 158 cm tall, kit doors are 222 cm, ceilings 3.3–4.2 m. So the shops are not small against the character; only the two shacks were truly tiny. No other building was scaled.

## Rules kept

- Collision: the visible mesh is the collider, no boxes. The four parked vehicles use our own copies with per-triangle collision in `/Game/BluePrints/Maps/Town/Kit/` (marketplace meshes untouched). Small flat things (debris, papers, rugs, mattresses, bushes, cones) have no collision, like grass.
- Every added piece has a real material: `MapTools/town_audit.py` reports 0 pieces with a blank or placeholder material in both maps.
- All added pieces are Movable (the town's light is baked; a movable piece is lit correctly without baking again). Indoor and small pieces cast no dynamic shadow; small pieces stop drawing at 35 m / 70 m / 140 m by size. The 8 hangar lights are movable, cast no shadow, radius 10 m.
- Navigation was rebuilt and saved with both maps after the last change.
- No C++ and no Config change. `CaptureTheFlag.umap` not touched (so it still shows the old town).

## Files that differ from the main project (size in bytes, SHA-256)

| File (under Content/) | Size | SHA-256 |
|---|---|---|
| Maps/ShooterMap.umap | 36678497 | 6088c8659e1425b387cdb0ba87472cb816eadeb4dd5c2363bf9e2ae01ffaaac0 |
| Maps/Teams.umap | 36748499 | e4e643965b283fe47c0e0fc9f2e35b5f08ab71edbcd624db69c6e2b8d4bb7053 |
| BluePrints/Maps/Town/Kit/SM_Veh_APC_02.uasset (new) | 173283 | 579d30c2e12a4c1c2464843ead810b7032127cf82109b0418c1b0710cca5b939 |
| BluePrints/Maps/Town/Kit/SM_Veh_Helicopter_Attack_02.uasset (new) | 129507 | c2898b172299c7077d0f671a74c0e9aa8dc32233dad4c378de62b4a6bd378dd0 |
| BluePrints/Maps/Town/Kit/SM_Veh_Pickup_Technical_01.uasset (new) | 286299 | 22fde11fea3c615b482d78cb2f7f9b182288672b0e29808ae2c55a84b47a328f |
| BluePrints/Maps/Town/Kit/SM_Veh_Truck_01.uasset (new) | 192279 | f6ab14ba536ef413cb7a75cc1a55720cad091ddcb09666d3516024e3378c451a |

Checked again after the user said "finished": both maps still have these checksums, and these six files are the whole import.

Other files also differ between the two folders, but not through this work, so do not import them: six weapon Blueprints under `BluePrints/Weapon/`, sounds under `Sound/Interface/` and five files under `Source/Shooter/`. The main project changed there after the sync of 2026-12-20; the work copy has the older versions. The maps were saved with that older code; the six grenade cases were present in both maps at every save.

## Tested

- Pictures at lowest graphics of every interior, both hangars, sample junk spots (`pictures/town_polish/`).
- Frame time on Teams (11 bots, whole map from above, 1280×720, normal graphics, 900 frames): very noisy on the day, the same map gave 10.9 and 17.1 ms back to back. Best runs: 10.9 ms before, 11.4 ms after.
- One 100 s match with 11 bots and no rendering on each map: no crash, no ensure, no script error.

## Not tested

- Whether bots get stuck on the new furniture (the match was only checked for errors, not for stuck bots or balance).
- Frame time inside the hangars and inside houses at normal graphics; only the camera from above was timed.
- Pictures at normal graphics (all pictures are lowest settings).
- The opening / respawn camera in a real match; from straight above the added pieces are small or under roofs.
- A real two-player game.

## Minimap

No building was added or moved except the two shacks (each about 1 m bigger, at the east edge). The playable area did not grow. The 3 rock groups and junk are small. A new minimap picture is optional.

## How to repeat

In `Shooter_SearchMap\MapTools`:

- `TD_MAP=ShooterMap bash ed.sh "<full path>/town_all.py"` works the layout out (scale, inside, hangar, junk) and writes it to `out/placed_*.json`.
- `TD_MAP=Teams TD_STEPS=scale,replay bash ed.sh "<full path>/town_all.py"` puts the identical layout into Teams.
- `bash ed.sh "<full path>/town_audit.py"` checks materials and counts in both maps.

Each step first removes its own `Polish/...` folder, so it can be run again. The scripts refuse to run when the six grenade cases are missing (old code).

## Added later on 2026-12-20: player starts moved (asked by the main session)

- `docs/maps/spawn_places.py` was run on both maps in the work copy (`MapTools/town_spawns.py`): 15 starts in ShooterMap, 9 green and 7 grey in Teams. It did not stop at any place; the ground was within 60 cm everywhere.
- 24 polish pieces that lay within 3 m of any of the 31 start places were removed, the same 24 in both maps (bushes, one rock, one crate, litter). Each map now has 1,683 polish pieces. Nothing is overhead at any start. The only solid things within 1.5 m of some starts are the town's own flat ground stones (`SM_Generic_Small_Rocks_01`, 10 cm high), which were there before.
- Navigation rebuilt and both maps saved after it. The two map checksums in the table above are the ones after this step.
- Hangar roof: in one editor run my traces from above also went through the roof (lines on the Visibility channel, simple and complex). In a second run on the same saved map every trace stopped at the roof: line down, line up, a 12 cm ball and a player capsule on the Visibility channel. The hangar mesh is set to block Visibility with per-triangle collision. So this looks like the editor not having all collision registered right after a level loads (seen several times today), not a hole in the roof. Not confirmed in a match with a bullet or grenade; in an earlier playtest a character stood on the roof.
- Not tested after the move: a match on either map.
