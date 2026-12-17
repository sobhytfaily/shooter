# T-0024: Combat tactics (movement, cover, retreat)

| Field | Value |
|---|---|
| Status | todo (needs T-0022, T-0023) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B3 |
| Machine | C++ on Mac or PC. EQS assets on PC. |

## Goal
Fights against bots feel like fights against people: they move, use cover, and don't fight to the death at 5 HP.

## Required changes
1. Strafing while firing (left/right with random timing), occasional crouch and jump-peek, sprint between cover.
2. Preferred range per weapon (shotgun close, rifle mid, sniper far); bots move to their weapon's range.
3. EQS queries (assets on PC, contexts in C++): nearest cover that blocks line of sight to the target, flank position,
   retreat position away from known enemies. Use `ABotHintPoint` Cover hints first.
4. Reload behind cover when possible; swap to the secondary when the primary is empty mid-fight.
5. Retreat when health is low (threshold by difficulty) and come back after regen.
6. Pre-aim corners where the target was last seen; peek instead of walking out.

## Acceptance criteria
- [ ] Playtest notes show bots strafing, using cover and retreating. No bot runs into walls in a loop.
