# Task board

Owned by the orchestrator. One row per task. Before spawning a worker, check that its **write-set** doesn't overlap
any `in-progress` row. Status values: proposed / todo / in-progress / blocked / review / done.

## Active

| ID | Title | Status | Assignee | Write-set | Issues |
|---|---|---|---|---|---|
| — | — | — | — | — | — |



## Wave 3 (from the 2026-12-17 full re-sweep; wave 3a started 2026-12-17)
Wave 3a tasks have disjoint code write-sets and can run in parallel. Shared docs (`game-flow.md`, `weapons.md`,
`controller-and-hud.md`), `KNOWN_ISSUES.md` and this board are orchestrator-only during the wave.
T-0011 uses a getter that T-0010 adds to `shotgun.h` — build after both. T-0012 waits for T-0011.

| ID | Title | Wave | Write-set | Issues | Priority |
|---|---|---|---|---|---|
| T-0010 | Lag-compensation hardening (server crash + cheat paths) | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `LagCompensationComponent.*`, `Weapon.h` (getter), `Weapon/shotgun.h` (getter), `Weapon/ProjectileWeapon.cpp` | **BUG-033 (S1)**, NET-008/009/010, BUG-034, BUG-036, PERF-009/010 | **1st** |
| T-0011 | Combat & grenade server hardening, stuck-state fixes | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `CombatComponent.*`, `ShooterCharacter.cpp` (input/elim/drop only) | NET-011, BUG-037..043, NET-006, NET-008, PERF-011 | high |
| T-0013 | Match flow, teams & HUD (round 2) | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `ShooterGameMode.*`, `TeamsGameMode.cpp`, `LobbyGameMode.*`, `GameState/*`, `PlayerController/*`, `ShooterHud.*`, `HUD/ScoreboardWidget.cpp` | BUG-049..061, BUG-031, PERF-004, NET-004 | high |
| T-0016 | Sessions & leave/settings menu (round 2) | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `Plugins/MultiplayerSessions/Source/**`, `HUD/ReturnToMainMenu.*` | BUG-069..078, BUG-027 | high |
| T-0014 | CTF flag lifecycle & weapon pickup prompts | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `Flag.*`, `CaptureTheFlag/*`, `CaptureTheFlagGameMode.*`, `Weapon.cpp` (overlap/HUD only) | BUG-062..066, BUG-024 | medium |
| T-0015 | Explosion kill credit & pickup robustness | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `Weapon/Projectile.*`, `ProjectileBullet.cpp`, `ProjectileGranade.cpp`, `ProjectileRocket.cpp`, `PickUps/*` | BUG-067, BUG-068 | medium |
| T-0017 | Config & build hygiene | 3a — **done** 2026-12-17 (built, reviewed; unverified in editor) | `Config/DefaultGame.ini`, `Config/DefaultInput.ini`, `Shooter.Build.cs`, `ShooterEditor.Target.cs` | BUG-079..083, BUG-026 | low |
| T-0012 | Movement networking (custom CMC) + character polish | 3b — **done** 2026-12-17 (built, Opus-reviewed + fixes; unverified in editor) | new `ShooterMovementComponent.*`, `ShooterCharacter.*`, `CombatComponent.cpp` (aim speed), `ShooterAnimInstance.cpp` | NET-012, BUG-032, BUG-044..048, NET-005, NET-007, PERF-012, BUG-081 (code), DEBT-010 | high (largest) |

Not scheduled (need a design decision): DEBT-001 Enhanced Input migration, DEBT-002 `TObjectPtr` migration,
DEBT-006 identifier renames (need CoreRedirects), DEBT-007 splitting `AShooterCharacter`, DEBT-009 global default GameMode.

## Bot mode (single player): planned 2026-12-17

Design and reasoning: `docs/design/BOT_MODE_ANALYSIS.md`. Waves run in order; tasks inside a wave run in parallel.
"Mac" = code can be written on the Mac; building, editor work and testing are on the Windows PC.

