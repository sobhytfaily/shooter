# System: Combat component

**File:** `Source/Shooter/ShooterComponent/CombatComponent.h/.cpp` — `UCombatComponent` (replicated, ticks).
**Owner:** `AShooterCharacter` (created in its constructor, `Character` back-pointer set in `PostInitializeComponents`;
`AShooterCharacter` is a `friend` and reads the private fields directly).
**Owns:** equipped/secondary weapon, aiming, firing cadence, reload, carried ammo, grenades, swap, flag-holding flag,
crosshair data for the HUD, camera FOV zoom.

## Replicated state

| Property | Condition | OnRep |
|---|---|---|
| `EquippedWeapon` | all | `OnRep_EuippedWeapon` (:206) attach to right hand, state Equipped |
| `SecondaryWeapon` | all | `OnRep_SecondaryWeapon` (:230) attach to back |
| `bAiming` | all | `OnRep_Aiming` (:593) local player keeps its own button state |
| `CarriedAmmo` | owner only | `OnRep_CarriedAmmo` (:1064) HUD + shotgun-end |
| `CombatState` (`ECombatState`) | all | `OnRep_CombatState` plays montages on remote machines; **the owner ignores it** (see below) |
| `Gerandes`, `SmokeGerandes` | all | HUD |
| `bHoldingTheFlag` | all | crouch locally |

`CarriedAmmoMap` (`TMap<EWeaponType,int32>`) is **server only**; `CarriedAmmo` is the replicated view of the current weapon's entry.

## Per-frame (local human player only) — `TickComponent` (:73)
Tick is enabled only when `IsHumanControlled()` (locally controlled **and** a player controller). Bots are locally
controlled on the server but don't tick this: `UpdateBotHitTarget()` sets `HitTarget` from the controller's
`IBotAimInterface::GetBotAimPoint()` at `Fire()` and `LaunchGrenadeNow()` instead of deprojecting the viewport (T-0018).
`TraceUnderCrosshairs` → `HitTarget`; `SetHudCrosshairs` (spread = velocity + in-air − aim + shooting factors);
`InterpFov` (camera zoom; TPS any weapon, FPS sniper only); `UpdateGrenadeTrajectory` (debug-line arc while
holding grenade). Auto-reload (`ReloadEmptyWeapon`, owner only) is event-driven, not per-tick: `FireTimerFinished`, `EquipPrimaryWeapon`, `OnRep_EuippedWeapon`, `FinishSwapWeapons`, `FinishSwap`, `ThrowGernadeFinish`, `OnRep_CarriedAmmo`, `PickUpAmmo`, and `Fire()` when the weapon is empty (fallback). `ReloadEmptyWeapon` itself returns unless locally controlled.

**Empty reloads:** the clips let the gun fire before the hand has pulled the handle, and a shot then stopped the clip halfway. An empty gun is ready only when its handle is home (`AWeapon::GetRackDone`, `bReloadHeld`): AK 2.12 s, M4 1.98, MAC-10 1.50, M1911 1.60, L96A1 2.36. With a round left in it nothing changed.

**The end of a reload clip:** the engine calls a clip over as soon as it begins to fade, about 0.25 s before its end. `GetOwnReload` is -1 from there on, so aiming and shooting are free. In first person the left hand runs on to the end by itself (`LedLoad` in `UFirstPersonRigComponent::PoseArms`), or it would jump from the slide to the grip.

## Fire pipeline

```
Input Fire → AShooterCharacter::FireButtonPressed → Combat::FireButtonPressed(true) (:312)
  Fire() (:250)  if CanFire(): bCanFire=false; switch FireType:
     FireHitScanWeapon / FireProjectileWeapon (:289/:277): apply scatter → HitTarget
         client: LocalFire(HitTarget) immediately (prediction)
         ServerFire(HitTarget, FireDelay) ──► MulticastFire ──► LocalFire on everyone
                                               except the predicting client
     FireShotgun (:301): pellets array → LocalShotgunFire / ServerShotgunFire → MulticastShotgunFire
  StartFireTimer() → FireDelay → FireTimerFinished (:182): bCanFire=true; re-fire if automatic & held
LocalFire (:419): only when CombatState == Unoccupied → PlayFireMontage + EquippedWeapon->Fire(target)
```
`CanFire` (:1050): not empty, `bCanFire`, `Unoccupied`, not `bLocallyReloading` — **except** shotgun may fire
while `Reloading` (interrupts shell reload).

