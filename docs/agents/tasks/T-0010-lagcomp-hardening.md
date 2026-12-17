# T-0010: Lag-compensation hardening (crash + remaining cheat paths)

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (**opus** — networking/anti-cheat) |
| Issues | **BUG-033 (S1)**, NET-008 (score-request side), NET-009, NET-010, BUG-034, PERF-009, PERF-010, BUG-036 |
| Build | orchestrator |
| Wave | 3a (parallel with T-0011, T-0013–T-0017) |

## Goal
The server can't be crashed by a score request, and a modified client can no longer rewind further than its real
ping, hit through walls, fake projectile trajectories, inflate shotgun pellets, or double-dip damage when SSR is off.
Honest players see no change.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/lag-compensation.md` (incl. "Server validation"),
`docs/systems/weapons.md` (projectile spawn matrix), `docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Source/Shooter/ShooterComponent/LagCompensationComponent.h/.cpp`
- `Source/Shooter/Weapon.h` (add a public `bool UsesServerSideRewind() const` getter only)
- `Source/Shooter/Weapon/shotgun.h` (add a public `GetNumberOfPellets()` getter only — T-0011 also uses it)
- `Source/Shooter/Weapon/ProjectileWeapon.cpp`
- `docs/systems/lag-compensation.md`

## Required changes
1. **BUG-033 (crash):** `ConfirmHit` / `ProjectileConfirmHit` return a miss when the frame has no character or no
   boxes; `MoveBoxes` / `ResetHitBoxes` / `InterpBetweenFrames` use `Find()` instead of `operator[]`.
2. **NET-010:** reject hitscan/shotgun/projectile score requests if the shooter's weapon has SSR off.
3. **NET-008:** shotgun score requests: cap `HitLocations` at the shotgun's pellet count.
4. **NET-009:**
   - Bound `HitTime` to `Now − (server-measured RTT of the shooter's connection + margin)` instead of the full
     `MaxRecordTime` (keep `MaxRecordTime` as the hard ceiling; margin `EditAnywhere`).
   - Projectile credits store `TraceStart`, `InitialVelocity` and the firing weapon (set in `AProjectileWeapon::Fire`
     where the credit is granted). `ProjectileServerScoreRequest` must match a credit within a tolerance and use the
     **stored** values (and the stored weapon's damage) for the rewind.
   - Add a world-occlusion check: after a confirmed hitbox hit, a `ECC_Visibility` trace from `TraceStart` to the impact
     point must not be blocked by world geometry (ignore pawns/hitboxes).
5. **BUG-034:** `UnmatchedScoreRequests` expires (e.g. store timestamps, drop entries older than ~1 s).
6. **PERF-009:** stop deep-copying a TMap per character per tick (`MoveTemp` into the list, or a fixed ring buffer).
7. **PERF-010:** in `AProjectileWeapon::Fire`, only warn on authority when the projectile class is null.
8. **BUG-036 (verify first):** if the server's SSR bullet is visible to its own shooter (who already has a cosmetic
   bullet), make it not relevant to the owner. Report what you found.

## Constraints
Do not edit `docs/KNOWN_ISSUES.md` or `docs/agents/BOARD.md` (orchestrator-only); list flips in your report.
RPC signatures unchanged. Host never rate-limited. No new Warning logs. Don't touch CombatComponent (T-0011).

## Acceptance criteria
- [ ] No `operator[]` on hit-box maps; empty/too-old frames are misses, never crashes.
- [ ] Each listed cheat path closed; tolerances `EditAnywhere` under **Validation**.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. 2 players, `Net PktLag=100`, `Net PktLagVariance=30`, `Net PktLoss=2`: client uses every weapon; all honest hits land.
2. Shoot a player the instant they respawn → no crash.
3. Shoot someone standing just behind a wall corner from the client → no hit through the wall.

---
## Worker report
Build: not run (orchestrator builds).
Files: LagCompensationComponent.h/.cpp, Weapon.h (`UsesServerSideRewind() const`), shotgun.h (`GetNumberOfPellets() const`, public),
ProjectileWeapon.cpp (`Fire`), docs/systems/lag-compensation.md.
- BUG-033: Confirm* functions return miss on null character / empty HitBoxInfo / missing head box; Find() in MoveBoxes, ResetHitBoxes, InterpBetweenFrames; FFramePackage fields now default-initialised.
- NET-010: `ValidateScoreRequest` rejects hitscan/shotgun when weapon SSR is off.
- NET-008: shotgun pellets truncated to `GetNumberOfPellets()`.
- NET-009: HitTime age bound = min(MaxRecordTime, PlayerState ping + `HitTimePingMargin` 0.2); `FProjectileCredit` stores start/velocity/weapon, granted in `AProjectileWeapon::Fire`; `ProjectileServerScoreRequest` matches within tolerance and uses stored values + stored weapon damage; `IsOccludedByWorld` ECC_Visibility check on every confirmed hit (pawns skipped).
- BUG-034: `UnmatchedRequestTimes` with 1 s expiry replaces the counter. PERF-009: MoveTemp into history. PERF-010: warning only if authority.
- BUG-036: verified present, NOT fixed (needs Projectile.h/.cpp, outside write-set): server SSR bullet is replicated, owner = shooter, no relevance override, so the owning client sees it plus its cosmetic bullet. Suggest `AProjectile::IsNetRelevantFor` returning false for the owner's connection when the bullet is the SSR server bullet (flag is server-side only, fine for relevance).
- Caveats: projectile occlusion is a straight line (arcing shots may be falsely rejected; verify gravity of ProjectileBullet is small); ping-based age bound relies on PlayerState ping being fresh.
- KNOWN_ISSUES flips: BUG-033, NET-008 (score-request side), NET-009, NET-010, BUG-034, PERF-009, PERF-010 -> fixed, unverified in editor (T-0010). BUG-036 stays open (needs Projectile.h/.cpp).

---
## Review

**Reviewer:** ue-reviewer (opus), 2026-12-17. Diffed `a835f94..working tree` for the write-set; other wave-3a edits
(CombatComponent T-0011, Projectile.* T-0015) read for interactions only.

**Verdict: changes requested**

Met: BUG-033 (all `operator[]` on hit-box maps gone; empty/too-old frames, missing `"head"` box, and zero-length
interpolation give a miss), NET-010 (hitscan/shotgun rejected when server `bUseServerSideRewind` is off, and that flag is
server-authoritative; projectile requests can only be paid for by a credit, and credits come only from the SSR
branch), NET-008 (score request truncated to `GetNumberOfPellets()`), PERF-009, PERF-010, the new `Validation`
tunables are `EditAnywhere`, getters added only, RPC signatures unchanged, host not rate-limited. The ping bound uses
`APlayerState::GetPingInMilliseconds()`. I checked the UE 5.7 source: on the server this is `ExactPing`, a 4-second
average of the RTT the server itself measures (`UNetConnection` -> `APlayerController::UpdatePing`, capped at
1.1 s), so the client can't simply report a fake value.

Findings (most severe first):

1. **High — honest projectile hits lost under sustained fire.** `LagCompensationComponent.cpp:202`
   (`ConsumeProjectileCredit`) takes the *oldest* credit that is within tolerance. 300 uu of start difference and 25 %
   of velocity (about 14 degrees) are wide enough that every bullet in a spray matches. Once one bullet misses, its
   credit stays (up to 4 s / 16 credits). Each later hit claim then spends the previous bullet's credit and rewinds
   along that bullet's trajectory, so the result is a miss or the wrong body part. This breaks playtest item 1 for
   automatic projectile weapons. Suggested change: pick the credit with the smallest normalised error (start distance
   / StartTolerance plus velocity error / VelocityTolerance), and optionally prefer credits whose
   `Time + |Impact - TraceStart| / speed` is closest to `HitTime`.

2. **High — occlusion check can be blocked by the shooter's own in-flight bullets.**
   `LagCompensationComponent.cpp:226-233` (`IsOccludedByWorld`) ignores only the shooter pawn, the hit character and
   other pawns. `AProjectile::CollisionBox` blocks `ECC_Visibility` (`Projectile.cpp:22`). When a projectile claim
   arrives (about one RTT after impact), the server's SSR copy of that same bullet, plus any later bullets from an
   automatic weapon, are flying along the same line from the muzzle to the target. Grenades and rockets in the line
   are also counted as "world". All of these reject honest hits (projectile and hitscan). Suggested change: treat any
   `AProjectile` as non-occluding (skip and re-trace, the same as pawns), or trace object types
   `WorldStatic`/`WorldDynamic` with projectiles excluded. Also, the loop gives up after 4 skipped actors and treats
   that as not occluded (fail-open). That is acceptable but should be commented.

3. **Medium — expiring `UnmatchedRequestTimes` brings back score-only shooting (regression from the T-0008 fix).**
   `LagCompensationComponent.cpp:151` (`ValidateScoreRequest`) drops unmatched entries after 1 s whether or not the
   client ever fired. A modified client that sends only `ServerScoreRequest` and never `ServerFire` now gets up to
   `ceil(BurstShots)+1` = 3 hits per second, still limited by the fire-rate bucket. Those hits spend no server ammo and
   send no `MulticastFire`, so other players get no tracer or sound. For slow weapons whose `FireDelay` is at least the
   1 s lifetime (sniper, pistol), that is unlimited and invisible. The old counter blocked this permanently. Suggested
   change: do the expiry only in `NoteServerShot` (`:168`). That means an accepted `ServerFire` first drops entries
   older than `UnmatchedRequestLifetime` (lost or rejected shots) and then pops one. An honest client recovers on its
   next accepted shot; a client that never fires never drains.

4. **Medium — hitscan/shotgun occlusion can be bypassed with a crafted `TraceStart`.** `ValidateScoreRequest` only
   requires the client's `TraceStart` to be within `MaxTraceStartDistance` (400 uu) of the shooter's actor. A cheater
   behind a corner or a thin wall can put `TraceStart` up to 400 uu sideways, past the cover, and the occlusion trace
   then starts on the far side. Playtest item 3 only holds for unmodified clients. Suggested change: also trace
   `ECC_Visibility` from the shooter's server-side eye or actor location to the claimed `TraceStart` (same
   pawn/projectile skip rules), or reduce `MaxTraceStartDistance` to about 150 uu.

