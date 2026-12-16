# T-0007: Character per-frame cost (+ sprint validation)

| Field | Value |
|---|---|
| Status | done (build passed 2026-12-16; review findings applied by orchestrator; unverified in editor) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | PERF-001, PERF-002, PERF-003, NET-003 |
| Build | orchestrator |
| Created | 2026-12-16 by orchestrator |
| Branch | `fix/wave2-T0007-T0009` — runs **in parallel** with T-0008 |

## Goal
Remove avoidable per-frame work from `AShooterCharacter` without changing what the player sees, and stop the server
trusting the client's sprint flag.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/character.md` (Tick, Camera TPS↔FPS, Movement extras),
`docs/KNOWN_ISSUES.md` rows PERF-001..003, NET-003.

## Files (write) — binding lock
- `Source/Shooter/ShooterCharacter.h`, `Source/Shooter/ShooterCharacter.cpp`
- `Source/Shooter/HUD/ReturnToMainMenu.cpp` (only to notify the character when sensitivity is saved)
- `docs/systems/character.md` (lines that become untrue)
- **Not** `docs/KNOWN_ISSUES.md` / `docs/agents/BOARD.md` (orchestrator-only; list flips in your report)

## Required changes
1. **PERF-001** `Turn` / `LookUp`: stop calling `GConfig->GetFloat` every axis event. Cache the sensitivity in a member,
   load it in `BeginPlay` (locally controlled only is fine), add a public `RefreshMouseSensitivity()` that re-reads it,
   and call it from `UReturnToMainMenu::SaveSensitivity` on the local `AShooterCharacter` (if any). Default stays 1.0.
2. **PERF-002** `HideCameraWhenCharacterClose`: make it change-driven. Compute a small "visibility state" each tick
   (mode: first-person / first-person-scoped-sniper / exiting-first-person / third-person-close / third-person-far, plus
   the current `EquippedWeapon` and `SecondaryWeapon` pointers) and **return early if it equals the last applied state**.
   Cache the extra skeletal-mesh component list once (e.g. in `BeginPlay`) instead of calling `GetComponents` every
   call. Behavior when the state changes must be identical to today, including the FPS→TPS fix (`bExitingFirstPerson`)
   and weapon swaps / pickups while in first person.
3. **PERF-003** `Tick`: remove the per-frame `UpdateHudAmmo()` call. Keep the existing one-time HUD init block and the
   `BeginPlay` call. Verify (and fix inside your write-set if needed) that magazine and carried ammo still reach the HUD
   on: spawn/respawn, pickup, swap, reload, firing, ammo pickup — weapon/combat already push via
   `SetHudWeaponAmmo` / `SetHudCarriedAmmo`; list any path you believe is missing in the report rather than editing
   other files.
4. **NET-003** `ServerSetSprinting_Implementation`: only accept `true` if `CanSprint()` passes on the server; otherwise
   force `bIsSprinting = false` and walk speed. (Replication of `bIsSprinting` will correct the client.)

## Constraints
No renames of BP-visible members (`bIsSprinting`, `SprintSpeed`, `WalkSpeed`, BlueprintImplementableEvents…). No new
logs. Don't touch other files.

## Acceptance criteria
- [ ] No `GConfig` reads in Turn/LookUp; sensitivity changes in the Esc menu apply immediately.
- [ ] `HideCameraWhenCharacterClose` does no work on frames where nothing changed; TPS/FPS/sniper-scope/close-camera
      visuals unchanged.
- [ ] HUD ammo still correct in all listed situations.
- [ ] Server rejects sprint when `CanSprint()` is false.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. Change sensitivity in the Esc menu → mouse speed changes right away; sniper-scope slowdown still works.
2. Toggle V repeatedly, scope the sniper in FPS, back into walls in TPS (camera close) → body/weapon visibility as before.
3. Ammo HUD correct after spawn, shooting, reload, swap 1/2, pickup, ammo pickup, respawn.
4. Sprint while aiming/reloading on a client → you don't sprint (no rubber-banding while normal sprinting).

