# T-0016: Sessions & leave/settings menu (round 2)

| Field | Value |
|---|---|
| Status | review |
| Assignee | ue-worker (sonnet) |
| Reviewer | ue-reviewer (sonnet) |
| Issues | BUG-069, BUG-070, BUG-071 (verify), BUG-072, BUG-073, BUG-074, BUG-075, BUG-076, BUG-077, BUG-078, BUG-027 |
| Build | orchestrator |
| Wave | 3a (parallel) |

## Goal
Players can always leave a match and join another one without restarting the game; Host/Join never crash when Steam
isn't ready; the settings menu applies and saves values safely.

## Read first
`CLAUDE.md`, `docs/systems/online-and-config.md`, `docs/systems/controller-and-hud.md` (Return-to-main-menu widget),
`docs/KNOWN_ISSUES.md` rows listed above.

## Files (write) — binding lock
- `Plugins/MultiplayerSessions/Source/MultiplayerSessions/**`
- `Source/Shooter/HUD/ReturnToMainMenu.h/.cpp`
- `docs/systems/online-and-config.md`, `docs/systems/controller-and-hud.md` (Return-to-main-menu section only)

## Required changes
1. **BUG-069:** `JoinSession` destroys an existing `NAME_GameSession` first (same pattern as `CreateSession`, with its
   own pending-join flag); also destroy the session when a client returns to the menu after the host leaves or on
   network failure (hook available in the subsystem/GameInstance; report the approach).
2. **BUG-070:** validate `GetWorld()`, `LocalPlayer` and `GetPreferredUniqueNetId()` before Create/Find/Join; on
   failure clear the delegate handle and broadcast failure (menu re-enables buttons).
3. **BUG-071 / BUG-072 / BUG-073:** the leave flow always ends on the main menu: full path `/Game/Maps/StartGameMap`,
   travel even if the destroy failed, and work when the player has no pawn (dead).
4. **BUG-027:** bind `OnLeftGame` once, before `ServerLeaveGame`, and unbind in teardown.
5. **BUG-074:** `UMenu` unbinds subsystem delegates in `NativeDestruct`; no double binds; null-check `GetGameInstance()`.
6. **BUG-075:** resolutions clamped to the desktop/supported list, keep the current window mode.
7. **BUG-076:** flush sensitivity to disk on menu teardown (not per slider tick); always load the saved value into the
   slider.
8. **BUG-077:** `MenuSetup` default lobby path `/Game/Maps/Lobby`.
9. **BUG-078:** stop advertising the session (or call `StartSession`) when the lobby travels to the match — add a
   subsystem method; the lobby game mode calling it is a follow-up for T-0013/orchestrator (report it).

## Constraints
Shared docs in wave 3a (`game-flow.md`, `weapons.md`, `controller-and-hud.md`) are **orchestrator-only**: list the doc changes in your report instead of editing them. Same for `docs/KNOWN_ISSUES.md` and `docs/agents/BOARD.md`.
No delegate signature changes visible to other modules unless required (report them).

## Acceptance criteria
- [ ] Items done; report lists KNOWN_ISSUES rows to flip and the follow-up call needed in `LobbyGameMode`.

## Playtest checklist (for the user)
1. Host leaves via the menu → client lands on the main menu → client can host/join a new game straight away.
2. Close the host window mid-match → client can still join another game without restarting.
3. Esc → Return while dead → you leave.
4. Change resolution to one larger than your monitor → it's clamped; window mode preserved.

---
## Worker report
Build: not run.
Files: MultiplayerSessionsSubsystem.h/.cpp (Initialize, Deinitialize, GetLocalPlayerNetId, HandlePostLoadMap, StopAdvertisingSession, CreateSession, FindSessions, JoinSession, DestroySession, OnDestroySessionComplete), Menu.h (default path), Menu.cpp (MenuSetup, OnJoinSession, NativeDestruct), ReturnToMainMenu.h/.cpp (MenuSetup, OnDestroySession, TravelToMainMenu, UnbindLeftGame, MenuTearDown, ReturnButtonClicked, OnPlayerLeftGame, SaveSensitivity, SetResolution), docs/systems/online-and-config.md.
BUG-069 approach: JoinSession pending-join flag; client-return hook = subsystem binds FCoreUObjectDelegates::PostLoadMapWithWorld and destroys a leftover session when a standalone world loads. BUG-070/071/072/073/027/074/075/076/077/078 done as specced. BUG-071: leave also has a 5 s fallback timer if OnLeftGame never fires.
KNOWN_ISSUES to flip (fixed, unverified in editor, T-0016): BUG-069..078, BUG-027.
Follow-up for LobbyGameMode (T-0013/orchestrator): before the lobby ServerTravel to the match, call `GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>()->StopAdvertisingSession();` (include "MultiplayerSessionsSubsystem.h").
Unverified: PostLoadMapWithWorld net-mode assumption (host in Lobby/listen map must not report NM_Standalone); UpdateSession on Steam lobby actually hides it; sensitivity flush is skipped if the widget is destroyed by a level change without MenuTearDown (in-memory value still saved at engine shutdown).
Doc changes for orchestrator: controller-and-hud.md Return-to-main-menu section: describe the leave flow above (no pawn leaves immediately, 5 s fallback, travel regardless of destroy result, full map path, resolution clamp keeps window mode, sensitivity flushed on teardown).

---
## Review

