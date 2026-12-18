# T-0021: Bot controller, perception and spawning

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (opus) |
| Build | orchestrator, on PC |
| Wave | B2 |
| Machine | Code on Mac or PC. Test on PC. |

## Goal
Bots spawn into any game mode, have names, scores and teams, see and hear enemies, and respawn like players.

## Files (write)
New `AI/ShooterAIController.h/.cpp`, new `AI/BotManagerComponent.h/.cpp` (on the game mode), `ShooterGameMode.*`
(hooks only), `ShooterCharacter.cpp` (noise events only), `Weapon.cpp` (noise on fire only).

## Required changes
1. `AShooterAIController`: `bWantsPlayerState = true`, implements `IBotAimInterface`, holds a
   `UAIPerceptionComponent` (sight, hearing, damage) and the State Tree component.
2. Smooth look: override `UpdateControlRotation` to rotate toward the focus point at a capped turn rate from the
   difficulty asset, instead of snapping.
3. `UBotManagerComponent`: reads `FBotMatchSettings`, spawns N bots after match start, names them from a list,
   assigns teams through `AssignTeam`, keeps the count topped up if a bot is removed.
4. Respawn through the existing `RequestRespawn`. Bots must not spawn during warmup or cooldown.
5. Noise: report noise events for gunshots (loud, long range), explosions, footsteps while sprinting (short range)
   and reloading (very short range).
6. Target memory: last known position and time for each perceived enemy; forget after a timeout.

## Acceptance criteria
- [ ] 8 bots spawn in Free For All, show on the scoreboard with names, and respawn after death.
- [ ] A bot turns toward a gunshot it heard and toward an attacker that hit it.

## Worker report
Build: worker, ShooterEditor Win64 Development: Result: Succeeded.
- New `AI/ShooterAIController.*`: `bWantsPlayerState`, `IBotAimInterface` (placeholder `GetBotAimPoint` = focus point or far along view), perception (sight/hearing/damage, all affiliations detected, teams filtered in `IsEnemy`), target memory (`FBotTargetMemory`, pruned every 0.5 s by timer, `MemoryTimeout` 8 s, dead enemies dropped), `UpdateControlRotation` override with capped `TurnRate`. Focus priority: `SetLookOverride` (T-0023) > visible enemy > fresh noise/hit (3 s) > last known position.
- New `AI/BotManagerComponent.*` on `AShooterGameMode` (`BotManager`): on `OnMatchStateSet` InProgress, only if `UBotMatchSubsystem::IsInBotMatch()`, applies the player team preference, then a 0.25 s timer spawns one bot per tick up to `BotCount` (teams + `bFillTeams`: rounded so team sizes match), names from a list, `AssignTeam`, starts at `ChooseSafestStart`. Other states stop the timer. Respawn is the existing elim timer -> `RequestRespawn`; manager restarts any bot left without a pawn.
- `ShooterGameMode.*`: component + one call in `OnMatchStateSet`.
- Noise: `Weapon.cpp AWeapon::Fire` gunshot (loudness 2), `ShooterCharacter.cpp UpdateSprintFootsteps` (0.5), `PlayReloadMontage` (0.2); all `HasAuthority()` only. Hearing range 3000 x loudness.
- Damage: controller binds the pawn's `OnTakeAnyDamage`, records attacker and calls `UAISense_Damage::ReportDamageEvent`.
- Deviation: explosion noise NOT added (projectile files are outside the write set). Add `UAISense_Hearing::ReportNoiseEvent` in the rocket/grenade explode code later. Build.cs already had the modules.
- Left for T-0022: aim error/reaction in `GetBotAimPoint`, TurnRate/perception ranges from difficulty (`SetBotDifficulty` stores it). Left for T-0023: movement, State Tree component (not added), `GetBestTarget`/`GetTargetMemory`/`SetLookOverride`.
- Unverified in editor. Risks: damage sense uses attacker position (knows direction when shot); perception relies on default auto-registration of pawns as sight sources.
