# System: Pickups, animation, buffs & small classes

## Pickups — `Source/Shooter/PickUps/`

| Class | File | Notes |
|---|---|---|
| `APickUp` | `PickUp.h/.cpp` | replicated actor; `OverlapSphere` (r=150, Pawn overlap) bound **0.25 s after spawn, server only** (`BindOverlapTimerFinished`); `PickUpMesh` purple outline; plays `PickUpSound` in `Destroyed`; after binding, `GetOverlappingActors` is checked once so a player already standing there picks it up; `bConsumed` guards double overlap (T-0015) |
| `AAmmoPickUp` | `AmmoPickUp.h/.cpp` | on overlap → `Combat->PickUpAmmo(weaponType, AmmoAmount)` → `bConsumed=true` + `Destroy()` (TODO: only consume when ammo actually added; needs `PickUpAmmo` to return bool) |
| `APickUpSpawnPoint` | `PickUpSpawnPoint.h/.cpp` | spawns a random class from `PickUpClasses` after `FRandRange(SpawnPickUpTimeMin, Max)`; restarts timer on the spawned pickup's `OnDestroyed` and also when the spawn fails/no classes |

BPs: `Content/BluePrints/PickUps/BP_*Ammo`, `BP_PickUp*` (weapon pickups placed in maps), `BP_PickUpSpawnPoint`,
`BP_PickUpSpawnShotgun`. **Weapon pickups are just dropped `AWeapon` actors**, not `APickUp`.

To add a pickup type (health, shield, speed): subclass `APickUp`, override `OnSphereOverlap`, act on the server.
`UBuffComponent` is the intended home for timed effects but is currently an **empty ticking component**.

## Animation — `Source/Shooter/ShooterAnimInstance.h/.cpp`
`UShooterAnimInstance::NativeUpdateAnimation` (:17) copies from the character every frame into BlueprintReadOnly
fields used by `BP_AnimBp`: `speed`, `IsInAir`, `isAccerlating`, `bWeaponEquipped`, `bIsCrouched`, `bAiming`,
`YawOffset`, `Lean`, `AO_Yaw`, `AO_Pitch`, `TurningInPlace`, `bRotateRootBone`, `bElimed`, `bHoldingTheFlag`,
`bIsSprinting`, `SprintAnimPlayRate`, plus IK data:
- `LeftHandTransform` — weapon `LeftHandSocket` converted into `hand_r` bone space (FABRIK target).
- `RightHandRotation` — rotates the right hand so the muzzle points at what the character aims at. The own player: `HitTarget`.
  Everybody else, bots included (Lyra grip only): `GetSeenTarget`, along `AShooterCharacter::GetSeenAimLine` (from the eye, or from the
  shoulder camera when `bShoulderView`) to the first thing in the way. Other people's lasers (`Weapon/LaserBeam`) follow the same line.
  Pointed at a first-person viewer the beam is drawn to the eyes and stops short of them: a glint and a short beam, no line over the ground.
  The own beam is drawn after a smoke cloud (sort priority 1) and cut where the smoke hides it; beams of others stay at 0 or they shine out of it.
- `bUseFabrick` / `bUseAimOffsets` / `bTransformRightHand` — gated on `CombatState == Unoccupied`
  (local player also respects `bLocallyReloading` and `bFinishedSwaping`).
`AnimNotify_PlaySound` plays 2D for the local player, 3D for others.
Montages (on `BP_ShooterCharacter`): Fire, Reload, HitReact, Elim, ThrowGrenade, Swap — sections listed in GLOSSARY.
Combat anim-notify callbacks are listed in combat.md.

## Small classes
- `UOverheadWidget` (`OverheadWidget.*`): shows the player name; removes itself when its level unloads.
  `ShowPlayerNetRole` is a debug stub that prints "fd".
- `IInteractWithCrosshairInterface` (`Interfaces/`): empty marker interface (crosshair turns red).
- `URocketMovementComponent` (`Weapon/RocketMovementComponent.*`): see weapons.md.
- `ATeamPlayerStart` (`PlayerStart/`): see game-flow.md.
- `Shooter.h/.cpp`: module + collision channel macros.

## Open issues
PERF-007 (empty ticks on `APickUp`, `APickUpSpawnPoint`, `UBuffComponent`), DEBT items in KNOWN_ISSUES.md.

## Loading screens (`HUD/LoadingScreens`)
`ULoadingScreens` (game instance subsystem) draws one Slate screen in two stages: the movie player while `LoadMap` blocks the game thread, then the same screen over the viewport until a player is there and shaders and textures are in (at most 7 s in a match, 3 s in the menu). Seamless travel starts with the second stage. Off in the editor and in `-Playtest` runs unless `-PlaytestLoading` is given. Whatever it draws must exist before loading starts: no new UObjects in `OnPaint`.

## Poses made in code (`ShooterAnimInstance`)
After the graph: stride, pistol hold, lean, bomb work (`WorkOnBomb`), ladder (`Climb`), toes. They need no clips, only the ladder's base clip `climbingLadder`.
- `BringGunIn`: the left hand stays on the gun when the body is turned far from the feet. The feet stay planted up to 90 degrees, and then the left arm is too short for a hold far out (the machine gun's hand sat 8 cm behind its grip). Both hands and the gun come in by exactly what is missing. Off while reloading, sprinting, with pistols and in the own first person.
- `CloseFingers` also lays the thumb: `LeftThumb` on a weapon, `Hold.OuterThumb` on a grip, a direction in the gun's axes. Zero leaves it as the clips have it; round an upright grip it then came out at the top of the gun.

## A gun coming back on the map
`AWeapon::ScheduleRespawn` waits with a timer and holds the gun's class with `TStrongObjectPtr`. A plain class pointer in the timer is not kept alive: the class could be cleaned up in the meantime and the host crashed (fixed in 0.25.0).
