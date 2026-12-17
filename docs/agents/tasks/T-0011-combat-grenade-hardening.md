# T-0011: Combat & grenade server hardening, stuck-state fixes

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (**opus** — networking) |
| Issues | NET-011, BUG-037, BUG-038, BUG-039, BUG-040, BUG-041, BUG-042, BUG-043 (verify), PERF-011, NET-006, NET-008 (ServerShotgunFire side) |
| Build | orchestrator |
| Wave | 3a (parallel). Uses `Ashotgun::GetNumberOfPellets()` added by T-0010 — build after both. |

## Goal
Grenades can't be spammed or thrown by dead/disabled players, reload can't get stuck, the server never accepts shots
from eliminated players, and fire/aim buttons can't get stuck "pressed".

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/combat.md` (Fire pipeline, Reload, Grenades hold/release),
`docs/systems/character.md` (input, death), `docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Source/Shooter/ShooterComponent/CombatComponent.h/.cpp`
- `Source/Shooter/ShooterCharacter.cpp` (only: grenade/fire/aim input handlers, `MulticaseElim`, `DropOrDestroyWeapons`)
- `docs/systems/combat.md`

## Required changes
1. **NET-011:** `ServerLunchGernade` / `ServerLunchSmokeGernade` must no longer be callable RPCs that spawn freely —
   move the spawn code into a private non-UFUNCTION helper used by `SpawnGrenade`; remove the RPCs (check nothing
   else calls them, incl. BP — they aren't BlueprintCallable). `ServerThrowGernade` / `ServerThrowSmokeGernade` require
   `Unoccupied`, an equipped weapon, not holding the flag, not eliminated/disabled.
2. **BUG-037:** grenade press handlers (character + combat) refuse when disabled/eliminated. On elim, cancel any held
   grenade (clear hold flags/timer, hide attached grenade, stop trajectory). `ServerReleaseGrenade` rejects if eliminated.
3. **BUG-038:** block grenade and swap while `bLocallyReloading`; clear `bLocallyReloading` when the reload montage is
   no longer playing (`FinishSwap`, `ThrowGernadeFinish`, `OnRep_CombatState(Unoccupied)`).
4. **BUG-039:** `CanServerAcceptShot` rejects eliminated/disabled shooters; `DropOrDestroyWeapons` nulls
   `EquippedWeapon`/`SecondaryWeapon` (check every user handles null).
5. **BUG-040:** `PickUpAmmo` on the server must not run the owner reload path for remote pawns — let the owner react
   via `OnRep_CarriedAmmo` (already a trigger); server-side only for the locally controlled host.
6. **BUG-041:** server-side max grenade hold (`EditAnywhere`, e.g. 5 s): auto-release (spawn) when exceeded; make sure a
   consumed grenade always either spawns or is refunded.
7. **BUG-042:** `FireButtonReleased` / `AimButtonReleased` always clear the pressed/aim state, even when holding the
   flag or disabled (skip only the action).
8. **BUG-043 (verify):** check the swap montage notifies; if the server never runs `FinishSwapWeapons`, call it from
   `FinishSwap` on authority. Report what you found.
9. **NET-008:** `ServerShotgunFire` caps pellets at `Ashotgun::GetNumberOfPellets()`.
10. **PERF-011:** Combat component ticks only when locally controlled (enable on possession changes).
11. **NET-006:** `MulticastFire` / `MulticastShotgunFire` → Unreliable (they are cosmetic + server already applied
    authority work before multicasting — verify server-side `LocalFire` doesn't depend on the multicast arriving).

## Constraints
Do not edit `docs/KNOWN_ISSUES.md` or `docs/agents/BOARD.md` (orchestrator-only); list flips in your report.
No renames of BlueprintCallable notify functions. Keep T-0007/T-0008 validation and the grenade hold/release design.

## Acceptance criteria
- [ ] All items done or explicitly reported as not applicable after verification.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. Client: press R then immediately G or 2 → can still fire afterwards.
2. Hold a grenade and die → no grenade spawns from the corpse; can throw normally after respawn.
3. Hold fire, pick up the flag, release fire, drop the flag → no auto-fire.
4. Full-auto fire as client with packet loss → no missing tracers/sounds on the shooter's own screen.

---
## Worker report

---
## Review

### Worker report (T-0011)
Build: not run (orchestrator builds after T-0010; uses `Ashotgun::GetNumberOfPellets() const`).
Files: `CombatComponent.h/.cpp`, `ShooterCharacter.cpp` (GernadeButtonPressed, SmokeGernadeButtonPressed, MulticaseElim, DropOrDestroyWeapons, AimButtonReleased, FireButtonReleased), `docs/systems/combat.md`.
Done: all 11 items. NET-011 (RPCs removed -> private `SpawnGrenadeProjectile`; throw RPCs validated; rejected throw -> new `ClientCancelGrenade` Client RPC so owner doesn't stay stuck); BUG-037 (+ new public `CancelGrenade()` called in MulticaseElim); BUG-038 (`ClearStaleLocalReloading`, `ShouldSwapWeapons` false while `bLocallyReloading`); BUG-039; BUG-040; BUG-041 (`MaxGrenadeHoldTime`=5 s, refund on failed spawn/elim via `RefundGrenade`); BUG-042; BUG-043; NET-008; PERF-011 (via `ReceiveControllerChangedDelegate`, since Character possession hooks are outside the write-set); NET-006.
Verification:
- BUG-043: `FinishSwap` only set state on authority and never ran `FinishSwapWeapons`; only the client-only `ServerFinishSwap` path did. Server relies on a BP notify that may not tick for non-local pawns. Fixed: authority `FinishSwap` calls `FinishSwapWeapons` if not already done (`bSwapAttachDone`, reset in `SwapWeapon`). BP notify setup itself not inspectable from C++.
- NET-006: server `ServerFire` -> `MulticastFire` executes locally on the server synchronously, and `LocalFire` runs the weapon's authority work there; remote clients only get cosmetics. Safe as Unreliable.
Notes: `Destroyed()` no longer destroys a dropped weapon at match end (EquippedWeapon now null after elim) - minor. Sniper-scope hide in MulticaseElim now also fires when EquippedWeapon already null. MulticaseElim path unchanged otherwise.

### Reviewer verdict (T-0011) — ue-reviewer (opus)
**Verdict: approve** (the follow-ups below are all low severity; none blocks the build or the playtest checklist)

Checked against `a835f94`: only write-set files touched for this task (`CombatComponent.h/.cpp`, `ShooterCharacter.cpp` in the allowed functions, `docs/systems/combat.md`). The grenade hold/release design is unchanged: `ThrowGernade` -> `StartGrenadeHoldTimer` (GrenadeHoldPoseTime), `ReleaseGrenade` -> `ResumeGrenadeMontage(GrenadeReleasePlayRate)`, `LunchGernade` -> `LaunchGrenadeNow`. Traced all 11 items:
- NET-011: `ServerLunch*` are removed and nothing else references them in Source. `SpawnGrenadeProjectile` is private, has no UFUNCTION, and is reached only from `SpawnGrenade`, which checks authority. `ServerThrow*` validate state, weapon, flag, elim and disabled. OK.
- BUG-037: press is gated in both the character and the component. `CancelGrenade` runs from `MulticaseElim` on every machine. On the server it refunds and returns to Unoccupied, so a late `ServerReleaseGrenade` is rejected by the state check. I traced host release-before-notify, remote release-in-flight and remote holding: no grenade spawns from the corpse. On sim proxies `OnRep_CombatState(Unoccupied)` runs `AttachActorToRightHand` with an already-null `EquippedWeapon` (same component bunch), so it does nothing. OK.
- BUG-038/040/042/043, NET-008 (cast of `uint32`, 0 cap for non-shotgun = reject), PERF-011 (UE 5.7 `APawn::NotifyControllerChanged` broadcasts the delegate from PossessedBy/UnPossessed/OnRep_Controller; the BeginPlay check covers OnRep before BeginPlay), NET-006 (a server-side NetMulticast runs locally and synchronously, so authority work in `LocalFire` does not depend on delivery). OK.
- Nulling `EquippedWeapon`/`SecondaryWeapon` in `DropOrDestroyWeapons`: every user in ShooterCharacter.cpp, ShooterAnimInstance and LagCompensationComponent null-checks. `OnRep_EuippedWeapon`/`OnRep_SecondaryWeapon` ignore null. OK.

Findings (by severity):
1. CombatComponent.cpp:1280 (ServerReleaseGrenade_Implementation) — low/medium. The release is rejected when `getDisabledGameplay()` is true, but `bGrenadeHeld`, the state and the max-hold timer are left alone. A remote owner who releases right after cooldown starts has already moved to Unoccupied locally (`LaunchGrenadeNow` -> `FinishGrenadeThrow`). The server then stays in `ECS_ThrowingGernade` for up to `MaxGrenadeHoldTime`, and `GrenadeMaxHoldTimerFinished` (:1331, which has no disabled check) auto-throws the grenade anyway, during cooldown. The host is inconsistent with this: `LaunchGrenadeNow` (:1260) -> `SpawnGrenade` spawns while disabled. — Suggested change: either reject only on elim (the spec asked for elim only; the throw was accepted before the disable), or on a disabled reject do a full cancel: `RefundGrenade` + `FinishGrenadeThrow()`.
2. CombatComponent.cpp:1331/1357 (GrenadeMaxHoldTimerFinished / ClientCancelGrenade) — low, race. On a remote auto-throw the replicated `CombatState=Unoccupied` can reach the owner before the `ClientCancelGrenade` RPC, because property and RPC ordering is not guaranteed. The owner is then Unoccupied with `bGrenadeHeld` still true and can press G again. `ThrowGernade` starts a new throw, the server accepts it and consumes a grenade, then the late `ClientCancelGrenade` cancels the new local throw. The server holds that grenade until the next 5 s auto-throw. — Suggested change: refuse a new press while `bGrenadeHeld` is still set (`GrenadeButtonPressed`/`SmokeGrenadeButtonPressed`/`ThrowGernade`/`ThrowSmokeGernade`: `if (bGrenadeHeld) return;`). Normal release and cancel both clear it, so legitimate throws are not affected.
3. CombatComponent.cpp:527 (SetAiming) and ShooterCharacter.cpp:1441 (MulticaseElim) — low, cosmetic, unverified (depends on BP). `ShowSnipeScopeWidget(false)` now also fires when `EquippedWeapon == nullptr`: on every aim release with no weapon, and at elim with a non-sniper weapon if the null `EquippedWeapon` replicates before the multicast. If `BP_ShooterCharacter`'s ShowSnipeScopeWidget plays a zoom-out animation or sound unconditionally, the player gets a stray zoom-out. — Suggested change: track whether the scope is actually shown (e.g. a `bSniperScopeShown` flag) and hide only when it is.
4. ShooterCharacter.cpp:1497 (Destroyed) — info. The worker already noted this. Because `EquippedWeapon` is now null after elim, a corpse destroyed after the match leaves InProgress no longer destroys its dropped weapon. Alive pawns are unaffected. Also by design: hitscan or shotgun shots and score requests from an already-eliminated shooter are now rejected (`CanServerAcceptShot`), so trade kills whose RPC arrives after the shooter's death no longer count. Acceptable per BUG-039; mention it in the playtest notes.
5. CombatComponent.cpp:1357 (ClientCancelGrenade_Implementation) — info. When the server rejected `ServerThrow*` because it was not Unoccupied (e.g. Reloading), the owner forces its local state to Unoccupied while the server is still Reloading. This briefly desyncs until the server's next state change (server shots are rejected in the meantime). It is still better than the old stuck-in-Throwing behaviour, so no change is required.
6. Task file — process. The worker report was written under `## Review` instead of `## Worker report`. KNOWN_ISSUES rows to flip (orchestrator): NET-011, BUG-037, BUG-038, BUG-039, BUG-040, BUG-041 (fixed apart from finding 1), BUG-042, BUG-043, PERF-011, NET-006 -> fixed. NET-008 -> ServerShotgunFire side done; the LagComp side belongs to T-0010.

Acceptance criteria: all items done or verified (met). KNOWN_ISSUES flips are only implied by the issue IDs in the worker report; listed explicitly above.

## Orchestrator fixes after review (2026-12-17)
- Finding 1: `ServerReleaseGrenade` now rejects only when eliminated (not when gameplay is disabled), matching the host path and the max-hold auto-throw.
- Finding 2: `ThrowGernade` / `ThrowSmokeGernade` refuse a new press while `bGrenadeHeld` is still set.
- Findings 3-5: left as is (cosmetic / by design); playtest note: shots from an already-eliminated shooter no longer count (no trade kills via late RPCs).
- Follow-up from T-0015: `PickUpAmmo` returns bool; `AAmmoPickUp` is consumed only when ammo was added. A full player standing on it must step off and on again after spending ammo.
- Build passed.
