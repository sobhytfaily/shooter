# Props that fall and break, bullet holes, the shooter's muzzle flash

| What | Where to change it |
|---|---|
| Which props react, strength, how long pieces stay, sounds (empty until picked) | `DA_SmashProps` in `/Game/BluePrints/Props`, or `prop_list.py` and then `cut_props.py` + `setup_props.py` |
| Size of holes, dust and chips, how many holes stay | `HoleSize`, `DustSize`, `DustStrength`, `ChipSize`, `SparkSize`, `FarSize`, `MaxHoles` in `Source/Shooter/Weapon/ShotMarks.h` |
| What counts as stone, metal, wood, glass or soft | the word lists in `ShotMarks.cpp` (the maps have no physical surfaces, the mesh name decides) |
| Muzzle flash in first person | `FlashSize`, `FlashSizeAiming` on the first-person rig; `FirstPersonFlash` and `FirstPersonFlashAiming` on each gun (SMG: 0.7 and 1.7) |

`bash docs/props/run.sh <script>` runs a script in a hidden editor. `make_holes.py` makes the hole materials, `make_flash.py` the rifle flash with less light (BRIGHT), `make_dust.py` the dust and chip materials (PALE).
Rule: only things nobody can hide behind may fall. Cover stays put.
The small portable work lights fall too, shot or walked into. The big road lights stay put.
Content is not in git: the assets these scripts make are in `Content/BluePrints/Props` and `Content/BluePrints/Weapon/Marks`.

## Throwable sizes

`throwable_size.py` sets how big the frag, flashbang and smoke are, and their pickups. Change the numbers at the top and run it again. The hand, the collision and the throw line follow the size.

## The sniper's bolt

`make_bolt.py` makes our own copy of the rifle (`SK_Sniper_Bolt`) whose bolt handle can move, and the shot animation that lifts, pulls, pushes and lowers it (`Fire_Sniper_Bolt_W`). In first person the right hand follows the handle by itself. The same times are used in `FirstPersonRigComponent.cpp`, so change both. The case comes out 0.66 s after the shot (`AWeapon::Fire`). The original rifle is untouched; the old `BP_SniperRifle` is in `Saved/Backups/Sniper_before_bolt`.

The sound is the weapon pack's own `SniperRifle_Reload_Cue`, started with the pull. `BoltSound` and `BoltVolume` on the rifle change it.
