# T-0020: Offline "Play vs Bots" menu and match settings

| Field | Value |
|---|---|
| Status | todo |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Build | orchestrator, on PC |
| Wave | B1 (parallel) |
| Machine | C++ on Mac or PC. Widget Blueprint layout on PC. |

## Goal
From the main menu a player can start a bot match without Steam: choose mode, map, bot count, difficulty and
(for team modes) which team they're on.

## Files (write)
New `Game/BotMatchSubsystem.h/.cpp` (a `UGameInstanceSubsystem`), `Plugins/MultiplayerSessions/.../Menu.*`
(new button and handler only), `HUD/ReturnToMainMenu.cpp` (leaving a bot match must not touch sessions).

## Required changes
1. `UBotMatchSubsystem` stores `FBotMatchSettings` (mode, map, bot count 1 to 15, difficulty, player team,
   fill-teams flag). Settings persist in a `USaveGame` so the menu remembers last choices.
2. "Play vs Bots" opens the map in standalone with the right game mode (`?game=` option). No online session is
   created and Steam being offline must not block it.
3. Return to Main Menu from a bot match travels back without destroying a session.
4. Widget: a simple panel with the settings (Blueprint on PC, bound to the subsystem).

## Acceptance criteria
- [ ] With Steam closed, the player can start and leave a bot match.
- [ ] Hosting and joining online still work.
