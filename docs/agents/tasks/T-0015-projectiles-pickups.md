# T-0015: Explosion kill credit & pickup robustness

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-067, BUG-068 |
| Build | orchestrator |
| Wave | 3a (parallel) |

## Goal
Grenades/rockets/bullets still deal damage and give kill credit after their thrower dies; pickups work when you're
already standing on the spawn, aren't wasted, and spawn points never die.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/weapons.md` (Projectiles), `docs/systems/pickups-animation-misc.md`,
`docs/KNOWN_ISSUES.md` rows BUG-067, BUG-068.

## Files (write) — binding lock
- `Source/Shooter/Weapon/Projectile.h/.cpp`, `Source/Shooter/Weapon/ProjectileBullet.cpp`,
  `Source/Shooter/Weapon/ProjectileGranade.cpp`, `Source/Shooter/Weapon/ProjectileRocket.cpp` (only if it uses the controller)
- `Source/Shooter/PickUps/*`
- `docs/systems/weapons.md` (Projectiles section only), `docs/systems/pickups-animation-misc.md`

## Required changes
1. **BUG-067:** cache a `TWeakObjectPtr<AController>` for the instigator's controller in `AProjectile::BeginPlay` (server)
   and use it in `ExplodeDamage` and bullet damage when the instigator pawn is gone. Keep self-damage behavior.
2. **BUG-068:**
   - `AAmmoPickUp`: only consume (Destroy) when ammo was actually added (weapon type tracked and not at max).
   - `APickUp`: after binding the overlap, check `GetOverlappingActors` once so a player standing on the spawn picks it up.
   - consume-once guard against double overlap.
   - `APickUpSpawnPoint`: if the spawn fails, restart the timer.

## Constraints
Shared docs in wave 3a (`game-flow.md`, `weapons.md`, `controller-and-hud.md`) are **orchestrator-only**: list the doc changes in your report instead of editing them. Same for `docs/KNOWN_ISSUES.md` and `docs/agents/BOARD.md`.
Don't touch `ProjectileWeapon.cpp` (T-0010) or `CombatComponent` (T-0011) — if `PickUpAmmo` needs to return whether
ammo was added, report it as a follow-up instead.

## Acceptance criteria
- [ ] Items done; report lists KNOWN_ISSUES rows to flip and any follow-up needed in CombatComponent.

## Playtest checklist (for the user)
1. Throw a grenade and die before it explodes → it still damages and the kill counts for you.
2. Stand on an empty pickup spawn until it respawns → you pick it up without moving.
3. Walk over ammo for a weapon type you're full on → it stays.

---
## Worker report

---
## Review

### Worker report (T-0015)
Build: not run (orchestrator).
- BUG-067: `AProjectile` caches `TWeakObjectPtr<AController> CachedInstigatorController` in `BeginPlay` (server); new `GetFiringController()` (live controller, else cache) used by `ExplodeDamage` (grenade/rocket) and by `AProjectileBullet::OnHit` as fallback when `OwnerCharacter->Controller` is null. ProjectileGranade/Rocket needed no change. Self-damage unchanged. Limit: bullet path still needs the owner chain (`GetOwner()`) to resolve a character; if the weapon/character actor is fully destroyed, bullet damage is still skipped.
- BUG-068: `APickUp::BindOverlapTimerFinished` checks `GetOverlappingActors(APawn)` once after binding; `bConsumed` flag (protected) guards double overlap; `AAmmoPickUp::OnSphereOverlap` returns if consumed/non-authority and only consumes for a character with a combat component; `APickUpSpawnPoint::SpawnPickUp` restarts the timer when spawn fails/no classes.
- NOT done: "only consume when ammo actually added" - `CarriedAmmoMap`/`MaxCarriedAmmo` are private. Follow-up in CombatComponent (T-0011): make `PickUpAmmo` return `bool` (true if tracked type and below max, ammo added), then in `AmmoPickUp.cpp` set `bConsumed`/`Destroy()` only on true (TODO comment marks the spot).
- KNOWN_ISSUES: flip BUG-067 -> fixed, unverified in editor (T-0015); BUG-068 -> partially fixed (full after PickUpAmmo bool follow-up).
- Doc changes for orchestrator: weapons.md Projectiles: mention cached instigator controller / `GetFiringController()` so explosions and bullets credit the thrower after death. pickups-animation-misc.md already updated by me.
- Unverified in editor: all of it. Initial-overlap call passes empty hit result/null OtherComp to `OnSphereOverlap`.

### Reviewer verdict (ue-reviewer)
**Verdict: changes requested** (minor; see 1-2)

1. `ProjectileBullet.cpp:~50-75 (OnHit)` - the BUG-067 bullet fix only helps while `OwnerCharacter` still resolves via `GetOwner()` (weapon -> character). On death the weapon is typically dropped and its Owner cleared, so `OwnerCharacter` is null and the new fallback is never reached; bullet damage/kill credit is still lost for in-flight bullets. Worker acknowledged the limit. Suggest resolving the controller without the character: if `OwnerCharacter` is null and `HasAuthority()`, apply damage with `GetFiringController()` (hitscan/SSR parts still need the character). Unverified.
2. `AmmoPickUp.cpp:~22 (OnSphereOverlap)` - still consumes unconditionally (known/accepted; BUG-068 stays "partially fixed" until `PickUpAmmo` returns bool).
3. `PickUp.h/.cpp (bConsumed)` - base `APickUp::OnSphereOverlap` never sets `bConsumed`; only `AAmmoPickUp` does. Any other C++ subclass must set it itself. Not a problem today (`OnSphereOverlap` is a non-BP `UFUNCTION()`, so BP subclasses cannot override it). Optional: note in the header comment.

Confirmed OK:
- Kill credit: `GetFiringController()` returns the live controller, else the cache. A respawned player keeps the same controller, so credit goes to the right one. There is no stale pawn deref (`GetInstigator()` is null-checked, the weak ptr is validated). `ExplodeDamage` is server-only. Self-damage is unchanged, since the instigator is still passed and damaged by the radial call as before.
- Initial overlap: the timer is only set when `HasAuthority()`, so this path is server only. `GetOverlappingActors` runs after the bind, so the initial check is the only path for already-overlapping actors. The `bConsumed` and `IsActorBeingDestroyed` checks stop a second consume within the loop and against a later BeginOverlap. `AAmmoPickUp` also returns early on `bConsumed`.
- Spawn point: `StartPickUpTimer` uses `SetTimer` on the same handle, which replaces any pending timer, so no duplicate pickups. `OnDestroyed` is bound only on successful spawn. Failure or an empty class list now retries.
- Write set: only the files in the task lock changed. The docs edit is in the allowed file. `weapons.md`, KNOWN_ISSUES and BOARD are correctly left to the orchestrator.
- No Blueprint-visible API changes, no new tick, no logging.
