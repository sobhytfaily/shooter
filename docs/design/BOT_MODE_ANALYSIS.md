# Bot Mode: Feasibility Analysis

Date: 2026-12-17. Based on the code at `master` 0247b58 (version 0.2.0).

## Verdict

Doable, and the codebase is in better shape for it than most hobby shooters. A bot mode that is genuinely fun
for single player is a medium-size feature. A rough estimate, in focused work:

| Tier | What you get | Effort |
|---|---|---|
| 1. Playable | Bots roam, see you, shoot, die, respawn, show on the scoreboard. Free For All only. | 1.5 to 2 weeks |
| 2. Fun | Difficulty levels, believable aim, pick up weapons and ammo, strafe, use cover, reload safely, throw grenades. Team Deathmatch. Offline "Play vs Bots" menu. | another 3 to 4 weeks |
| 3. Polished | Capture the Flag roles (attack, defend, escort, return flag), team callouts, ladders and the watch tower, bots filling empty online slots. | another 2 to 3 weeks |

Tier 2 is where it becomes enjoyable. Tier 3 is where it feels like a finished mode. Most of the time goes into
tuning how bots *feel*, not into writing code.

## What already works in our favour

- **Bots run on the server, and the server already owns the truth.** An AI controller counts as "locally
  controlled" on the server, so a bot goes through the same fire, reload, swap and grenade paths a host player
  uses. No new networking is needed, and online clients see bots like any other player.
- **Movement and animation are input-agnostic.** Movement uses `AddMovementInput`, and aim offsets and the anim
  instance read `GetBaseAimRotation()`. An AI controller that sets its control rotation drives the aim pose,
  turn-in-place and sprint the same way a mouse does.
- **Combat is component-based.** `UCombatComponent` exposes fire, reload, swap, aim and grenade actions a bot
  controller can call directly.
- **Respawn already takes a generic `AController`** (`AShooterGameMode::RequestRespawn`).
- **The scoreboard and top-score logic read `PlayerArray`**, so bots appear automatically once they own a
  player state.
- **Hardening from 0.2.0 helps.** Server-side fire-rate, ammo and state checks also keep bots honest, and the
  stuck-state fixes remove a class of bugs bots would hit constantly.

## What has to change first (blockers)

| # | Problem | Where | Fix |
|---|---|---|---|
| 1 | Bot aim would come from the **host's screen**. `TraceUnderCrosshairs` deprojects the viewport centre, and on a listen server that is the host's camera. | `CombatComponent.cpp:89-93, 370` | If the controller is not a player controller, take the aim point from the bot's controller instead of the viewport. |
| 2 | Kills by or on bots **score nothing**. `PlayerEliminated` takes `AShooterPlayerController*`, so a bot's controller arrives as null. | `ShooterGameMode.h:24`, `TeamsGameMode`, `CaptureTheFlagGameMode` | Change the parameters to `AController*` and read `PlayerState` from that. Kill-feed broadcast stays player-only. |
| 3 | Bots get **no team**. Teams are assigned in `PostLogin`, which only runs for human players. | `TeamsGameMode.cpp:15` | Assign a team when a bot spawns, using the same balancing rule. |
| 4 | **No navigation mesh in any map.** Bots cannot path at all. | `ShooterMap`, `Teams`, `CaptureTheFlag` | Add NavMesh Bounds Volumes, nav links for ladders, jumps and the watch tower, and nav modifiers for no-go areas. |
| 5 | **No AI modules linked.** | `Shooter.Build.cs` | Add `AIModule`, `NavigationSystem`, `GameplayTasks`, and `StateTreeModule` / `GameplayStateTreeModule` if we use State Tree. |
| 6 | The HUD code casts to `AShooterPlayerController` in many places. Most calls are null-safe, but each needs checking. | `ShooterCharacter.cpp`, `CombatComponent.cpp` | Audit for unguarded casts. |
| 7 | Single player currently **goes through Steam sessions** (Host / Join). | `MultiplayerSessions` menu | Add an offline "Play vs Bots" button that opens a map directly, with no Steam session. |
| 8 | Projectile hits from a server-owned bot may go through the server-side rewind request path. | `ProjectileBullet.cpp:96` | Make the authority path apply damage directly for bots. Easy, but must be checked. |

Blockers 1 to 5 are about 3 to 5 days of work. That is most of tier 1's code.

## What a bot is made of

1. **`AShooterAIController`** (C++). It owns the bot's player state, so bots get a name, score and team. It
   holds the perception component, runs the brain, and turns "look at this point" into smooth control rotation
   with a limited turn speed. Raw AI rotation snaps instantly and looks robotic.
