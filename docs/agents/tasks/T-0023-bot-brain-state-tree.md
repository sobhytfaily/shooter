# T-0023: Bot brain v1 (State Tree)

| Field | Value |
|---|---|
| Status | todo (needs T-0021) |
| Assignee | ue-worker (sonnet) for C++ tasks; State Tree asset on PC |
| Reviewer | ue-reviewer (opus) |
| Build | orchestrator, on PC |
| Wave | B2 |
| Machine | C++ on Mac or PC. **State Tree asset editing on PC only.** |

## Goal
A full loop that makes a Free For All match playable: roam, notice, fight, chase, search, back to roaming.

## Files (write)
New `AI/StateTree/` folder with C++ State Tree tasks, conditions and evaluators. Asset `Content/AI/ST_Bot` (PC).

## Required changes
1. Evaluators: current target (best perceived enemy by threat and distance), own health and ammo, has line of sight.
2. Tasks (C++): `MoveToLocation`, `MoveToHint` (by hint type), `EngageTarget` (aim and fire through
   `UBotAimComponent`), `ChaseLastKnown`, `SearchArea` (look around 3 to 5 points near the last known spot),
   `Reload`, `SwapWeapon`.
3. States: Roam (patrol hints and pickups) → Engage → Chase → Search → Roam. Higher-priority interrupts: being shot,
   hearing combat nearby.
4. Bots must never stand still in the open for more than about 2 seconds while in combat.

## Acceptance criteria
- [ ] A 10-minute Free For All with 8 bots: no bot stuck for more than 10 seconds, every bot gets kills.
