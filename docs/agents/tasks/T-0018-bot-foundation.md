# T-0018: Bot foundation (decouple gameplay from player controllers)

| Field | Value |
|---|---|
| Status | review (code written on the Mac 2026-12-17; not built) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (opus, networking) |
| Build | orchestrator, on the Windows PC (Build.cs change: full rebuild) |
| Wave | B1 (parallel with T-0019, T-0020) |
| Machine | Code on Mac or PC. Build and test on PC. |

## Goal
An AI-controlled `AShooterCharacter` can aim, fire, score, die, respawn and join a team with no
`AShooterPlayerController`, while human play stays exactly the same.

## Read first
`CLAUDE.md`, `docs/design/BOT_MODE_ANALYSIS.md` ("What has to change first"), `docs/systems/weapons.md`,
`docs/systems/game-flow.md`, `docs/systems/lag-compensation.md`.

## Files (write)
`Shooter.Build.cs`, `ShooterComponent/CombatComponent.*`, `ShooterGameMode.*`, `TeamsGameMode.*`,
`CaptureTheFlagGameMode.*`, `ShooterCharacter.*` (cast audit only), `Weapon/ProjectileBullet.cpp`,
`Weapon/HitScanWeapon.cpp`, `Weapon/shotgun.cpp`, new `Interfaces/BotAimInterface.h`.

## Required changes
1. Add `AIModule`, `NavigationSystem`, `GameplayTasks`, `StateTreeModule`, `GameplayStateTreeModule` to the module
   dependencies, and enable the `StateTree` and `GameplayStateTree` plugins in `Shooter.uproject`.
2. **Aim source.** Add `IBotAimInterface` with `FVector GetBotAimPoint() const`. In `CombatComponent`, when the
   pawn's controller is not a `APlayerController`, take `HitTarget` from that interface instead of
   `TraceUnderCrosshairs`. Never deproject the viewport for a non-player pawn. Crosshair and HUD code stays
   player-only.
3. **Scoring.** Change `PlayerEliminated(..., AShooterPlayerController*, AShooterPlayerController*)` to take
   `AController*` in all three game modes and every caller. Read player states from `AController::PlayerState`.
   Kill-feed broadcast still only goes to player controllers.
4. **Teams.** Move team assignment out of `PostLogin` into `void AssignTeam(AShooterPlayerState*)`, called from
   `PostLogin` and available for bots. Keep the current balancing rule.
5. **Damage path for server-owned pawns.** For a pawn that is both authority and locally controlled (host or bot),
   hitscan, shotgun and projectile hits apply damage directly and never send a server-side-rewind request.
6. **Cast audit.** Every `Cast<AShooterPlayerController>` in `ShooterCharacter.cpp` and `CombatComponent.cpp` must be
   null-safe. List any that weren't.
7. `IsLocallyControlled()` is true for AI on the server. Check every branch that uses it for "this is a human with a
   screen" and add `IsPlayerControlled()` where that is what is meant.

## Constraints
No behaviour change for human players. Don't edit `KNOWN_ISSUES.md` or `BOARD.md`.

## Acceptance criteria
- [ ] Builds clean.
- [ ] Possessing a character with a plain `AAIController` (temporary test) does not crash, and a bot kill scores.
- [ ] Two-client PIE: shooting, SSR hits, kill feed and teams behave as before.

## PC steps before building (files not in git)
1. `Shooter.uproject`, `"Plugins"` array: add
   `{ "Name": "StateTree", "Enabled": true }` and `{ "Name": "GameplayStateTree", "Enabled": true }`.
2. `Build.cs` changed: close the editor, regenerate project files, then do a full build (Live Coding can't add modules).

## Playtest checklist (for the user)
1. Two-client PIE, Free For All, listen server: shoot each other with the rifle, shotgun and a projectile weapon. Hits,
   headshots, hit markers, kill marker, kill feed and scores behave as before.
2. Same in Teams: both players get a team at login, team scores count, friendly fire still does 0.
3. Host: weapon pickup prompt, sniper scope, damage indicator and own sounds (2D) still work.
4. Temporary bot test: place a `BP_ShooterCharacter` in the map with Auto Possess AI = "Placed in World", AI Controller
   Class = `AIController`. No crash; shooting it to death works. (It has no player state yet, so it doesn't score;
   that needs `bWantsPlayerState = true` on the bot controller, which is T-0021.)

---
## Worker report
- **Status:** review. Written directly by the orchestrator on the Mac; **not built, unverified in editor**.
- **Changed:**
  - `Shooter.Build.cs`: added `AIModule`, `NavigationSystem`, `GameplayTasks`, `StateTreeModule`, `GameplayStateTreeModule`.
  - new `Interfaces/BotAimInterface.h`: native C++ interface `IBotAimInterface::GetBotAimPoint() const`.
  - `CombatComponent.*`: `IsHumanControlled()` (locally controlled + player controller); tick enabled only for humans.
    `UpdateBotHitTarget()` sets `HitTarget` from the bot's controller at `Fire()` and `LaunchGrenadeNow()` (no per-frame
    work). Sniper-scope widget is human-only.
  - `ShooterGameMode.*`, `TeamsGameMode.*`, `CaptureTheFlagGameMode.*`: `PlayerEliminated` takes `AController*`
    (not a UFUNCTION, so no Blueprint impact). Kill-feed broadcast still player-controller only.
  - `TeamsGameMode.*`: new public `AssignTeam(AShooterPlayerState*)`, same balancing rule, used by `PostLogin` and
    `HandleMatchHasStarted`.
  - `ShooterCharacter.cpp`: `RecieveDamage` passes `Controller` / `InstigatorController` to `PlayerEliminated`; kill
    marker stays human-attacker only.
  - `Weapon/ProjectileBullet.cpp`: damage path uses `AController` (before, a bot's bullets did **no damage** because the
    controller was cast to `AShooterPlayerController`). The SSR claim still requires a player controller.
  - `Weapon/HitScanWeapon.cpp`, `Weapon/shotgun.cpp`: hit markers human-only. Damage path already applied damage
    directly for authority + locally controlled pawns (bots, host): no change needed.
  - `Weapon/ProjectileWeapon.cpp`: no change needed; an authority + locally controlled shooter already spawns the
    non-SSR projectile.
- **Cast audit (item 6):** every `Cast<AShooterPlayerController>` in `ShooterCharacter.cpp` (7) and
  `CombatComponent.cpp` (7) was already null-checked. None needed fixing.
- **`IsLocallyControlled` audit (item 7):** added `IsPlayerControlled()` where a human is meant:
  `BeginPlay` first-person mask/body hide, `HideCameraWhenCharacterClose`, `SetOverlappingWeapon` pickup prompt,
  `Elim` sniper-scope hide, `ClientShowDamageIndicator`, the 2D-vs-3D sound helper (bots would otherwise play 2D sounds
  on the host), Combat tick, sniper scope in `SetAiming`. Left as is on purpose (bots need them): `AimOffset`,
  `UpdateSprint`, reload/grenade owner logic, `ConsumeServerFireBudget` host exemption (bots are server-side),
  first/third-person toggles (input-only).
- **Not done here (files not in git):** enabling the plugins in `Shooter.uproject` (see PC steps above).
- **Docs updated:** `systems/game-flow.md`, `systems/combat.md`, `systems/weapons.md`, `ARCHITECTURE.md`.
- **Notes for T-0021:** the bot controller must set `bWantsPlayerState = true`, implement `IBotAimInterface`, and call
  `ATeamsGameMode::AssignTeam` after spawning in team modes.
