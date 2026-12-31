# System: Game flow — GameModes, GameState, PlayerState, CTF

**Owns:** match lifecycle, scoring, teams, respawn, flag capture.
**Authority:** everything here runs on the server except `OnRep_*` handlers.

## Files

| File | Class | Base |
|---|---|---|
| `Source/Shooter/ShooterGameMode.h/.cpp` | `AShooterGameMode` (free-for-all) | `AGameMode` |
| `Source/Shooter/TeamsGameMode.h/.cpp` | `ATeamsGameMode` | `AShooterGameMode` |
| `Source/Shooter/CaptureTheFlagGameMode.h/.cpp` | `ACaptureTheFlagGameMode` | `ATeamsGameMode` |
| `Source/Shooter/LobbyGameMode.h/.cpp` | `ALobbyGameMode` | `AGameMode` |
| `Source/Shooter/GameState/ShooterGameState.h/.cpp` | `AShooterGameState` | `AGameState` |
| `Source/Shooter/PlayerState/ShooterPlayerState.h/.cpp` | `AShooterPlayerState` | `APlayerState` |
| `Source/Shooter/PlayerStart/TeamPlayerStart.h` | `ATeamPlayerStart` (adds `ETeam Team`) | `APlayerStart` |
| `Source/Shooter/Flag.h/.cpp` | `AFlag` | `AWeapon` (see weapons.md) |
| `Source/Shooter/CaptureTheFlag/FlagZone.h/.cpp` | `AFlagZone` (sphere + `ETeam Team`) | `AActor` |
| `Source/Shooter/Announcement.h` | namespace `Announcement` (end-of-match strings) | — |

Blueprints: `Content/BluePrints/GameModes/BP_{Shooter,Teams,CTF,Lobby}GameMode`, `GameState/BP_ShooterGameState`,
`PlayerState/BP_ShooterPlayerState`, `PlayerStart/BP_Green/GreyTeamPlayerStart`, `CaptureTheFlag/BP_Green/GreyFlagZone`,
`Weapon/BP_Flag`, `BP_GreenFlag`, `BP_GreyFlag`.

## Match lifecycle (`AShooterGameMode`)

`bDelayedStart = true`, so the match sits in `WaitingToStart` until the warm-up ends.

```
BeginPlay ── LevelStartingTime = now   (first-launch Medium quality now lives in the local PlayerController, T-0013)
Tick (ShooterGameMode.cpp)
  WaitingToStart: CountDown = WarmUpTime - now + LevelStartingTime → StartMatch()
  InProgress:     CountDown = WarmUp + MatchTime - now + Start      → SetMatchState(Cooldown)
  Cooldown:       CountDown = Cooldown + WarmUp + Match - now + Start → RestartGame() once (bRestartRequested latch)
OnMatchStateSet (:84) → every AShooterPlayerController::OnMatchStateSet(MatchState, bTeamMatch)
```
All three states use `GetWorld()->GetTimeSeconds()` (not real time).
Defaults (EditDefaultsOnly, overridden in BP): `WarmUpTime 10`, `MatchTime 120`, `CooldownTime 10`. Free for All lasts ten minutes:
`BP_ShooterGameMode` has `MatchTime 600`, set by `docs/maps/set_match_times.py`.
Clients compute their own countdown from values sent by `ServerCheckMatchState` (see controller-and-hud.md).

## Elimination & respawn
1. `AShooterCharacter::RecieveDamage` (server) → `GameMode->CalculateDamage(Attacker, Victim, Dmg)` → health hits 0.
2. `AShooterGameMode::PlayerEliminated(ElimedCharacter, AController* Victim, AController* Attacker)` (:101): takes
   generic controllers since T-0018, so kills by or on bots (AI controllers) score; player states come from
   `AController::PlayerState`. Attacker `AddToScore(1)`, `GameState->UpdateTopScore`, victim `AddToDeaths(1)`,
   `Character->Elim(false)`, then `BroadcastElim` to **every** controller (kill-feed).
   Before that the victim's player state is marked down (`SetDown`; a new soldier clears it through `OnPawnSet`) and
   `GiveAssists` runs: everybody else with at least 25 damage on the victim in the last 8 s (`AShooterPlayerState::AssistDamage`,
   `AssistSeconds`, noted by `AddDamageDealt`) gets an assist. No assist for falls, own grenades or teammates. Assists give no
   score and there are none in Free for All: they only decide the order on the leaderboard between equal kills. The helper sees `UAssistNote`.
