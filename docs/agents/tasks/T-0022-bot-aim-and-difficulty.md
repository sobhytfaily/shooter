# T-0022: Aim model and difficulty presets

| Field | Value |
|---|---|
| Status | todo (needs T-0021) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B2 |
| Machine | Code on Mac or PC. Tuning on PC. |

## Goal
Bots miss the way people miss. Difficulty changes how they play, not just their health.

## Files (write)
New `AI/BotDifficulty.h/.cpp` (a `UPrimaryDataAsset`), new `AI/BotAimComponent.h/.cpp`, `AI/ShooterAIController.cpp`
(wiring only).

## Required changes
1. `UBotDifficulty` fields: reaction time range, initial aim error (degrees), error decay per second while
   tracking, minimum error, turn rate, vision range and cone, error added for target speed, burst length and pause
   per weapon type, grenade chance, uses cover, strafes, hearing multiplier.
2. Presets: Recruit, Regular, Veteran, Elite.
3. `UBotAimComponent` produces the aim point every tick:
   - Reaction delay before the first shot on a new target.
   - Error that starts wide and shrinks while the target stays visible; resets on losing sight.
   - Aims for the chest; head only at Elite with a chance.
   - Leads moving targets for projectile weapons using projectile speed and gravity (rocket, grenade launcher).
   - Extra error when the bot itself is moving or jumping, less when crouched or aiming down sights.
4. Fire control: hold for automatics in bursts, tap for semi-auto and sniper, sniper only fires when error is small.
5. Debug draw (console variable `bot.DebugAim 1`): current error cone and aim point.

## Acceptance criteria
- [ ] Measured over 50 engagements against a strafing player: Recruit hits about 15% of shots, Elite about 45%.
  Record the numbers in the report.