---
## Worker report
Status: review. Build: not run.

Files changed:
- `ShooterCharacter.h`: added `RefreshMouseSensitivity()` (public), `CachedMouseSensitivity`, change-driven cache members (`LastCameraVisibilityMode`, `LastVisibilityEquippedWeapon/SecondaryWeapon`, `ExtraSkelComps`, `bExtraSkelCompsCached`).
- `ShooterCharacter.cpp`: `BeginPlay` (loads sensitivity, invalidates visibility cache), `Turn`/`LookUp` (use cache), new `RefreshMouseSensitivity`, `Tick` (removed `UpdateHudAmmo`), `HideCameraWhenCharacterClose` (state early-out + cached skel comps), `ServerSetSprinting_Implementation` (`bSprinting && CanSprint()`).
- `HUD/ReturnToMainMenu.cpp`: `SaveSensitivity` calls `RefreshMouseSensitivity()` on the first player controller's `AShooterCharacter` pawn.
- `docs/systems/character.md` updated.

KNOWN_ISSUES rows to flip: PERF-001, PERF-002, PERF-003, NET-003 -> fixed, unverified in editor (T-0007).

Notes / unverified:
- State = {mode, EquippedWeapon, SecondaryWeapon}; the TPS-close distance test still runs each tick (cheap) but visibility writes only happen on change. Anything outside this function that flips mesh visibility/bOwnerNoSee without changing mode/weapons would no longer be re-corrected per frame.
- Ammo HUD paths: weapon pushes via `AWeapon::SetHudAmmo` (SpendRound, AddAmmo, ClientAddAmmo, OnRep_Ammo, OnRep_Owner, equip state), combat via `SetHudCarriedAmmo` (CombatComponent ~648/850/866/1112), `BeginPlay` still calls `UpdateHudAmmo`, Tick init block calls `UpdateCarriedAmmo`. I found no clearly missing path, but swap and respawn-with-existing-HUD are the most worth playtesting; I did not trace the swap carried-ammo path in depth.
- Server `CanSprint()` uses server-side speed (>=10), so a sprint request in the first instant of movement could be rejected until the next state change; client re-requests only on change, so it could stay un-sprinted briefly (replication corrects bIsSprinting to false, and client UpdateSprint will then re-evaluate).

---
## Review

**Verdict: changes requested** (reviewed by ue-reviewer; code not built or run)

1. CombatComponent.cpp:934-936 (FinishSwapWeapons) vs ShooterCharacter.cpp:997-1002 (HideCameraWhenCharacterClose) - regression. Swap changes the Equipped/Secondary pointers early, so the new state is applied once. Later, the swap-finish notify calls `EquippedWeapon->GetWeaponMesh()->SetOwnerNoSee(false)`. The pointers and mode don't change then, so the early-out never re-corrects it. In TPS-close (mode 3) the weapon becomes visible to the owner while the body is hidden. The old per-tick code fixed this on the next frame. Scoped sniper (mode 1) can break the same way if a swap overlaps aiming. The same applies to any other external `SetOwnerNoSee`/`SetVisibility` on weapon meshes (CombatComponent.cpp:216, 577, 934). Fix: add a `ForceVisibilityRefresh()` that sets `LastCameraVisibilityMode = 255`, and call it from the end of FinishSwapWeapons (and from OnRep_EuippedWeapon/EquipWeapon for safety). CombatComponent.cpp is outside this task's write-set, so the orchestrator should schedule it. Alternatively, track `bOwnerNoSee` of the equipped weapon mesh in the state key (cheap, inside the write-set).

