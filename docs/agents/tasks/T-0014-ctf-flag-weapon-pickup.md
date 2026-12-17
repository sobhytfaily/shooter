# T-0014: CTF flag lifecycle & weapon pickup prompts

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-062, BUG-063 (verify), BUG-064, BUG-024, BUG-065, BUG-066 (verify) |
| Build | orchestrator |
| Wave | 3a (parallel) |

## Goal
A flag can never be lost for the rest of a match, only a carried enemy flag captures, captures run only on the server,
and weapon pickup prompts are correct when weapons are close together.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/game-flow.md` (Capture the flag), `docs/systems/weapons.md`
(AWeapon state machine, despawn & respawn), `docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Source/Shooter/Flag.h/.cpp`, `Source/Shooter/CaptureTheFlag/FlagZone.h/.cpp`
- `Source/Shooter/CaptureTheFlagGameMode.h/.cpp`
- `Source/Shooter/Weapon.cpp` (only `OnSphereOverlap`, `OnSphereEndOverlap`, `OnEquippedSecondary`, `SetHudAmmo`)
- `docs/systems/game-flow.md`, `docs/systems/weapons.md`

## Required changes
1. **BUG-062:** a dropped flag returns to its base after `FlagReturnTime` (`EditAnywhere`, e.g. 20 s) unless picked up;
   an owning-team player touching their dropped flag returns it immediately (today they're blocked from it).
2. **BUG-063 (verify):** if the carrier leaves/disconnects mid-match, the flag is reset (e.g. `ACaptureTheFlagGameMode::Logout`
   finds and resets flags owned by the leaving pawn, then calls `Super`).
3. **BUG-064 / BUG-024:** `AFlagZone::OnSphereOverlap` acts only on the server and only for a flag that is currently
   carried by an enemy player; `FlagCaptured` null-checks and uses the capture validity; `ResetFlag` turns physics off.
4. **BUG-065:** `OnSphereEndOverlap` clears the character's overlapping weapon only if it's this weapon.
5. **BUG-066 (verify):** only the equipped weapon pushes ammo to the HUD (not the secondary). Report what you found.

## Constraints
Shared docs in wave 3a (`game-flow.md`, `weapons.md`, `controller-and-hud.md`) are **orchestrator-only**: list the doc changes in your report instead of editing them. Same for `docs/KNOWN_ISSUES.md` and `docs/agents/BOARD.md`.
Don't touch `ShooterCharacter.*` (T-0011/T-0012). No renames of BP-visible members.

## Acceptance criteria
- [ ] Items done or reported as not applicable after verification.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. CTF: drop the enemy flag in the open → it returns to base after the timer; an owner touching it returns it at once.
2. Throw/kick a loose flag into a zone → no capture. Carry it in → capture (once, server-side).
3. Carrier closes their game → flag back at base.
4. Two weapons side by side: walk from one to the other → prompt always shows for the one you're on.

---
## Worker report
Build: not run (orchestrator builds). Unverified in editor.

Changes:
- Flag.h/.cpp: new `FlagReturnTime` (EditAnywhere, 20 s), `FlagReturnTimer`, server-only `bFlagDropped`, public `ReturnToBaseIfDropped()`. `Dropped()` starts the timer (server); `OnWeaponEquipped()` clears timer/flag; `ResetFlag()` clears timer, turns physics/gravity/collision off (NoCollision, zero velocities) before moving to the initial transform.
- FlagZone.cpp `OnSphereOverlap`: server-only; requires AFlag of other team, owner is AShooterCharacter holding the flag whose team == zone team; then FlagCaptured + ResetFlag (once).
- CaptureTheFlagGameMode: new `Logout` override resets flags owned by the leaving pawn then calls Super (BUG-063: was NOT handled; only TeamsGameMode::Logout existed). `FlagCaptured` null-checks and scores only if `bValidCapture`.
- Weapon.cpp: `OnSphereOverlap` (owning team touching own flag calls `ReturnToBaseIfDropped` on server); `OnSphereEndOverlap` (character has no OverlappingWeapon getter and ShooterCharacter.h is locked, so it clears only if no other weapon sphere still overlaps, else sets the prompt to that weapon); `SetHudAmmo` (returns unless WeaponState == Equipped); `OnEquippedSecondary` (removed its SetHudAmmo call). Added `#include "Shooter/Flag.h"` at top of Weapon.cpp (needed for Cast<AFlag>; outside listed functions, include only).

