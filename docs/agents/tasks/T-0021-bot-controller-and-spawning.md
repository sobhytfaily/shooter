# T-0021: Bot controller, perception and spawning

| Field | Value |
|---|---|
| Status | todo (needs T-0018) |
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