2. ShooterCharacter.cpp:330-336 (Tick) - HUD ammo risk after removing UpdateHudAmmo. Weapon::SetHudAmmo (Weapon.cpp:254-268) and OnRep_Owner push the magazine count only if `PlayerCharacter->Controller` is already valid. If the controller is not yet replicated when `OnRep_EuippedWeapon`/`OnRep_Owner` fire on a remote client respawn, the push is silently dropped. SetHudWeaponAmmo's pending-init path only helps when the PC exists but the overlay does not. Before, the per-tick call masked this. The Tick init block only calls `UpdateCarriedAmmo`, not the magazine count. Suggested fix: also call `UpdateHudAmmo()` once in that `!IntializedHud` block. This is cheap, one-shot, and restores the old guarantee. The other paths look covered: SpendRound/AddAmmo/OnRep_Ammo in Weapon, CombatComponent 585-586/648/850/866/942-943/1112, and the pending-init flush at ShooterPlayerController.cpp:698-699. Swap carried-ammo is covered by FinishSwapWeapons:942-943. Unverified in PIE.

3. ShooterCharacter.cpp:1836-1853 (ServerSetSprinting_Implementation) - the server check uses `bIsCrouched`. The client's uncrouch arrives via unreliable CMC moves, while ServerSetSprinting is a reliable RPC and can arrive first. A player who uncrouches and sprints in the same moment can be spuriously rejected, which means a 0.5 s stall plus a speed snap. The aiming/reload checks don't have this race. They go through reliable RPCs on the same channel, or the server is authoritative. Suggested change: drop the `bIsCrouched` condition from the server-side check (add a param or a separate server variant). Crouch-sprint is only a cheat of minor value. Minor.

4. ShooterCharacter.h:125-128 - `SprintRetryBlockedUntil` is declared public and is not a UPROPERTY. Move it to private. `ClientSprintRejected` as Reliable is OK. Rejections are rate-limited to about 2/s by the 0.5 s block and the server-side `bSprinting && !bAllowed` condition, so there is no spam. Unreliable would also be enough. Minor.

5. ShooterCharacter.cpp:1855-1863 (ClientSprintRejected_Implementation) - correct for the owning client. Setting `bIsSprinting=false` locally covers the case where the server value didn't change and so wouldn't replicate. A late RPC can cancel a newer legitimate sprint, but the retry after 0.5 s recovers. Remote-client rubber-banding: the client raises MaxWalkSpeed before the server does (pre-existing). A rejected sprint therefore causes a short correction. This is acceptable, and it is not a regression from NET-003. The listen-server host path (`HasAuthority`) never calls the RPC and is unaffected.

6. Verified OK, no action:
   - Transitions: the FPS/FPS-scoped/exiting/TPS-close/TPS-far state machine matches the old branches. Entering FPS applies on the next tick after `inFirst=true` (the Tick block runs after Hide, as before). Exiting applies mode 2 on the first frame, then mode 3/4 once `inFirst=false` (ShooterCharacter.cpp:450-454). The Changefov timing is preserved.
   - Respawn creates a new actor, and BeginPlay resets the cache. The dead `IsLocallyControlled() && inFirst` call at :275 is unchanged.
   - Sensitivity: SaveSensitivity (the only writer) refreshes the first local player's pawn. BeginPlay reads on all instances (one-time, fine). The sniper-scope multiplier is intact. The comment about "not gated on IsLocallyControlled" is fine.
   - Write-set respected (ShooterCharacter.h/.cpp, ReturnToMainMenu.cpp, character.md). The `UPROPERTY` TObjectPtr cache members are non-BP, so there is no Blueprint-safety concern. `CanSprint()` keeps its BlueprintPure signature.

7. Docs: character.md still says the server accepts sprint only "if `CanSprint()` passes". Update it to `CanSprintState()` (no speed check) plus the ClientSprintRejected / 0.5 s retry block. KNOWN_ISSUES: flip PERF-001, PERF-002, PERF-003 and NET-003 only after findings 1-2 are addressed (or keep them "fixed, unverified").