5. **Low — straight-line occlusion for arcing projectiles.** `ProjectileConfirmHit` uses
   `PredictProjectilePath`, which runs with world gravity because no `OverrideGravityZ` is set. The arc lies above the
   straight chord, so a long shot fired over the top of low cover can be rejected. The worker already noted this
   caveat; it is acceptable if bullet gravity is small (BP `ProjectileGravityScale` unverified). A better check would
   trace the `PathResult.PathData` segments up to the impact on `ECC_Visibility`.

6. **Low — `HitTime` bound when ping is new or rising.** `:127`: `ExactPing` is a 4 s average updated once per
   second. It is 0 until the first recalculation, and on the server `CompressedPing` is 0 unless
   `bShouldUpdateReplicatedPing` is set. In that case the bound falls to `HitTimePingMargin` (0.2 s), so clients
   above about 200 ms lose hits for roughly the first second after joining, and during a sudden ping spike until the
   average catches up. Suggested change: when `RoundTrip <= 0`, use `MaxRecordTime` (or a larger floor such as
   0.5 s), and consider a margin that scales with ping (for example `RTT * 1.5 + margin`). Unverified in the editor.

7. **Low — close-range velocity tolerance.** For a strafing remote shooter, the server muzzle trails the client muzzle
   by about 50-100 uu, and both shots aim at the same `HitTarget`. Within about 300 uu of the target the angle between
   them can pass the 25 % (about 14 degree) velocity tolerance, so an honest point-blank claim finds no credit.
   Unverified; watch for it in playtest item 1 and widen the tolerance if seen.

