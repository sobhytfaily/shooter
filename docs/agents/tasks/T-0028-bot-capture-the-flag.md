# T-0028: Capture the Flag bots

| Field | Value |
|---|---|
| Status | todo (needs T-0027) |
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
