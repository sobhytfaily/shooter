# System: Shooter character

**Files:** `Source/Shooter/ShooterCharacter.h/.cpp` — `AShooterCharacter : ACharacter, IInteractWithCrosshairInterface`
(the interface is an empty marker that turns the crosshair red). Largest file in the project (~1800 lines).
**Blueprint:** `Content/BluePrints/Characters/BP_ShooterCharacter` (anim BP: `Characters/Animation/BP_AnimBp`).

## Components (constructor, ShooterCharacter.cpp:31)
`CameraBoom` (spring arm on mesh) → `FollowCamera`; `OverheadWidget` (player name); `Combat` (`UCombatComponent`);
`Buff` (`UBuffComponent`, empty); `LagCompensation` (`ULagCompensationComponent`); `DesolveTimeline`;
`AttachedGernade` (static mesh on `RightHandSocket`); `MaskMesh` (on `headSocket`); 16 `UBoxComponent` hit boxes
registered in `HitCollisionBoxies` (object type `ECC_HitBox`, used only by server-side rewind).
Net: `NetUpdateFrequency 66`, `MinNetUpdateFrequency 33`, linear smoothing with enlarged smoothing distances.

## Replicated
`OverlappingWeapon` (owner only, `OnRep_OverlappingWeapon` toggles pickup widget), `Health` (`OnRep_Health` → HUD +
hit-react), `bDisableGameplay`, `bIsSprinting` (`COND_SkipOwner`, no OnRep).

## Input (legacy input, `SetupPlayerInputComponent` :504)
Axis: `MoveForward`, `MoveRight`, `Turn`, `LookUp`. Actions: `Jump`, `Equip`, `Crouch`, `Aim`, `Fire`, `Reload`,
`Gernade`, `SmokeGernade`, `ChangeFOV`, `SwapToPrimary`, `SwapToSecondary`, `Sprint`, `SprintToggle`.
`Quit` and `Scoreboard` are bound in the PlayerController. Mappings: `Config/DefaultInput.ini` (see input-config-content.md).
Most handlers early-out on `bDisableGameplay` and on `Combat->bHoldingTheFlag`.

## Tick (:320) — does a lot every frame
One-time HUD init (ammo HUD is push-driven now, no per-frame `UpdateHudAmmo`; PERF-003) → `UpdateSprint` (local) → `RotateInPlace`
(aim offset / turn-in-place for local, sim-proxy turn for remote) → first-person crouch camera offset →
`HideCameraWhenCharacterClose` → `PollInit` (waits for PlayerState) → FPS/TPS camera transition when `Changefov`.

## Health, damage, death
- `RecieveDamage` (:830, bound to `OnTakeAnyDamage` on server): `GameMode->CalculateDamage`, clamp health, reset regen
  timer, hit-react, on 0 → kill marker + `GameMode->PlayerEliminated`; always `ServerShowDamageIndicator`, which now calls the
  owner-only unreliable `ClientShowDamageIndicator` (NET-005; the multicast was removed).
- **Spawn protection:** `ProtectedUntil` (server time, replicated), 3 s from the moment the player is in control: the owner reports the end of the
  dive (`UpdateSpawnProtection` → `ServerTookControl`), the server waits for that 4.5 s at most. Bots: 3 s from the spawn. Ends with the own
  shot or throw. Stops everything another player does, not a fall and not the own grenade. None in Search and Destroy, in the range and on
  a stage. `GetSpawnProtectionLeft()` is right on every machine (HUD sign: `MatchHudMarks.cpp`). Bots prefer other targets meanwhile and
  hold their fire (`GetBestTarget`, `UpdateFiring`).
- `RegenerateHealth`: server timer (`HealthRegenTimer`, started by `RecieveDamage`, step `HealthRegenStep` 0.2 s, stops at full
  health/elim, not in Tick): after `HealthRegenDelay` (1.5 s) heals `HealthRegenRate` (25/s) in 0.2 s steps. (Older root md files
  document different numbers — the code is authoritative.)
- `Landed` (:876): fall damage from impact speed, `FallDamageMinHeight 300` → 0, `FallDamageLethalHeight 700` → 100%.
  Applied with a **null instigator controller** (Teams `CalculateDamage` now null-checks; BUG-015 fixed).
- `Elim` (:1369) → `DropOrDestroyWeapons` + `MulticaseElim` (:1300): elim montage, dissolve material + timeline,
  disable movement/collision, elim-bot FX, hide sniper scope, `ElimTimer` → `ElimTimerFinished` (:1411) → respawn or
  broadcast `OnLeftGame`.

