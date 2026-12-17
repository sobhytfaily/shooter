# Known issues ledger

Found by a full read of `Source/` and `Plugins/MultiplayerSessions/Source/` on 2026-11-18. Line numbers are as of
that read — **re-check with grep before editing** (they drift).

**How to use:** a task file (`agents/tasks/`) references issue IDs. When an issue is fixed, change its Status to
`fixed (T-xxxx)` — don't delete rows. New findings get the next free ID in their section.
Severity: **S1** crash / data corruption / game-breaking · **S2** wrong gameplay or visible bug · **S3** minor / polish.
"Verify" = plausible from code, needs in-editor confirmation.

## Bugs

| ID | Sev | Location | Problem | Suggested fix | Status |
|---|---|---|---|---|---|
| BUG-001 | S1 | `ShooterCharacter.cpp:1399` | `Destroyed()` calls `Super::Destroy()` instead of `Super::Destroyed()` — re-enters destroy, `AActor::Destroyed` (and `OnDestroyed` broadcast) never runs for characters | call `Super::Destroyed()` | fixed, unverified in editor (T-0001) |
| BUG-015 | S1 | `ShooterCharacter.cpp:876` (`Landed`) → `TeamsGameMode.cpp:56` | fall damage uses `nullptr` instigator; `ATeamsGameMode::CalculateDamage` dereferences `Attacker` → **crash in Teams/CTF on any damaging fall** | null-check `Attacker`/`Victim` in `CalculateDamage` (return `BaseDamage`) | fixed, unverified in editor (T-0001) |
| BUG-002 | S1 | `LagCompensationComponent.cpp:220,247,253,261` | shotgun SSR damage reads the **victim's** equipped weapon (and skips victims without one); DamageCauser is the victim's weapon | use `Character->GetEqiuppedWeapon()` (shooter) | fixed, unverified in editor (T-0002) |
| BUG-004 | S2 | `Weapon/ProjectileRocket.cpp:85` | `Destroyed()` is empty — no `Super::Destroyed()`; `OnHit` runs only on server so **clients never see rocket impact FX/sound** | call `Super::Destroyed()` (or multicast impact cosmetics) and avoid double FX on server | fixed, unverified in editor (T-0003) |
| BUG-007 | S2 | `Weapon/ProjectileWeapon.cpp:28` vs `Weapon/ProjectileBullet.cpp:60,77` | projectile Owner is the character, but `OnHit` casts `GetOwner()` to `AWeapon` → damage fall-off never applied; server-local SSR branch never sets `TraceStart` | pass weapon via a member/instigator chain; set `TraceStart` in all spawn branches | fixed, unverified in editor (T-0003) |
| BUG-008 | S2 | `PlayerController/ShooterPlayerController.cpp:61` | `GetPingInMilliseconds() * 4` — UE5 already returns ms, so threshold is effectively 30 ms → SSR disabled for most players | drop the `* 4` | fixed, unverified in editor (T-0005) |
| BUG-009 | S2 | `Weapon.cpp:436,501,532` | `!HighPingDelegate.IsBound()` guard → only the first weapon ever binds; swapped/picked-up weapons never get ping updates | use `IsAlreadyBound(this, &AWeapon::OnPingTooHigh)` / `AddUniqueDynamic` | fixed, unverified in editor (T-0004) |
| BUG-010 | S2 | `ShooterPlayerController.cpp:132-170` | `HandleCooldown` runs on every server-side PC and each loops all PCs → N² RPCs; winner text computed from the sending PC's perspective (wrong "You Are The Winner") | send from GameMode once per PC, compute text per recipient (or on client) | fixed, unverified in editor (T-0005) |
| BUG-013 | S2 | `ShooterGameMode.cpp:69,77` | warm-up uses `GetTimeSeconds`, in-progress/cooldown use `GetRealTimeSeconds`; clients use `GetTimeSeconds` → timer drift/desync | use `GetTimeSeconds` everywhere | fixed, unverified in editor (T-0005) |
| BUG-014 | S2 | `TeamsGameMode.cpp:39` | `Logout` override never calls `Super::Logout` | add `Super::Logout(Exiting)` | fixed, unverified in editor (T-0001) |
| BUG-021 | S2 | `Plugins/.../MultiplayerSessionsSubsystem.cpp:39-46` | when a session exists, `DestroySession()` is called but the function **continues** to `CreateSession` → failed/double create | `return;` after `DestroySession()` | fixed, unverified in editor (T-0006) |
| BUG-023 | S2 | `Weapon.cpp:543` | `DestroyWeapon` body commented out → dropped weapons never despawn (actor count grows over a match) | restore destroy-if-still-dropped | fixed, unverified in editor (T-0004) |
| BUG-032 | S2 verify | `CombatComponent.cpp:446,455` vs `ShooterCharacter.cpp:209,1735` | two walk-speed sources: Combat `BaseWalkSpeed/AimWalkSpeed` (BP) vs Character `WalkSpeed/SprintSpeed`; releasing aim restores `BaseWalkSpeed`, not `WalkSpeed` | single source of truth for speed | fixed, unverified in editor (T-0012) |
| BUG-003 | S3 | `LagCompensationComponent.cpp:239` | shotgun SSR distance averages `HitLocations` (endpoints at `TRACE_LENGHT`) → always max fall-off | use confirmed impact points | fixed, unverified in editor (T-0002) |
| BUG-005 | S3 | `CombatComponent.cpp:756,765,831` | inverted lazy-init `Controller = Controller ? Cast(...) : Controller` → grenade/shotgun-shell HUD not updated while `Controller` is null | `Controller == nullptr ? Cast(...) : Controller` | fixed, unverified in editor (T-0009) |
| BUG-006 | S3 | `Weapon/shotgun.cpp:104` | pellet hit-sound pitch `FRandRange(-.5f,.5f)` (≤0 pitch) | e.g. `FRandRange(0.8f,1.2f)` | fixed, unverified in editor (T-0003) |
| BUG-011 | S3 | `ShooterPlayerController.cpp:654` | `ShooterGameMode->LevelStartingTime` dereferenced before null check (crash if PC is used under a non-Shooter GameMode) | null-check | fixed, unverified in editor (T-0005) |
| BUG-012 | S3 | `ShooterGameMode.cpp:143` | `RequestRespawn` indexes `StartActors[RandRange(0,-1)]` when map has no PlayerStart | guard `Num()>0` | fixed, unverified in editor (T-0005) |
| BUG-016 | S3 | `ShooterCharacter.cpp:1376` | `SetTeamColor` guard uses `&&` (should be `||`) | fix condition | fixed, unverified in editor (T-0001) |
| BUG-017 | S3 | `ShooterCharacter.cpp:~248-252` | `BeginPlay` checks `ElimBotSound` but plays `ElimBotSoundSpawn` | check the sound it plays | fixed, unverified in editor (T-0001) |
| BUG-018 | S3 | `ShooterCharacter.cpp:333-335` | Tick fallback `if (!Combat) { Combat = ...; Combat->Character = this; }` dereferences null | remove (Combat is a default subobject) | fixed, unverified in editor (T-0001) |
| BUG-019 | S3 | `ShooterCharacter.cpp:1147` | `SpawnDefaultWeapon` doesn't null-check the spawned weapon | guard | fixed, unverified in editor (T-0001) |
| BUG-020 | S3 | `ShooterHud.cpp:69,83` | kill-feed `ElimMessages` never pruned → grows, holds removed widgets | `ElimMessages.Remove(Msg)` in timer callback | fixed, unverified in editor (T-0009) |
| BUG-022 | S3 | `Plugins/.../Menu.cpp:130` | `OnJoinSession` ignores `Result`, travels even on failure; Join button not re-enabled | handle non-Success | fixed, unverified in editor (T-0006) |
| BUG-024 | S3 | `CaptureTheFlagGameMode.cpp:17`, `CaptureTheFlag/FlagZone.cpp:21` | `bValidCapture` unused; no null checks; overlap not authority-gated | gate on `HasAuthority()`, use the flag | fixed, unverified in editor (T-0014) |
| BUG-026 | S3 | `Config/DefaultInput.ini` | `Gamepad_FaceButton_Left` bound to both Equip and Reload | rebind one | fixed, unverified in editor (T-0017) |
| BUG-027 | S3 | `HUD/ReturnToMainMenu.cpp:222` | `OnLeftGame.AddDynamic` after `ServerLeaveGame` and on every click (dup-bind ensure) | bind once, before the RPC | fixed, unverified in editor (T-0016) |
| BUG-028 | S3 | `CombatComponent.cpp:419` (`LocalFire`) | AR shows a hit marker when crosshair is red **and** `AHitScanWeapon::Fire` shows one → double marker | keep one | fixed, unverified in editor (T-0009) |
| BUG-029 | S3 | `Weapon/shotgun.cpp` (`FireShotgun`) | hit markers use `PlayerCharacter` before it is assigned | assign first | fixed, unverified in editor (T-0003) |
| BUG-030 | S3 | `CombatComponent.cpp:155,1064` | `InterpFov` / `OnRep_CarriedAmmo` dereference `Character` without null check | guard | fixed, unverified in editor (T-0009) |
| BUG-031 | S3 | `GameState/ShooterGameState.cpp:17` | `TopScore` not recomputed when a top player leaves | recompute from `PlayerArray` | fixed, unverified in editor (T-0005 + T-0013) |