**Whose hands:** the player's own machine leads its own `CombatState`. Every reload, swap and throw starts and ends there first; the server follows half a
trip later, in the same order, and `PostNetReceive` puts the owner's own value back before any OnRep runs. Taking the server's word locked the trigger for a round trip after
each of them. The server still checks every shot against its own state, ammo and pace; what it refuses comes back as an ammo count.

**A pull of the trigger is not lost:** pulled while the hands are busy or the gun is not ready, the shot comes as soon as both are (`TryWaitingShot`: still held,
or let go less than 0.2 s ago; `bPressSpent` = it has had its shot). A tap while sprinting fires once the gun is up (`SprintOutFire`). The pause after a shot
belongs to the gun (`FiredAt`, `ReadyTrigger`), not to the hands.

**Rate:** timers go off with the picture after their time; `StartFireTimer` takes that off the next pause (humans only), or the AR fires 8.6 instead of
10 shots a second at 60 frames.

Fire modes (`AWeapon::HasFireModes`, `EFireMode`): `NextFireMode` on B. Burst counts down `BurstLeft` for `BurstGun`; a pause
of 0.14 s follows. `CanFire` is also false while sprinting or with the hands on the bomb (`IsUsingBomb`).

Recoil: `AWeapon::TakeRecoil` (degrees by weapon type, or `RecoilUpDeg`/`RecoilSideDeg`/`RecoilReturn` on the Blueprint) →
`AShooterCharacter::KickView` → `UpdateRecoil`, which gives a share back after the shooting minus what the player pulled.
Only the local human; bots use `FirstPersonRecoil` in their aim.

## Bots aiming down sights (`AI/BotBrainAiming.cpp`)
`UBotBrainComponent::UpdateSights` runs last in every brain tick (0.1 s) and raises or lowers the sights through
`AShooterCharacter::SetBotAiming` → `SetAiming`, so walk speed, spread and pose follow as for a player. How often depends on the gun
and the distance (`BotSights::Of`) and on `SightsChance` / `SightsDelay` of `FBotDifficultyPreset`. A reload, swap, throw, sprint, the
flag, the bomb or a flash takes them down at once; otherwise at least 0.7 s up and 0.45 s down. `UpdateFiring` waits for
`AreSightsReady`, and aimed bursts far off are shorter with longer pauses.
- **Spread:** the gun's own aimed spread as for players, plus `AWeapon::BotAimedSpreadDeg` (0 on the sniper and the pistols; rifles and
  LMG in `docs/weapons/set_spread.py`: a gun made more accurate for players needs a little more of it).
- **Sniper:** never shoots beyond 3.5 m without the scope: raise, stand still for `ScopeSettle`, one shot, lower, work the bolt
  1.2 to 1.8 s and move. The scope has no spread, so `UBotAimComponent` adds a slow sway of `ScopeErrorDeg` while in it, and
  `ScopeFirstShot` is the least time from seeing somebody to the first scoped shot, also for a bot that waits with the scope up.

| | `ScopeSettle` | `ScopeErrorDeg` | `ScopeFirstShot` | one shot per | hits per second against hip fire (15 / 25 / 40 m) |
|---|---|---|---|---|---|
| Recruit | 1.05 s | 1.9 | 1.6 s | 3.3 s | x1.2 / 1.2 / 1.2 |
| Regular | 0.9 s | 2.7 | 1.25 s | 2.9 s | x1.5 / 1.5 / 1.2 |
| Veteran | 0.75 s | 2.0 | 1.0 s | 2.6 s | x2.1 / 2.0 / 1.7 |
| Elite | 0.6 s | 2.5 | 0.8 s | 2.4 s | x2.2 / 2.0 / 1.7 |

