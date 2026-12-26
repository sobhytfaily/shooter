# Props that fall and break, bullet holes, the shooter's muzzle flash

| What | Where to change it |
|---|---|
| Which props react, strength, how long pieces stay, sounds (empty until picked) | `DA_SmashProps` in `/Game/BluePrints/Props`, or `prop_list.py` and then `cut_props.py` + `setup_props.py` |
| Size of holes, dust and chips, how many holes stay | `HoleSize`, `DustSize`, `DustStrength`, `ChipSize`, `SparkSize`, `FarSize`, `MaxHoles` in `Source/Shooter/Weapon/ShotMarks.h` |
| What counts as stone, metal, wood, glass or soft | the word lists in `ShotMarks.cpp` (the maps have no physical surfaces, the mesh name decides) |
| Muzzle flash in first person | `FlashSize`, `FlashSizeAiming` on the first-person rig; `FirstPersonFlash` and `FirstPersonFlashAiming` on each gun (SMG: 0.7 and 1.7) |

`bash docs/props/run.sh <script>` runs a script in a hidden editor. `make_holes.py` makes the hole materials, `make_flash.py` the rifle flash with less light (BRIGHT), `make_dust.py` the dust and chip materials (PALE; every point of a puff takes its brightness from the same four places round the puff's middle: per point it showed four pale copies of the gun in front of it).
Rule: only things nobody can hide behind may fall. Cover stays put.
The small portable work lights fall too, shot or walked into. The big road lights stay put.
Content is not in git: the assets these scripts make are in `Content/BluePrints/Props` and `Content/BluePrints/Weapon/Marks`.

## Throwable sizes

`throwable_size.py` sets how big the frag, flashbang and smoke are, and their pickups. Change the numbers at the top and run it again. The hand, the collision and the throw line follow the size.

## The sniper's bolt

The sniper rifle is the L96A1 since 2026-12-23. `docs/weapons/make_sniper.py` makes all of it: mesh `SK_L96A1` with a bolt of our own on the bone `Ammo`, the rail, the scope as a part of its own, the shot animation `Fire_L96A1_W` that lifts, pulls, pushes and lowers the bolt, the hold and the HUD picture. In first person the right hand follows the knob by itself (`FirstPersonRigComponent`); its place at rest is in `AWeapon::GetBoltKnob` too, change both. The times are also in `FirstPersonRigComponent.cpp` and, for the soldier everybody else sees, in `ShooterAnimInstance.cpp` (`UpdateBolt`, `WorkBolt`). The case comes out 0.66 s after the shot (`AWeapon::Fire`).

The sound is the weapon pack's own `SniperRifle_Reload_Cue`, started with the pull. `BoltSound` and `BoltVolume` on the rifle change it. `make_bolt.py` made the rifle before this one (`SK_Sniper_Bolt`) and is only kept for that.
