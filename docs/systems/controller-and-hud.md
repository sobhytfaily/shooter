# System: Player controller, HUD & widgets

## Files

| File | Class | Role |
|---|---|---|
| `Source/Shooter/PlayerController/ShooterPlayerController.h/.cpp` | `AShooterPlayerController` | HUD setters, match-state client side, time sync, ping, menus, scoreboard, kill feed |
| `Source/Shooter/ShooterHud.h/.cpp` | `AShooterHud : AHUD` + `FHUDPackage` | crosshair drawing, owns overlay/announcement widgets, kill-feed stack |
| `Source/Shooter/HUD/CharacterOverlay.h` | `UCharacterOverlay` | main in-match widget (BindWidget fields) |
| `Source/Shooter/HUD/Announcement.h` | `UAnnouncement` | warm-up / cooldown screen |
| `Source/Shooter/HUD/ElimAnnouncement.h/.cpp` | `UElimAnnouncement` | one kill-feed line |
| `Source/Shooter/HUD/ScoreboardWidget.h/.cpp`, `ScoreboardRow.*` | `UScoreboardWidget`, `UScoreboardRow` | Tab scoreboard (sorted by score, K/D) |
| `Source/Shooter/HUD/MatchBoardWidget.h/.cpp` | `UMatchBoardWidget` | The leaderboard on Tab and the end screen, drawn in code: kills, assists, deaths, damage; the dead (`AShooterPlayerState::IsDown`) dimmed with a skull |
| `Source/Shooter/HUD/AssistNote.h/.cpp` | `UAssistNote` | "ASSIST name" beside the aim point, put into the overlay by `AShooterHud::AddAssist` |
| `Source/Shooter/HUD/QuietNote.h/.cpp` | `UQuietNote` | a few small words on the upper left in the look of the unlock note: new team, "still there?" with its countdown (`AShooterPlayerController::GetNote`) |
| `Source/Shooter/HUD/ReturnToMainMenu.h/.cpp` | `UReturnToMainMenu` | The menu of a match (Esc, Options), drawn: RESUME, WEAPONS, SETTINGS, CHANGE TEAM, RESPAWN, LEAVE MATCH. The last one, and RESPAWN in Search and Destroy, ask to be pressed twice. The two pages open over it. The match goes on behind it |
| `Source/Shooter/OverheadWidget.h/.cpp` | `UOverheadWidget` | old name tag over every head; switched off in `AShooterCharacter::BeginPlay`, `MatchHudMarks.cpp` took its place |
| `Source/Shooter/HUD/MatchHudMarks.cpp` | `UMatchHudWidget` | names over team mates (real players nearly white, bots blue; nearer names win, nothing in a scope), pings, spawn protection sign |
| `Source/Shooter/PlayerController/TeamPing.h/.cpp` | `FTeamPing`, `AShooterPlayerController` | action `Ping`: found on the own machine, checked and limited (3 in 4 s) by the server, sent to the team only |
| `Source/Shooter/Chat/MatchChat.h/.cpp` | `UMatchChat` | text and voice, one on every player controller. The rules who hears whom are in `MatchChat::MayReach` and run on the server; also push to talk, muting, the mute keys on the open leaderboard |
| `Source/Shooter/Chat/ChatBox.h/.cpp` | `UChatBox` | the lines on the lower left, the line to type in, who is talking. Takes the input while open; `Watch` and `GiveBack` return it |
| `Source/Shooter/Chat/SteamVoice.*`, `VoiceOut.*`, `VoiceSign.h` | | microphone, unpacking and word filter from Steam; playback of one voice; the small speaker |

Widget BPs: `Content/BluePrints/HUD/` — `WPB_CharacterOverlay`, `WBP_Announcement`, `WBP_ElimAnnouncement`,
`ScoreboardWidget`, `WBP_ScoreboardRow`, `WBP_OverheadWidget`, `WPB_PickUpWidget`,
`WPB_SniperScope`, `WBP_HitMarker`, `WBP_HitMarkerHeadShot`, `WBP_Kill`, `WBP_HitIndicator`. `BP_ShooterHud`,
`PlayerController/BP_ShooterPlayerController`.

