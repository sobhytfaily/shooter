# System: Weapons & projectiles

**Owns:** weapon actors, ammo-in-magazine, firing implementations (hitscan / projectile / shotgun), projectiles,
grenades, rockets, smoke, shell casings, damage fall-off.
**Driven by:** `UCombatComponent` (combat.md) which decides *when* to fire; weapons decide *how*.

## Class tree

```
AActor
├─ AWeapon                         Source/Shooter/Weapon.h/.cpp            (BP_Weapon)
│  ├─ AHitScanWeapon               Weapon/HitScanWeapon.*                  (BP_AssualtRifle, BP_Pistol, BP_SMG, BP_SniperRifle — verify in BP)
│  │  └─ Ashotgun                  Weapon/shotgun.*                        (BP_shotgun)
│  ├─ AProjectileWeapon            Weapon/ProjectileWeapon.*               (BP_RocketLuncher, BP_GranadeLuncher)
│  └─ AFlag                        Flag.*                                  (BP_Flag, BP_GreenFlag, BP_GreyFlag)
├─ AProjectile                     Weapon/Projectile.*                     (BP_Projectile)
│  ├─ AProjectileBullet            Weapon/ProjectileBullet.*               (BP_ProjectileBullet, BP_ServerSideRewindProjectileBullet)
│  ├─ AProjectileRocket            Weapon/ProjectileRocket.* + URocketMovementComponent (BP_Rocket)
│  └─ AProjectileGranade           Weapon/ProjectileGranade.*              (BP_ProjectileGranade, BP_ThrowGernade)
│     └─ AProjectileSmokeGranade   Weapon/ProjectileSmokeGranade.*         (BP_SmokeGrenade)
└─ ABulletShell                    Weapon/BulletShell.*                    only its class is still read: a gun with one throws cases
```
Which C++ class each weapon BP derives from is set in the editor — confirm in the BP before relying on the mapping above.

## AWeapon (Weapon.cpp)

Components: `WeaponMesh` (root, skeletal), `AreaSphere` (pickup overlap, enabled in `BeginPlay`), `PickupWidget`.