3. `AShooterCharacter::Elim` → `DropOrDestroyWeapons` + `MulticaseElim` → after `ElimDelay` (3 s) `ElimTimerFinished`
   → `GameMode->RequestRespawn` (:131): `Reset()+Destroy()` the pawn, `RestartPlayerAtPlayerStart` at a random `APlayerStart` (falls back to `RestartPlayer` if the level has none).
4. Team modes: the new character's `SetSpawnPoint()` then teleports to a matching `ATeamPlayerStart`.
5. Score/deaths only count while `InProgress`, and `RequestRespawn` only respawns while `InProgress` (T-0013). Kills in
   Cooldown still call `Elim` and the kill feed; the victim stays pawnless until travel/restart.

Leaving: `ServerLeaveGame` → `PlayerLeftGame` calls `GameState->RecomputeTopScore(Leaving)` (rebuilds `TopScore`/`TopScoringPlayers` from `PlayerArray`) and calls `Elim(true)`;
the client's `OnLeftGame` delegate then destroys the session (see controller-and-hud.md, Return-to-main-menu).
A disconnect without leaving goes through `Logout`, which also recomputes the top score (T-0013).

Away from the keys (`PlayerController/IdleWatch.cpp`): the server counts, once a second, how long each joined player has done nothing.
Any input counts: walking the server sees itself, everything else (looking around, menus, a stick) the player's machine reports with
`ServerStillHere`, at most every 10 s, at once while a warning is up. After 150 s a quiet countdown, at 180 s out: `ClientIdleLeave` goes to the
main menu, which says why (`TakeLeaveReason`), the server treats it like leaving through the menu, and ends the connection itself after 6 s if the
machine did not go. The clock stands still while dead, before and after the match and outside `Live`/`Planted` in Search and Destroy. Never the host,
never alone, never in the range. Tests (not in Shipping, on the host): `-IdleWarn=8 -IdleOut=16`.

## Teams (`ATeamsGameMode`, `bTeamMatch = true`)
- `AssignTeam(AShooterPlayerState*)` puts an `ET_NoTeam` player state on the smaller team
  (`RedTeam`⇔Green, `BlueTeam`⇔Grey — see GLOSSARY). Called from `PostLogin` and `HandleMatchHasStarted`, and by the
  bot spawner (bots never go through `PostLogin`) (T-0018).
- Choosing a side: `UTeamSelectWidget` over the opening view → `ServerPickSide` → `PickSide` (six at most per side). The
  warm-up is at least 20 s and drops to 4 s once every human has picked. Joining a running match: `HandleStartingNewPlayer`
  holds the soldier back for up to 10 s (`Choosing`, `LetIn`); without bots only the side with room can be picked.
- Changing teams in a running match: pause menu → `ServerChangeSide` → `ChangeSide`. `CanChangeSide` is asked on every machine (the menu shows
  the reason, the server decides): always while the other team has a bot nobody else has asked for, or a player who waits to come over: it is one
  for one and both teams stay as large as they are. Without bots over there only if the numbers stay within one of each other; 30 s between two changes. `PutAcross`: the soldier falls without a death or a kill (`FallQuietly`), then the
  team changes, and the normal respawn brings the new outfit, base and guns, so nothing on a pawn has to be flipped. `SendAcross` puts as many
  bots the other way. Search and Destroy never does it in a running round: it only notes the wish (`bChangesSide`; a second press takes it back) and
  does it in `StartRound` between two rounds, after a half-time switch. Should places have gone missing by then, whoever asked last stays.
- Search and Destroy: `AShooterGameState::Attackers` = green, `Defenders` = grey. Maps without their own `ABombSite` swap the
  bases (`GetBaseOf`), so the defenders start at the sites.
