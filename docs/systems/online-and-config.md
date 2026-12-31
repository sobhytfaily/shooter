# System: Online sessions, maps, input & config

## MultiplayerSessions plugin — `Plugins/MultiplayerSessions/`
Separate module (`MULTIPLAYERSESSIONS_API`), a dependency of the game module.

| File | Class | Role |
|---|---|---|
| `Source/MultiplayerSessions/Public/MultiplayerSessionsSubsystem.h`, `Private/...cpp` | `UMultiplayerSessionsSubsystem : UGameInstanceSubsystem` | wraps `IOnlineSession`: Create / Find / Join / Destroy (Start is a stub); broadcasts `MultiplayerOn*Complete` delegates; stores `DesiredNumPublicConnections`, `DesiredMatchType` |
| `Public/Menu.h`, `Private/Menu.cpp` | `UMenu : UUserWidget` | Host / Join buttons. `MenuSetup(NumConnections, MatchType, LobbyPath)` is called from the start map BP |
| `MultiplayerSessions.Build.cs` | — | defines `MPSESSIONS_WITH_STEAM` for the worldwide lobby distance filter |

Flow: **Host** → `CreateSession` (lobbies, presence, `MatchType` setting) → `OnCreateSession` → `ServerTravel(Lobby?listen)`.
**Join** → `FindSessions(10000)` (Steam worldwide filter) → `OnFindSessions` picks the lowest-ping session with the
same `MatchType` → `JoinSession` → `OnJoinSession` → (on non-Success: on-screen message, Join re-enabled) `ClientTravel(resolved address)`.
Offline bot match (T-0020): `UMenu` has an optional `PlayVsBotsButton` (`BindWidgetOptional`) whose click fires the
BP event `OnPlayVsBotsClicked`; the menu Blueprint opens a settings panel bound to `UBotMatchSubsystem`
(`Source/Shooter/Game/BotMatchSubsystem.*`, a `UGameInstanceSubsystem`). `FBotMatchSettings` (mode, map, bots 1–15,
difficulty, player team, fill teams) is saved in the `BotMatchSettings` save slot. `StartBotMatch()` opens
`/Game/Maps/<Map>` **standalone** (no `?listen`, no session, works with Steam closed) with
`?game=<mode BP>?bots=?difficulty=?team=?fillteams=`. Game mode BP paths are `Config` properties
(`[/Script/Shooter.BotMatchSubsystem]` in `DefaultGame.ini`), defaulting to `BP_ShooterGameMode`, `BP_TeamsGameMode`,
`BP_CTFGameMode` under `/Game/BluePrints/GameModes/`. Allowed maps per mode: FFA any; Teams `Teams`/`CaptureTheFlag`; CTF `CaptureTheFlag`.
Lobby → match travel: `ALobbyGameMode` (game-flow.md). Leave → `UReturnToMainMenu` (controller-and-hud.md).
### Finding matches (own Steam search since 2026-12-31)
The engine's lobby search asks Steam again for every lobby and waits for exactly as many answers. One missing or late answer = 15 s of waiting,
then **every** result is thrown away; the leftovers spoil the next search too, so the list stayed empty until a restart. Seen in a test: one match known, nothing shown.
- Packaged game with Steam (`MPSESSIONS_OWN_SEARCH`): `AskSteam()` + `TickSteamSearch()` ask with worldwide filter, 8 s limit, one retry, and read each
  lobby with the engine's `FillSessionFromLobbyData`; one that cannot be read is skipped. The editor and `-nosteam` still use the engine's search.
- One search at a time (`bFinding`). `false` in `MultiplayerOnFindSessionsComplete` = no answer (not "none found"): the list keeps what it had and tries again after 3 s; an empty list asks again after 7 s.
- `UAVERSION` in the session = ProjectVersion. Other versions are listed with a chip, cannot be joined and QUICK JOIN skips them.
- `GameServerQueryPort=65535` in `Config/DefaultEngine.ini` (not in git): with the usual port 27015 taken by another program, Steam stayed off for the whole session. `SteamMissing()` says so in the list.
- Test two copies on one PC: `-BuildIdOverride=777` (hidden from real players), one hosts, the other searches.

Note: `UMenu::MenuSetup`'s default `LobbyPath` is now `/Game/Maps/Lobby` (T-0016; a BP that passes its own path still wins).
T-0016: `JoinSession` destroys a stale `NAME_GameSession` first (`bJoinSessionOnDestroy`, then joins from `OnDestroySessionComplete`);
Create/Find/Join validate world + local player + net id and broadcast failure (menu re-enables buttons). The subsystem
destroys a leftover session when a standalone world loads (`PostLoadMapWithWorld`, i.e. back at the main menu after host
left / connection loss). `StopAdvertisingSession()` (host) hides the lobby from Find; `ALobbyGameMode` should call it before
travelling to the match. `UMenu` unbinds its subsystem delegates in `NativeDestruct`.
Leave flow (`UReturnToMainMenu`): binds `OnLeftGame` once before `ServerLeaveGame`; no pawn -> leaves immediately; 5 s fallback
timer if `OnLeftGame` never fires; always travels to `/Game/Maps/StartGameMap` even if `DestroySession` failed. Resolutions and window
modes: `HUD/DisplaySettings` (FULLSCREEN = borderless, EXCLUSIVE with "Keep this picture?", WINDOWED); sensitivity is flushed to disk on menu teardown.