**BindWidget contract:** every `UPROPERTY(meta=(BindWidget))` name in `UCharacterOverlay`, `UAnnouncement`,
`UElimAnnouncement`, `UScoreboard*` must exist with that exact name in the widget BP or the BP
fails to compile. Overlay fields: `LowHealth`, `ScoreAmount`, `GreenTeamScore`, `GreyTeamScore`, `DeathAmount`,
`ScoreSpacerText`, `WeaponAmmoAmount`, `CarriedWeaponAmmount`, `MatchCountDownText`, `GernadeText`,
`SmokeGernadeText`, `HighPingImage`, `DamageIndicator`, anim `HighPingAnimation`.

## HUD setter pattern
Every `SetHud*` on the controller (`SetHudScore`, `SetHudDeaths`, `SetHudWeaponAmmo`, `SetHudCarriedAmmo`,
`SetHudDamageOverlay`, `SetHudGernades`, `SetHudSmokeGernades`, team scores, countdowns) does:
lazy-cast `ShooterHUD` → if overlay + target widget valid, `SetText`; else cache the value and set a
`bIntialize*` flag. `PollInit` applies cached values once the overlay exists — only values that were actually cached
(`bCachedHealth/Score/Deaths`), so a fresh overlay doesn't get stale zeros (T-0013). `ShooterHUD` is resolved lazily.
The controller `Tick` runs only on the local controller.
Health is shown only as a red `LowHealth` image opacity (`SetHudDamageOverlay` :411) — there is no health bar
(`SetHudHealth` is declared but unused).

## Match state on the client
`BeginPlay` → `ServerCheckMatchState` (:814) → `ClientJoinMidGame` (:800) with warm-up/match/cooldown lengths and
`LevelStartingTime`. `MatchState` also replicates (`OnRep_MatchState` :727).
- `InProgress` → `HandleMatchHasStarted` (:739): create overlay, hide announcement, show/hide team scores.
- `Cooldown` → `HandleCooldown` (:132): overlay removed, announcement shows winner text (`GetInfoText`,
  `GetTeamsInfoText`), gameplay disabled. Each PC runs this itself (via `OnMatchStateSet`) and sends
  `ClientShowCooldownAnnouncement` only to itself, so text is per-recipient.
`SetHudTime` (:642) recomputes the countdown each tick from `GetServerTime()` (server uses the GameMode's value).
Team scores: `ServerCheckMatchState` sends `bShowTeamScores` from the GameMode's `bTeamMatch` (so mid-match joiners
get it), `InitTeamScores` reads the current values from the GameState, and `HideTeamScores` runs once
(`bTeamScoresHidden`) — T-0013.

## Time sync & ping
`ReceivedPlayer` and every `TimeSyncFreq` (5 s): `ServerRequestServerTime` → `ClientReportServerTime` →
`SingleTripTime`, `ServerClientDelta`. Client `CheckPing` every 20 s only drives the HUD warning animation.
The **server** measures ping itself: `ServerCheckHighPing` runs on a timer (`CheckPingFrequency`, armed in BeginPlay
and re-armed in `OnPossess` if not active; skipped for local controllers) and broadcasts `HighPingDelegate` →
weapons disable SSR. `ServerReportPingStatus` is kept for signature compatibility but ignored (T-0013, NET-004).
First-launch "Medium quality" default is applied here on the local controller (was GameMode, host only).

## Kill feed / announcements
Server `AShooterGameMode::PlayerEliminated` → each PC `BroadcastElim` → `ClientElimAnnoucement` (:256) chooses
"You"/"you"/"yourself"/"themselves" phrasing → `AShooterHud::AddElimAnnouncement` (stacks lines upward, removes each
after `ElimAnnouncementTime` 2.5 s, triggers the kill marker only when its `bLocalKill` argument is true — i.e. you
killed someone else; not on suicide or for a player named "You"). Overlay/announcement widgets are never created twice
and `CreateWidget` results are null-checked. The scoreboard refreshes once per Tab press.

