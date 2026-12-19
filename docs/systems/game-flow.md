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
Defaults (EditDefaultsOnly, overridden in BP): `WarmUpTime 10`, `MatchTime 120`, `CooldownTime 10`.
Clients compute their own countdown from values sent by `ServerCheckMatchState` (see controller-and-hud.md).

## Elimination & respawn
1. `AShooterCharacter::RecieveDamage` (server) → `GameMode->CalculateDamage(Attacker, Victim, Dmg)` → health hits 0.
2. `AShooterGameMode::PlayerEliminated(ElimedCharacter, AController* Victim, AController* Attacker)` (:101): takes
   generic controllers since T-0018, so kills by or on bots (AI controllers) score; player states come from
   `AController::PlayerState`. Attacker `AddToScore(1)`, `GameState->UpdateTopScore`, victim `AddToDeaths(1)`,
   `Character->Elim(false)`, then `BroadcastElim` to **every** controller (kill-feed).
3. `AShooterCharacter::Elim` → `DropOrDestroyWeapons` + `MulticaseElim` → after `ElimDelay` (3 s) `ElimTimerFinished`
   → `GameMode->RequestRespawn` (:131): `Reset()+Destroy()` the pawn, `RestartPlayerAtPlayerStart` at a random `APlayerStart` (falls back to `RestartPlayer` if the level has none).
4. Team modes: the new character's `SetSpawnPoint()` then teleports to a matching `ATeamPlayerStart`.
5. Score/deaths only count while `InProgress`, and `RequestRespawn` only respawns while `InProgress` (T-0013). Kills in
   Cooldown still call `Elim` and the kill feed; the victim stays pawnless until travel/restart.

Leaving: `ServerLeaveGame` → `PlayerLeftGame` calls `GameState->RecomputeTopScore(Leaving)` (rebuilds `TopScore`/`TopScoringPlayers` from `PlayerArray`) and calls `Elim(true)`;
the client's `OnLeftGame` delegate then destroys the session (see controller-and-hud.md, Return-to-main-menu).
A disconnect without leaving goes through `Logout`, which also recomputes the top score (T-0013).

## Teams (`ATeamsGameMode`, `bTeamMatch = true`)
- `AssignTeam(AShooterPlayerState*)` puts an `ET_NoTeam` player state on the smaller team
  (`RedTeam`⇔Green, `BlueTeam`⇔Grey — see GLOSSARY). Called from `PostLogin` and `HandleMatchHasStarted`, and by the
  bot spawner (bots never go through `PostLogin`) (T-0018).
- Choosing a side: `UTeamSelectWidget` over the opening view → `ServerPickSide` → `PickSide` (six at most per side). The
  warm-up is at least 20 s and drops to 4 s once every human has picked. Joining a running match: `HandleStartingNewPlayer`
  holds the soldier back for up to 10 s (`Choosing`, `LetIn`); without bots only the side with room can be picked.
- Search and Destroy: `AShooterGameState::Attackers` = green, `Defenders` = grey. Maps without their own `ABombSite` swap the
  bases (`GetBaseOf`), so the defenders start at the sites.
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
| `AShooterPlayerState` | `Score` (engine, `OnRep_Score` → HUD), `Deaths` (`OnRep_Deaths`), `Team` (`OnRep_Team` → `SetTeamColor`) | |

`RedTeam` / `BlueTeam` arrays are **server-only** (not replicated).

## Gotchas / open issues
See `docs/KNOWN_ISSUES.md`. Wave 3a (T-0013/T-0014) fixes are unverified in the editor; things to watch: the flag
can be shoved by the carrier's ragdoll when dropped, and elimination is detected up to 0.25 s late.

## How to extend
- **New game mode:** subclass `AShooterGameMode` (or `ATeamsGameMode`), override `PlayerEliminated` / `CalculateDamage`,
  create a BP, add a map, and add a branch in `ALobbyGameMode::StartTravelToMatch` + a match-type string in the menu.
- **New score type:** put replicated state on `AShooterGameState`/`AShooterPlayerState`, push to HUD via a new
  `AShooterPlayerController::SetHud*` setter (follow the existing "cache if overlay not ready" pattern).
