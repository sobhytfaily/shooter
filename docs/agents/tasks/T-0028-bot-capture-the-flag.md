# T-0028: Capture the Flag bots

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (opus) |
| Build | orchestrator, on PC |
| Wave | B4 |
| Machine | Code on Mac or PC. Hint placement on PC. |

## Required changes
1. Team roles assigned by a team brain: Attacker, Defender, Escort, Free. Rebalance when the flag state changes.
2. Attackers grab the enemy flag and run home by the safest path (avoid recently seen enemies).
3. Defenders hold FlagDefense hints, chase the carrier, and touch a dropped flag to return it.
4. Escorts follow and protect their own carrier.
5. Everyone reacts to "our flag taken" and "enemy flag dropped" events.

## Acceptance criteria
- [ ] Bot-only CTF match produces captures for both teams; dropped flags get returned or recaptured.

## Worker report (T-0028)
Files: AI/BotBrainTeam.cpp, AI/BotBrainComponent.h/.cpp (carrier never leaves Roam).
Roles (re-evaluated every 1.2 s from the flag state, so they rebalance automatically): defenders = max(1, bots/3) lowest-rank bots (none when a team has a single bot); attackers fetch the enemy flag (or the dropped one) and equip it via BotEquipOverlappingWeapon; carrier runs to its team AFlagZone, shoots back while running, never fights/chases/fetches; escorts (attackers while a teammate carries) trail the carrier at 300 uu spread by rank; defenders hold a FlagDefense hint (or a random point within 700 uu) near the own flag, chase the enemy carrier (with every even-rank attacker) and touch a dropped own flag to return it. Carrier positions are public knowledge (no perception needed).
Not done: safest-path planning around recently seen enemies. Needs two AFlag (one per team) and AFlagZone per team on the map.
Build: succeeded. Unverified in editor.

