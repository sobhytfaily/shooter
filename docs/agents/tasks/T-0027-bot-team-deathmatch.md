# T-0027: Team Deathmatch bots (allies and enemies)

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B4 |
| Machine | Code on Mac or PC. |

## Required changes
1. Bots fill both teams around the human; teammates use team colours and never target allies.
2. Friendly-fire avoidance: don't fire if an ally is in the line of fire; don't throw frags near allies.
3. Some ally bots follow the player loosely and help in their fights; others hold areas.
4. Squad spread: allies avoid stacking in one doorway.
5. Simple callouts (optional): an ally pings a spotted enemy on the minimap or with a short HUD text.

## Acceptance criteria
- [ ] 4 vs 4 (player + 3 allies) plays a full match; allies are useful and never team-kill.

## Worker report (T-0027)
Files: AI/BotBrainTeam.cpp (new), AI/BotBrainComponent.h/.cpp.
Behaviour: Team targeting already uses AShooterAIController::IsEnemy (no allies targeted). No friendly fire: UpdateFiring holds fire when a living ally is within 90 uu of the line to the target; frags are never thrown with an ally within 700 uu of the landing. Every other bot (by rank among team bots) trails the nearest living human teammate within ~700 uu; the rest roam/hold areas. Squad spread: roam hints are skipped when an ally is within 350 uu. Callout: a roaming bot chases an enemy a teammate currently sees within 3500 uu (6 s cooldown). Mode choice: already exists (EBotMatchMode / UBotMatchSubsystem::StartBotMatch); bots spawn through the base game mode so Teams/CTF work. No new UI hook needed if the existing bot-match panel exposes Mode and PlayerTeam.
Not done: HUD/minimap pings (optional item).
Build: succeeded. Unverified in editor.