## Networking / anti-cheat (server trusts the client)

| ID | Sev | Location | Problem | Suggested fix | Status |
|---|---|---|---|---|---|
| NET-001 | S2 | `CombatComponent.cpp:401,410` | `ServerFire`/`ServerShotgunFire` don't check fire rate (`FireDelay` param unused), ammo, combat state, or target sanity | validate on server; consider `WithValidation` | partial (T-0008) — grenade RPCs + elim/disabled shooters unchecked → NET-011, BUG-039 |
| NET-002 | S2 | `LagCompensationComponent.cpp:105,196,214` | score requests not validated (HitTime window vs `MaxRecordTime`, TraceStart near shooter, rate) | add checks | partial (T-0008) — see BUG-033, BUG-034, NET-008, NET-009, NET-010 |
| NET-003 | S3 | `ShooterCharacter.cpp:1759` | `ServerSetSprinting` trusts client | check `CanSprint()` on server | partial (T-0007) — see NET-012, BUG-044 |
| NET-004 | S3 | `ShooterPlayerController.cpp:121` | client decides its own high-ping status (toggles SSR) | measure ping server-side | fixed, unverified in editor (T-0013) |
| NET-005 | S3 | `ShooterCharacter.h:77`, `.cpp:1625-1645` | damage indicator is a **reliable multicast to everyone** on every hit; only the victim uses it | Client RPC on the victim's controller, unreliable | fixed, unverified in editor (T-0012) |
| NET-006 | S3 | `CombatComponent.h` (`MulticastFire`, `MulticastShotgunFire`) | high-frequency cosmetic multicasts are Reliable | Unreliable | fixed, unverified in editor (T-0011) |
| NET-007 | S3 verify | `ShooterCharacter.cpp:1646` | `SetIsOnLadder` changes movement mode from BP without server/client agreement → CMC corrections | verify BP_Ladder calls it on both sides; else RPC | fixed, unverified in editor (T-0012) — verify BP_Ladder and BP_WatchTower (two volumes) in playtest |