2. **Perception** (`UAIPerceptionComponent`):
   - Sight, with a view cone and range per difficulty.
   - Hearing: gunshots, explosions and footsteps report noise events, so bots turn toward fights.
   - Damage: a bot that gets shot turns to the attacker.
3. **Brain: State Tree (recommended) or Behavior Tree.** UE 5.7's State Tree is Epic's current direction, is
   easier to read for this size of AI, and is C++-friendly. Top-level states:
   - Idle / roam to interesting places: weapon spawns, pickups, power positions.
   - Get a better weapon or ammo when low.
   - Engage: strafe, crouch or jump-peek, burst fire.
   - Reposition to cover (from EQS) when health is low or while reloading.
   - Throw a grenade at grouped or camping enemies.
   - Chase the last known position, then search.
   - Capture the Flag: attack, defend, carry, return the flag.
4. **EQS (Environment Query System)** for "where should I stand": cover spots that block line of sight to the
   enemy, flank positions, best weapon pickup by distance and value, and spread from teammates.
5. **Aim model.** This decides whether bots are fun more than anything else:
   - Reaction delay before the first shot (about 150 to 600 ms by difficulty).
   - Aim error that starts wide and closes in while tracking a target, so the first shots miss.
   - Turn-speed cap, plus extra error against fast or strafing targets.
   - Burst discipline and recoil handling per weapon type.
   - Leading targets with rockets and the grenade launcher, using known projectile speed.
   - No wall-hacks: a bot only knows what perception gave it and the last known position.

   Bots should feel like they miss the way people miss. They should not be perfect aimers with dice rolls.
6. **Difficulty presets** (data asset): Recruit, Regular, Veteran, Elite. Each sets reaction time, aim error,
   turn speed, vision range, grenade use and whether the bot uses cover.

## Tools we can use (all built into UE 5.7)

| Need | Tool |
|---|---|
| Pathing | Navigation System and Recast NavMesh, plus `NavLinkProxy` for ladders and jumps |
| Decisions | State Tree (`GameplayStateTree` plugin), or Behavior Tree with Blackboard |
| Senses | AI Perception (sight, hearing, damage), with `ReportNoiseEvent` on shots |
| Positioning | EQS |
| Debugging | Gameplay Debugger (the apostrophe key in PIE), Visual Logger, AI debug draw |
| Future, optional | Learning Agents plugin (reinforcement learning). The project already has the LearningKit sample maps. It is interesting for training aim or movement later, but it is slower and harder to control than hand-built bots. Not recommended for the first version. |

Store-bought AI kits from Fab are an option, but they assume their own weapon and health systems. Wiring one into
our combat component would take about as long as building ours, so I wouldn't use one.

## How good can it get?

- **Realistic target:** bots that feel like classic arena-shooter bots. They pressure you, punish standing still,
  go for pickups, retreat when hurt, and have difficulty levels that both new and experienced players enjoy. This
  is very achievable at tier 2.
- **Hard to reach:** bots that pass for humans. They need team tactics, prediction and mind games. That is a
  long tuning effort and isn't needed for an enjoyable single-player mode.
- **Map quality matters a lot.** `ShooterMap` is large and multi-level, with ladders and a watch tower. Good
  nav links and a few hand-placed hints (cover and sniper spots) make bots look smart for little code.

## Performance

AI runs only on the server or host. Eight to twelve bots is normal for UE on desktop hardware:
- Perception should update about 5 to 10 times a second, not every frame.
- EQS queries are time-sliced.
- Characters were already made lighter in 0.2.0, which helps directly.

Online, bots replicate like players, so the bandwidth cost is about one player per bot.

## Suggested task breakdown (for the agent workflow)

1. **T-B1 Decouple combat and scoring from player controllers.** Blockers 1, 2, 3, 6 and 8, plus build modules.
2. **T-B2 Navigation.** NavMesh and nav links on `ShooterMap` first, then `Teams` and `CaptureTheFlag`. This is
   editor work in the maps, so it can't be done purely in C++.
3. **T-B3 `AShooterAIController` and perception, with a basic engage/roam State Tree.** Reaching this step
   completes tier 1.
4. **T-B4 Aim model and difficulty presets.**
5. **T-B5 Pickups, cover via EQS, grenades, retreat and reload behaviour.**
6. **T-B6 "Play vs Bots" offline menu**, with bot count, difficulty and mode.
7. **T-B7 Team Deathmatch support.** Then **T-B8 Capture the Flag roles.**
8. **T-B9 Optional: bots fill empty slots in online matches.**

Tasks T-B1, T-B2 and T-B6 can run in parallel. The rest depend on T-B3.