The last two columns are calculated (standing body, moving at half its run speed), not measured in a match. The numbers belong together:
without the sway a Regular would hit about 5 to 7 times as often as from the hip.
Measured with 9 Veteran bots (8 matches of 60 s, half of the time from the hip): half the shots, twice the share of hits (32 % against 18 %), so
kills and damage a minute stay about the same (x0.9). Without the longer pauses of aimed fire far off they were up by 40 %.

Bots land rockets and grenades beside their target on purpose, another way each shot (`BlastMiss` in `BotDifficulty.cpp`): a blast still kills metres away, so an aim error in degrees was no error. `bot.Stray 0` = as before, `bot.Stats arm BP_Name` = every bot fights with that gun.

To test (not in Shipping, with `-Playtest`, on the host): `bot.Sights 0` = bots shoot from the hip as before, `bot.Stats start` / `print` = shots, hits,
kills and time in the sights, `bot.Pose` = puts bots in a row with a gun, a look and a stance (`Dev/BotSightsTest.cpp`); `anim.SeenHands 0 / -1` = the
gun hands of others as they were, `laser.Log 1` = where other people's lasers point.

## Reload
`Reload` (:676) (client or server) → `ServerReload` sets `CombatState=Reloading` + `HandleReload` (montage).
Montage anim-notify (Blueprint) calls `FinishReloading` (:861) → server `UpdateAmmoValues` (:806) moves
`AmountToReload()` from `CarriedAmmoMap` into the weapon.
The owner counts the magazine in at once (`AWeapon::PredictAmmo`), the server's count follows.
- **By the clock** (`StartReloadClock`, not for shotguns): 0.05 s behind the mark in the clip the reload ends anyway. A slide swallows those marks.
- **`SettleReload`** (server, remote players): their next shot, swap, throw or pickup shows that their reload is over. Due within `ReloadGrace` (0.3 s): it is
  finished here too. Longer than that: it was cut short, so it is here, and `ClientReloadCut` tells the owner the true counts.

Shotgun: notify `ShotgunShellReload` (:321) → `UpdateShotgunAmmoValues` (:822) +1 shell; `JumpToShotgunEnd`
when full/empty (montage section `ShotgunEnd`).

## Equip / swap
- `EquipWeapon` (:473, server via `AShooterCharacter::ServerEquipButtonPressed`):
  flag → `AttachFlagToLeftHand`, crouch, `bHoldingTheFlag`; else if a primary exists and no secondary →
  `EquipSecondayWeapon`, else `EquipPrimaryWeapon` (drops current primary).
- Swap: `AShooterCharacter::SwapToPrimary/SecondaryWeapon` → `SwapWeapon` (:507) (server; client predicts montage +
  `ServerSwapWeapon`). Swap montage notifies `FinishSwapWeapons` (re-attach) and `FinishSwap` (state → Unoccupied).

## Shooting in the air (2026-12-31)
Sights do not save a jump shot: `AirSpreadDeg` stays with `GetAimedAirShare()` (sniper all of its 10 degrees, Dragunov 1.4 times its 5, the rest 0.8) instead of
`AimedPenaltyScale`, and the shots lie evenly in the cone, not close to its middle. `GetAirShare()`: 1 from the first moment of a jump, after 0.12 s when walking
off an edge (stairs do not count), back to 0 in `GetLandingTime()` after the landing (sniper 0.5 s, others 0.2 to 0.35). The marks open round iron sights, the
scope's cross opens and its middle is empty. Bots keep their old numbers. Test: `gun.Air` (how many of 4000 shots hit at 10, 20, 40 m). Sniper in a jump: 65 % at 10 m before, 9 % now.

## Grenades (hold to aim, release to throw — changed 2026-11-19)
- **Press** (`GrenadeButtonPressed`) → `ThrowGernade` (owner) + `ServerThrowGernade` (server): state `ThrowingGernade`,
  montage, show `AttachedGernade`, decrement count (server), `bGrenadeHeld = true` on owner **and** server.
