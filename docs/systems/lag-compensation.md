# System: Lag compensation (server-side rewind, "SSR")

**File:** `Source/Shooter/ShooterComponent/LagCompensationComponent.h/.cpp` — `ULagCompensationComponent`
on every `AShooterCharacter`.

## Idea
The server records each character's 16 hit boxes every tick. A client that hits someone with SSR enabled sends the
hit + the **server time at which it fired**; the server rewinds the victim's boxes to that time, re-traces on
`ECC_HitBox`, and applies damage only if the trace confirms.

## Data
- `FBoxInformation { Location, Rotation, BoxExtent }`
- `FFramePackage { Time, TMap<FName,FBoxInformation> HitBoxInfo, Character }`
- `FServerSideRewindResult { bHitConfirmed, bHeadShot, HitDistance }`
- `FShotgunServerSideRewindResult { TMap<Char*,uint32> HeadShots, BodyShots }`
- `FrameHistory`: `TDoubleLinkedList<FFramePackage>`, head = newest, trimmed to `MaxRecordTime` (4 s). A frame holds the boxes and the round hull (`Middle`, `Hull`).

## Flow

```
TickComponent → SaveFramePackage()  (server only; early-out elsewhere)       :26/:33
Client weapon hit (HitScanWeapon / shotgun / ProjectileBullet) with bUseServerSideRewind
   HitTime = PC->GetServerTime() - PC->SingleTripTime
   ├─ ServerScoreRequest(HitChar, Start, HitLocation, HitTime)                :196
   ├─ ShotgunServerScoreRequest(HitChars, Start, HitLocations[], HitTime)     :214
   └─ ProjectileServerScoreRequest(HitChar, Start, InitialVelocity, HitTime)  :105
Server: GetFrameToCheck(HitChar, HitTime) (:139) – find bracketing frames, InterpBetweenFrames (:266)
        ConfirmHit / ShotgunConfirmHit / ProjectileConfirmHit (:345/:501/:429):
          CacheBoxPosition → MoveBoxes → disable mesh collision
          trace with only head box enabled → headshot? else enable all boxes → body?
          ResetHitBoxes + re-enable mesh collision
        ApplyDamage with the shooter's equipped weapon damage + fall-off
```
`ProjectileConfirmHit` uses `PredictProjectilePath` from `TraceStart`/`InitialVelocity` instead of a line trace.

## When SSR is on/off
`AWeapon::bUseServerSideRewind` (BP default per weapon) is flipped off by `AWeapon::OnPingTooHigh` when the
controller's `HighPingDelegate` fires (`AShooterPlayerController::CheckPing`, every `CheckPingFrequency` 20 s,
threshold `HighPingThreshold` 120 ms), but only when the shooter's ping is above `AWeapon::MaxRewindPing` (300 ms); between 120 and
300 ms only the warning on the screen comes. With SSR off, the server's own trace/projectile decides damage.

## Clock
`AShooterPlayerController::GetServerTime()` = local time + `ServerClientDelta`, synced every `TimeSyncFreq` (5 s) via
`ServerRequestServerTime` / `ClientReportServerTime`; `SingleTripTime` = RTT/2.

## What an honest claim may be off by (2026-12-22)
The numbers sit under **Validation** and **Lag Compensation** on the component.
- **One pace per gun:** shots and claims are paid from `AWeapon::ShotPace` / `ClaimPace` (`FFirePace`), 0.9 of the fire delay each with
  0.5 s to spare. The spare covers packets that come in bunches; over time nobody shoots faster than 1.1 times the gun's rate. One budget for all guns had
  the sniper's bolt hold back the pistol drawn after it.
- **Which shot a bullet's claim belongs to:** the claimed line must pass the aim point the shooter sent with that shot
  (`ProjectileCreditAimTolerance` 10 cm + `ProjectileCreditAimSlope` 0.3 % of the distance), start within 450 cm of the server's muzzle and have the
  same speed. Directions are not compared: up close they differ by a wide angle although both bullets go to the same point.
- **Beside the boxes:** the bullet on the shooter's screen stops at the round hull of a soldier, which is wider than the 16 boxes.
  `PassesThroughHull` (bullets) counts such a hit as one on the body, never on the head. `NearHitSlack` is how far beside boxes and hull still counts, for
  bullets and hitscan: 16 cm (`NearHitTolerance`: a pose is never quite the same on two machines) and 0.05 s of the pace the target had just then
  (`NearHitSeconds`, 40 cm at most): someone who turns round is drawn too far on the shooter's screen until the news arrives. The head has to be hit exactly.
- **In the way:** soldiers, bullets and guns (carried or falling) never block a claim, walls do.
- **Somebody at the barrel:** a shot starts at the muzzle, 75 cm in front of the eye. With an enemy closer than that it started inside them or behind them:
  blood, but no hit. `AWeapon::KeepBeforeBodies` takes the start back to the eye then, for everybody's shots and on every machine; the
  player's own shot in first person starts at the camera, so it hits what the crosshair is on. A shot aims at least `NearestAim` (60 cm) ahead of the eye,
  and over the shoulder the crosshair no longer skips somebody face to face with the player (`TraceUnderCrosshairs`).
