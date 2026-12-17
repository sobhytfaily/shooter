# T-0013: Match flow, teams & HUD (round 2)

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-049, BUG-050, BUG-051, BUG-052, BUG-053 (verify), BUG-054, BUG-031 (remainder), BUG-055, BUG-056, BUG-057, BUG-058, BUG-059, BUG-060, BUG-061, PERF-004, NET-004 |
| Build | orchestrator |
| Wave | 3a (parallel) |

## Goal
Late joiners see correct team scores, nobody fights during the end-of-match screen, self-kills don't score for the
team, the lobby can't start or stall wrongly, and the HUD never shows stale or duplicated values.

## Read first
`CLAUDE.md`, `docs/GLOSSARY.md`, `docs/systems/game-flow.md`, `docs/systems/controller-and-hud.md`,
`docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Source/Shooter/ShooterGameMode.h/.cpp`, `Source/Shooter/TeamsGameMode.cpp`, `Source/Shooter/LobbyGameMode.h/.cpp`
- `Source/Shooter/GameState/ShooterGameState.h/.cpp`
- `Source/Shooter/PlayerController/ShooterPlayerController.h/.cpp`
- `Source/Shooter/ShooterHud.h/.cpp`, `Source/Shooter/HUD/ScoreboardWidget.cpp`
- `docs/systems/game-flow.md`, `docs/systems/controller-and-hud.md`

## Required changes
1. **BUG-049:** `ServerCheckMatchState` sets `bShowTeamScores = GameMode->bTeamMatch` (replicated → OnRep shows them).
2. **BUG-050:** `InitTeamScores` shows the GameState's current Green/Grey scores, not "0".
3. **BUG-051:** no respawn outside `InProgress` (or the new pawn starts with gameplay disabled); `PlayerEliminated`
   only scores while `InProgress`.
4. **BUG-052:** `ATeamsGameMode::PlayerEliminated` gives no team point for self-kills.
5. **BUG-053 / BUG-054:** rename the lobby's private `StartMatch` to `StartTravelToMatch` (it hides the engine
   virtual), set `bDelayedStart = true`; require `DesiredNumPublicConnections > 0` for the early start; unknown/empty
   match type falls back to FreeForAll instead of latching.
6. **BUG-031 remainder:** override `AShooterGameMode::Logout` to `RecomputeTopScore(leaving PlayerState)` then `Super`.
   (`ATeamsGameMode::Logout` must still call `Super`.)
7. **BUG-055:** pass an explicit "local player got the kill" flag to `AddElimAnnouncement` (no marker on suicide).
8. **BUG-056:** `PollInit` only applies HUD caches that were actually stored.
9. **BUG-057:** resolve the HUD lazily in `ClientJoinMidGame`; `AddCaracterOverlay` / `AddAnnouncement` don't create a
   second widget and null-check `CreateWidget`.
10. **BUG-058:** move the first-launch "Medium quality" default from `AShooterGameMode::BeginPlay` to the local
    PlayerController (`BeginPlay`, `IsLocalController()`).
11. **BUG-059:** refresh the scoreboard once per Tab press. **BUG-060:** latch `RestartGame()`.
    **BUG-061:** derive menu-open state from the widget being in the viewport.
12. **PERF-004:** HUD-only work in `Tick` (`HideTeamScores`, `SetHudTime`, `PollInit`, `CheckPing`) only on local
    controllers; hide team scores once instead of every frame.
13. **NET-004:** decide high ping on the server from the connection's measured ping (`PlayerState` ping as seen by the
    server) instead of the client's report; keep the client-side warning icon.

## Constraints
Shared docs in wave 3a (`game-flow.md`, `weapons.md`, `controller-and-hud.md`) are **orchestrator-only**: list the doc changes in your report instead of editing them. Same for `docs/KNOWN_ISSUES.md` and `docs/agents/BOARD.md`.
RPC signatures unchanged where BP or other code calls them; no renames of BP-visible members.

## Acceptance criteria
- [ ] Each item done or reported as not applicable after verification.
- [ ] Report lists KNOWN_ISSUES rows to flip.

## Playtest checklist (for the user)
1. Teams: join a match in progress → team scores visible with the current numbers.
2. Die right as the match ends → you don't respawn into the cooldown; kills during cooldown don't count.
3. Teams: kill yourself with a rocket → team score unchanged.
4. Host lobby alone → it waits for the timer/full lobby instead of travelling instantly.
5. Leader disconnects (close the client window) → correct winner at the end.

---
## Worker report
Build: not run (orchestrator builds). All 13 items done; unverified in editor.