## Movement extras
- **Speed / prediction (T-0012):** `UShooterMovementComponent` (`ShooterComponent/ShooterMovementComponent.h/.cpp`, installed via
  `SetDefaultSubobjectClass` in the character constructor `AShooterCharacter(const FObjectInitializer&)`). Sprint and aim are
  compressed move flags (`FLAG_Custom_0` / `FLAG_Custom_1`, custom `FSavedMove_Shooter`). `GetMaxSpeed()` returns, when walking/falling and not crouched:
  aim → `Combat->AimWalkSpeed`, else sprint → `SprintSpeed`, else `WalkSpeed` (via `AShooterCharacter::GetGroundMoveSpeed`);
  crouch and flying (ladder) use the engine values. Nothing writes `MaxWalkSpeed` any more (BeginPlay sets it once to `WalkSpeed`
  as an engine fallback; crosshair spread reads `GetMaxSpeed()`). Unused now: Combat `BaseWalkSpeed` (BP value ignored).
- **Sprint:** `bSprintButtonHeld` (hold or toggle) + `CanSprint()` → `UpdateSprint` (Tick, local player; the only place sprint
  transitions happen — `AimButtonPressed` calls it after `SetAiming`) sets `bIsSprinting` and `CMC->bWantsToSprint`. The server
  validates the flag on every client move (`UpdateFromCompressedFlags` → `ServerValidateSprintMove`): accepted only if
  `CanSprintState(false)` passes (no speed or crouch check — those lag on the server), mirrors the result into `bIsSprinting`
  (replicated `COND_SkipOwner`, no OnRep; anim BP still reads it) and on rejection calls `ClientSprintRejected` (throttled to 0.25 s),
  which stops the client sprint and blocks re-requests for 0.5 s (NET-003). `ServerSetSprinting` RPC was removed.
  `SprintSpeed 750`, `WalkSpeed 600`, `SprintAnimationPlayRate 2`.
- **Ladder:** `SetIsOnLadder` (BlueprintCallable — called from `BP_Ladder`) switches to `MOVE_Flying`, forward
  input becomes vertical. Runs on authority and autonomous proxy only (not sim proxies); no-op if state unchanged;
  caches MaxAcceleration / BrakingDecelerationFlying / MaxFlySpeed / GravityScale on enter and restores them on exit.
- **The top of a ladder:** `FLadder::FindWay` (`ShooterComponent/Ladder.*`) tries out with the player's own capsule, once per climb, at which
  height the body gets from the rungs onto the floor above, how far in it can let go, and where that floor is. From 10 cm under the last
  rung (or with a jump up to 1.2 m below) the player goes up, in and down by itself (`StartClimbOver`, `GetClimbOverVelocity`,
  `AfterClimbMove`; part of the predicted move, not to be cancelled). No way found: the old push. Got on from above, "up" counts again
  once the key was let go. Bots use the same height and go onto the line of the rungs before they rise. The watch tower's first ladder
  leaves 20 cm between the railing and the roof beam.
- **Edges:** crouched players walk off them like standing ones (`UShooterMovementComponent::CanWalkOffLedges`); crouched bots do not.
- **Steps:** none while aiming, gear included (`PlayFootstep`), for the player and for everybody else. Rungs, landing and slide stay.
- **Bots on ladders (T-0019):** `AShooterNavLinkProxy` (`AI/ShooterNavLinkProxy.*`, a smart `NavLinkProxy` placed
  per ladder) catches a bot's path at the ladder, calls `SetIsOnLadder(true)`, pushes up/down input on a 0.01 s timer
  (only while someone climbs) until the feet pass the far point, glides onto the ledge, then `SetIsOnLadder(false)` and
  `ResumePathFollowing`. 14 s timeout. Map hints for bots: `ABotHintPoint` (`AI/BotHintPoint.*`).
  When something holds the bot on the way (always so going down the watch tower) the link moves it itself (`StartLeading`): only the tick of the
  movement component is off then, the mode stays `MOVE_Flying`. Never `DisableMovement()` there: the climbing pose, the gun on the back and what
  other machines see all hang on that mode.
- **Crouch** toggles; `Jump` while crouched uncrouches.

