# T-0027: Team Deathmatch bots (allies and enemies)

| Field | Value |
|---|---|
| Status | todo (needs T-0024) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B4 |
| Machine | Code on Mac or PC. |

## Required changes
1. Bots fill both teams around the human; teammates use team colours and never target allies.
2. Friendly-fire avoidance: don't fire if an ally is in the line of fire; don't throw frags near allies.
3. Some ally bots follow the player loosely and help in their fights; others hold areas.
4. Squad spread: allies avoid stacking in one doorway.
5. Simple callouts (optional): an ally pings a spotted enemy on the minimap or with a short HUD text.

## Acceptance criteria
- [ ] 4 vs 4 (player + 3 allies) plays a full match; allies are useful and never team-kill.