- **Hold:** owner starts `GrenadeHoldTimer` (`GrenadeHoldPoseTime`, default 0.35 s, EditAnywhere) →
  `PauseGrenadeMontage()` freezes the wind-up while `bGrenadeHeld`.
- **Dying with it in the hand:** `Elim()` → `DropLiveGrenade()` (server): it falls at the body with the fuse that is left and belongs to the one who cooked it. `AProjectileGranade::Falls` sends the speed along, or other players saw it thrown.
- **Release** (`GrenadeButtonReleased`) → `ReleaseGrenade()`: clear timer, `ResumeGrenadeMontage(GrenadeReleasePlayRate)`
  (default 1.75×). Tapping before the hold point just speeds the throw up.
- **Montage notify `LunchGernade`** (hand-release frame): on the owner, if released → `LaunchGrenadeNow()`: owner predicts
  `FinishGrenadeThrow()` (hide grenade, `StopGrenadeMontage`, `ThrowGernadeFinish` → `Unoccupied`) and sends
  `ServerReleaseGrenade(HitTarget)`; the server spawns via `SpawnGrenade(Target, server's bThrowingSmokeGernade)` and
  finishes. Host does both locally. If still held when the notify fires (hold point set too late) it pauses there.
  Remote views just hide the attached grenade.
- `ThrowGernadeFinish` now no-ops unless state is `ThrowingGernade` (protects against blend-out notifies).
- Remote views: `OnRep_CombatState(Unoccupied)` stops the throw montage, hides the grenade, re-attaches the weapon.
  Simulated proxies don't see the held pose (the hold flag isn't replicated) — known cosmetic limitation.
Smoke grenades use the same path (`SmokeGrenadeButtonPressed/Released`, `bThrowingSmokeGernade` selects the class).
Requires the `LunchGernade` notify to sit at the hand-release frame of `ThrowGrenadeMontage`.

Anim-notify entry points (`UFUNCTION(BlueprintCallable)`, called from montages in `BP_AnimBp`):
`FinishReloading`, `ShotgunShellReload`, `FinishSwap`, `FinishSwapWeapons`, `ThrowGernadeFinish`, `LunchGernade`.
**Renaming any of these breaks Blueprints.**

## Ammo pickup
`PickUpAmmo(type, amount)` (:340) clamps into `CarriedAmmoMap` (`MaxCarriedAmmo` 300) and auto-reloads if the
equipped weapon of that type is empty.

## Tunables (EditAnywhere, set in BP_ShooterCharacter's component)
`BaseWalkSpeed` (unused since T-0012; `AShooterCharacter::WalkSpeed` is the walk speed), `AimWalkSpeed` (read by `UShooterMovementComponent` via `AShooterCharacter::GetGroundMoveSpeed`; `SetAiming` only feeds the predicted aim move flag via `SetAimMoveFlag`, nothing writes `MaxWalkSpeed`), `ZoomedFov`, `ZoomInterpSpeed`, `Starting*Ammo`, `MaxCarriedAmmo`, `Gerandes/MaxGerandes`,
`SmokeGerandes/MaxSmokeGerandes`, `GernadeClass`, `SmokeGernadeClass`, `Grenade*ThrowSpeed/GravityScale`, `TrajectorySegments`.
Unused: `TrajectorySpline`, `TrajectoryMeshes`, `TrajectoryMesh/Material`, `LandingDecal*` (`ShowGrenadeTrajectory` is empty).

## Open issues
BUG-005 (inverted `Controller ?` ternary → HUD not updated), BUG-028 (double hit marker), BUG-030 (null derefs),
BUG-032 (two walk-speed sources), NET-001 (fire RPCs validated server-side (T-0008): UCombatComponent::CanServerAcceptShot (weapon/ammo/CombatState, shared with SSR score requests), leaky-bucket fire budget with BurstShots, host exempt, shotgun pellet cap, rejected remote shots resync ammo via AWeapon::ResyncOwnerAmmo), PERF-005.

