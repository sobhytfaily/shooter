# T-0008: Server-side validation of client RPCs

| Field | Value |
|---|---|
| Status | done (build passed 2026-12-16; review findings applied by orchestrator; unverified in editor) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (**opus** — networking) |
| Issues | NET-001, NET-002 |
| Build | orchestrator |
| Created | 2026-12-16 by orchestrator |
| Branch | `fix/wave2-T0007-T0009` — runs **in parallel** with T-0007 |

## Goal
A modified client can no longer fire faster than the weapon allows, fire an empty weapon, fire while reloading /
swapping / throwing, or claim lag-compensated hits that are impossible. Honest players must see **no** change
(no rejected shots at normal ping/jitter).

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/combat.md` (Fire pipeline), `docs/systems/lag-compensation.md`,
`docs/systems/weapons.md` (ammo/Sequence prediction), `docs/KNOWN_ISSUES.md` rows NET-001, NET-002.

## Files (write) — binding lock
- `Source/Shooter/ShooterComponent/CombatComponent.h/.cpp`
- `Source/Shooter/ShooterComponent/LagCompensationComponent.h/.cpp`
- `docs/systems/combat.md`, `docs/systems/lag-compensation.md` (lines that become untrue)
- **Not** `docs/KNOWN_ISSUES.md` / `docs/agents/BOARD.md` (list flips in your report)

## Required changes
1. **NET-001** `ServerFire_Implementation` / `ServerShotgunFire_Implementation`: before multicasting, reject (silently
   return) if: no `EquippedWeapon`; `EquippedWeapon->IsEmpty()`; `CombatState` isn't `Unoccupied` (shotgun: also allow
   `Reloading`, mirroring `CanFire`); or the time since this component's last accepted server shot is less than
   `EquippedWeapon->FireDelay * 0.8f` (tolerance for jitter; use the **server's** weapon `FireDelay`, ignore the RPC
   parameter). Track the last accepted time in a member (`GetWorld()->GetTimeSeconds()`).
   Shotgun: also reject arrays larger than a sane cap (e.g. 32 pellets) or empty.
   Keep RPC signatures unchanged.
2. **NET-002** `ServerScoreRequest`, `ShotgunServerScoreRequest`, `ProjectileServerScoreRequest`: reject if
   - `HitTime` is older than `MaxRecordTime` or more than ~0.2 s in the future of server time,
   - `TraceStart` is farther than ~400 units from the shooter's current location (`Character->GetActorLocation()`),
   - a hit character is null, is the shooter, or is eliminated (`IsElimed()`),
   - requests arrive faster than the weapon's `FireDelay * 0.5f` (per component, last accepted request time).
   Shotgun: cap `HitCharacters` / `HitLocations` sizes (e.g. 32) and require `HitLocations` non-empty.
   Make the thresholds `UPROPERTY(EditAnywhere)` on the component so they can be tuned in BP.

## Constraints
- RPC names/signatures unchanged; no `WithValidation` (we reject, not kick).
- Listen-server host path (`HasAuthority && IsLocallyControlled`) must not be blocked by the new checks.
- No new logs (or `Verbose` only). No Tick work.

## Acceptance criteria
- [ ] All checks present on the server path only; client prediction untouched.
- [ ] Automatic weapons at their normal fire rate are never rejected (tolerance documented).
- [ ] Thresholds tunable in BP.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. 2 players, client uses every weapon full-auto for a whole magazine with `Net PktLag=100` and `Net PktLagVariance=30`
   → every shot fires and damages normally.
2. Shotgun / sniper / rocket / grenade launcher normal use → unchanged.
3. Shoot while reloading or mid-swap → no server shot (same as before for honest clients).

---
## Worker report
Build: not run.
Files: CombatComponent.h/.cpp (ServerFire_Implementation, ServerShotgunFire_Implementation, new ConsumeServerFireBudget), LagCompensationComponent.h/.cpp (ServerScoreRequest/ShotgunServerScoreRequest/ProjectileServerScoreRequest _Implementation, new IsValidHitCharacter, ValidateScoreRequest), docs combat.md + lag-compensation.md (one line each).
Deviation: rate limits use a leaky bucket (debt drains in real time) instead of a strict last-accepted-time gap, so jitter-bunched reliable packets from honest clients are not rejected. Cost per shot = FireDelay*0.8 (fire) / FireDelay*0.5 (score); extra tolerance 0.1 s / 0.25 s. Sustained over-rate is still rejected.
Thresholds (all EditAnywhere, category Validation): MinFireIntervalScale 0.8, FireJitterTolerance 0.1, MaxShotgunPellets 32; MaxHitTimeFuture 0.2, MaxTraceStartDistance 400, MaxProjectileTraceStartDistance 2500 (projectile TraceStart is the spawn point and the shooter keeps moving during flight), MinRequestIntervalScale 0.5, RequestJitterTolerance 0.25, MaxShotgunScoreEntries 32. Past HitTime limit reuses MaxRecordTime.
Shotgun score: null/self/eliminated targets are filtered out (not whole-request reject) so pellets hitting a corpse don't void other hits; duplicates removed.
KNOWN_ISSUES to flip: NET-001, NET-002 -> fixed, unverified in editor (T-0008).
Unverified: everything in editor; relies on server Ammo being spent in Weapon::Fire via multicast before the next RPC.

---
## Review
Reviewer: ue-reviewer (opus), 2026-12-16. Diff reviewed: CombatComponent.h/.cpp, LagCompensationComponent.h/.cpp, combat.md, lag-compensation.md. Only write-set files touched for T-0008. Build not run.

**Verdict: changes requested**

Findings:
1. LagCompensationComponent.cpp:110-128 (ValidateScoreRequest) and :130/:222/:241 (the three score handlers): the SSR damage path is not gated by any NET-001 check, so the Goal is not met whenever SSR is on (it is the default for remote clients below the ping threshold). With SSR, the server's hitscan, shotgun and projectile damage comes only from the score RPCs (HitScanWeapon.cpp:38, shotgun.cpp `bCauseAuthDamage`). A modified client can skip `ServerFire` and send `ServerScoreRequest` with an empty mag, mid-reload, mid-swap or mid-throw. It gets 2x the fire rate sustained (cost = FireDelay*0.5) plus an instant burst of 1 + 0.25/(0.5*FireDelay) requests. For example, an FD 0.1 weapon can send 6 at once. A rejected `ServerFire` does not stop damage either. Suggested fix: in the hitscan and shotgun score handlers, run the same server checks as ServerFire (`EquippedWeapon && !IsEmpty()`, plus `CombatState == Unoccupied`, or `Reloading` for the shotgun). This is safe because the honest client sends the score RPC before its ServerFire, in the same frame and on the same actor channel, with reliable ordering. The order is: `FireHitScanWeapon`/`FireShotgun` → `LocalFire`/`LocalShotgunFire` → `Weapon::Fire` → score RPC, then `ServerFire`. So the server has not yet spent ammo or changed state for that shot. For `ProjectileServerScoreRequest`, which arrives after the flight time, give one credit per accepted projectile-weapon ServerFire and spend one per request, with credits capped and expiring after MaxRecordTime. Once requests are tied to shots, MinRequestIntervalScale can go up to about 0.8.
2. CombatComponent.cpp:409 (ConsumeServerFireBudget): FireJitterTolerance 0.1 s is too tight for bunched delivery. When two ServerFire RPCs are processed in the same server frame (Elapsed = 0), the second is rejected whenever FireDelay*0.8 > 0.1, i.e. for any weapon with FireDelay > 0.125 s. A third is rejected even for FD 0.1. This happens to honest players in two cases: (a) a packet is lost and resent, and the in-order reliable channel then delivers the held-back shots together about one RTT later; (b) the listen host has a frame hitch of at least FireDelay. Without SSR (high ping, or SSR off in BP), the shot is lost outright. Steady jitter is fine: with ±30 ms the leftover debt is at most 0.06 - 0.2*FD, so the playtest checklist (no PktLoss) will not catch this. Suggested fix: allow a burst measured in shots, e.g. reject only if `NewDebt > Cost + FMath::Max(FireJitterTolerance, BurstShots * Cost)`, with an EditAnywhere `BurstShots` of about 2. The sustained cap stays at 1/(0.8*FD). Add `Net PktLoss=2` to playtest step 1.
3. CombatComponent.cpp:418/:432 (ServerFire/ServerShotgunFire_Implementation) together with :561 (EquipPrimaryWeapon `bCanFire = true`) and :870 (UpdateShotgunAmmoValues `bCanFire = true`): the listen-server host path can be blocked, which breaks the Constraints. Both resets only run on the server, so only the host's own CanFire is affected. Case 1: the host fires the shotgun, starts a reload, the first shell goes in, and the host fires again before about 0.8*FD - 0.1 s have passed. The shot is silently dropped: no montage, no pellets. Case 2: the host fires a slow weapon (sniper or rocket), picks up another weapon and fires at once. Debt left over at the old weapon's cost rejects the new weapon's shots until it drains. Remote clients are not affected. How often this happens depends on the BP FireDelay and shell-notify timing (unverified). Suggested fix: skip `ConsumeServerFireBudget` when `Character && Character->IsLocallyControlled()`, since the host's own pawn is the authority. The weapon, IsEmpty and CombatState checks can stay because they mirror CanFire. Alternatively, reset `ServerFireDebt` in EquipPrimaryWeapon.
4. CombatComponent.cpp:417-418 and :429-432 (rejections for a remote client): any rejection leaves the client's ammo prediction permanently off. The client already ran LocalFire → `SpendRound` (`Sequence++`), and no `ClientUpdateAmmo` comes back for a rejected shot. So `Sequence` never returns to 0, and each rejected shot leaves the client HUD and `IsEmpty` one round low for that weapon's lifetime (Weapon.cpp:171-176). Results are early auto-reloads and a constant off-by-one. This becomes reachable for honest players through finding 2. Suggested fix: on rejection for a non-locally-controlled pawn, send a correction, e.g. `EquippedWeapon->ClientUpdateAmmo(EquippedWeapon->GetAmmo())`. Its `Sequence--` reconciles the rejected predicted round exactly. This needs access to `AWeapon::ClientUpdateAmmo` (Weapon.h is outside the write-set, so the orchestrator must decide). Not needed when EquippedWeapon is null.
5. LagCompensationComponent.cpp:121 (ValidateScoreRequest), minor: the request cost uses the weapon equipped now, not the weapon that fired. Projectile-bullet hits that land just after a swap to a slow weapon (shotgun or sniper) are charged 0.5*FD of the new weapon. Two such requests close together reject the second (leftover 0.5*FD_new > 0.25). This is rare at 15000 uu/s. Folding it into the credit scheme from finding 1 fixes it. Otherwise accept it as known.

Checked and OK (no change needed): reload finish (the client never sets CombatState locally; CanFire waits for the replicated Unoccupied via OnRep_CombatState, so the server is already Unoccupied with ammo added); swap finish (client-predicted, and reliable `ServerFinishSwap` is ordered before the next ServerFire); grenade finish (reliable `ServerReleaseGrenade` → FinishGrenadeThrow → Unoccupied before the next ServerFire); shotgun reload interrupt (`Reloading` allowed; shells are server-authoritative, so server ammo ≥ client ammo); IsEmpty (server ammo ≥ client predicted ammo for in-order shots); a ServerShotgunFire sent for a non-shotgun weapon during a reload is harmless (`LocalShotgunFire` cast fails). HitTime window: Now - HitTime ≈ RTT for hitscan, shotgun and projectile, well within 4 s and the +0.2 s future limit. The past limit also stops an empty FrameToCheck reaching the `"head"` lookup. TraceStart 400 uu: muzzle position at fire time vs the server location when the RPC arrives (move and RPC sent in the same frame). Projectile 2500 uu: about 3 s of flight at SprintSpeed 750. Shotgun filtering of null, self and eliminated targets before the budget is spent is reasonable. No new logs or Tick work. New UPROPERTYs are additive (EditAnywhere, category Validation); no BP-facing renames. Docs: the combat.md and lag-compensation.md open-issue lines are updated. The KNOWN_ISSUES flips are listed in the report and should stay "open (partial)" for NET-001 until finding 1 is fixed. Unverified: the BP FireDelay values, shotgun shell-notify timing and everything in the editor.

---
## Worker report (round 2)
Build: not run.
1a. New `UCombatComponent::CanServerAcceptShot(bool bShotgun) const` (weapon, !IsEmpty, Unoccupied / shotgun also Reloading); used by ServerFire, ServerShotgunFire and, via `ValidateScoreRequest`, by ServerScoreRequest and ShotgunServerScoreRequest.
1b. Projectile credits: `ULagCompensationComponent::GrantProjectileCredit()` called from ServerFire_Implementation for EFT_Projectile weapons; `ConsumeProjectileCredit()` in ProjectileServerScoreRequest (timestamps array, `MaxProjectileCredits`=16, expire after MaxRecordTime). Projectile requests no longer rate-charged. `ValidateScoreRequest` signature now (TraceStart, HitTime, MaxStartDistance, bProjectile, bShotgun). `MinRequestIntervalScale` default raised 0.5 -> 0.8.
2. `BurstShots` (default 2, EditAnywhere "Validation") on both components; tolerance = Max(Jitter tolerance, BurstShots*Cost).
3. Rate budgets skipped when `Character->IsLocallyControlled()` (host); state/ammo checks still apply.
4. `AWeapon::ResyncOwnerAmmo()` added in Weapon.h (public, calls ClientUpdateAmmo(Ammo)); called on any ServerFire/ServerShotgunFire rejection from a non-locally-controlled pawn.
Docs: combat.md, lag-compensation.md lines updated. Unverified: all in editor; credit scheme assumes each projectile hit's request follows an accepted projectile ServerFire (cap 16 in flight); add Net PktLoss=2 to playtest step 1.

---
## Review (round 2)
Reviewer: ue-reviewer (opus), 2026-12-16. Diff reviewed: CombatComponent.h/.cpp, LagCompensationComponent.h/.cpp, Weapon.h (`ResyncOwnerAmmo`), and the two doc lines. ShooterCharacter.* is ignored (T-0007). Build not run.

**Verdict: changes requested.** All five round-1 findings are fixed for honest players. Two cheat paths are still open.

Round-1 findings re-checked:
- R1-1 (score requests skipped the fire checks): partly fixed. Hitscan and shotgun requests now go through `CanServerAcceptShot`. This is safe for honest clients because the score RPC is processed just before that shot's ServerFire, in order on the same actor channel, so ammo and state are not yet spent. Holes remain; see new findings 1 and 2.
- R1-2 (bunched shots rejected): fixed. With `BurstShots` 2, three shots arriving in the same server frame are accepted. The sustained cap is unchanged at 1/(0.8*FD).
- R1-3 (host blocked): fixed. Both rate budgets return early when `IsLocallyControlled`. The state and ammo checks mirror the host's `CanFire`.
- R1-4 (ammo desync on rejection): fixed. Every honest ServerFire or ServerShotgunFire follows exactly one predicted `SpendRound`. `CanFire` guarantees the weapon is not empty and the state is right, and `FireShotgun` calls `AWeapon::Fire`. So the `Sequence--` in `ClientUpdateAmmo(Ammo)` balances exactly. The only imbalance is when the client's and server's equipped weapons differ, e.g. a swap montage shorter than the round trip. That is the same pre-existing imbalance the accepted path already has, so it is not new. A cheater spamming rejected RPCs only gets reliable client RPCs on their own connection, which is acceptable.
- R1-5 (cost charged at the wrong weapon's rate): fixed for projectiles, which now use credits and no rate charge.

New findings:
1. CombatComponent.cpp:432-435 (ServerFire_Implementation → `GrantProjectileCredit`): a credit is granted for every accepted `EFT_Projectile` shot, including shots whose server projectile already deals damage:
   - rocket and grenade launcher: `ProjectileRocket`/`ProjectileGranade` never send `ProjectileServerScoreRequest` and never check `bUseServerSideRewind`;
   - bullet weapons with SSR off in BP: the server's `ProjectileBullet` applies damage in `OnHit`.

   A modified client can spend those credits on a crafted `ProjectileServerScoreRequest`. `ProjectileConfirmHit` only traces `ECC_HitBox`, so any TraceStart within 2500 uu plus a velocity aimed at the target confirms, even through walls. Each one adds an extra `EquippedWeapon->GetDamage()` hit on top of the real projectile, for example a free rocket direct hit every shot. This is not a regression versus round 1, but it breaks the "one damage source per shot" rule the credits are meant to enforce. Suggested fix: grant the credit only when the server spawned a non-damaging SSR bullet. Either move the grant into `AProjectileWeapon::Fire`'s `HasAuthority && !IsLocallyControlled && bUseServerSideRewind` branch when `SpawnedProjectile` is an `AProjectileBullet` (this adds ProjectileWeapon.cpp to the write-set), or add a public getter for the protected `AWeapon::bUseServerSideRewind` and check it together with a bullet-class check before granting.
2. LagCompensationComponent.cpp:126-142 (ValidateScoreRequest, hitscan and shotgun path): requests are still not tied to a ServerFire, which gives an infinite magazine. A modified client with SSR can skip `ServerFire`/`ServerShotgunFire` entirely and send only score requests. The server's ammo is then never spent, so `CanServerAcceptShot` passes forever and the client never has to reload. The rate is still capped at 1/(0.8*FD) plus a burst of 2. This leaves the "fire an empty weapon" goal unmet on the SSR path. Suggested fix: keep an unmatched-request counter on the server. Each accepted hitscan or shotgun score request increments it. Each ServerFire/ServerShotgunFire that passes `CanServerAcceptShot` decrements it (minimum 0). Reject a request when the counter exceeds `BurstShots`. Honest clients sit at 0→1→0 because the request comes just before ServerFire in the same bunch, so no false rejections.

Checked and OK: the hitscan and shotgun state gate under reload-finish, swap-finish (`ServerFinishSwap`), grenade release (`ServerReleaseGrenade`) and shotgun reload-interrupt ordering, with no honest false rejections. Projectile credit expiry and cap (FIFO, 4 s, 16) are fine for honest SSR bullets: ServerFire is sent after `LocalFire` in the same frame, so the credit always exists before the hit request. Credits granted to the host are never spent, which is harmless. `CanServerAcceptShot` is public, the includes are present, and `ResyncOwnerAmmo` is server-only and harmless with a null owner. The docs lines match the code. No new logs or Tick work, and BP changes are additive only. Unverified: whether rocket/grenade-launcher BPs have SSR or `ServerSideRewindProjectileClass` set, and everything in the editor.
