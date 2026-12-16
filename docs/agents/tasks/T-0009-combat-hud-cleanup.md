# T-0009: Combat HUD/null fixes, tick trims, log cleanup

| Field | Value |
|---|---|
| Status | done (build passed 2026-12-16; review findings 1–2 applied by orchestrator; unverified in editor) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-005, BUG-020, BUG-028, BUG-030, PERF-005, PERF-006, PERF-007, PERF-008 |
| Build | orchestrator |
| Created | 2026-12-16 by orchestrator |
| Branch | `fix/wave2-T0007-T0009` |

## Goal
Grenade/shell HUD counts always update, kill feed doesn't leak, one hit marker per hit, no null crashes in combat
HUD code, no empty or needless ticking, no warning-level log spam in hot paths.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/combat.md`, `docs/systems/controller-and-hud.md` (kill feed),
`docs/systems/lag-compensation.md`, `docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Source/Shooter/ShooterComponent/CombatComponent.cpp`
- `Source/Shooter/ShooterHud.cpp`
- `Source/Shooter/ShooterComponent/LagCompensationComponent.cpp`, `Source/Shooter/ShooterComponent/BuffComponent.h/.cpp`
- `Source/Shooter/Weapon.h/.cpp`, `Source/Shooter/Weapon/Projectile.h/.cpp`
- `Source/Shooter/PickUps/PickUp.h/.cpp`, `Source/Shooter/PickUps/PickUpSpawnPoint.h/.cpp`
- `Source/Shooter/ShooterCharacter.cpp` (log lines only), `Source/Shooter/Weapon/HitScanWeapon.cpp` (log line only)
- `docs/systems/*.md` (lines that become untrue)
- **Not** `docs/KNOWN_ISSUES.md` / `docs/agents/BOARD.md` (list flips in your report)

## Required changes
1. **BUG-005** `UpdateHudGerandes`, `UpdateHudSmokeGerandes`, `UpdateShotgunAmmoValues`: fix the inverted lazy init to
   `Controller == nullptr ? Cast<...>(Character->Controller) : Controller`, null-checking `Character`.
2. **BUG-020** `AShooterHud::ElimAnnouncementTimerFinished`: also `ElimMessages.Remove(MsgToRemove)`.
3. **BUG-028** `UCombatComponent::LocalFire`: remove the extra assault-rifle hit marker based on crosshair colour
   (hit-scan weapons already show the marker on an actual hit).
4. **BUG-030** `InterpFov`, `OnRep_CarriedAmmo` (and any other function in CombatComponent.cpp that dereferences
   `Character` unguarded): add null checks.
5. **PERF-005** `TickComponent`: remove the per-tick `ReloadEmptyWeapon()`. Auto-reload must still happen: it already
   runs in `FireTimerFinished`; also call it (owner only) after equipping/swapping to an empty weapon
   (`EquipPrimaryWeapon`, `OnRep_EuippedWeapon`, `FinishSwapWeapons`) and after the server sends ammo (keep
   `PickUpAmmo` behavior). Describe the remaining trigger list in the report.
6. **PERF-006** `ULagCompensationComponent`: only tick on the server (e.g. in `BeginPlay`, disable component tick when
   the owner has no authority).
7. **PERF-007** Disable ticking for `AWeapon`, `AProjectile`, `APickUp`, `APickUpSpawnPoint`, `UBuffComponent`
   (`bCanEverTick = false`, remove the empty `Tick`/`TickComponent` overrides). Blueprints that implement Event Tick
   re-enable ticking automatically — note in the report which of those BPs you could not check.
8. **PERF-008** Remove or demote to `Verbose` the Warning/Log `UE_LOG`s in hot paths: `Weapon.cpp` (ammo/equip/state
   logs), `ShooterCharacter.cpp` (`RecieveDamage` health logs, fall-damage log), `LagCompensationComponent.cpp`
   ("got in function"), `HitScanWeapon.cpp` ("Hit Rewing"). Keep logs in the sessions plugin and menus.

## Constraints
Don't change behavior beyond the listed items. No renames. T-0007 and T-0008 changes are already in these files —
keep them intact.

## Acceptance criteria
- [ ] All 8 items done; auto-reload still works in every case listed.
- [ ] Report lists KNOWN_ISSUES rows to flip and any Blueprint Tick usage that couldn't be verified.

## Playtest checklist (for the user)
1. Throw grenades/smokes and reload the shotgun shell by shell → HUD counts update on host and client.
2. Empty a magazine → auto-reload; pick up/swap to an empty weapon with reserve ammo → auto-reload.
3. Many kills in a row → kill feed lines disappear after ~2.5 s, no buildup.
4. Rifle hit → single hit marker.
5. Pickups, spawn points, projectiles, weapons behave as before (rotating pickups still rotate if their BP does that).

---
## Worker report
**Done (Build: not run — orchestrator builds).**
- CombatComponent.cpp: BUG-005 (`UpdateHudGerandes`, `UpdateHudSmokeGerandes`, `UpdateShotgunAmmoValues` fixed to `== nullptr ?`, Character null-checked); BUG-028 (`LocalFire` extra hit marker removed); BUG-030 (`InterpFov`, `OnRep_CarriedAmmo`, `UpdateCarriedAmmo` null guards); PERF-005 (per-tick `ReloadEmptyWeapon` removed from `TickComponent`).
- Auto-reload triggers now (all owner/locally-controlled only, `Reload()` still guarded by CombatState/bLocallyReloading/CarriedAmmo>0): `FireTimerFinished` (existing), `EquipPrimaryWeapon`, `OnRep_EuippedWeapon`, `FinishSwapWeapons`, `OnRep_CarriedAmmo` (when not the shotgun-end case), `PickUpAmmo` (existing, server). Not covered anymore: weapon becoming empty by non-fire means with no other trigger (e.g. client OnRep of weapon Ammo; Weapon.cpp not changed for this).
- ShooterHud.cpp: BUG-020 `ElimMessages.Remove(MsgToRemove)`.
- LagCompensationComponent.cpp: PERF-006 `BeginPlay` disables tick when owner lacks authority.
- PERF-007: bCanEverTick=false + empty Tick/TickComponent removed (decl + def) in Weapon, Projectile, PickUp, PickUpSpawnPoint, BuffComponent. No C++ subclass overrode them. BP Event Tick usage in BP_ subclasses (Content/BluePrints/Weapon, PickUps, WorldItems, CaptureTheFlag) NOT checked; BPs with Event Tick re-enable ticking automatically, but any BP "Parent: Tick" call node still resolves to AActor::Tick.
- PERF-008: LogTemp Warning/Log demoted to Verbose in Weapon.cpp, ShooterCharacter.cpp (RecieveDamage, fall damage), LagCompensationComponent.cpp, HitScanWeapon.cpp.
- Docs: systems/combat.md (auto-reload triggers), systems/lag-compensation.md (PERF-006).
- KNOWN_ISSUES to flip: BUG-005, BUG-020, BUG-028, BUG-030, PERF-005, PERF-006, PERF-007, PERF-008 -> fixed, unverified in editor (T-0009).
- Risk: OnRep_EuippedWeapon auto-reload may see stale weapon Ammo if the weapon's Ammo replicates after EquippedWeapon; Reload also checks IsFull, and FireTimer/OnRep_CarriedAmmo cover later.

---
## Review

**Verdict:** changes requested

1. CombatComponent.cpp:~946 (FinishSwapWeapons) / :~928 (FinishSwap) - the new `ReloadEmptyWeapon()` in `FinishSwapWeapons` very likely runs while `CombatState` is still `ECS_SwapingWeapons`. `ServerFinishSwap_Implementation` (line ~566) calls `FinishSwapWeapons()` before it sets `Unoccupied`, and the anim-notify order is unverified. `Reload()` requires `Unoccupied`, so it silently does nothing and nothing retries now that the tick is gone. Swapping to an empty weapon with reserve ammo would then not auto-reload. Fix: also call `ReloadEmptyWeapon()` at the end of `FinishSwap()` (locally controlled, after the state reset to `Unoccupied`), or defer it.
2. CombatComponent.cpp:~244 (Fire) - the per-tick safety net is gone and `Fire()` never reloads when `CanFire()` fails on an empty weapon. The remaining triggers are `FireTimerFinished`, equip, `OnRep_CarriedAmmo` and `PickUpAmmo`. An empty weapon is no longer auto-reloaded after a throw or other state change that ends with `Unoccupied` and an empty weapon. Examples: a reload cancelled by a grenade throw, or a reload that was blocked at the moment the last shot was fired. The report lists this only partly. Suggest calling `ReloadEmptyWeapon()` from `FinishReloading`/grenade-finish, or from `Fire()` when the weapon is empty (locally controlled).
3. CombatComponent.cpp:1146 (OnRep_CarriedAmmo) - the new reload trigger runs on every carried-ammo change, including the decrement after a finished reload. The client's weapon `Ammo` is owner-only, replicated on a different actor, and may be stale (empty) at that point. If `CombatState` is already `Unoccupied`, this can start a spurious second reload. It is bounded by the `IsFull` check and the server's state guard, and the old tick had the same stale window, so this is low severity. The `OnRep_EuippedWeapon` stale-ammo risk is already in the worker report. Both are unverified in the editor.
4. CombatComponent.cpp:226 (OnRep_EuippedWeapon) - `IsLocallyControlled()` on a client during the OnRep can be false if the pawn's controller has not replicated yet (for example on respawn). The trigger is then skipped, and the only fallbacks are `OnRep_CarriedAmmo` (which fires only if the value changed) and the next shot. Low severity, unverified.
5. Verified OK:
   - BUG-005: the three lazy-inits are fixed, `Character` is null-checked, and `UpdateShotgunAmmoValues` is guarded by its earlier `Character == nullptr` return.
   - BUG-020: the `Remove` is placed correctly.
   - BUG-028: the extra hit marker is removed.
   - BUG-030: the guards are present.
   - PERF-006: the lag-comp tick is disabled off-authority in `BeginPlay`. The server and listen-server host pawn have authority, so they keep recording. `SaveFramePackage` also checks `HasAuthority`.
   - PERF-007: no C++ subclass or call site references the removed `Tick`/`TickComponent`, and there is no `SetActorTickEnabled` use. `ProjectileMovement` and the other components tick independently of the actor tick.
   - PERF-008: no non-Verbose `UE_LOG` remains in `Weapon.cpp`, `ShooterCharacter.cpp`, `HitScanWeapon.cpp` or `LagCompensationComponent.cpp`.
   - The write set was respected. T-0007 and T-0008 changes are intact.
6. Docs: the KNOWN_ISSUES flips are listed in the report. Please add the `combat.md` auto-reload trigger list once findings 1 and 2 are resolved. Blueprint Event Tick usage in the BP subclasses remains unverified (the worker did not check).
