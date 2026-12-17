# T-0029: Bots in online matches (optional)

| Field | Value |
|---|---|
| Status | todo (needs T-0026) |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (opus, networking) |
| Build | orchestrator, on PC |
| Wave | B5 |
| Machine | Code on Mac or PC. Online test on PC with two machines. |

## Required changes
1. Host option "Fill with bots" in the host menu: keeps the match at a target player count.
2. When a human joins, a bot leaves (between its deaths, not mid-fight); when a human leaves, a bot joins.
3. Bots are marked as bots in the scoreboard.
4. Check bandwidth and server CPU with 4 humans + 8 bots.

## Acceptance criteria
- [ ] Two-machine test: join and leave swaps bots correctly; no desync or rubber-banding from bots.