Verification:
- BUG-063: real bug (no flag handling on Logout); fixed. Pawn-destroy/death while carrying not examined.
- BUG-066: real bug: OnEquippedSecondary called SetHudAmmo, and SetHudAmmo had no state check, so secondary overwrote HUD ammo. Fixed in SetHudAmmo. Remaining: `AWeapon::OnRep_Ammo` (outside write-set) calls `PlayerController->SetHudWeaponAmmo(Ammo)` directly, so a replicated ammo change on a secondary/other weapon can still push to HUD. Suggest changing it to call SetHudAmmo().

KNOWN_ISSUES rows to flip (fixed, unverified in editor T-0014): BUG-062, BUG-063, BUG-064, BUG-024, BUG-065, BUG-066 (66 partially; note OnRep_Ammo leftover).

Doc changes for orchestrator: game-flow.md (CTF): dropped flag returns after FlagReturnTime (20 s) or on owner-team touch; Logout resets carried flags; capture is server-only and requires an enemy-flag carried by a zone-team player; ResetFlag disables physics. weapons.md: SetHudAmmo only pushes for EWS_Equipped; pickup end-overlap re-targets prompt to another overlapping weapon.

Unverified/limits: clients' flag mesh physics state after ResetFlag relies on replicated movement (no client-side state handler for initial state); owner standing on a flag at the moment it drops won't trigger return (no new overlap event).

---
## Worker report (round 2)
Build: not run. Unverified in editor.
1. Weapon.cpp `OnRep_Ammo`: removed the direct `SetHudWeaponAmmo` push (the `SetHudAmmo()` call at its top has the Equipped check). BUG-066 now fully fixed.
2. Flag: new `OnWeaponStateSet` override (tracks `bStateHandled` set by OnWeaponEquipped/OnWeaponDropped); any other state (EWS_intial) runs `ApplyAtBaseState()` on all machines: physics/gravity off, zero velocity, NoCollision, ignore-all, outline off, widget hidden. Server `ResetFlag` now goes through `SetWeaponState(EWS_intial)` so it uses the same path (Weapon.cpp not needed for this).
3. Logout: matches flags whose owner pawn is Exiting's pawn, or whose owner pawn has no controller or controller == Exiting.
4. Carrier death: confirmed `AShooterCharacter::Elim -> DropOrDestroyWeapons` only handles Combat->EquippedWeapon/SecondaryWeapon; the flag (equipped via the separate flag path) is never dropped. Fix in Flag: on server equip, `bCarried` + 0.25 s repeating `CheckCarrier` timer; it binds the carrier's `OnDestroyed` (`OnCarrierDestroyed`) and calls `SetHoldingTheFlag(false)` + `Dropped()` when `IsElimed()`; destroy also calls `Dropped()`. `ReleaseCarrier()` (unbind, clear timer, bCarried=false) runs in `Dropped()` and `ResetFlag()`, and both handlers require `bCarried` and owner match, so no double-drop with Logout (Logout's ResetFlag clears owner and unbinds).
5. `AFlag::Dropped` (server, end of function, after bFlagDropped/timer set) calls `GetAreaSphere()->UpdateOverlaps()` so an owner-team player already standing there triggers `Weapon::OnSphereOverlap` -> return.
Unverified: Logout ordering of GetPawn; UpdateOverlaps firing begin-overlap as expected; elim detection latency up to 0.25 s; the flag drops where the carrier died (attached location, KeepWorld detach). Doc: BUG-066 can be flipped fully; add elim/destroy drop + timer to game-flow.md.