## Online config (`Config/DefaultEngine.ini`)
- `DefaultPlatformService=Steam`, `SteamDevAppId=4797420`, net driver `SteamSocketsNetDriver` with `IpNetDriver` fallback.
- Plugins (`Shooter.uproject`): `OnlineSubsystemSteam`, `SteamSockets`, `HDRIBackdrop`, `ModelingToolsEditorMode` (editor).
- Game module deps (`Source/Shooter/Shooter.Build.cs`): Core, CoreUObject, Engine, InputCore, UMG, Slate, SlateCore, Niagara, MultiplayerSessions,
  OnlineSubsystem, OnlineSubsystemSteam (T-0017, BUG-082).
- `DefaultGame.ini`: `[/Script/Engine.GameSession] MaxPlayers=100` (section name fixed in T-0017; session size actually comes from `DesiredNumPublicConnections`).

## Maps — `Content/Maps/`
`StartGameMap` (default + editor startup; main menu), `Lobby`, `ShooterMap` (FFA), `Teams`, `CaptureTheFlag`,
`TransitionMap` (seamless travel). `GlobalDefaultGameMode` still points at the template `BP_ThirdPersonGameMode`;
each map's World Settings overrides it.

## Input — `Config/DefaultInput.ini` (legacy Action/Axis mappings, not Enhanced Input)

| Action | Keyboard/Mouse | Gamepad |
|---|---|---|
| Jump | Space | A |
| Equip (also plant, defuse) | F | X held |
| Crouch, slide while sprinting | Left Ctrl | B |
| Aim / Fire | RMB / LMB | LT / RT |
| Reload | R | X tapped |
| Gernade / SmokeGernade | G / H | RB / LB |
| Choose smoke or flash | — | D-pad right |
| ChangeFOV (TPS↔FPS) | V | D-pad down |
| Ping / Talk (hold) | middle mouse / Z | D-pad up tapped / held |
| Chat | Enter | — |
| Fire mode, laser, scope zoom | B, T, wheel | D-pad left |
| SwapToPrimary / SwapToSecondary | 1 / 2 | Y swaps |
| Sprint (hold) / SprintToggle | Left Shift / — | — / L3; while aiming L3 and R3 lean |
| Inspect | see settings page | R3 |
| Map / Scoreboard | M / Tab | View tapped / held |
| Quit (menu) | P, Esc | Menu |

The controller layout is `ShooterBindings::PadLayout()`; one button with two jobs goes through `Input/TapHold`. A player who had
changed pad buttons before it came keeps the whole old layout (`KeepOwnPad`).
Mouse smoothing off; right-stick deadzone 0.25 on both axes (T-0017).
Axes: MoveForward (W/S, LeftY), MoveRight (D/A, LeftX), Turn (MouseX, RightX), LookUp (MouseY inverted, RightY).

## Content layout (`Content/`)
Game-owned: `BluePrints/` (all gameplay BPs, see system docs), `Maps/`, `Characters/`, `FX/`, `Sound/`, `Materials/`,
`Curves/`, `Images/`, `Fonts/`. Marketplace / third-party packs (don't edit, large): `Customizable Weapon Pack 5.1`,
`FPS_Weapon_Bundle`, `MilitaryPolygon`, `MilitaryWeapSilver`, `ParagonDekker`, `Quixel`, `WeaponsPack`, `Weapon_Pack`,
`LearningKit_*`, `LevelPrototyping`, `ThirdPerson`, `BlockGame`, `HDRI`.

## Build
Engine: UE **5.7** at `C:\Program Files\Epic Games\UE_5.7`. Targets: `Shooter` (Game), `ShooterEditor`.
```
"C:\Program Files\Epic Games\UE_5.7\Engine\Build\BatchFiles\Build.bat" ShooterEditor Win64 Development -Project="C:\Unreal Projects\Shooter - Copy 5.7\Shooter.uproject" -WaitMutex
```
Close the editor first or use Live Coding (Ctrl+Alt+F11) from inside the editor; UBT refuses to build a module the
running editor has loaded.

## Open issues
BUG-021 / BUG-022 fixed in T-0006, BUG-026/079/080/081/082/083 fixed in T-0017 (all unverified in editor).
