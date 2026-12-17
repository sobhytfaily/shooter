# T-0020: Offline "Play vs Bots" menu and match settings

| Field | Value |
|---|---|
| Status | review (C++ written on the Mac 2026-12-17; not built; widget not made) |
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

## PC steps (Blueprint work, not in git)
1. Check the game mode Blueprint paths: `/Game/BluePrints/GameModes/BP_ShooterGameMode`, `BP_TeamsGameMode`,
   `BP_CTFGameMode`. If a name differs, set it in `Config/DefaultGame.ini`:
   ```
   [/Script/Shooter.BotMatchSubsystem]
   FreeForAllGameMode=/Game/BluePrints/GameModes/BP_ShooterGameMode.BP_ShooterGameMode_C
   TeamsGameMode=/Game/BluePrints/GameModes/BP_TeamsGameMode.BP_TeamsGameMode_C
   CaptureTheFlagGameMode=/Game/BluePrints/GameModes/BP_CTFGameMode.BP_CTFGameMode_C
   ```
2. Main menu widget (the `UMenu` Blueprint): add a button named exactly `PlayVsBotsButton`. Implement the event
   `OnPlayVsBotsClicked` to show a new panel widget.
3. New panel widget (`WBP_BotMatchSettings`): on construct, `Get Game Instance Subsystem (BotMatchSubsystem)` →
   `GetSettings` to fill the controls. Controls: mode (combo), map (combo filled from `GetMapsForMode`), bot count
   (slider/spin 1–15), difficulty (combo), team (Green/Grey/Auto, hidden for FFA), fill teams (checkbox, hidden for FFA).
   On change: `SetSettings` (it clamps and saves). Start button: `StartBotMatch`. Back button: hide the panel.

## Playtest checklist (for the user)
1. Close Steam. Launch the game (standalone, not PIE with listen). Play vs Bots → pick FFA / ShooterMap → Start: the
   map opens with your character, no "Failed to create session" message. (No bots yet: they come with T-0021.)
2. Esc → Return to Main Menu: back at the main menu in about a second, no 5 s wait.
3. Re-open the panel: last choices are remembered, also after restarting the game.
4. Steam open: Host and Join still work, and leaving an online match still works.

---
## Worker report
- **Status:** review. Written by the orchestrator on the Mac; **not built, unverified in editor**. Branch
  `feat/T-0020-play-vs-bots` (from `plan/bot-mode`, independent of T-0018).
- **Changed:**
  - new `Game/BotMatchSubsystem.h/.cpp`: `EBotMatchMode`, `EBotDifficulty` (Recruit/Regular/Veteran/Elite, for
    T-0022 too), `FBotMatchSettings`, `UBotMatchSaveGame`, `UBotMatchSubsystem` (`GetSettings`, `SetSettings`
    (clamp + save), `GetMapsForMode`, `StartBotMatch`, `IsInBotMatch`, `LeaveBotMatch`). All Blueprint-exposed.
  - `MultiplayerSessions/Menu.*`: optional `PlayVsBotsButton`, click → BP event `OnPlayVsBotsClicked`. The plugin
    doesn't depend on the game module, so the settings panel itself lives in Blueprint. Host/Join untouched.
  - `HUD/ReturnToMainMenu.cpp`: in a bot match, Return goes straight to `StartGameMap` via `LeaveBotMatch()`; no
    `ServerLeaveGame`, no `DestroySession`.
- **Assumptions to check on PC:** game mode BP names/paths; `Teams` and `CaptureTheFlag` maps have team player starts.
  A map's World Settings game mode is overridden by the `?game=` URL option.
- **Docs updated:** `systems/online-and-config.md`, `systems/controller-and-hud.md`.
- **Notes for T-0021:** read bot count/difficulty/team from `UBotMatchSubsystem::GetSettings()` (or the URL options
  `bots`, `difficulty`, `team`, `fillteams` via `UGameplayStatics::ParseOption(OptionsString, ...)`); only spawn bots
  when `IsInBotMatch()` (until T-0029).