## Camera: third ↔ first person
`ChangeFOV` (key `V`) sets `Changefov`; Tick then either snaps to FPS (`SocketOffset (25,10,30)`, arm 0, FOV 90, owner-
no-see on body parts, pitch clamp −60/70) or interpolates back to TPS (`(0,100,50)`, arm 300). `inFirst` is the mode flag
(read by `UCombatComponent::InterpFov` and `AimOffset`). `HideCameraWhenCharacterClose` manages visibility in both modes (change-driven: it early-outs unless the mode
[FPS / FPS-scoped-sniper / exiting-FPS / TPS-close / TPS-far] or the equipped/secondary weapon pointer changed; extra
skeletal mesh components are cached once in the first call after `BeginPlay`; PERF-002). Mouse sensitivity is cached
in `CachedMouseSensitivity` (loaded in `BeginPlay`, refreshed via `RefreshMouseSensitivity()` from
`UReturnToMainMenu::SaveSensitivity`; PERF-001);
while leaving FPS (`inFirst && Changefov`) it treats the character as third person and skips the "camera too close"
hide, so head/legs/body reappear on the first frame of the transition (fixed 2026-11-19).
The choice outlives the soldier: `bPrefersFirstPerson` (static, own machine, until the game is closed) gives a new soldier the view its player
left with, in its first tick, before the dive from above gets near. Search and Destroy is always first person and does not change it.

## Eyes out of the rocks
The first-person eye stands 25 cm before the middle of the capsule, and the capsule is round at the top: under a leaning rock the eye was inside it and looked through. `CalcCamera` sweeps a ball of `EyeRoom` (7 cm) from the middle of the body to the eye and stops at what it meets. `shooter.EyeRoom 0` = as before.
Crouched is the worst case: the capsule is 80 cm high and the eye is at about 110, so under a rock that leans out the body fits and the eye was in the rock (Black Ice, the rock at the barracks wall). `WallShift` (next section) does not move the eye: measured.
Tests: `eye.Walls 40 Rock` walks into every rock, `eye.Round <name>` pushes at one from 36 sides, `eye.Gaps <name>` crouches in every narrow place round it. All count how often the eye or the body is behind a surface.

## Back against a wall
The body stands 48 cm behind the middle of its capsule (mesh x -47.7 in `BP_ShooterCharacter`), so facing a wall there is room for the arms
and the gun, but backwards the body, the first-person eye and the third-person camera's start went into it. `KeepBackOffWall` (after every
move, from the movement component's tick, on every machine) looks behind the body with a flat box from step height to the shoulders and moves
the mesh and `BaseTranslationOffset` forward by what is missing (`GetWallShift`, up to 46 cm, crouched 56; `BackDepth`, `CrouchedBackDepth`). In at
900 cm/s, out at 130, faster while turning. Off on ladders and when dead. The anim instance stands still while such a player keeps pushing
back (`StuckFor`). Measure: playtest `gowall`, `facewall yaw pitch`, `wall secs`.

## Aim offset / turning
`AimOffset` (:667): standing still → `AO_Yaw` relative to `StartingAimRotation`, `TurnInPlace` at ±90°; moving → reset.
`CalculateYO_Ptich` remaps pitch >90 for remote pawns. Sim proxies use `SimProxiesTurn` (:760) from replicated rotation.
Values are read by `UShooterAnimInstance` (animation.md).

## BlueprintImplementableEvents (implemented in BP_ShooterCharacter)
`ShowSnipeScopeWidget`, `ShowHitMarker`, `ShowHeadShotHitMarker`, `ShowKillMarker`, `ShowHitIndicator` (uses `Angle`).

## Teams / spawn
`OnPlayerStateIntialized` (:1122, via `PollInit`) refreshes score/deaths HUD, `SetTeamColor`, `SetSpawnPoint` (team
start teleport), overhead name. `SpawnDefaultWeapon` (:1140, server) spawns `DefaultWeaponClass` with `bDestroyWeapon=true`.

## Open issues
Gamepad look axes are scaled by DeltaTime x `GamepadLookRate` (36, x2.5 legacy axis scale ≈ 90 deg/s) when a gamepad right-stick axis is active (BUG-081); mouse input is unscaled.
**Server sprint validation (T-0012 review):** the move's own aim flag and hard blocks (disabled, ladder, flag, elim) reject at once; aim/reload/grenade state the server learned by RPC only rejects after a grace of ping + 0.1 s (0.15–0.5 s), because a held-back sprint move can arrive after that RPC. The owner also stops sprinting on its predicted reload (`bLocallyReloading`). Known client trust: the aim **speed** follows the move's aim flag, so a modified client could claim aim on the server while moving at walk speed (low impact).
Ladders: both `BP_Ladder` and `BP_WatchTower` call `SetIsOnLadder`; the watch tower has two overlap volumes. Its hatch cannot be climbed down from above: one drops the 3.5 m through it (no damage).
Damage indicator: the owner-only RPC sends the causer's **location** (a projectile causer may be destroyed before it resolves).
