# T-0019: Navigation and bot hints on all maps

| Field | Value |
|---|---|
| Status | todo |
| Assignee | ue-worker (sonnet) for C++; orchestrator plus user for map editing |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B1 (parallel) |
| Machine | C++ on Mac or PC. **Map work on PC only** (maps are not in git). |

## Goal
Bots can path everywhere a player can go, including ladders, the watch tower and jump-ups, and the maps tell bots
where the good spots are.

## Files (write)
New `AI/BotHintPoint.h/.cpp`, new `AI/ShooterNavLinkProxy.h/.cpp` (if a custom link is needed for ladders),
`Config/DefaultEngine.ini` (navigation settings). Map assets: `ShooterMap`, `Teams`, `CaptureTheFlag`.

## Required changes
1. `ABotHintPoint` actor with a type enum (Cover, SniperSpot, Ambush, PatrolPoint, FlagDefense, Overlook), a facing
   arrow, an optional team, and an editor icon. Bots and EQS query these.
2. Navigation config: agent radius and height matching the capsule, crouch height, runtime generation Static
   (or Dynamic Modifiers Only if doors and moving objects exist).
3. Ladders: smart nav link that makes a bot walk to the ladder, use the existing ladder enter/exit logic, and leave
   at the top. Jump-ups and drop-downs: plain nav links.
4. Map pass (PC): NavMesh Bounds Volume per map, nav links at every ladder, the watch tower and ledges, nav
   modifiers on no-go areas, and 15 to 40 hint points per map.
5. Check with the `P` key in PIE that no playable area is missing navmesh.

## Acceptance criteria
- [ ] Each map has full navmesh coverage; screenshots of the `P` view attached to the report.
- [ ] A test AI ordered to `MoveTo` the top of the watch tower gets there.
