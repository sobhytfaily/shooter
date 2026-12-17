# T-0019: Navigation and bot hints on all maps

| Field | Value |
|---|---|
| Status | review (C++ written on the Mac 2026-12-17; not built; map work on PC) |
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

## PC steps (not in git)
1. `Shooter.uproject`: same two plugin lines as T-0018 (StateTree, GameplayStateTree) if not added yet.
2. `Config/DefaultEngine.ini` — navigation (check the capsule in `BP_ShooterCharacter` first; values below assume
   radius 42, half height 96, crouched half height 60):
   ```
   [/Script/NavigationSystem.RecastNavMesh]
   AgentRadius=42.0
   AgentHeight=192.0
   AgentMaxStepHeight=45.0
   AgentMaxSlope=44.0
   RuntimeGeneration=Static

   [/Script/NavigationSystem.NavigationSystemV1]
   bAutoCreateNavigationData=True
   ```
   Use `RuntimeGeneration=DynamicModifiersOnly` instead if a map has doors or moving blockers.
3. Per map (`ShooterMap`, `Teams`, `CaptureTheFlag`): NavMesh Bounds Volume over the playable area; press `P` and
   fix gaps. One `ShooterNavLinkProxy` per ladder and the watch tower: left point on the floor in front of the ladder,
   right point on the floor at the top, then Smart Link → "Copy End Points from Simple Link", direction Both Ways.
   Plain `NavLinkProxy` for jump-ups/drop-downs. Nav Modifier Volumes (NavArea_Null) on no-go areas. 15–40
   `BotHintPoint`s per map (arrow = look direction; set Team on CTF flag-defense hints).

## Playtest checklist
1. `P` in PIE on each map: green everywhere a player can walk, links show as arcs at ladders/ledges.
2. Temporary test: an `AIController`-possessed character with a Blueprint `AI MoveTo` to a hint on the watch tower:
   it walks to the ladder, climbs, steps off at the top. Also climbing back down.

---
## Worker report
- **Status:** review. Written by the orchestrator on the Mac; **not built, unverified in editor**. Branch
  `feat/T-0019-bot-navigation` (from `plan/bot-mode`).
- **Changed:** new `AI/BotHintPoint.h/.cpp` (`EBotHintType`, team filter, weight, crouch, enabled, facing arrow,
  editor billboard, static `GetHintsOfType`; no tick, not replicated). New `AI/ShooterNavLinkProxy.h/.cpp` (ladder
  smart link, see `systems/character.md`). `Shooter.Build.cs`: same AI module line as T-0018 (needed for
  `NavLinkProxy`; identical text so the merge is clean).
- **Not done here:** `DefaultEngine.ini` and all map work (not in git) — exact values and steps above.
- **Risks:** the climb assumes the bot can rise in flying mode next to the ladder without being blocked by geometry
  at the top; if it sticks, raise `TopOvershoot` per link. Ladder overlap volumes (`BP_Ladder`, watch tower) may end
  the ladder state early; the link re-applies `SetIsOnLadder(true)` every update until the climb ends.