**Verdict: changes requested** (one real leave-flow hole; rest approved, with unverified engine assumptions)

1. ReturnToMainMenu.cpp:~225-240 (MenuTearDown) + ShooterPlayerController.cpp:139 (ShowReturnToMainMenu) - Esc toggles the widget to MenuTearDown while a leave is in flight. Teardown unbinds OnDestroySession and OnLeftGame and clears LeaveFallbackTimer, but leaves `bLeaving` and `bDestroyIssued` true. The server has already run PlayerLeftGame, so the pawn is eliminated and never respawns. The player is then stuck in the match with no travel. Reopening the menu does reset the flags, and with no pawn the Return button then leaves immediately, so it is recoverable. Suggest: in MenuTearDown, if `bLeaving` is set, finish the leave first (call OnPlayerLeftGame, or TravelToMainMenu if the destroy was already issued). Or ignore the Esc toggle while `bLeaving`.
2. MultiplayerSessionsSubsystem.cpp:~58 (HandlePostLoadMap) - unverified: the `NM_Standalone` filter depends on the net driver being attached before PostLoadMapWithWorld fires. Tracing the engine from memory, the host in `Lobby?listen` is NM_ListenServer, because Listen() runs inside LoadMap before the broadcast. A client's real map load has the pending net driver moved onto the world first. Seamless transition and destination worlds keep the net driver. Traced paths: StartGameMap load with a leftover session (intended destroy), host CreateSession then the Lobby load, client Join then ClientTravel then the host map, Lobby to match seamless travel. None should destroy a live session. If the listen failed, the world is standalone and the session gets destroyed, which is acceptable. Confirm in the editor and in a packaged build that the host's session survives the Lobby load. Adding a log in the destroy branch would make this easy to check.
3. MultiplayerSessionsSubsystem.cpp:~214-225 (JoinSession / OnDestroySessionComplete) - the flag interplay is correct. HandlePostLoadMap skips when `bCreateSessionOnDestroy` or `bJoinSessionOnDestroy` is set. DestroySession's synchronous-failure path clears both flags and broadcasts failure. The re-entrant JoinSession after the destroy finds no named session. Minor: if both flags were ever set at once (Host then Join clicked quickly), Create and Join would both fire. Optionally clear the other flag when one is set.
4. MultiplayerSessionsSubsystem.cpp:~252 (DestroySession) - pre-existing, not new: every call re-adds the destroy delegate and overwrites the stored handle. Two overlapping calls would leak the first delegate. HandlePostLoadMap's `Destroying` check, and the leave flow's one-shot `bDestroyIssued`, make it unlikely. No action needed.
5. ReturnToMainMenu.cpp:~255-290 (leave flow) - no double travel.
   - `bDestroyIssued` guards the OnLeftGame / fallback-timer race.
   - OnPlayerLeftGame clears the timer and unbinds OnLeftGame.
   - `bLeaving` makes OnDestroySession travel only once.
   - Destroy fail or success both travel.
   - Host takes the `ReturnToMainMenuHost` path (its own travel plus clients' ClientReturnToMainMenu).
   - Client takes OpenLevel to the full path.
   - The 5 s fallback is longer than ElimDelay (3 s). It is cleared in OnPlayerLeftGame and in MenuTearDown. OnLeftGame fires on the locally controlled pawn only, which is the one bound.
   - Only caveat: finding 1.
6. ReturnToMainMenu.cpp:~397 (SetResolution) - the clamp to desktop resolution and the preserved window mode are correct. `SetFullscreenMode(GetFullscreenMode())` is redundant but harmless. The clamp can change the aspect ratio when only one axis exceeds the desktop. Acceptable.
7. ReturnToMainMenu.cpp:~233 (MenuTearDown flush) - flushes the whole GameUserSettings ini on every teardown, including the host/client travel path. Fine. The worker's note that the flush is skipped on a level-change destroy stands. The value is still flushed at shutdown, or by ApplySettings.
8. LobbyGameMode.cpp:~62 (StartTravelToMatch -> StopAdvertisingSession) - the call is correct. It runs on the server (game mode), after the `bMatchStarted` guard, and before ServerTravel. The null-subsystem fallback is safe. StopAdvertisingSession is guarded by `bHosting`. Unverified: whether the Steam lobby OSS honours `bShouldAdvertise=false` through UpdateSession (the worker flagged the same). If it doesn't, set the lobby not-joinable some other way. Note: the LobbyGameMode diff goes beyond the one call. It renames StartMatch to StartTravelToMatch, adds a constructor, and adds a `DesiredNumPublicConnections > 0` guard. These are consistent with the header and look fine, but they are outside T-0016's write set. The orchestrator should track them under another task.
9. Menu.cpp:~41 and ~252 - the unbind-before-bind in MenuSetup and the unbind in NativeDestruct are correct. Find and Join use native delegates (RemoveAll is valid). The others use Dynamic (RemoveDynamic is valid). The GetGameInstance null-check is done. No BP-visible signature changes. Only the MenuSetup default string changed.
10. Docs - online-and-config.md is updated. The worker's report lists the KNOWN_ISSUES flips and the controller-and-hud.md leave-flow text for the orchestrator. controller-and-hud.md and KNOWN_ISSUES.md were not edited by the worker, which is correct. The online-and-config.md diff also contains T-0017 edits (input table, Build.cs deps, MaxPlayers). Those are not this task's.
