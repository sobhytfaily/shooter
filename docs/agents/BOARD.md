# Task board

Owned by the orchestrator. One row per task. Before spawning a worker, check that its **write-set** doesn't overlap
any `in-progress` row. Status values: proposed / todo / in-progress / blocked / review / done.

## Active

| ID | Title | Status | Assignee | Write-set | Issues |
|---|---|---|---|---|---|
| — | — | — | — | — | — |



## Proposed backlog

| ID | Title | Wave | Write-set | Issues |
|---|---|---|---|---|
| — | (empty — next candidates: BUG-024 CTF capture checks, BUG-026 gamepad binding, BUG-027 leave-menu bind, BUG-032 walk-speed sources, NET-004/005/006/007, DEBT items) | — | — | — |

## Done

| ID | Title | Closed | Notes |
|---|---|---|---|
| T-0001 | Character & Teams crash/null fixes | 2026-11-18 | review approved, build passed; unverified in editor (playtest checklist in task file) |
| T-0003 | Projectile fixes (rocket FX on clients, bullet fall-off, shotgun pitch/markers) | 2026-11-19 | review approved; review findings 2–3 (client instigator re-enable, Destroyed FX fallback) applied by orchestrator; build passed; unverified in editor — watch for double rocket explosion if the launcher uses SSR |
| (direct) | FPS→TPS head/legs visible instantly; grenades hold early wind-up pose, throw at 1.75× on release | 2026-11-19 | orchestrator edit (CombatComponent.*, ShooterCharacter.*), build passed; tune `GrenadeHoldPoseTime` / `GrenadeReleasePlayRate` in BP |
| T-0007 | Character per-frame cost + sprint validation | 2026-12-16 | review: changes requested → orchestrator fixed swap visibility drift (applied-bits snapshot), respawn HUD ammo, server sprint check (no speed/crouch, ClientSprintRejected + 0.5 s retry block); build passed; unverified in editor |
| T-0008 | Server-side validation of client RPCs | 2026-12-16 | Opus review x2: round 2 by worker (shared shot gate, projectile credits, burst tolerance, host exempt, ammo resync); round 3 by orchestrator (credits only for server rewind bullets, unmatched score-request counter); build passed; unverified in editor |
| T-0009 | Combat HUD/null fixes, tick trims, log cleanup | 2026-12-16 | review: changes requested → orchestrator added auto-reload triggers (FinishSwap, ThrowGernadeFinish, Fire on empty); build passed; BP Event Tick usage unchecked; unverified in editor |
| T-0004 | Weapon lifecycle + respawn at origin | 2026-11-19 | parallel wave; review approved; orchestrator added map-weapon respawn (user request) and SSR-aware ping bind/unbind; build passed; unverified in editor |
| T-0005 | Match flow & timers | 2026-11-19 | parallel wave; review requested changes → orchestrator fixed team-text source, mid-cooldown join announcement, host countdown offset, stale top-player entries; build passed; unverified in editor |
| T-0006 | Sessions plugin robustness | 2026-11-19 | parallel wave; review requested changes → orchestrator fixed failed-destroy-before-create path and silent join failure; build passed; unverified in editor |
| T-0002 | Shotgun server-side-rewind damage | 2026-11-18 | review approved (2 minor findings applied by orchestrator), build passed; unverified in editor |
