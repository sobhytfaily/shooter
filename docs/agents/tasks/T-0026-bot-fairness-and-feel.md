# T-0026: Fairness, personality and "fun" pass

| Field | Value |
|---|---|
| Status | todo (needs T-0024) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B3 |
| Machine | Code on Mac or PC. Tuning on PC. |

## Goal
The match feels fair and alive for a single human.

## Required changes
1. **Attack tokens:** at most 2 bots actively shooting the human at once (by difficulty); others reposition, fight
   each other or flank. This is the biggest single factor in fun.
2. Bots fight each other too, so the player isn't the only target.
3. Spawn protection respected; bots don't camp spawn points.
4. Personalities (data): Aggressive (rushes), Tactician (cover, flanks), Sniper (long range, overlooks), Scavenger
   (pickups first). Each bot gets one at spawn.
5. Optional dynamic difficulty (setting, off by default): small aim adjustments if the player is far ahead or behind.
6. Bot names and personality shown in the scoreboard; bots appear in the kill feed normally.

## Acceptance criteria
- [ ] Playtest: a Regular match is winnable but close for an average player; record score margins for 3 matches.