## Performance

| ID | Location | Problem | Suggested fix | Status |
|---|---|---|---|---|
| PERF-001 | `ShooterCharacter.cpp:578,594` | `GConfig->GetFloat` for sensitivity on every Turn/LookUp axis call (2×/frame) | cache; refresh when the menu changes it | fixed, unverified in editor (T-0007) |
| PERF-002 | `ShooterCharacter.cpp:357` (`HideCameraWhenCharacterClose`) | every Tick: `GetComponents` arrays + visibility/owner-no-see churn | run only on mode/threshold change | fixed, unverified in editor (T-0007) |
| PERF-003 | `ShooterCharacter.cpp:331` (`UpdateHudAmmo`) | sets two HUD texts (string+FText alloc) every frame | event-driven (already pushed by weapon/combat) | fixed, unverified in editor (T-0007) |
| PERF-004 | `ShooterPlayerController.cpp:42` | `HideTeamScores()` every Tick in FFA | call once | fixed, unverified in editor (T-0013) |
| PERF-005 | `CombatComponent.cpp:88` | `ReloadEmptyWeapon` every Tick | trigger on ammo change | fixed, unverified in editor (T-0009) |
| PERF-006 | `LagCompensationComponent.cpp:26-77` | ticks on clients too; allocates a TMap + list node per character per server tick | disable tick off-server; ring buffer / fixed array | partial (T-0009) — see PERF-009 |
| PERF-007 | `AWeapon`, `AProjectile`, `APickUp`, `APickUpSpawnPoint`, `UBuffComponent` | `bCanEverTick = true` with empty Tick | disable tick | fixed, unverified in editor (T-0009) |
| PERF-008 | `Weapon.cpp` (ammo logs), `ShooterCharacter.cpp` (`RecieveDamage`, fall damage), `LagCompensationComponent.cpp` ("got in function"), `HitScanWeapon.cpp` ("Hit Rewing") | `UE_LOG Warning` in hot paths | remove or `Verbose` under a project log category | partial (T-0009) — see PERF-010 |

