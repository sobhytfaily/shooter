# T-0012: Movement networking (custom CMC) + character polish

| Field | Value |
|---|---|
| Status | done |
| Assignee | ue-worker (sonnet) — design-heavy; orchestrator may take parts |
| Reviewer | ue-reviewer (**opus** — movement prediction) |
| Issues | **NET-012**, BUG-032, BUG-044, BUG-045, NET-007, NET-005, BUG-046, BUG-047, BUG-048, PERF-012, BUG-081 (stick DeltaTime scaling), DEBT-010 |
| Build | orchestrator |
| Wave | 3b — **after T-0011** (shares `ShooterCharacter.cpp` and `CombatComponent::SetAiming`) |

## Goal
Sprint, aim and ladder speed changes are predicted by the CharacterMovementComponent so clients at high ping don't
rubber-band; one source of truth for walk/aim/sprint speeds; assorted character correctness fixes.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/character.md`, `docs/systems/combat.md` (aiming),
`docs/KNOWN_ISSUES.md` rows listed above. Unreal docs/patterns: custom `FSavedMove_Character` with compressed flags,
`UCharacterMovementComponent::GetMaxSpeed`, `UpdateFromCompressedFlags`.

## Files (write) — binding lock
- New `Source/Shooter/ShooterComponent/ShooterMovementComponent.h/.cpp` (`UShooterMovementComponent`)
- `Source/Shooter/ShooterCharacter.h/.cpp`
- `Source/Shooter/ShooterComponent/CombatComponent.cpp` (only `SetAiming`, `SeverSetAiming`, `BeginPlay` walk-speed lines)
- `Source/Shooter/ShooterAnimInstance.cpp`
- `docs/systems/character.md`, `docs/systems/combat.md`

## Required changes
1. **NET-012 / BUG-032:** add `UShooterMovementComponent` (set via `ObjectInitializer.SetDefaultSubobjectClass` in the
   character constructor). Sprint and aim become compressed move flags (`FLAG_Custom_0/1`); `GetMaxSpeed()` returns
   sprint / aim / walk speed from those flags (and crouch/ladder as today). Remove direct `MaxWalkSpeed` writes from
   sprint and aim code. Speeds live in one place (keep the BP-facing `WalkSpeed`/`SprintSpeed` on the character and
   `AimWalkSpeed` on Combat as the inputs — **don't rename or remove BP-visible properties**; note any BP value that
   becomes unused). Server-side sprint validation (T-0007) must still apply.
2. **BUG-044 / BUG-045:** sprint state transitions owned by one place; `bIsSprinting` replicated `COND_SkipOwner`
   (still used by the anim BP).
3. **NET-007:** ladder: make movement-mode changes consistent on server and owning client (verify how `BP_Ladder` calls
   `SetIsOnLadder`); **BUG-048** restore cached CMC values on exit.
4. **NET-005:** damage indicator → owner-only Client RPC (unreliable) instead of a reliable multicast.
5. **PERF-012:** health regen in fixed steps on a timer (e.g. 0.2 s) instead of every tick.
6. **BUG-046:** `bFinishedSwaping` defaults to true. **BUG-047:** guard `DeltaTime` in the lean calculation.
7. **BUG-081 (code part):** scale gamepad look-axis input by DeltaTime (mouse unchanged).
8. **DEBT-010:** remove the dead `AnimNotify_PlaySound` and dead `inFirst` check.

## Constraints
Do not edit `docs/KNOWN_ISSUES.md` or `docs/agents/BOARD.md` (orchestrator-only); list flips in your report.
BP-visible names unchanged. If the CMC change gets too large, finish items 2–8, implement 1 for sprint only, and
report what's left.

## Acceptance criteria
- [ ] With `p.NetShowCorrections 1` and `Net PktLag=150`, toggling sprint/aim produces no corrections.
- [ ] Report lists KNOWN_ISSUES rows to flip and any BP property that became unused.

## Playtest checklist (for the user)
1. Client at `Net PktLag=150`: sprint, stop, aim while sprinting, climb ladders → no rubber-banding.
2. Other players see sprint animation stop when you aim.
3. Health regen still smooth on the HUD; damage indicator only on the victim.

---
## Worker report
Build: not run (orchestrator builds). Unverified in editor.

**Files:** new `ShooterComponent/ShooterMovementComponent.h/.cpp`; `ShooterCharacter.h/.cpp`; `CombatComponent.cpp`
(`BeginPlay`, `SeverSetAiming`, `SetAiming`); `ShooterAnimInstance.cpp` (lean guard); `docs/systems/character.md`, `combat.md`.

**Items**
1. NET-012/BUG-032: `UShooterMovementComponent` with `FSavedMove_Shooter` (Clear/GetCompressedFlags/CanCombineWith/SetMoveFor/PrepMoveFor),
   `FNetworkPredictionData_Client_Shooter`, `GetPredictionData_Client`, `UpdateFromCompressedFlags`, `GetMaxSpeed`. Sprint=`FLAG_Custom_0`,
   aim=`FLAG_Custom_1`. Installed through new ctor `AShooterCharacter(const FObjectInitializer&)`. Speeds read from
   `AShooterCharacter::GetGroundMoveSpeed` (WalkSpeed/SprintSpeed, Combat `AimWalkSpeed`); crouch/flying use engine values. All sprint/aim
   `MaxWalkSpeed` writes removed (character BeginPlay still sets it once to `WalkSpeed` as a base value because crosshair spread reads it;
   Combat BeginPlay write removed). T-0007 validation preserved: server `UpdateFromCompressedFlags` calls `ServerValidateSprintMove`
   (`CanSprintState(false)`), sprint speed is only applied if it passes; rejection -> throttled `ClientSprintRejected`.
   `ServerSetSprinting` RPC removed (not BP-exposed).
2. BUG-044/045: `UpdateSprint` is the only local transition (`AimButtonPressed` now calls it after `SetAiming` instead of clearing state);
   `bIsSprinting` is `COND_SkipOwner`, `OnRep_IsSprinting` removed (property still `BlueprintReadOnly`, same name).
3. NET-007/BUG-048: `SetIsOnLadder` skips sim proxies (runs on authority + owning client), no-op when unchanged, caches/restores
   MaxAcceleration, BrakingDecelerationFlying, MaxFlySpeed, GravityScale. Could not inspect `BP_Ladder` (binary): it is the only caller (found by asset grep).
4. NET-005: `MulticastShowDamageIndicator` replaced by `ClientShowDamageIndicator(AActor*)` (Client, Unreliable); `ServerShowDamageIndicator` kept as plain wrapper.
5. PERF-012: removed from Tick; `HealthRegenTimer` 0.2 s looping timer started in `RecieveDamage`, self-clears at full health/elim.
6. BUG-046 default true; BUG-047 `DeltaTime > SMALL_NUMBER` guard.
7. BUG-081: `Turn`/`LookUp` multiply by `GamepadLookRate` (new EditAnywhere, 90 deg/s) x DeltaTime when `GetInputAnalogKeyState(Gamepad_RightX/Y)` is non-zero; mouse unchanged. Both devices share the "Turn"/"LookUp" axes, hence the key-state check.
8. DEBT-010: dead `inFirst` check in BeginPlay removed. **NOT DONE: `AnimNotify_PlaySound`** — it is a `virtual` declared in `ShooterAnimInstance.h` (outside write-set); removing only the .cpp body would break linking. Needs the header added to the write-set (delete decl + definition).

**KNOWN_ISSUES to flip** (fixed, unverified in editor, T-0012): NET-012, BUG-032, BUG-044, BUG-045, NET-007 (verify BP_Ladder), NET-005, BUG-046, BUG-047, BUG-048, PERF-012, BUG-081 (now fully: config T-0017 + code). DEBT-010: partial (AnimNotify_PlaySound left). NET-003 note: now enforced in CMC move validation.

**BP values now unused:** Combat `BaseWalkSpeed` (BP_ShooterCharacter); CMC `MaxWalkSpeed` BP value is now only a base (overridden by WalkSpeed in BeginPlay).

**Risks / for reviewer:** (a) `CombatComponent.cpp:~129` crosshair reads `MaxWalkSpeed` (= WalkSpeed now, no longer varies with sprint/aim) — could use `GetMaxSpeed()`; outside my line scope. (b) Server's `Combat->bAiming` arrives by RPC while the aim flag arrives in moves; a sprint move right after aim release could be rejected once if the RPC lags (costs one correction + 0.5 s retry block). (c) BP_ShooterCharacter's CMC keeps serialized values when class changes to the subclass, but verify in editor. (d) Gamepad look default 90 deg/s is a guess; tune `GamepadLookRate`.

**Playtest:** per task checklist; plus `p.NetShowCorrections 1`, `Net PktLag=150`.

---
## Review

**Reviewer:** ue-reviewer (opus), 2026-12-17. Reviewed the uncommitted diff on `fix/wave3b`, including the two orchestrator
additions.

**Verdict: CHANGES REQUESTED.** One issue blocks the acceptance criterion. Everything else is fine or low severity.

**What checks out**
- `FSavedMove_Shooter`: Clear, GetCompressedFlags (Custom_0 sprint / Custom_1 aim), CanCombineWith (won't combine moves
  whose flags differ), SetMoveFor and PrepMoveFor are correct. `AllocateNewMove` / `GetPredictionData_Client` follow the
  engine pattern. The engine `PrepMoveFor` also calls `UpdateFromCompressedFlags` during client replay. The `HasAuthority`
  guard means sprint is only validated on the server, so replays don't run it.
- `GetMaxSpeed` uses the right source on each machine. Owning client: move flags. Server for a remote pawn
  (ROLE_Authority): flags restored per move. Listen-server host's own pawn: flags set directly by `UpdateSprint` /
  `SetAimMoveFlag`, with no saved moves. Simulated proxy: replicated `bIsSprinting` / `bAiming`. Crouch and flying
  fall through to the engine values. Falling uses the ground speed on both sides.
- Aim in normal play: speed uses the move flag on both sides, so they match. Aim always takes priority over sprint in
  `GetGroundMoveSpeed`, so a rejected sprint flag during aim doesn't change speed.
- T-0007: a cheater who sends the sprint flag gets `bWantsToSprint=false` before the move is simulated, so moves at
  walk speed and gets corrected. Rejection notifications are throttled.
- Blueprint safety: the removed `ServerSetSprinting`, `OnRep_IsSprinting`, `MulticastShowDamageIndicator` and
  `AnimNotify_PlaySound` were not Blueprint-exposed. No asset references any of them (asset name grep; the
  `AnimNotify_PlaySound` hits are the engine notify class). `bIsSprinting` keeps its name and `BlueprintReadOnly`.
  `SetIsOnLadder` keeps its signature.
- The constructor uses `SetDefaultSubobjectClass` with the same component name, so `BP_ShooterCharacter` keeps its
  serialized CMC overrides (unverified in editor).
- NET-005, PERF-012, BUG-046, BUG-047 and DEBT-010 (now complete) are fine. The crosshair `GetMaxSpeed()` change is
  correct and guards against zero.

**Findings (most severe first)**
1. **High (blocks "no corrections").** `ShooterCharacter.cpp:1806/1809` (`CanSprintState`, called from
   `ServerValidateSprintMove` :1850 via `ShooterMovementComponent.cpp:47`). The server validates each sprint move
   against state that reaches it outside the move stream. Two cases cause corrections at `PktLag=150`:
   - **Aim while sprinting.** At normal frame rates the CMC holds the previous move back as PendingMove (sprint=1,
     aim=0). The aim flag change makes the new move important, so it is sent immediately together with that held
     move. Both go after the reliable `SeverSetAiming(true)` that was queued earlier in the same frame. The server sets
     `bAiming=true` first, then rejects the old sprint move and simulates it at walk speed while the client used
     sprint speed. Result: an intermittent correction plus a `ClientSprintRejected`.
   - **Reload while sprinting (regression).** `UCombatComponent::Reload` doesn't set `CombatState` on the client;
     only the server does, in `ServerReload`, and it replicates back about one RTT later. The client's `CanSprint`
     stays true during that window, the server rejects every sprint move, and the result is a correction on every
     reload plus a 0.5 s sprint block. Before this change the server was told about sprint only when it changed, so it
     didn't re-check during a reload.
   - **Suggested change:** add a server-side variant, e.g. `CanSprintState(false, /*bIgnoreServerAim*/ true)`. Judge
     aim by the move's own flag (`bWantsToAim` is already decoded on :40 before validation). Trusting that flag is safe
     because aim only lowers speed.
   - On the client, add `Combat->bLocallyReloading` (accessible as a friend class) to `CanSprintState`, so the client
     stops sending the flag on the frame reload starts.
   - Optionally give the server a short grace window (about one RTT) after entering Reloading/ThrowingGrenade before
     rejecting.
   - Grenade throw is already predicted locally (`CombatComponent.cpp:786`), so it only has the same
     PendingMove-ordering case as aim.
2. **Low.** `CombatComponent.cpp:510` (`SeverSetAiming`) and `ShooterMovementComponent.cpp:40`. The server no longer
   enforces aim speed from its own `bAiming`; it trusts the move's aim flag. A modified client can be "aiming" on the
   server (anims, fire montage) while moving at walk or sprint speed. Impact is small because scatter is already
   computed on the client, but this is new client trust. **Suggested change:** record it as a NET note in
   KNOWN_ISSUES, or have the server force `bWantsToAim |= Combat->bAiming` only after `bAiming` has been true for
   longer than about one RTT.
3. **Low (docs/comments are stale).**
   - `ShooterCharacter.cpp:222`: the comment says crosshair spread reads `MaxWalkSpeed`; it now uses `GetMaxSpeed()`.
   - `docs/systems/character.md:48`: same stale statement.
   - `character.md:86`: still lists DEBT-010 `AnimNotify_PlaySound` as remaining; it is now removed.
   - `character.md` Ladder bullet and the Worker report: `BP_WatchTower` also calls `SetIsOnLadder` (asset grep:
     actor overlap plus a `Box1` component overlap), not only `BP_Ladder`.
   - **Suggested change:** fix the comment and docs, and list `BP_WatchTower` in the NET-007 verification.
4. **Low.** `ShooterCharacter.cpp:582/609` (`Turn`/`LookUp`) and `ShooterCharacter.h:307`.
   `bEnableLegacyInputScales=True` (`DefaultInput.ini:67`), so `AddControllerYaw/PitchInput` is multiplied by 2.5 more.
   The real full-stick rate is therefore about 225 deg/s × sensitivity, not the documented 90 deg/s (it used to be
   about 150 deg/s at 60 fps). Also, mouse input in a frame where the right stick is past the dead zone gets scaled
   too (rare). **Suggested change:** correct the comment/doc or lower the default to about 36 (≈90 deg/s); tune in
   the playtest.
5. **Low, unverified.** `ShooterCharacter.cpp:1717` (`ServerShowDamageIndicator`). The now-unreliable Client RPC
   passes the `DamageCauser` actor. If that is a projectile destroyed on impact, the reference may not resolve on the
   client and the indicator won't show. **Suggested change:** send the causer's location (`FVector_NetQuantize`)
   instead of the actor.
6. **Low, unverified, existing behaviour.** `ShooterCharacter.cpp:1738` (`SetIsOnLadder`). With the new "no-op if
   unchanged" guard, overlapping volumes (`BP_WatchTower` has two) can still drop the player off the ladder on the
   first end-overlap. Ladder entry and exit come from separate overlaps on server and client, so expect occasional
   one-off corrections at the transition. Check this in the ladder playtest.

**Acceptance criteria**
- "No corrections when toggling sprint/aim": **not met** until finding 1 is fixed. Aim pressed during sprint, and
  reload during sprint, both correct at 150 ms.
- "Report lists KNOWN_ISSUES rows and unused BP properties": met. Also add `BP_WatchTower` to the NET-007 note, and
  mark DEBT-010 fixed because the orchestrator removed `AnimNotify_PlaySound`.

**Write-set:** `ShooterAnimInstance.h` and `CombatComponent.cpp:128` are outside the listed write-set, but both are the
declared orchestrator additions. `BOARD.md` was changed by the orchestrator.

## Orchestrator fixes after review (2026-12-17)
- Finding 1 (high): `ServerValidateSprintMove(bRequested, bMoveAiming)` uses the move's aim flag; aim/reload/grenade state from RPCs (`HasSprintCombatBlock`) rejects only after a grace of ping+0.1 s (0.15-0.5 s, `SprintCombatBlockStart`). Owner's `CanSprintState` also checks `bLocallyReloading`.
- Finding 2: documented as known low-impact client trust (character.md).
- Finding 3: comments/docs fixed; DEBT-010 finished by orchestrator (removed dead `AnimNotify_PlaySound`). `BP_WatchTower` noted.
- Finding 4: `GamepadLookRate` default 36 (x2.5 legacy scale ≈ 90 deg/s).
- Finding 5: `ClientShowDamageIndicator(FVector_NetQuantize CauserLocation)` sends a location instead of the actor.
- Finding 6: playtest item. Crosshair spread now reads `GetMaxSpeed()`. Build passed.
