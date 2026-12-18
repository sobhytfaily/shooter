# T-0023: Bot brain v1 (State Tree)

| Field | Value |
|---|---|
| Status | review (built OK, not tested in game) |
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

## Worker report
**Deviation (orchestrator decision):** implemented as a pure C++ state machine (`UBotBrainComponent`), no State Tree asset or module.
Files: new `AI/BotBrainComponent.h/.cpp`; `AI/ShooterAIController.h/.cpp` (owns the brain, `GetBotBrain()`); `ShooterCharacter.h/.cpp` (bot-only hooks `SetBotSprint`, `GetBotWeaponStatus`, `BotSwapWeapon`; all no-op for player-controlled pawns).
States (brain ticks every 0.1 s): Roam (hint points 70% / random nav point, sprint when goal >600 away, dwell 1-3 s) -> Engage when a target is visible (no sprint, strafe destination every 0.8-1.6 s, re-pick if idle >1.2 s, burst fire 0.7-1.6 s with pauses, only when aim within ~10 degrees) -> Chase after 0.5 s without sight (to last known spot, sprint, 10 s cap) -> Search (3-5 nav points within 1200 of the spot, 1-1.8 s view sweep each, 25 s cap) -> Roam. Interrupts: fresh damage sends Roam/Search to Chase at the attacker; fresh gunshot sends Roam to Chase (4 s cooldown).
Firing: `CombatComponent::FireButtonPressed` (held for automatic, press+release for semi-auto); reload: `Combat->Reload()` when empty, or under half in calm moments; swap when empty with no carried ammo and a usable secondary. Stuck: sampled every 1 s; 2 s stuck = jump + new goal, 4 s = random nearby point.
Left for T-0022/T-0024: aim error/difficulty (brain only calls the existing aim interface), pickups as roam goals, crouching at hints, ADS/scope, grenades. Cover/ambush hints are only used as roam goals.
Build: Succeeded (ShooterEditor Win64 Development). Not tested in game.