8. **Docs — the BUG-036 note is out of date.** `docs/systems/lag-compensation.md` (Hardening section) says BUG-036 is
   "found, NOT fixed". T-0015 has since added `AProjectile::IsNetRelevantFor` (`Projectile.cpp:179`), which hides
   SSR server bullets from the shooter's own connection; that logic looks correct. The orchestrator should reword this
   paragraph and decide whether BUG-036 is closed under T-0015.

Interactions checked, no problems: T-0011 `ServerShotgunFire` cap and `NoteServerShot` pairing are consistent. The
T-0015 `CachedInstigatorController` change does not touch credits. The host's projectiles grant no credits and apply
damage directly.

KNOWN_ISSUES (orchestrator): BUG-033, NET-008 (score-request side), NET-010, PERF-009, PERF-010 -> fixed (T-0010,
unverified in editor). NET-009 -> partial until findings 1, 2 and 4 are fixed. BUG-034 -> keep open until finding 3 is
fixed, because the current fix re-opens score-only shooting. BUG-036 -> see finding 8.

## Orchestrator fixes after review (2026-12-17)
- Finding 1: `ConsumeProjectileCredit` now spends the closest credit (normalized start + velocity error), not the oldest.
- Finding 2: `IsOccludedByWorld` skips `AProjectile` actors as well as pawns (up to 8 skips).
- Finding 3: stale `UnmatchedRequestTimes` expire only inside `NoteServerShot` (accepted shot), not in `ValidateScoreRequest`.
- Finding 4: hitscan/shotgun requests need a clear line from the shooter's server `GetPawnViewLocation()` to the claimed `TraceStart`.
- Finding 6: when the server-measured ping still reads 0, the HitTime window falls back to `MaxRecordTime`.
- Findings 5 and 7: left as playtest watch items (documented in lag-compensation.md). Finding 8: doc fixed.
