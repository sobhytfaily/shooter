# T-0018: Bot foundation (decouple gameplay from player controllers)

| Field | Value |
|---|---|
| Status | todo |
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