- **The boxes** are off except while a hit is checked (`ResetHitBoxes`), and only the head's own box counts as the head, and only for a shot that hit the head or neck on the
  shooter's screen (`bHeadShotClaim`, `HeadPellets`): the box is 35 cm wide and made heads of shoulders and chests. Their size is never set: a package holds
  it with the body's scale in it, and writing that back made them smaller, and the head's wider, with every hit.
- **After a reload:** the server's clip runs half a trip behind. `UCombatComponent::SettleReload` ends it for the first claim or shot (see combat.md).

## Debugging
`-LogCmds="LogTemp Verbose"`: `[Claim] sent` on the shooter's machine; `[Claim] body|head|shell|refused: checks|refused: no such shot|refused: beside` on the server.
`Shooter.Test.HitParts` (`Dev/HitPartsTest.cpp`): every part of a body from near and far, blood against damage, on the host or on a client.
`ShowFramePackage(Package, Color)` draws boxes for 4 s. Commented `DrawDebugBox` blocks exist in each confirm function.

## Open issues
BUG-002 / BUG-003 (shotgun SSR damage source and distance) fixed, unverified in editor (T-0002); BUG-008
(ping ×4 → SSR disabled far too often), NET-002 (validation added in T-0008: HitTime window, TraceStart distance, hit-target checks; hitscan/shotgun requests pass the same CanServerAcceptShot gates + leaky-bucket rate (host exempt); projectile requests spend one credit granted per accepted projectile ServerFire; tunables under "Validation" on the component), NET-004 (client controls
its own SSR flag), PERF-006 (per-tick TMap allocations; component tick now disabled on non-authority in BeginPlay). `TMap::operator[]` on `"head"` asserts if a
hit box is missing — keep the 16 boxes in sync with the constructor.

## Server validation (T-0008, 2026-12-16)
All checks are server-side; the listen-server host is never rate-limited.
- `ServerFire` / `ServerShotgunFire` and hitscan/shotgun score requests share `UCombatComponent::CanServerAcceptShot`
  (weapon, ammo, CombatState) and leaky-bucket rate limits with a `BurstShots` (2) allowance. Rejected remote shots call
  `AWeapon::ResyncOwnerAmmo()` so the client's predicted magazine stays correct.
- Hitscan/shotgun score requests must be matched by real shots: `UnmatchedRequestTimes` (+1 per accepted request,
  −1 per accepted `ServerFire` via `NoteServerShot`) may not exceed `BurstShots`.
- Projectile score requests spend a credit granted only when the server spawns a non-damaging rewind
  `AProjectileBullet` for a remote shooter (`AProjectileWeapon::Fire`); credits cap at `MaxProjectileCredits` and expire
  after `MaxRecordTime`. Rockets/grenades never grant credits.
- Score requests also check `HitTime` window, `TraceStart` distance (400 hitscan / 2500 projectile), and valid targets.
All thresholds are `EditAnywhere` under **Validation** on the components.

## Hardening (T-0010, 2026-12-17; unverified in editor)
- BUG-033: `ConfirmHit` / `ProjectileConfirmHit` / `ShotgunConfirmHit` return a miss for a frame with no character or
  no boxes or a missing `"head"` box; `MoveBoxes` / `ResetHitBoxes` / `InterpBetweenFrames` use `Find()`.
- NET-010: hitscan/shotgun requests are rejected when the shooter's weapon `UsesServerSideRewind()` is false.
- NET-008: shotgun `HitLocations` are truncated to `Ashotgun::GetNumberOfPellets()`.
- NET-009: `HitTime` must be within `min(MaxRecordTime, shooter PlayerState ping + HitTimePingMargin)` of now
  (server-measured ping; while it still reads 0 right after joining, the full `MaxRecordTime` is allowed).
  Projectile credits store the server's `TraceStart`, `InitialVelocity` and weapon (`FProjectileCredit`);
  `ProjectileServerScoreRequest` spends the **closest** credit within tolerance (`ProjectileCreditStartTolerance`,
  `ProjectileCreditVelocityTolerance`) and rewinds/damages with the **stored** values. After a confirmed hit,
  `IsOccludedByWorld` traces `ECC_Visibility` from `TraceStart` to the impact point (pawns and projectiles skipped,
  stops `OcclusionEndTolerance` short); world-blocked = miss. Hitscan/shotgun requests also need a clear line from
  the shooter's server-side eye (`GetPawnViewLocation`) to the claimed `TraceStart`.
  Projectile occlusion uses a straight line, so a lobbed shot over a wall corner may be rejected.
- BUG-034: stale `UnmatchedRequestTimes` entries (older than `UnmatchedRequestLifetime`, 1 s) are dropped in
  `NoteServerShot`, i.e. only when an accepted shot arrives — time alone never refills the allowance.
- PERF-009: frames are `MoveTemp`ed into the history (no per-tick TMap copy).
- BUG-036 (fixed in T-0015): `AProjectile::IsNetRelevantFor` hides the server's SSR bullet from its own shooter, who
  already has a cosmetic copy.
- Playtest watch: shots fired with the muzzle pushed into a wall may fail the eye-to-muzzle check.