## Tech debt / dead code

| ID | Item |
|---|---|
| DEBT-001 | Legacy input (`BindAction/BindAxis`) — UE5 standard is Enhanced Input. Migration touches BP + ini. |
| DEBT-002 | Raw `UObject*` UPROPERTYs everywhere; UE5 prefers `TObjectPtr<>`. `FHUDPackage` texture pointers are not UPROPERTY. |
| DEBT-003 | `UBuffComponent` empty; `UCombatComponent::ShowGrenadeTrajectory` empty and trajectory spline/mesh/decal properties unused; `UMultiplayerSessionsSubsystem::StartSession` empty; `UOverheadWidget::ShowPlayerNetRole` stub. |
| DEBT-004 | Duplicate getters `GetCombatComponent`/`getCombatComponent`; `SwapToPrimaryWeapon` and `SwapToSecondaryWeapon` are identical toggles. |
| DEBT-005 | Duplicated `ZoomedFov`/`ZoomInterpSpeed` on both `UCombatComponent` and `AWeapon`. |
| DEBT-006 | Misspelled identifiers (see GLOSSARY) — renames require Blueprint redirects (`CoreRedirects`) and must be a dedicated task. |
| DEBT-007 | `AShooterCharacter` is ~1800 lines doing camera, input, health, sprint, ladder, elim, team color — candidate to split into components. |
| DEBT-008 | Root-level `BEFORE_AFTER_CODE_COMPARISON.md`, `HEALING_TIME_OPTIMIZATION.md`, `WEAPON_AMMO_*.md` describe past edits with stale numbers/lines; `Source/Shooter/README.md` only says "UrbanAssualt". |
| DEBT-009 | `GlobalDefaultGameMode` still the ThirdPerson template BP. |

## Sweep 2 findings (2026-12-17, full re-read after waves 1–2)
Four parallel read-only audits (character/combat, weapons/lag-comp, game flow/HUD, sessions/config). Task in brackets.

