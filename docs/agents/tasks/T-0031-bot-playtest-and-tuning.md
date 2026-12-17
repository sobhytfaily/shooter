# T-0031: Playtest and tuning pass (human in the loop)

| Field | Value |
|---|---|
| Status | todo (needs T-0026; repeat after T-0028) |
| Assignee | orchestrator plus user |
| Wave | B4 and B5 |
| Machine | **PC only** (editor and packaged builds). |

## Goal
Measure fun, then tune the difficulty assets and personalities.

## Checklist per difficulty (record in this file)
- Time to kill and time to death for the player; average engagement length.
- Player kill/death ratio after 3 matches (targets: Recruit 2.5+, Regular about 1.2, Veteran about 0.8, Elite about 0.5).
- Times the player died without seeing the attacker (should be rare below Veteran).
- Bots stuck, bots walking into walls, bots ignoring obvious targets.
- "Felt unfair" moments, with timestamps.

## Output
Updated `UBotDifficulty` values, a list of bugs as new tasks, and release notes for the bot mode in the
`docs/RELEASE_NOTES_FORMAT.md` style.