## Out of the round (Search and Destroy)
`ASpectateCamera` sits on the right side of the watched teammate's helmet (`Mount`, `Tilt`, `LensFov`, `ShakeShare`), follows
the head bone and is never a third-person view. Playing is first person only too (`AShooterCharacter::IsFirstPersonOnly`). Its picture text is drawn in `MatchHudSearch.cpp`.

## Crosshair
`UCombatComponent::SetHudCrosshairs` fills `FHUDPackage` every tick → `AShooterHud::DrawHUD` (:111) draws 5 textures
offset by `CrosshairSpreadMax * CrosshairSpread`, red when the trace hits an `IInteractWithCrosshairInterface`.

## The menu of a match
`ShowReturnToMainMenu` toggles `UReturnToMainMenu::MenuSetup/MenuTearDown`; whether it's open is derived from
`IsInViewport()` (survives travel). Leave flow (T-0016):
`LeaveMatch` → (offline bot match, `UBotMatchSubsystem::IsInBotMatch()`: `LeaveBotMatch()` opens `StartGameMap` directly, no session calls, T-0020) → (no pawn, e.g. dead: leave immediately) else `ServerLeaveGame` → (server elim) → client
`OnLeftGame`, or a 5 s fallback timer → `DestroySession()` once (`bDestroyIssued`) → `OnDestroySession` →
`TravelToMainMenu` **regardless of the destroy result**: host `ReturnToMainMenuHost()`, client
`OpenLevel("/Game/Maps/StartGameMap")`. While `bLeaving`, `MenuTearDown` (Esc) is ignored so the leave can't be
abandoned half-way. A stale session left on a client is also destroyed by the subsystem when a standalone map loads.
It is made in code (`CreateWidget` of the class itself) and closes by itself when the match is over, so that everybody sees the result.

## Open issues
See `docs/KNOWN_ISSUES.md`. Wave 3a (T-0013/T-0016) fixes are unverified in the editor; to watch: after seamless
travel a retained controller may keep a stale `ShooterHUD`/overlay pointer (review note, unverified).

## Controller (after 0.10.0)
- Steam hands every controller to the game as an Xbox one, but only with a gamepad template chosen in Steamworks → Steam Input. Without it Steam falls back to WASD + mouse.
- `Input/PadNames.*`: PlayStation or Xbox names on screen (`PadNames` 0 auto, 1 Xbox, 2 PlayStation); auto asks `ISteamInput`.
- `USettingsRow` (HUD/SettingsWidget): base of all settings rows, `Mark()` = where a controller stands. Left / right change the value.
- `AimSensitivity` is the mouse, `PadAimSensitivity` the controller; the second starts from the first.
- `ScopeSensitivityLow` (2x to 4x), `Mid` (5x to 8x), `High` (10x and up), with `Pad` in front for the controller: on top of the aiming one, 1.00 changes nothing. It follows the zoom in use, so a scope with two zooms can use two of them. `GetAimLookScale` in `ShooterCharacter.cpp`.

## Where a hit comes from

`Source/Shooter/HUD/HitDirection.*`, since 2026-12-24 instead of the picture in the old overlay. The bullet cuts through a ring round the aim point: a tracer comes in from its side and splits the ring into two blades with a slit at the exact direction. They flash, cool to red and close. An explosion is a wide soft swell with two waves and no slit.

- The mark keeps the place the shot came from, so it turns with the view. It does not follow the shooter.
- More damage: longer and thicker blades. Another hit from the same side (16 degrees) lets the mark grow instead of adding one. Four at most.
- The server sends place, damage and whether it was a blast to the one who was hit (`ClientShowDamageIndicator`); the marks live in `AShooterCharacter::HitsFrom`.
- Try it: playtest command `hitfrom <degrees> <damage> [blast]`.