- **MVP of Search and Destroy** (`Search/SearchMvp.*`, drawn by `HUD/MvpPaint.*`): after each round the best of the winning team, at the end the best of the
  winning team over all rounds. Points in one place, `MvpWorth`: kill 50, damage 0.5 a point, assist 20, plant 50 (+125 if it goes off), defuse 350, teammate
  killed -100, teammate's damage -0.5 a point. From one victim nobody gets more than its full health in a round, healed or not, so the leaderboard's damage can be higher.
  Equal: more damage, then who acted first; in the match more rounds as MVP, then more damage. Nobody with 0 points or less.
  The server counts in `AShooterPlayerState::Mvp` and sends only `RoundMvp`, `MatchMvp` (with the name, so it stays when they leave) and `MvpStars`.
  Shown by `MvpPaint::Card`: small under ROUND WON / ROUND LOST, and on the end screen alone for `MomentSeconds` between the result and the table
  (`UMatchBoardWidget`, `SettleAt`). The server adds the same seconds to `CooldownTime`. The scoreboard key brings the table at once; the XP bar waits for it.
  It pays nothing. Log: `[Mvp]`, one line per player and round (not in Shipping). Tests: `Shooter.Test.MvpState`, `MvpMate`, `MvpLeaves`.
- `CalculateDamage` returns 0 for friendly fire (self-damage still allowed).
- `PlayerEliminated` adds 1 to the attacker's team score via `GreenTeamScores()/GreyTeamScores()` — only while
  `InProgress` and never for a self-kill (T-0013).

## Capture the flag (`ACaptureTheFlagGameMode`)
- `PlayerEliminated` skips the team-kill score (calls `AShooterGameMode::PlayerEliminated` directly).
- `AFlagZone::OnSphereOverlap` (**server only**): scores only when the overlapping `AFlag` is the enemy flag, is
  carried by a living (`!IsElimed()`) player of the zone's team → `FlagCaptured(Flag, Zone)` (scores only if
  `bValidCapture`) → `Flag->ResetFlag()`. A loose flag rolling into a zone does nothing.
- Flag pickup is a normal weapon equip with `EWT_Flag`: carrier is forced to crouch, can't jump/aim/fire/swap/grenade
  (checks of `Combat->bHoldingTheFlag` in `AShooterCharacter` input handlers). Own-team flag can't be picked up
  (`AWeapon::OnSphereOverlap`) — touching your own **dropped** flag returns it to base (`ReturnToBaseIfDropped`).