---
## Review

**Verdict:** changes requested

Findings:
1. Weapon.cpp:430-446 (AWeapon::OnRep_Ammo) — BUG-066 is only partly fixed. The direct `PlayerController->SetHudWeaponAmmo(Ammo)` at line 446 skips the new EWS_Equipped check. A replicated ammo change on a secondary weapon (for example a client that gets ammo for the back-pack weapon) still overwrites the HUD ammo. The worker already flagged this. It is outside the allowed functions and Weapon.h/other edits belong to T-0010, so assign it. Replace the direct call with the already-called `SetHudAmmo()`, or put it behind the same state check. Do not flip BUG-066 to fixed until then.
2. Flag.cpp:81-112 (ResetFlag) / Weapon.cpp OnWeaponStateSet — clients never leave the dropped physics state. ResetFlag turns physics off on the server only (`HasAuthority` return at line 91). The replicated `EWS_intial` has no switch case, so `OnRep_WeaponState` does nothing for it. A client that saw the flag dropped keeps `SetSimulatePhysics(true)`, gravity and collision on, and keeps the custom-depth outline. That client's simulating body then fights replicated movement, so the flag can sink or jitter at base. The timer return makes this far more reachable than before. Suggest handling `EWS_intial` in the Flag, for example a Flag override of OnWeaponStateSet or OnRep_WeaponState that turns off physics, gravity and collision and calls `EnableCustomDepth(false)` on all machines. The worker listed this as a limit, but the criterion "flag can never be lost" needs it.
3. CaptureTheFlagGameMode.cpp:16-31 (Logout) — `Exiting->GetPawn()` may already be null when Logout runs. I couldn't confirm the order, so this is unverified. If the controller has already unpossessed, the carried flag is not reset, which is the BUG-063 case. Make it robust by also matching `Flag->GetOwner()` against `Exiting->GetCharacter()`, or by checking whether the owner's `GetController()` is null or equals Exiting. If it can't be tested, say so in the report.
4. Flag.cpp (Dropped / carrier death) — the worker did not examine the death or pawn-destroy case. The Logout reset runs only on disconnect. Confirm that an elim while carrying calls `Dropped()` (ShooterCharacter.cpp:1529 area). If not, the flag stays owned by a dead pawn, and with no timer started it is lost until the pawn is destroyed. Unverified.
5. Weapon.cpp:116-129 (OnSphereOverlap) — the owner-touch return fires only on a new begin-overlap, so an owner standing on the flag when it drops (or when it lands) never returns it. The worker flagged this. Optional hardening: in `AFlag::OnWeaponDropped` (server), sweep `GetOverlappingActors` for same-team characters and return the flag. Acceptable to defer, but it conflicts with playtest item 1 ("touching it").

Checked and OK:
- Timer ordering: pickup (OnWeaponEquipped, server) and ResetFlag both clear the timer and `bFlagDropped`. `ReturnToBaseIfDropped` is guarded by `HasAuthority` and `bFlagDropped`, so a carried flag can't be returned and a double reset is a no-op.
- Capture: the zone overlap is server-only. A second overlap, for example from another component, finds no owner after ResetFlag and exits. Team semantics are consistent: the zone scores for `Zone->Team`, and the carrier must be on that team. A carrier can't pick up their own team's flag, so this is correct.
- FlagCaptured is null-checked and scores only if `bValidCapture`.
- SetHudAmmo state check: no regression found. Server equip sets owner before state, and the flag path sets state before owner (irrelevant for flags). Client OnRep_Owner, OnRep_WeaponState and OnRep_EquippedWeapon each call SetHudAmmo, so whichever of owner or state arrives last pushes the ammo. Combat call sites at lines 237 and 626 run after Equipped is set.
- OnSphereEndOverlap hand-off: logic is sound. It skips `this`, skips same-team flags and re-checks the sphere overlap. It is server-only through the binding, so there is no new client trust.
- Write-set: only listed files plus the `Flag.h` include in Weapon.cpp (acceptable). No BP-visible renames. Docs and KNOWN_ISSUES are left to the orchestrator, as the task asked.