| ID | Sev | Location | Problem | Suggested fix | Status |
|---|---|---|---|---|---|
| BUG-033 | **S1** | `LagCompensationComponent.cpp` (`GetFrameToCheck` → `ConfirmHit`/`ProjectileConfirmHit` → `MoveBoxes`) | empty `FFramePackage` (victim history empty/too new) reaches `MoveBoxes`, whose `HitBoxInfo[Key]` asserts → **server crash**; triggerable by a crafted HitTime or an honest shot at a just-respawned player | return a miss if `Package.Character == nullptr` or `HitBoxInfo.Num()==0`; use `Find()` in Move/ResetBoxes [T-0010] | fixed, unverified in editor (T-0010) |
| NET-008 | S2 | `LagCompensationComponent.cpp` (`ShotgunServerScoreRequest`), `CombatComponent.cpp` (`ServerShotgunFire`) | pellet count capped at 32, not the shotgun's `numberOfPellets` (10) → 3.2× damage | cap at the weapon's pellet count [T-0010 score request, T-0011 ServerShotgunFire] | fixed, unverified in editor (T-0010 + T-0011) |
| NET-009 | S2 | `LagCompensationComponent.cpp` (`ValidateScoreRequest`, `ProjectileServerScoreRequest`) | rewind window is the full 4 s regardless of ping; projectile velocity/TraceStart client-supplied and unchecked; no world-occlusion trace; credit damage uses the weapon equipped at hit time | bound HitTime by measured ping + margin; store TraceStart/velocity/weapon in the credit; add a visibility trace [T-0010] | fixed, unverified in editor (T-0010) |
| NET-010 | S2 | `LagCompensationComponent.cpp` (`ValidateScoreRequest`) | score requests accepted even when the server weapon's `bUseServerSideRewind` is false (server already applied damage) → double damage | reject when SSR is off (add a getter) [T-0010] | fixed, unverified in editor (T-0010) |
| BUG-034 | S3 | `LagCompensationComponent.cpp` (`UnmatchedScoreRequests`) | only decremented by accepted ServerFire; rejected ServerFire leaks the count → after 3 leaks all SSR hits rejected until respawn | expire by time [T-0010] | fixed, unverified in editor (T-0010) |
| PERF-009 | S3 | `LagCompensationComponent.cpp` (`SaveFramePackage`) | per tick per character: TMap alloc + deep copy into list node | `MoveTemp` or preallocated ring buffer [T-0010] | fixed, unverified in editor (T-0010) |
| PERF-010 | S3 | `Weapon/ProjectileWeapon.cpp` (`Fire`) | "Failed to spawn projectile" Warning on every client/proxy shot | log only on authority with null class [T-0010] | fixed, unverified in editor (T-0010) |
| BUG-036 | S3 verify | `Weapon/ProjectileWeapon.cpp` | server SSR bullet replicates to its owner, who also has a cosmetic bullet → double bullet/FX | make the SSR bullet owner-irrelevant (`bOnlyRelevantToOwner` inverse / `IsNetRelevantFor`) [T-0010] | fixed, unverified in editor (T-0015) |
| NET-011 | S2 | `CombatComponent.cpp` (`ServerLunchGernade`, `ServerLunchSmokeGernade`, `ServerThrow*`) | grenade spawn RPCs still exposed and unvalidated (unlimited grenades); ServerThrow* don't check state/flag/elim | make spawn a private helper; validate ServerThrow* [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-037 | S2 | `CombatComponent.cpp` (`GrenadeButtonPressed`, `ThrowGernade`), `ShooterCharacter.cpp` (`GernadeButtonPressed`, `MulticaseElim`) | grenades usable while dead/disabled; a held grenade released after death spawns from the corpse; trajectory keeps drawing | gate on disabled/elim; cancel hold on elim; re-check in `ServerReleaseGrenade` [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-038 | S2 | `CombatComponent.cpp` (`Reload`, `ThrowGernade`, swap) | client presses R then G/swap within one RTT → reload montage replaced, `bLocallyReloading` stuck true → can't fire until re-equip/respawn | block grenade/swap while `bLocallyReloading`; clear it when the reload montage isn't active [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-039 | S3 | `CombatComponent.cpp` (`CanServerAcceptShot`), `ShooterCharacter.cpp` (`DropOrDestroyWeapons`) | server accepts shots from eliminated/disabled players; `EquippedWeapon` still points at the dropped weapon | reject elim/disabled; null weapon pointers on drop [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-040 | S3 | `CombatComponent.cpp` (`PickUpAmmo` → `Reload` on server) | for remote pawns the server runs the owner reload path → reload montage played twice, server `bLocallyReloading` set | let the owner's `OnRep_CarriedAmmo` trigger reloads; server path sets state only [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-041 | S3 | `CombatComponent.cpp` (server grenade hold) | no server-side max hold; lost release keeps the server in ThrowingGernade; late notify can consume a grenade that never spawns | server max-hold timer (auto-release or cancel+refund) [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-042 | S3 | `ShooterCharacter.cpp` (`FireButtonReleased`, `AimButtonReleased`) | release handlers return early while holding flag/disabled → fire/aim stays "pressed" → auto-fire later | always clear state on release [T-0011] | fixed, unverified in editor (T-0011) |
| BUG-043 | S3 verify | `CombatComponent.cpp` (`ServerFinishSwap`, `FinishSwap`) | `FinishSwapWeapons` only runs on server if state still Swapping; server notify usually reset it first | call `FinishSwapWeapons` from `FinishSwap` on authority (check the swap montage notifies) [T-0011] | fixed, unverified in editor (T-0011) |
| PERF-011 | S3 | `CombatComponent.cpp` (tick) | Combat ticks on every character on every machine just to early-out | enable tick only when locally controlled [T-0011] | fixed, unverified in editor (T-0011) |
| NET-012 | S2 | `ShooterCharacter.cpp` (`UpdateSprint`), `CombatComponent.cpp` (`SetAiming`) | MaxWalkSpeed changed outside the CharacterMovementComponent's saved moves → server simulates moves at old speed → corrections/rubber-banding at ping | custom CMC: compressed sprint/aim flags + `GetMaxSpeed` override (also resolves BUG-032) [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-044 | S2 | `ShooterCharacter.cpp` (`AimButtonPressed` vs `UpdateSprint`) | aiming while sprinting clears sprint locally without telling the server → server/proxies keep `bIsSprinting=true` | let `UpdateSprint` own the transition [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-045 | S3 | `ShooterCharacter.cpp` (`bIsSprinting` replication) | replicates to the owner → late values overwrite local state, speed flicker | `COND_SkipOwner` (or moot after NET-012) [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-046 | S3 | `ShooterCharacter.h` (`bFinishedSwaping`) + `ShooterAnimInstance.cpp` | defaults false → owner left-hand IK wrong during reloads until the first swap | default true [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-047 | S3 | `ShooterAnimInstance.cpp` (`NativeUpdateAnimation`) | `Delta.Yaw / DeltaTime` with no zero guard → NaN lean | guard DeltaTime [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-048 | S3 | `ShooterCharacter.cpp` (`SetIsOnLadder`) | ladder exit hard-codes MaxAcceleration/BrakingDecelerationFlying instead of restoring | cache on enter, restore on exit [T-0012] | fixed, unverified in editor (T-0012) |
| PERF-012 | S3 | `ShooterCharacter.cpp` (`RegenerateHealth`) | health changes every tick while regenerating → replicated + HUD update every frame | regen in 0.1–0.25 s steps [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-049 | S2 | `ShooterPlayerController.cpp` (`ServerCheckMatchState`, `ClientJoinMidGame`) | mid-match joiners in Teams/CTF never get `bShowTeamScores` → team scores never shown | set it on the server from `GameMode->bTeamMatch` [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-050 | S2 | `ShooterGameState.cpp` (`OnRep_*TeamScore`), `ShooterPlayerController.cpp` (`InitTeamScores`) | late joiners see 0\|0 until the next score | `InitTeamScores` reads the GameState values [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-051 | S2 | `ShooterGameMode.cpp` (`RequestRespawn`, `PlayerEliminated`) | players respawned during Cooldown have gameplay enabled; kills still score | no respawn (or disabled pawn) outside InProgress; score only InProgress [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-052 | S2 | `TeamsGameMode.cpp` (`PlayerEliminated`) | self-kills give the team a point | skip when attacker == victim [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-053 | S2 verify | `LobbyGameMode.h/.cpp` | `ALobbyGameMode::StartMatch` hides `AGameMode::StartMatch`; without `bDelayedStart` the engine may start/travel immediately | rename to `StartTravelToMatch`, set `bDelayedStart` [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-054 | S3 | `LobbyGameMode.cpp` (`PostLogin`, `StartMatch`) | `DesiredNumPublicConnections` 0 → starts on first login; unknown match type latches `bMatchStarted` and never travels | require >0 and a known type, fallback FFA [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-055 | S3 | `ShooterHud.cpp` (`AddElimAnnouncement`) | kill marker on suicide / player named "You" | explicit `bLocalKill` flag [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-056 | S3 | `ShooterPlayerController.cpp` (`PollInit`) | first overlay poll overwrites live score/deaths with stale cache | only apply caches that were stored [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-057 | S3 | `ShooterPlayerController.cpp` (`ClientJoinMidGame`), `ShooterHud.cpp` (`AddCaracterOverlay`, `AddAnnouncement`) | uses unresolved `ShooterHUD`; widgets can be created twice; `CreateWidget` not null-checked | resolve HUD lazily; guard duplicates [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-058 | S3 | `ShooterGameMode.cpp` (`BeginPlay`) | "Medium quality on first launch" only runs on the host | move to the PlayerController (local) [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-059 | S3 | `HUD/ScoreboardWidget.cpp`, `ShooterPlayerController.cpp` (`ShowScoreboard`) | scoreboard rebuilt twice per Tab press | refresh once [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-060 | S3 | `ShooterGameMode.cpp` (`Tick`, Cooldown) | `RestartGame()` called every tick until travel | latch [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-061 | S3 | `ShooterPlayerController.cpp` (`ShowReturnToMainMenu`) | `bReturnToMainMenuOpen` survives travel → first Esc does nothing | derive from `IsInViewport()` [T-0013] | fixed, unverified in editor (T-0013) |
| BUG-062 | S2 | `Flag.cpp` (`OnWeaponDropped`), `Weapon.cpp` (`OnSphereOverlap`) | dropped flag never returns; owning team can't touch it to return → flag lost for the match | return timer + owning-team touch returns it [T-0014] | fixed, unverified in editor (T-0014) |
| BUG-063 | S2 verify | `ShooterCharacter.cpp` (`Destroyed`), `CaptureTheFlagGameMode` | carrier disconnects mid-match → flag stays Equipped, unpickable | CTF `Logout` (or flag owner-destroyed hook) resets the flag [T-0014] | fixed, unverified in editor (T-0014) |
| BUG-064 | S3 | `CaptureTheFlag/FlagZone.cpp`, `Flag.cpp` (`ResetFlag`) | overlap runs on clients; a loose (uncarried) flag rolling into a zone captures; reset leaves physics on (extends BUG-024) | authority + carried-only capture; disable physics on reset [T-0014] | fixed, unverified in editor (T-0014) |
| BUG-065 | S3 | `Weapon.cpp` (`OnSphereEndOverlap`) | leaving one weapon clears the prompt of another still-overlapped weapon | clear only if `OverlappingWeapon == this` [T-0014] | fixed, unverified in editor (T-0014) |
| BUG-066 | S3 verify | `Weapon.cpp` (`OnEquippedSecondary` → `SetHudAmmo`) | the secondary weapon can push its ammo to the HUD | only the equipped weapon updates HUD [T-0014] | fixed, unverified in editor (T-0014) |
| BUG-067 | S2 | `Weapon/Projectile.cpp` (`ExplodeDamage`), `ProjectileBullet.cpp`, `ProjectileGranade.cpp` | damage/kill credit lost if the instigator died/respawned before impact (controller looked up at impact) | cache a weak controller at spawn [T-0015] | fixed, unverified in editor (T-0015) |
| BUG-068 | S3 | `PickUps/*` | ammo pickup consumed when useless; standing on a spawn doesn't pick up; failed spawn kills the spawn point; possible double consume | check overlaps after bind; restart timer on failure; consume-once guard [T-0015] | fixed, unverified in editor (T-0015 + PickUpAmmo bool follow-up) |
| BUG-069 | S2 | `MultiplayerSessionsSubsystem.cpp` (`JoinSession`), `HUD/ReturnToMainMenu.cpp` | clients never destroy their old session when the host leaves/drops → every later join fails until restart | destroy an existing session before joining; destroy on return to menu / network failure [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-070 | S2 | `MultiplayerSessionsSubsystem.cpp` (`CreateSession`, `FindSessions`, `JoinSession`) | `LocalPlayer` / `GetPreferredUniqueNetId()` dereferenced unchecked → crash when Steam isn't ready | validate, broadcast failure [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-071 | S2 verify | `HUD/ReturnToMainMenu.cpp` (`OnDestroySession`) | client leave uses short map name `OpenLevel("StartGameMap")` (fragile in packaged builds) | `/Game/Maps/StartGameMap` [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-072 | S2 | `HUD/ReturnToMainMenu.cpp` (`OnDestroySession`) | failed session destroy leaves the player eliminated in the match | travel to menu regardless [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-073 | S3 | `HUD/ReturnToMainMenu.cpp` (`ReturnButtonClicked`) | Return does nothing while dead (no pawn) | fall back to destroy + travel [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-074 | S3 | `Plugins/.../Menu.cpp` (`MenuSetup`, `NativeDestruct`) | subsystem delegates never unbound; double bind possible | unbind in `NativeDestruct`, `AddUnique` [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-075 | S3 | `HUD/ReturnToMainMenu.cpp` (`SetResolution`) | resolution unvalidated, forces fullscreen, no revert | clamp to desktop, keep window mode, confirm/revert [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-076 | S3 | `HUD/ReturnToMainMenu.cpp` (`SaveSensitivity`, `MenuSetup`) | disk flush on every slider tick; saved value not loaded into the slider if BP binds it | flush on teardown; always load [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-077 | S3 | `Plugins/.../Menu.h` (`MenuSetup` default `LobbyPath`) | default `/Game/ThirdPersonCPP/Maps/Lobby` doesn't exist | `/Game/Maps/Lobby` [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-078 | S3 | `Plugins/.../MultiplayerSessionsSubsystem.cpp` (`StartSession` empty) | session stays advertised/joinable after the match starts | stop advertising / StartSession when travelling to the match [T-0016] | fixed, unverified in editor (T-0016) |
| BUG-079 | S3 | `Config/DefaultGame.ini` | `[Script/Engine.GameSession]` missing leading `/` → `MaxPlayers` ignored | fix section name [T-0017] | fixed, unverified in editor (T-0017) |
| BUG-080 | S3 | `Config/DefaultInput.ini` | `bEnableMouseSmoothing=True` adds aim latency | False [T-0017] | fixed, unverified in editor (T-0017) |
| BUG-081 | S3 | `Config/DefaultInput.ini` | gamepad: asymmetric right-stick deadzones; no SwapToSecondary binding (with BUG-026) | fix bindings/deadzones [T-0017]; stick DeltaTime scaling in code [T-0012] | fixed, unverified in editor (T-0017 config + T-0012 code) |
| BUG-082 | S3 | `Source/Shooter/Shooter.Build.cs` | uses UMG/Slate types without listing `UMG`, `Slate`, `SlateCore` | add explicit deps [T-0017] | fixed, unverified in editor (T-0017) |
| BUG-083 | S3 verify | `Source/ShooterEditor.Target.cs` | `bOverrideBuildEnvironment` forces a unique build environment (slower builds) | remove unless needed [T-0017] | fixed, unverified in editor (T-0017) |
| DEBT-010 | — | `ShooterAnimInstance.cpp` (`AnimNotify_PlaySound` never called), `ShooterCharacter.cpp` (dead `inFirst` check in BeginPlay) | dead code | remove [T-0012] | fixed, unverified in editor (T-0012) |
| BUG-084 | S2 | `Weapon/Projectile.cpp` (`BeginPlay`) | the shooter's capsule was blocked by its own projectiles spawned at the muzzle → running/jumping forward while firing felt "pulled back" (user report) | `MoveIgnoreActorAdd` on the instigator in BeginPlay (all machines), removed in `EndPlay` | fixed, unverified in editor (direct, 2026-12-17) |