- **Flag lifecycle (T-0014):** while carried, a 0.25 s server `CheckCarrier` timer (plus the carrier's `OnDestroyed`)
  drops the flag when the carrier is eliminated or destroyed, and resets it if the owner is gone. A dropped flag
  returns after `FlagReturnTime` (20 s). `Dropped` calls `UpdateOverlaps()` so a teammate already standing on it
  returns it. `ResetFlag` goes through `SetWeaponState(EWS_intial)`, whose `OnWeaponStateSet` override runs
  `ApplyAtBaseState` on every machine (physics/gravity/collision/outline off). `Logout` resets a flag carried by the
  leaving player.

## Lobby (`ALobbyGameMode`)
`BeginPlay` starts a `LobbyWaitTime` (30 s) timer; `PostLogin` starts early when
`DesiredNumPublicConnections > 0 && PlayerArray.Num() >= DesiredNumPublicConnections`. `StartTravelToMatch`
(renamed from `StartMatch`, which silently overrode `AGameMode::StartMatch` — BUG-053) calls
`Subsystem->StopAdvertisingSession()` then seamless `ServerTravel` to `/Game/Maps/ShooterMap`, `/Game/Maps/Teams` or
`/Game/Maps/CaptureTheFlag` based on `DesiredMatchType` (`"FreeForAll" | "Teams" | "CaptureTheFlag"`; unknown → FFA).
The lobby does not set `bDelayedStart`.

## Replicated state

| Class | Property | Notes |
|---|---|---|
| `AShooterGameState` | `TopScoringPlayers` | used for winner text |
| `AShooterGameState` | `GreenTeamScore`, `GreyTeamScore` (`OnRep_*` → HUD of first local PC) | floats |
| `AShooterPlayerState` | `Score` (engine, `OnRep_Score` → HUD), `Deaths` (`OnRep_Deaths`), `Team` (`OnRep_Team` → `SetTeamColor`), `Assists`, `bDown` (dead or waiting for the next round, polled by the leaderboard) | |

`RedTeam` / `BlueTeam` arrays are **server-only** (not replicated).

## Gotchas / open issues
See `docs/KNOWN_ISSUES.md`. Wave 3a (T-0013/T-0014) fixes are unverified in the editor; things to watch: the flag
can be shoved by the carrier's ragdoll when dropped, and elimination is detected up to 0.25 s late.

## How to extend
- **New game mode:** subclass `AShooterGameMode` (or `ATeamsGameMode`), override `PlayerEliminated` / `CalculateDamage`,
  create a BP, add a map, and add a branch in `ALobbyGameMode::StartTravelToMatch` + a match-type string in the menu.
- **New score type:** put replicated state on `AShooterGameState`/`AShooterPlayerState`, push to HUD via a new
  `AShooterPlayerController::SetHud*` setter (follow the existing "cache if overlay not ready" pattern).

## Shooting range — `Source/Shooter/Range/`, map `/Game/Maps/ShootingRange`
Offline, from the main menu (SHOOTING RANGE). `ARangeGameMode`: no clock, no score to win, no bots of the match; the player comes back
at once (`bOnStage`: no drone, no spawn protection), the reserve stays at ten magazines and grenades refill. `ARangeTarget` places one
target soldier that holds a rifle but never shoots (stands, ducks, strafes, walks, runs) and stands up again 2 s after it fell.
`ARangeGunPlace` keeps one gun on its table (back after 2 s). `URangeWidget`: damage numbers and one quiet line with distance and damage.
**Spray panel** (`URangeWidget::Shot`, `DrawSpray`; left side of the HUD): a dot for each bullet (light to gold), the climb of the recoil alone
as a thin line, the bloom cone of the last shot as a ring, the spray before it faint. All in cm on a wall 25 m away, seen from where the player
aimed at the first shot. A new spray begins after a pause of FireDelay + 0.22 s (at least 0.45 s; guns that fire once per pull FireDelay + 0.8 s).
It hears of shots through `UCombatComponent::OnOwnShot` (only the local human, only the range listens) and reads `AShooterCharacter::GetRecoilMoved`
(the sum of what the recoil turned the view). No panel for launchers. **Spray wall**: 15 m, tag `SprayWall`; `ARangeGameMode::WipeBoard` takes
the old holes away when a new spray hits it. `con log LogTemp Verbose` writes every shot as `[Spray]`.
The map is built by `docs/maps/make_range.py` (safe to run again; "Error saving" = a match has it open). No distant war sounds there.
**The hall** (2026-12-23; before that it was in the open): black, no window, no sun or sky, fixed exposure (`EXPOSURE` in the script). Every glowing line is
only seen (`strip`), the light comes from a lamp beside it, so it looks the same without Lumen. A frame of light at 10, 25, 50, 75 and 100 m. The floor's
material has "Concrete" in its name: that makes the steps sound like stone (`FloorUnder`). It has a roof, so shots ring as in a hangar (`FeelRoom`: hall).
Bounced light and reflections do not search the picture there (`lumen_*_screen_traces` off in the script): they found the thin bright lines only by chance and
walls and floor glittered. The shine beside the frames and on the floor comes from real lamps instead. Keep the floor's roughness even: bumps shimmer as well.
The player is the pack's pilot in plain black (`ARangeGameMode::PlayerLook`, `AShooterCharacter::OwnLook`; made by `docs/characters/make_range_pilot.py`).

## The sky light

A map whose sky light photographs the sky once can open before the sky is ready to be drawn, on the first start after an update. Then the shade is pitch black for the whole match, except with the best light setting. `Source/Shooter/Game/SkyAgain.*` takes that picture again 1 and 3 seconds after a map has opened, on every map, and after 7, 14 and 30 seconds only if the light has still changed or the sky itself is not on the graphics card yet. Every picture holds the game up for 40 ms: those of second 14 and 30 used to hit in the middle of play. `-LogCmds="LogTemp Verbose"` shows each decision (`[Sky]`).

## Controls across matches
A menu's UI-only input mode sits in the viewport client and outlives the travel to the next match: everything was dead there. `ReceivedPlayer()` gives the
keys back to the game, and no pause menu or chat opens while a loading picture covers the screen (`LoadingScreens::IsCovering`).