## T-0011 hardening (combat/grenades)
- **Tick (PERF-011):** `bStartWithTickEnabled=false`; enabled only when locally controlled (`BeginPlay` check + `Pawn->ReceiveControllerChangedDelegate` → `OnPawnControllerChanged`).
- **Fire:** `CanServerAcceptShot` also rejects eliminated/disabled shooters (BUG-039); `ServerShotgunFire` caps pellets at `Ashotgun::GetNumberOfPellets()` (NET-008); `MulticastFire`/`MulticastShotgunFire` are **Unreliable** (NET-006: cosmetic, the server already ran its own `LocalFire` when it called the multicast, so its authority work doesn't depend on delivery). `DropOrDestroyWeapons` nulls `EquippedWeapon`/`SecondaryWeapon` on the server.
- **Grenades (NET-011/BUG-037/041):** the `ServerLunch*Gernade` RPCs are gone; `SpawnGrenade` -> private `SpawnGrenadeProjectile` (server only) and refunds if nothing spawned. `ServerThrowGernade/SmokeGernade` require Unoccupied, an equipped weapon, not holding the flag, not eliminated/disabled (rejected -> `ClientCancelGrenade` resets the owner). Press is blocked while `bLocallyReloading`, eliminated or disabled; `ServerReleaseGrenade` rejects eliminated. Server max hold `MaxGrenadeHoldTime` (5 s, EditAnywhere) auto-releases (`GrenadeMaxHoldTimerFinished`). `CancelGrenade()` (from `MulticaseElim`) clears hold state, hides the grenade and refunds.
- **Stuck states (BUG-038/040/042/043):** `ClearStaleLocalReloading()` clears `bLocallyReloading` when no reload montage plays (`FinishSwap`, `ThrowGernadeFinish`, `OnRep_CombatState(Unoccupied)`); `ShouldSwapWeapons()` is false while it is set. `FinishSwap` on authority runs `FinishSwapWeapons` itself if the notify never ran on the server (`bSwapAttachDone`). `PickUpAmmo` reloads directly only for the locally controlled pawn (remote owners use `OnRep_CarriedAmmo`). `FireButtonReleased`/`AimButtonReleased` always clear pressed/aim state.

## Where bots look (`AShooterAIController::CalmLook`)
An enemy in view is aimed at. Everything else (a noise, a hit, a remembered enemy, a watch point) is only a look round: level, at most 30 degrees up or down
and only with a free line to it, and once the feet run more than 75 degrees away from it the bot looks where it runs. A throw is the exception (`SetLookOverride(Point, true)`).
Grenades are only thrown flat; the steep solution made them stare at the sky. To test: `bot.CalmEyes 0` = as before, `bot.Looks start` / `print`.

## How bots divide the map (`AI/BotGround.*`, `AI/BotBrainRoutes.cpp`)
`FBotGround` makes areas of 18 m from the navigation of whatever map is running: how near the middle, how far to a side, how far along between the
bases, high or not. Nothing is written down per map; a new map needs navigation and nothing else.
- **Roaming:** every life draws a side (left, middle, right; the one with the fewest mates, not the last one) and `PickArea` takes the next stretch:
  not looked at lately, own side, away from mates, towards the last fight heard. In Team Deathmatch also a little towards where bots of the
  other side came through in the last 25 s (18 m areas, never a player), or two spread teams pass each other by on a big map.
- **A shot or a call:** the first two run straight there, everybody else comes round a side if that is at most about a third longer (`EnterChase(.., bRound)`).
- **Search and Destroy:** two groups of attackers, each by its own way (`FSearchTactics::Via`), meet at the site. Defenders hold both sites, with one roaming.
- **Capture the Flag:** attackers go round, at most three escort a carrier.
- **On a ledge no way leads from:** `LeaveLedge` walks or jumps down after 1.5 s.
To test (with `-Playtest`, host): `bot.Split 0` = as before; `bot.Spread 1 alone 3` writes where everybody is each second (without the player, three times
as fast), `docs/maps/bot_spread.py <log>` counts it: time in the middle (even = 15 %), standing, bunching, ground seen, lives.