| ID | Title | Wave | Needs | Mac | Tier |
|---|---|---|---|---|---|
| T-0018 | Bot foundation: decouple aim, scoring and teams from player controllers | B1 — **review** 2026-12-17 (code on Mac, branch `feat/T-0018-bot-foundation`; not built) | — | code | 1 |
| T-0019 | Navigation and bot hint points on all maps | B1 — **review** 2026-12-17 (C++ on Mac, branch `feat/T-0019-bot-navigation`; not built; maps on PC) | — | C++ only; maps on PC | 1 |
| T-0020 | Offline "Play vs Bots" menu and settings | B1 — **review** 2026-12-17 (C++ on Mac, branch `feat/T-0020-play-vs-bots`; not built; widget on PC) | — | C++ only; widget on PC | 1 |
| T-0021 | Bot controller, perception and spawning | B2 | T-0018 | code | 1 |
| T-0022 | Aim model and difficulty presets | B2 | T-0021 | code | 2 |
| T-0023 | Bot brain v1 (State Tree) | B2 | T-0021 | C++ only; asset on PC | 1 |
| T-0024 | Combat tactics: movement, cover, retreat | B3 | T-0022, T-0023 | C++ only; EQS on PC | 2 |
| T-0025 | Pickups, weapon choice and grenades | B3 | T-0023 | code | 2 |
| T-0030 | Bot performance and debugging tools | B3 | T-0023 | code | 2 |
| T-0026 | Fairness, personality and "fun" pass | B3 | T-0024 | code | 2 |
| T-0027 | Team Deathmatch bots | B4 | T-0024 | code | 3 |
| T-0028 | Capture the Flag bots | B4 | T-0027 | C++ only; hints on PC | 3 |
| T-0031 | Playtest and tuning pass | B4, B5 | T-0026 | PC only | 2–3 |
| T-0029 | Bots in online matches (optional) | B5 | T-0026 | code | 3 |

Tier 1 = playable (B1 + B2 minus T-0022). Tier 2 = fun. Tier 3 = polished. Start with B1.

## Done

| ID | Title | Closed | Notes |
|---|---|---|---|
| T-0001 | Character & Teams crash/null fixes | 2026-11-18 | review approved, build passed; unverified in editor (playtest checklist in task file) |
| T-0003 | Projectile fixes (rocket FX on clients, bullet fall-off, shotgun pitch/markers) | 2026-11-19 | review approved; review findings 2–3 (client instigator re-enable, Destroyed FX fallback) applied by orchestrator; build passed; unverified in editor — watch for double rocket explosion if the launcher uses SSR |
| (direct) | FPS→TPS head/legs visible instantly; grenades hold early wind-up pose, throw at 1.75× on release | 2026-11-19 | orchestrator edit (CombatComponent.*, ShooterCharacter.*), build passed; tune `GrenadeHoldPoseTime` / `GrenadeReleasePlayRate` in BP |
| T-0007 | Character per-frame cost + sprint validation | 2026-12-16 | review: changes requested → orchestrator fixed swap visibility drift (applied-bits snapshot), respawn HUD ammo, server sprint check (no speed/crouch, ClientSprintRejected + 0.5 s retry block); build passed; unverified in editor |
| T-0008 | Server-side validation of client RPCs | 2026-12-16 | Opus review x2: round 2 by worker (shared shot gate, projectile credits, burst tolerance, host exempt, ammo resync); round 3 by orchestrator (credits only for server rewind bullets, unmatched score-request counter); build passed; unverified in editor |
| T-0009 | Combat HUD/null fixes, tick trims, log cleanup | 2026-12-16 | review: changes requested → orchestrator added auto-reload triggers (FinishSwap, ThrowGernadeFinish, Fire on empty); build passed; BP Event Tick usage unchecked; unverified in editor |
| T-0004 | Weapon lifecycle + respawn at origin | 2026-11-19 | parallel wave; review approved; orchestrator added map-weapon respawn (user request) and SSR-aware ping bind/unbind; build passed; **rack/map weapon respawn verified in PIE by user 2026-12-17** |
| T-0005 | Match flow & timers | 2026-11-19 | parallel wave; review requested changes → orchestrator fixed team-text source, mid-cooldown join announcement, host countdown offset, stale top-player entries; build passed; unverified in editor |
| T-0006 | Sessions plugin robustness | 2026-11-19 | parallel wave; review requested changes → orchestrator fixed failed-destroy-before-create path and silent join failure; build passed; unverified in editor |
| T-0002 | Shotgun server-side-rewind damage | 2026-11-18 | review approved (2 minor findings applied by orchestrator), build passed; unverified in editor |