Files/functions: ShooterGameMode.h/.cpp (BeginPlay quality block removed, Tick latch `bRestartRequested`, PlayerEliminated gated on InProgress, RequestRespawn only respawns InProgress, new Logout override); TeamsGameMode.cpp (PlayerEliminated: no point outside InProgress or on self-kill); LobbyGameMode.h/.cpp (ctor sets bDelayedStart, StartMatch -> StartTravelToMatch, early start needs DesiredNumPublicConnections > 0, unknown type -> FFA, latch only when travelling); ShooterHud.h/.cpp (AddElimAnnouncement `bLocalKill` param default false, AddCaracterOverlay/AddAnnouncement no duplicate + null check); ScoreboardWidget.cpp (NativeConstruct no longer refreshes; ShowScoreboard refreshes once); ShooterPlayerController.h/.cpp (BeginPlay quality default + server ping timer, Tick local-only, ServerCheckHighPing new, CheckPing no RPC, ShowReturnToMainMenu via IsInViewport (bReturnToMainMenuOpen removed), ServerReportPingStatus now a no-op, ClientElimAnnoucement passes bLocalKill, HideTeamScores/InitTeamScores (+bTeamScoresHidden), PollInit (+bCachedHealth/Score/Deaths, lazy HUD, applies team scores), ClientJoinMidGame lazy HUD, ServerCheckMatchState sets bShowTeamScores). ShooterGameState.cpp untouched.

BUG-053 verified REAL: lobby's private `void StartMatch()` matched the signature of virtual `AGameMode::StartMatch`, so it silently overrode it; without bDelayedStart the engine's ReadyToStartMatch/Tick would call it as soon as one player existed (instant travel). Fixed by rename + bDelayedStart.

KNOWN_ISSUES rows to flip to "fixed, unverified in editor (T-0013)": BUG-049, 050, 051, 052, 053, 054, 055, 056, 057, 058, 059, 060, 061, BUG-031 (fully), PERF-004, NET-004. (BUG-049 row isn't in my grep output but is listed in the task.)

Notes: PlayerEliminated still calls Elim and broadcasts kill feed during Cooldown, just no score/deaths. Player killed in Cooldown has no pawn until the travel/restart. RPC ServerReportPingStatus kept (signature unchanged) but ignored; server now measures ping on a timer (CheckPingFrequency, 20s) per PC and broadcasts HighPingDelegate.

Doc changes for orchestrator: game-flow.md - score/respawn only InProgress, RestartGame latched, lobby uses StartTravelToMatch + bDelayedStart + >0 connections + FFA fallback, Logout recompute, quality default moved to local PC. controller-and-hud.md - Tick is local-only, team scores hidden once, InitTeamScores reads GameState, PollInit only applies cached values, AddElimAnnouncement bLocalKill, scoreboard refreshed once, menu state from IsInViewport, server-side ping timer (ServerReportPingStatus ignored).

---
## Review

**Verdict: approve** (with minor non-blocking findings; build/editor unverified)

1. ShooterPlayerController.cpp:50-53 (BeginPlay) - server ping timer is set once in BeginPlay on a world TimerManager. If the PC actor survives seamless travel (same PC class lobby -> match) BeginPlay is not re-run and the old world's timer is gone, so NET-004 detection would silently stop after travel (unverified; depends on whether the PC is swapped). Suggest also (re)arming the timer idempotently in `OnPossess`/`PostSeamlessTravel` (guard with `IsTimerActive`).
2. ShooterPlayerController.cpp:30 (BeginPlay) / PollInit - `ShooterHUD` and cached `CharacterOverlay` are only re-resolved when null. After seamless travel with a retained PC they can be stale (new HUD actor/overlay) - pre-existing, but BUG-057 "lazy resolve" does not cover it (unverified). Suggest resetting both in `PostSeamlessTravel`/`ReceivedPlayer`.
3. ShooterPlayerController.cpp:84-88 (ServerCheckHighPing) - broadcasts every 20 s on every PC, including the listen host's own PC (ping 0) and before PlayerState has a measured ping; harmless, but could skip non-remote/`IsLocalController()` PCs. Info only.
4. LobbyGameMode.cpp:9-13 (constructor) - empty constructor with only a comment; header declares it. Dead code after orchestrator removed bDelayedStart; remove ctor or keep comment elsewhere. Cosmetic.
5. ShooterPlayerController.cpp:402-413 (ShowScoreboard) - confirmed single refresh per Tab press (NativeConstruct refresh removed); no problem. Checked OK: Tick early return does not break time sync (client-driven RPC), SetHudTime for host (local, still runs with HasAuthority branch), Logout ordering (Teams -> Super -> Shooter Logout recompute excluding leaving PS -> Super; PlayerLeftGame double-recompute is harmless), RequestRespawn/PlayerEliminated gating + latched RestartGame, PollInit cache flags (cleared before Set*, re-set by the else branch if overlay not valid), Weapon delegate binding is server-only and matches the server broadcast, bLocalKill only true in the "You killed other" branch.
6. Docs - KNOWN_ISSUES rows and game-flow.md / controller-and-hud.md updates are correctly listed in the report for the orchestrator; add a note on the ServerReportPingStatus no-op and the lobby ctor no longer setting bDelayedStart (orchestrator change).
