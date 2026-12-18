# T-0024: Combat tactics (movement, cover, retreat)

| Field | Value |
|---|---|
| Status | review |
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

## Worker report (T-0024)
Files: AI/BotBrainTactics.cpp (new), AI/BotBrainComponent.h/.cpp (Cover state appended; strafe changes), AI/BotDifficulty.h/.cpp (RetreatHealthFraction 0.15/0.25/0.30/0.35, CoverChance 0.15/0.3/0.45/0.55, FlankChance 0.05/0.15/0.25/0.35).
Behaviour: Cover state = go to a spot the enemy has no line of sight to (Cover hint points first, else 8 random navmesh samples), crouch, pre-aim the enemy's last spot, shoot if seen, reload, then peek (chase last known). Triggers: nearly empty mag (x2 chance) or just hit, cooldown 4-5 s. Retreat = Cover mode farther from the enemy (700-2500 uu) when health < difficulty threshold; stays until health >= 60 % or 14 s, retry cooldown 10 s. Flank: every 8 s of a fight, FlankChance to make wide lateral moves (700-1100 uu) for 6 s at 900-2800 uu. Crouch-peek (20 %) beyond 1500 uu, jump (6 %) under 700 uu. Preferred range per weapon (shotgun 200-650, SMG 300-1300, pistol 300-1200, sniper 1500-4000, rocket 800-2500, GL 700-2200, rifle uses PreferredMin/MaxRange).
Deviations: no EQS assets (pure C++ as ordered); "sprint between cover" is just sprint while moving to cover.
Build: succeeded. Unverified in editor.