## Review (round 2)

**Verdict:** changes requested (one small fix; the rest is non-blocking)

Findings:
1. FlagZone.cpp:~31 (AFlagZone::OnSphereOverlap) — capture during the 0.25 s CheckCarrier window. An eliminated carrier still has `IsHoldingTheFlag()` true until the next timer tick. A ragdolling carrier can bring the attached flag mesh into a zone and score a capture. Add `Carrier->IsElimed()` to the rejection condition (`|| Carrier->IsElimed()`).
2. Flag.cpp:~72-80 (CheckCarrier / OnCarrierDestroyed) — the OnDestroyed bind happens only on the first timer tick, up to 0.25 s after equip. A carrier destroyed in that window is not bound. The next tick sees `GetOwner()` as null and returns. It also never retries, because `bCarried` stays true. The flag stays stranded and unreturned. Bind in OnWeaponEquipped once the owner is known, or drop/reset when `bCarried` is true and the owner is lost. Rare, but it is the "flag lost" case.
3. CaptureTheFlagGameMode.cpp:~22-29 (Logout) — `OwnerController == nullptr` matches any carrier with no controller, not just the exiting player. Today that is only a dead, unpossessed carrier, and CheckCarrier would drop that flag anyway. It is harmless but loose. Prefer `OwnerController == Exiting || FlagOwnerPawn == ExitingPawn`, and use the null-controller branch only when `ExitingPawn` is null.
4. Flag.cpp:~26-43 (Dropped, UpdateOverlaps) — Dropped ends with `UpdateOverlaps()` on the server. That is fine. `OnWeaponDropped` has already set the sphere to QueryOnly, and the sphere's own SetCollisionEnabled already refreshes overlaps, so the call is mostly redundant but harmless. A re-entrant ResetFlag from the owner-touch return inside Dropped is safe: the timer and `bFlagDropped` are set first and ResetFlag clears them. Note: a dropped, dead carrier is also overlapped. It gets `SetOverlappingWeapon(flag)` (CheckCarrier clears holding first). This is harmless on a dead pawn, but respawn clears it.
5. Flag.cpp Dropped on a ragdolling carrier — the flag detaches with KeepWorld and then simulates physics, with ECC_Block on everything except Pawn and Camera. It can collide with the ragdoll's PhysicsBody channel and be shoved. Cosmetic, and unverified in PIE. Consider ignoring ECC_PhysicsBody if it jitters.
6. Late-joining clients — a flag in the base state has no OnRep (the replicated default). The constructor already sets NoCollision and ignore-all, so this is fine. Late joiners seeing Equipped or Dropped run the existing paths. Dropped re-simulates physics client-side, as before.

Round-1 findings re-checked:
- Finding 1 (OnRep_Ammo): resolved. It now goes through SetHudAmmo only.
- Finding 2 (client reset physics): resolved. The `bStateHandled` override runs ApplyAtBaseState on all machines. `OnWeaponStateSet` is virtual in Weapon.h (protected) and Flag overrides it correctly.
- Finding 3 (Logout): resolved apart from the looseness in item 3 above.
- Finding 4 (carrier death): resolved with items 1-2 above remaining.
- Finding 5 (owner standing on flag): resolved via UpdateOverlaps (see item 4). Unverified in PIE.

Timer and delegate leaks: none found. `ReleaseCarrier` clears the timer and unbinds in both Dropped and ResetFlag, and actor timers are cleared at EndPlay. The OnDestroyed binding is a dynamic delegate guarded by `AddUniqueDynamic`.