Iron sights: the tops of the rear sight and of the front post stand level at the exact middle of the picture. `FirstPersonSight` is that point in drawn cm (mesh value x 0.95 x the blueprint's scale). The M1911 has its own mesh with a higher front post and a glowing dot (`docs/weapons/make_m1911.py`), the G17 and the M4 shotgun come from `make_glock.py` and `make_m4.py`.

What can be put on a gun (sights, silencers, grips, lasers, lights) is in [attachments.md](attachments.md): `AWeapon::Attach` / `Detach` in `Weapon/WeaponAttachments.cpp`, the table of what fits where in `docs/weapons/attachments.js`.

**State machine** — `SetWeaponState` (:321) → `OnWeaponStateSet` (:337), replicated via `OnRep_WeaponState`:

| State | Handler | Effect |
|---|---|---|
| `EWS_Equipped` | `OnWeaponEquipped` (:444) | no physics/collision, hide outline, clear `DestroyWeaponTimer`, `AddUniqueDynamic` to `HighPingDelegate` if SSR |
| `EWS_EquippedSecondary` | `OnEquippedSecondary` (:402) | same, attached to back (also clears `DestroyWeaponTimer`, binds ping delegate) |
| `EWS_Dropped` | `OnWeaponDropped` (:509) | physics on, outline on, unbind ping delegate, start `DestroyWeaponTimer` (`DestroyWeapon` destroys on authority only if still `EWS_Dropped`; `AFlag` overrides and never despawns) |

SMG is special-cased (strap physics: `QueryAndPhysics` + gravity, ignores all channels).

**Ammo (client prediction with sequence numbers):**
- `Ammo` replicates `COND_OwnerOnly`; `MagCapacity` is BP-set.
- `SpendRound` (:108): decrement locally; server sends `ClientUpdateAmmo(Ammo)`; client increments `Sequence`.
- `ClientUpdateAmmo`, `ClientAddAmmo` and `OnRep_Ammo` all go through `SetAmmoFromServer(count)`: the server's count less the shots it has not answered
  yet (`Sequence`; forgotten 1.5 s after the last shot, so a lost answer cannot keep a round missing).
- `AddAmmo` server-side sends the whole count with `ClientAddAmmo` (which also triggers `JumpToShotgunEnd` for a full shotgun). The owner has put
  its magazine in already: `PredictAmmo` at the end of the reload.
- HUD push: `SetHudAmmo` → `AShooterPlayerController::SetHudWeaponAmmo`, **only when the weapon is `EWS_Equipped`**;
  `OnRep_Ammo` and `OnEquippedSecondary` go through it, so the back-pack weapon never overwrites the HUD (T-0014).

**Pickup prompt:** `OnSphereEndOverlap` clears the character's overlapping weapon only if no other weapon sphere still
overlaps it; otherwise it hands the prompt to that weapon (T-0014). Touching your own team's dropped flag calls
`AFlag::ReturnToBaseIfDropped` (server).

**Firing base:** `Fire` (:562) plays `FireAnimation`, throws the empty case (`ASpentShells`), calls `SpendRound`.
Subclasses call `Super::Fire` then do their own trace/spawn.

**Scatter:** `TraceEndWithScatter` (:236) – random point in a sphere `*DistanceToSphere` in front of the muzzle,
separate hip-fire (`bHipFireScatter`, 80/80) and aim (`bAimingScatter`, 40/40) settings.

**Damage fall-off:** `CalculateDamageWithFalloff(Distance, Base)` (:270): full damage ≤ `MinDamageDistance` (500),
linear to `Base*MinDamageMultiplier` (0.5) at `MaxDamageDistance` (5000). Only if `bUseDamageFalloff`.

**Server-side rewind flag:** `bUseServerSideRewind` (replicated owner-only). `bWantsServerSideRewind` captures the BP
value in `BeginPlay`; weapons that want SSR bind `HighPingDelegate` (`AddUniqueDynamic`) on every equip and always
unbind on drop. `OnPingTooHigh` sets `bUseServerSideRewind = bWantsServerSideRewind && !bPingTooHigh`, so high ping can
turn SSR off and back on, but never on for a weapon configured without it.

**Never asleep in the air:** a stutter of about 0.12 s made `WatchFall` believe the gun had landed. It now counts only the time physics really moved, and a gun may only sleep while it touches something (`TouchesSomething`). Tests: `gun.Throws stutter`, `gun.Stall 0.12`, `gun.Hanging`.

**Despawn & respawn (T-0004):** a dropped weapon is destroyed after `DestroyWeaponTime` (50 s) unless picked up again
(timer cleared on equip; flags never despawn). Map-placed weapons (`EWS_intial` at `BeginPlay`) remember their
`SpawnTransform`; the first pickup calls `ScheduleRespawn()`, which sets a **world** timer (`RespawnDelay`, 60 s;
`bRespawnAfterPickup` toggle) that spawns a fresh actor of the same class at that spot. Once per actor; starting weapons
(`bDestroyWeapon`) and flags are skipped. The copy uses class defaults, so per-instance level overrides (e.g. ammo) are
not carried over. An in-place level reset without travel would not cancel a pending respawn.

**Size:** `WorldSize` (set in `BeginPlay` on the server, replicated once) is the size of a gun that nobody carries: what the map says, or the blueprint.
`TakeWorldSize` puts it back whenever a gun is let go; hands and backs use `CarriedSize`. The respawn spawns with `OverrideRootScale`: without it
the engine multiplies the scale by the blueprint's own once more each time, and the AR, AK, LMG and Glock shrank with every pickup.

Key tunables (EditAnywhere): `FireDelay`, `bAutomatic`, `Damage`, `HeadShotDamage`, `ZoomedFov`, `ZoomInterpSpeed`,
`MagCapacity`, `WeaponType`, `FireType`, `Team` (flags), crosshair textures, `EquipeSound`, `DestroyWeaponTime`,
`bRespawnAfterPickup`, `RespawnDelay`.

## AHitScanWeapon::Fire (HitScanWeapon.cpp:14)
Line trace from `MuzzleFlash` socket toward `HitTarget * 1.25` (`WeaponTraceHit`, :111, ignores owner).
- Locally controlled shooter → hit-marker / headshot-marker (BlueprintImplementableEvents on character).
- **Server** applies damage if `!bUseServerSideRewind || shooter is the listen-server host`.
- **Client with SSR** sends `LagCompensation->ServerScoreRequest(HitChar, Start, HitTarget, ServerTime - SingleTripTime)`.
- Cosmetics: `ImpactParticle`, `HitSound`, `MuzzleFlash`, `FireSound`, `BeamParticle` (beam to impact).

## Ashotgun (shotgun.cpp)
`ShotgunTraceEndWithScatter` (:15) generates `numberOfPellets` (10) scattered endpoints (client), sent as an array.
`FireShotgun` (:40) traces each pellet, accumulates body/head hits per character in maps, applies one
`ApplyDamage` per character on the server, or sends `ShotgunServerScoreRequest` when SSR. Shotgun reload is
one-shell-at-a-time (see combat.md).

## AProjectileWeapon::Fire (ProjectileWeapon.cpp:9)
Spawns from `MuzzleFlash` toward the target. Spawn matrix:

| SSR? | Machine | Bullets (AR, AK, LMG) | Rockets, launched grenades |
|---|---|---|---|
| no | server | `ProjectileClass`, deals damage | the same, replicated |
| no | client | a copy only to be seen (`bOnlyShow`) | nothing, the server's appears |
| yes | server, local host | `ProjectileClass`, deals damage | - |
| yes | server, remote shooter | `ServerSideRewindProjectileClass`, no damage, grants one claim | - |
| yes | client, local shooter | `ServerSideRewindProjectileClass`, claims its hit | - |
| yes | somebody else's shot | a copy only to be seen (`bOnlyShow`) | - |

**Bullets** fly at `AProjectileBullet::InitialSpeed`, 90000 cm/s for everybody: the shooter's own, the server's, the copies and the rewind check. `BeginPlay`
writes it into the movement component, so the blueprint's number there does not count (`docs/weapons/set_bullets.py` keeps both alike). A bullet is gone within a
frame or two, so none is replicated. "Failed to spawn projectile" is logged only on authority.
The light that is seen is not on the bullet, which nobody could see: `AProjectileWeapon::Fire` draws it with `AShotMarks::Streak` on every machine, out of
the barrel that is drawn, up to what the bullet is about to hit. Speed, length, width and strength are properties of `AShotMarks`; the material comes from
`docs/weapons/make_streak.py`.

## Projectiles (Projectile.cpp)
- `AProjectile`: `CollisionBox` root (blocks Visibility/WorldStatic/Pawn/SkeletalMesh), optional `Tracer`,
  Niagara trail (`SpawnTrailSystem`), `OnHit` bound on the server (rocket also binds it on clients, cosmetic only), instigator collision ignored for 0.5 s.
- `ExplodeDamage` (:89): radial damage with fall-off (`damage`, min 10, `DamageInnerRadius` 200, `DamageOuterRadius` 500),
  **can damage the instigator**. Damage is credited through `GetFiringController()`: the instigator's live
  controller, else `CachedInstigatorController` (weak, cached in `BeginPlay` on the server), so a grenade/rocket/bullet
  still credits the shooter after they died (T-0015, BUG-067). `AProjectileBullet::OnHit` falls back to that controller
  (non-SSR, server) even when the weapon→character owner chain is gone.
- `Destroyed` (:142): impact particles + sound (skipped on dedicated server).
- `AProjectileBullet::OnHit` (ProjectileBullet.cpp:40): the damage path uses the generic `AController` (bots deal damage, T-0018); the SSR claim needs an `AShooterPlayerController`. Server damage (fall-off via `SourceWeapon`, set with `TraceStart`/`InitialVelocity` in every `AProjectileWeapon::Fire` spawn branch) when not SSR; locally-controlled SSR shooter sends
  `ProjectileServerScoreRequest`. Never replicated.
- Blood and its sound: `AShotMarks::Blood`; nothing on a soldier under spawn protection.
- `AProjectileRocket`: `URocketMovementComponent` keeps flying through blocking hits (`AdvanceNextSubstep`);
  `OnHit` (server and clients, guarded by `bExploded`) explodes (server-only damage), plays FX/sound, hides mesh, stops loop sound, server destroys after `DestroyTime`; `Destroyed` only calls `AActor::Destroyed` (no duplicate FX).
- `AProjectileGranade`: bouncy, replicated movement; explodes in `Destroyed` after `DestroyTime`; bounce sound with
  velocity/cooldown gate.
- `AProjectileSmokeGranade`: no damage; `Destroyed` lays an `ASmokeCloud` on the floor below (server) and plays the pop;
  skips `AProjectile::Destroyed` on purpose. The flash grenade derives from it.
- `ASmokeCloud` (Weapon/SmokeCloud.*): 1800 cells of 40 cm spread through WorldStatic collision from the replicated `Origin` and `Popped`, so
  every machine gets the same cloud (compare two with the test command `smoke round x y z`): about 3.9 m to each side and roughly 3.4 m high in the open, steep sides so a standing man is covered at the rim, other
  bulges at every place. Builds in 1.1 s, stands 12 s, thins in 3.5 s (see-through after about 1.5 s of that, `Left`).
  - One field (`Field`, metres inside the gas) feeds the picture and `ClearView`/`Hides`, which bots, aim assist, crosshair, marks, pings and the
    laser dot ask. Thickness by distance from the eye: haze up to 70 cm, a wall from 225 cm (`SmokePerCm`). Change it there, the material gets it.
  - Look: `docs/weapons/make_smoke.py` makes `M_SmokeWall` (walks along the line of sight through the cells), `T_SmokePuffs` (the lumps) and
    `M_SmokeCore`. Constants for the look are in its `LOOK`. Without the assets the look before 2026-12-22 (`M_SmokeCloud`) is used.
  - It is drawn after depth of field and sorted as if it were where its nearest edge is (`SortFrom`): over outlines, light rays, blood, flashes and
    everything else translucent in or behind it, under what is in front (one's own flash and shells). Beams that reach in from outside end at the
    core: solid blocks a metre inside, never seen, that write depth. A new effect with a sort priority above 0 shines through.
  - Third person: the haze also reaches from the camera to one's own body (`Own` in `Show`), or nobody would see himself in there.
- `ASpentShells` (Weapon/SpentShells.*): one actor for a world moves all empty cases itself, no physics. The table `Ways` says how each gun throws them; the socket `AmmoEject` gives only the place. They bounce by surface, ring once (`Shell_*` sets), roll, lie 14 s; at most 72, none beyond 26 m. Models: docs/weapons/make_shells.py.
- Gun models: the first ten use `Renovated/Smooth` (docs/weapons/use_smooth_guns.py; SMOOTH_BACK=1 goes back to the boxier ones). Their materials carry their own colour sheet, so camos need no line in DA_GunPaint.

## Open issues
See `docs/KNOWN_ISSUES.md`. All fixes from T-0003/T-0004/T-0014/T-0015 are unverified in the editor.

## Desert Eagle and Dragunov (2026-12-28)
Both are built by `docs/weapons/make_new_guns.py` (values, firing clips, blueprint out of `BP_Pistol` / `BP_AK`); it can run again at any time, afterwards `make_attachments.py` and `attachment_stats.py`.
- **Desert Eagle** (`BP_DesertEagle`, key `deagle`): still `EWT_Pistol`, told apart by `IsHandCannon()`. Its kick is `FirstPersonRigComponent` (hand cannon part), its smoke `AShotMarks::GunBlast`, made after slow motion films of the real gun: a ball of fire for a blink, then clear air with hardly a haze, and one thin veil that streams out of the barrel (`DrawVeil`: a ribbon through all the points that left it, drawn with a `UProceduralMeshComponent`; it follows the barrel and never tears). No separate puffs: they looked like cotton balls. Materials `M_GunSmoke` and `M_SmokeVeil` come from `docs/weapons/make_gun_smoke.py`; their brightness is taken from six fixed places of the screen, never from behind the smoke. Half as dense while the shooter aims. The bullet trail of this gun starts 12 m out in the own view.
- **Dragunov** (`BP_Dragunov`, key `marksman`): its own type `EWT_Marksman`, a shot for each click, 4x scope from the start (`bThroughScope`, reticle `LongPSO`), nothing through bodies. Body 45, head 75 at any distance: three body shots or two headshots, one of each also kills (the user, 2026-12-30). No magnifier, and no silencer whose line is about range. No ammo case on the maps is made for it: `RoundsFit` (WeaponTypes.h) lets rifle and sniper rounds go to it, for players and bots; of rifle rounds it gets a third (`RoundsOutOf`), so a case is four magazines for it as for an AK.
- Sounds: `SourceAudio/Pro/two_guns.py` makes them, `docs/sound/make_two_guns.py` brings them in.
- Left hand on the front grips of the Dragunov: `docs/weapons/borrow_grips.py` (from the AK), not `make_holds.py`.
- Pictures: `make_gun_pictures.py`, `make_weapon_icons.py`, `draw_mag_picture.py`.
- The guns are loaded by name; what brings them into the packaged game is the shooting range, where they lie on the counter.

## How to add a weapon
0. The list below is the core. The Desert Eagle also needed: `LevelGuns` (key, label, icon), `GunSetups`, `GunClasses`, `PlayerGuns`, `SearchShop`/`SearchMoney`/`BuyMenu`, bots (Aiming, Items, Tactics), `AimAssist`, `MatchHudWidget`, `SpentShells`, `DeathFallComponent`, holds and inspects, `WeaponsPage` (families, own camo), `docs/levels/make_unlocks.py`, the server's `GUNS`/`WORDS` and `quests.py`, `docs/maps/make_range.py`.
1. Add `EWT_*` to `EWeaponType` (WeaponTypes.h) — append before `EWT_MAX` to keep BP enum values stable.
2. Add starting ammo in `UCombatComponent::IntializeCarriedAmmo` (+ a `Starting*Ammo` UPROPERTY).
3. Add a reload montage section name in `AShooterCharacter::PlayReloadMontage` and the section in the montage.
4. Create a BP from `AHitScanWeapon` / `Ashotgun` / `AProjectileWeapon`, set `FireType`, `WeaponType`, sockets
   (`MuzzleFlash`, `AmmoEject`, `LeftHandSocket`), crosshairs, sounds.
5. Optional pickup: BP from `AAmmoPickUp` with the new `weaponType`; add to a `BP_PickUpSpawnPoint`.

## MAC-10 numbers (0.25.0)
Body 20, head 35, one shot every 0.067 s, falling to 55 % between 12 m and 35 m. Up close: five hits to the body or three to the head. They stand in `BP_SMG`.

## Fingers in an inspect
While a gun is being inspected, middle, ring and little finger of the trigger hand close on the grip and the thumb is pressed on (`FInspectHands::Close` in `ShooterComponent/InspectMoves.cpp`, `close` and `shape look_grip…` lines in `InspectMoves.inl`, fitted to each gun: `docs/weapons/grip_fit/README.md`); the plain hold is untouched. Check: `hand.Fingers <name>` starts and `hand.Fingers` ends a measurement, the gaps are written to the log as `[Fingers]` (not in the Shipping build).
