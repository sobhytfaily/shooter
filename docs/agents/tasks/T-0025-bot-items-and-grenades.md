# T-0025: Pickups, weapon choice and grenades

| Field | Value |
|---|---|
| Status | todo (needs T-0023) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B3 |
| Machine | Code on Mac or PC. |

## Goal
Bots compete for the map like players: they grab better weapons, go for ammo and health, and use grenades well.

## Required changes
1. Item value scoring: weapon tier list, need-based value for ammo and health, distance and danger cost.
2. Bots path to map weapons and racks; they know rack respawn times (60 s) and time their return.
3. Equip logic uses the same server functions as players (equip, swap, drop).
4. Grenades: throw at a target behind cover, at 2+ grouped enemies, or at a camper; frag only when no teammate is
   near the target. Smoke grenades to cover a retreat or a flag run. Use the existing hold/release flow.
5. Bots don't waste grenades: cooldown per bot, and the chance comes from the difficulty asset.

## Acceptance criteria
- [ ] Bots upgrade from the starting weapon within about the first minute, and throw grenades at sensible targets.
