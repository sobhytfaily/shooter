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
| `CombatState` (`ECombatState`) | all | `OnRep_CombatState` (:772) plays montages on remote machines |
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

Fire modes (`AWeapon::HasFireModes`, `EFireMode`): `NextFireMode` on B. Burst counts down `BurstLeft` for `BurstGun`; a pause
of 0.14 s follows. `CanFire` is also false while sprinting or with the hands on the bomb (`IsUsingBomb`).

Recoil: `AWeapon::TakeRecoil` (degrees by weapon type, or `RecoilUpDeg`/`RecoilSideDeg`/`RecoilReturn` on the Blueprint) →
`AShooterCharacter::KickView` → `UpdateRecoil`, which gives a share back after the shooting minus what the player pulled.
Only the local human; bots use `FirstPersonRecoil` in their aim.

## Reload
`Reload` (:676) (client or server) → `ServerReload` sets `CombatState=Reloading` + `HandleReload` (montage).
Montage anim-notify (Blueprint) calls `FinishReloading` (:861) → server `UpdateAmmoValues` (:806) moves
`AmountToReload()` from `CarriedAmmoMap` into the weapon.
Shotgun: notify `ShotgunShellReload` (:321) → `UpdateShotgunAmmoValues` (:822) +1 shell; `JumpToShotgunEnd`
when full/empty (montage section `ShotgunEnd`).

## Equip / swap
- `EquipWeapon` (:473, server via `AShooterCharacter::ServerEquipButtonPressed`):
  flag → `AttachFlagToLeftHand`, crouch, `bHoldingTheFlag`; else if a primary exists and no secondary →
  `EquipSecondayWeapon`, else `EquipPrimaryWeapon` (drops current primary).
- Swap: `AShooterCharacter::SwapToPrimary/SecondaryWeapon` → `SwapWeapon` (:507) (server; client predicts montage +
  `ServerSwapWeapon`). Swap montage notifies `FinishSwapWeapons` (re-attach) and `FinishSwap` (state → Unoccupied).

## Grenades (hold to aim, release to throw — changed 2026-11-19)
- **Press** (`GrenadeButtonPressed`) → `ThrowGernade` (owner) + `ServerThrowGernade` (server): state `ThrowingGernade`,
  montage, show `AttachedGernade`, decrement count (server), `bGrenadeHeld = true` on owner **and** server.
- **Hold:** owner starts `GrenadeHoldTimer` (`GrenadeHoldPoseTime`, default 0.35 s, EditAnywhere) →
  `PauseGrenadeMontage()` freezes the wind-up while `bGrenadeHeld`.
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
