# T-0030: Bot performance and debugging tools

| Field | Value |
|---|---|
| Status | todo (needs T-0023) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B3 (parallel) |
| Machine | Code on Mac or PC. Profiling on PC. |

## Required changes
1. Perception and State Tree update at 5 to 10 Hz; EQS time-sliced; aim at full rate only while engaging.
2. Bots far from any human use cheaper updates (significance by distance).
3. Gameplay Debugger category "ShooterBot": state, target, aim error, current hint, personality.
4. Visual Logger entries for decisions (why a target or cover spot was chosen).
5. Console commands: `bot.Add N`, `bot.Kill`, `bot.Freeze`, `bot.Difficulty X`.
6. Profile 12 bots in a packaged Development build: game thread cost for AI under 2 ms.

## Acceptance criteria
- [ ] Profiling numbers in the report; debugger category works in PIE.
