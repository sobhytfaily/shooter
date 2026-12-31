// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterPlayerController.h"
#include "Shooter/Chat/MatchChat.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Levels/LevelSubsystem.h"
#include "Shooter/Input/TapHold.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "ShooterPlayerController.h"
#include "Shooter/Announcement.h"
#include "Shooter/HUD/CharacterOverlay.h"
#include "Shooter/ShooterHud.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Shooter/ShooterCharacter.h"
#include "Net/UnrealNetwork.h"
#include "Shooter/ShooterGameMode.h"
#include "Shooter/HUD/Announcement.h"
#include "Shooter/HUD/LoadingScreens.h"
#include "Shooter/HUD/ReturnToMainMenu.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Components/Image.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/HUD/MatchBoardWidget.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/HUD/QuietNote.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/HUD/TeamSelectWidget.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Components/TextBlock.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "MultiplayerSessionsSubsystem.h"
#include "TimerManager.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

AShooterPlayerController::AShooterPlayerController()
{
	CreateDefaultSubobject<UPlayerGuns>(TEXT("Guns"));
	CreateDefaultSubobject<UMatchChat>(TEXT("Chat"));
	CreateDefaultSubobject<UPlayerPurse>(TEXT("Purse"));
}

void AShooterPlayerController::BeginPlay()
{
	Super::BeginPlay();

	ShooterHUD = Cast<AShooterHud>(GetHUD());
	ServerCheckMatchState();

	if (IsLocalController())
	{
		// Set default graphics quality to Medium on first launch (runs on every machine, host or client)
		UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings();
		if (Settings && GConfig)
		{
			bool bHasInitializedGraphics = false;
			GConfig->GetBool(TEXT("Shooter.Settings"), TEXT("HasInitializedGraphics"), bHasInitializedGraphics, GGameUserSettingsIni);
			if (!bHasInitializedGraphics)
			{
				// Scalability levels: 0=Low, 1=Medium, 2=High, 3=Epic
				Settings->SetOverallScalabilityLevel(1);
				Settings->ApplySettings(false);
				Settings->SaveSettings();

				// Mark as initialized so we don't override user settings on next launch
				GConfig->SetBool(TEXT("Shooter.Settings"), TEXT("HasInitializedGraphics"), true, GGameUserSettingsIni);
				GConfig->Flush(false, GGameUserSettingsIni);
			}
		}
	}

	if (IsLocalController() && GetNetMode() == NM_Client && PlayerCameraManager)
	{
		bOnBlack = true;
		PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
		GetWorldTimerManager().SetTimer(BlackTimer, this, &AShooterPlayerController::FadeFromBlack, 4.f, false);   // whatever happens
	}

	if (HasAuthority())
	{
		// Server measures each connection's ping itself (the client's report can't be trusted)
		GetWorldTimerManager().SetTimer(ServerPingTimerHandle, this, &AShooterPlayerController::ServerCheckHighPing, CheckPingFrequency, true);
		GetWorldTimerManager().SetTimer(IdleTimer, this, &AShooterPlayerController::WatchIdle, 1.f, true);
	}
}

void AShooterPlayerController::FadeFromBlack()
{
	if (!bOnBlack) return;
	bOnBlack = false;
	GetWorldTimerManager().ClearTimer(BlackTimer);
	if (PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.4f, FLinearColor::Black, false, false);
}

void AShooterPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Everything below is time sync or HUD work: remote controllers on the server have neither
	if (!IsLocalController()) return;

	TimeSyncRunningTime += DeltaTime;
	if (TimeSyncRunningTime > (ClockSamples.Num() < 4 ? FMath::Min(0.5f, TimeSyncFreq) : TimeSyncFreq))
	{
		ServerRequestServerTime(GetWorld()->GetTimeSeconds());
		TimeSyncRunningTime = 0.f;
	}
	if (!bShowTeamScores && !bTeamScoresHidden)
	{
		HideTeamScores();
	}
	SetHudTime();
	PollInit();
	CheckPing(DeltaTime);
	UpdateIdle();
	UpdateFarWar(DeltaTime);
}

void AShooterPlayerController::UpdateFarWar(float DeltaTime)
{
	if (ARangeGameMode::Is(this)) return;   // no war near the shooting range
	const bool bMatch = MatchState == MatchState::InProgress;
	FarWarPlaying.RemoveAllSwap([](const FFarWarScene& Scene) { return !Scene.Sound.IsValid() || !Scene.Sound->IsPlaying(); });
	if (!bMatch && MatchState != MatchState::WaitingToStart)
	{
		// The match is over (or this is no match at all): it all dies away
		if (FarWarBedPlaying) FarWarBedPlaying->FadeOut(5.f, 0.f);
		FarWarBedPlaying = nullptr;
		for (const FFarWarScene& Scene : FarWarPlaying) Scene.Sound->FadeOut(3.f, 0.f);
		FarWarPlaying.Reset();
		return;
	}

	const float Now = GetWorld()->GetTimeSeconds();
	if (const AShooterCharacter* Me = Cast<AShooterCharacter>(GetPawn()); Me && !Me->IsElimed())
	{
		if (Me->getHealth() < FarWarHealth || Me->GetNearMiss() > 0.f || Now - Me->GetLastShotTime() < 0.5f) FarWarFoughtAt = Now;
		FarWarHealth = Me->getHealth();
	}
	const AShooterGameState* Game = GetWorld()->GetGameState<AShooterGameState>();
	const bool bCounts = bMatch && (Game == nullptr || !Game->IsSearch() || Game->Search.Phase == ESearchPhase::Live || Game->Search.Phase == ESearchPhase::Planted);
	const bool bLastSeconds = bCounts && PhaseTimeLeft > 0.f && PhaseTimeLeft < 15.f;
	const bool bHeld = bLastSeconds || Now - FarWarFoughtAt < 4.f;
	// Steps back at once, comes back slowly
	const float Was = FarWarLevel;
	FarWarLevel = FMath::FInterpConstantTo(FarWarLevel, bHeld ? FarWarInFight : 1.f, DeltaTime, bHeld ? 1.f : 0.09f);

	if (FarWarBed && !IsValid(FarWarBedPlaying))
	{
		FarWarBedPlaying = UGameplayStatics::CreateSound2D(this, FarWarBed, 1.f, 1.f, 0.f, nullptr, false, false);
		if (FarWarBedPlaying)
		{
			FarWarBedPlaying->SetVolumeMultiplier(FarWarBedVolume * FarWarLevel);
			// Anywhere in it, so no two matches begin the same
			FarWarBedPlaying->FadeIn(6.f, 1.f, FMath::FRandRange(0.f, FMath::Max(0.f, FarWarBed->GetDuration() < 600.f ? FarWarBed->GetDuration() - 1.f : 60.f)));
		}
	}
	if (FarWarLevel != Was)
	{
		if (IsValid(FarWarBedPlaying)) FarWarBedPlaying->SetVolumeMultiplier(FarWarBedVolume * FarWarLevel);
		for (const FFarWarScene& Scene : FarWarPlaying) Scene.Sound->SetVolumeMultiplier(Scene.Volume * FarWarLevel);
	}

	FarWarTurn -= DeltaTime;
	if (FarWarTurn <= 0.f || FarWarFront < 0.f)
	{
		if (FarWarFront >= 0.f) bFarWarBusy = !bFarWarBusy;
		const FVector2D& Long = bFarWarBusy ? FarWarBusyTime : FarWarQuietTime;
		if (FarWarTurn <= 0.f) FarWarTurn = FMath::FRandRange(Long.X, Long.Y);
		// The front moves on, it does not jump
		FarWarFront = FarWarFront < 0.f ? FMath::FRandRange(0.f, 360.f) : FMath::Fmod(FarWarFront + 360.f + FMath::FRandRange(-100.f, 100.f), 360.f);
		if (bFarWarBusy) FarWarWait = FMath::Min(FarWarWait, FMath::FRandRange(2.f, 6.f));
	}
	FarWarRareWait -= DeltaTime;
	FarWarWait -= DeltaTime;
	if (FarWarWait > 0.f || bHeld) return;
	const FVector2D& Silence = bFarWarBusy ? FarWarBusySilence : FarWarSilence;
	FarWarWait = FMath::FRandRange(Silence.X, Silence.Y);
	if (FarWarRareWait <= 0.f && FarWarRare.Num() > 0)
	{
		FarWarRareWait = FMath::FRandRange(FarWarRareSilence.X, FarWarRareSilence.Y);
		PlayFarWar(FarWarRare, 180.f);
		return;
	}
	const bool bScene = FarWarScenes.Num() > 0 && FMath::FRand() < (bFarWarBusy ? 0.65f : 0.15f);
	PlayFarWar(bScene ? FarWarScenes : FarWarSounds, bFarWarBusy ? 40.f : 90.f);
}

void AShooterPlayerController::PlayFarWar(const TArray<TObjectPtr<USoundBase>>& From, float Spread)
{
	if (From.Num() == 0) return;
	int32 Pick = FMath::RandHelper(From.Num());
	if (From[Pick] == LastFarWar.Get()) Pick = (Pick + 1) % From.Num();
	USoundBase* Sound = From[Pick];
	if (Sound == nullptr) return;
	LastFarWar = Sound;

	constexpr float Far = 60000.f;
	if (FarWarAir == nullptr)
	{
		// Only a direction: the distance is in the recordings already
		FarWarAir = NewObject<USoundAttenuation>(this);
		FSoundAttenuationSettings& Air = FarWarAir->Attenuation;
		Air.bAttenuate = false;
		Air.bSpatialize = true;
		Air.AttenuationShape = EAttenuationShape::Sphere;
		Air.AttenuationShapeExtents = FVector(Far * 20.f, 0.f, 0.f);
		Air.bAttenuateWithLPF = false;
		Air.bEnableOcclusion = false;
		Air.bEnableReverbSend = false;
		Air.StereoSpread = Far * 0.9f;   // about 24 degrees to each side: it is wide out there
	}
	FVector Eye;
	FRotator Look;
	GetPlayerViewPoint(Eye, Look);
	const FVector From3D = Eye + FRotator(4.f, FarWarFront + FMath::FRandRange(-Spread, Spread), 0.f).Vector() * Far;
	const float Volume = FarWarVolume * FMath::FRandRange(0.55f, 1.f);
	if (UAudioComponent* Playing = UGameplayStatics::SpawnSoundAtLocation(this, Sound, From3D, FRotator::ZeroRotator, Volume * FarWarLevel, FMath::FRandRange(0.92f, 1.05f), 0.f, FarWarAir))
	{
		FFarWarScene& Scene = FarWarPlaying.AddDefaulted_GetRef();
		Scene.Sound = Playing;
		Scene.Volume = Volume;
	}
}

void AShooterPlayerController::ServerCheckHighPing()
{
	// Runs on the server: PlayerState ping here is the one measured on this player's connection
	if (PlayerState == nullptr || IsLocalController()) return; // the listen host has no network ping
	HighPingDelegate.Broadcast(PlayerState->GetPingInMilliseconds() > HighPingThreshold);
}

void AShooterPlayerController::CheckPing(float DeltaTime)
{
	HighPingRunningTime += DeltaTime;
	if (HighPingRunningTime > CheckPingFrequency)
	{
		if (PlayerState == nullptr)
		{
			PlayerState = GetPlayerState<APlayerState>();
		}
		if (PlayerState)
		{
			// Client-side warning icon only; the server decides on its own (ServerCheckHighPing)
			if (PlayerState->GetPingInMilliseconds() > HighPingThreshold)
			{
				HighPingWarning();
				HighPingAnimationTime = 0.f;
			}
		}
		HighPingRunningTime = 0.f;
	}
	bool bHighPingAnimationPlaying = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->HighPingAnimation &&
		ShooterHUD->CharaterOverlay->IsAnimationPlaying(ShooterHUD->CharaterOverlay->HighPingAnimation);
	if (bHighPingAnimationPlaying)
	{
		HighPingAnimationTime += DeltaTime;
		if (HighPingAnimationTime > HighPingDuration)
		{
			StopHighPingWarning();
		}
	}
}
void AShooterPlayerController::ShowReturnToMainMenu()
{
	if (UPlayerPurse* Purse = UPlayerPurse::Of(this)) Purse->CloseMenu();
	if (ReturnToMainMenu == nullptr) ReturnToMainMenu = CreateWidget<UReturnToMainMenu>(this);
	if (ReturnToMainMenu)
	{
		// Derive open state from the widget itself (a stale flag survived level travel)
		if (!ReturnToMainMenu->IsInViewport())
		{
			if (ULoadingScreens::IsCovering(this)) return;
			ReturnToMainMenu->MenuSetup();
		}
		else
		{
			ReturnToMainMenu->MenuTearDown();
		}
	}
}
void AShooterPlayerController::OnRep_ShowTeamScores()
{
	if (bShowTeamScores)
	{
		InitTeamScores();
	}
	else
	{
		HideTeamScores();
	}
}



void AShooterPlayerController::ServerReportPingStatus_Implementation(bool bHighPing)
{
	// Ignored: the server decides high ping from its own measurement (ServerCheckHighPing).
	// RPC kept so existing callers/Blueprints still link.
}
void AShooterPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AShooterPlayerController, MatchState);
	DOREPLIFETIME(AShooterPlayerController, bShowTeamScores);
}

void AShooterPlayerController::HandleCooldown()
{
	// On the server, calculate the announcement text and send it to all clients
	if (HasAuthority())
	{
		AShooterGameState* ShooterGameState = Cast<AShooterGameState>(UGameplayStatics::GetGameState(this));
		if (ShooterGameState)
		{
			// Decide team vs FFA from the game mode: bShowTeamScores isn't set for players who joined mid-match.
			AShooterGameMode* AuthGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : nullptr;
			const bool bTeamMatch = AuthGameMode ? AuthGameMode->bTeamMatch : bShowTeamScores;
			bShowTeamScores = bTeamMatch;
			FString Winner;
			const uint8 Outcome = GetResult(ShooterGameState, bTeamMatch, Winner);

			// OnMatchStateSet calls HandleCooldown on every PC, so only send to this one
			ClientShowResult(Outcome, Winner);
		}
	}

	// Disable gameplay for this player (works on both server and client)
	AShooterCharacter* shooterCharacter = Cast<AShooterCharacter>(GetPawn());
	if (shooterCharacter && shooterCharacter->getCombatComponent())
	{
		shooterCharacter->bDisableGameplay = true;
		shooterCharacter->getCombatComponent()->FireButtonPressed(false);
	}
}

uint8 AShooterPlayerController::GetResult(const AShooterGameState* State, bool bTeams, FString& OutWinner) const
{
	const AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
	if (bTeams)
	{
		const int32 Green = FMath::RoundToInt(State->GreenTeamScore), Grey = FMath::RoundToInt(State->GreyTeamScore);
		if (Green == Grey)
		{
			OutWinner = FString::Printf(TEXT("Both teams  %d - %d"), Green, Grey);
			return (uint8)EMatchOutcome::Draw;
		}
		const ETeam Best = Green > Grey ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
		const bool bOurs = Mine && Mine->GetTeam() == Best;
		// In Search and Destroy both teams wore both colours
		OutWinner = FString::Printf(TEXT("%s team wins  %d - %d"), State->IsSearch() ? (bOurs ? TEXT("Your") : TEXT("The other")) : Green > Grey ? TEXT("Green") : TEXT("Grey"), FMath::Max(Green, Grey), FMath::Min(Green, Grey));
		return (uint8)(Mine && Mine->GetTeam() == Best ? EMatchOutcome::Won : EMatchOutcome::Lost);
	}
	// A top player can have left without the leave menu
	TArray<const AShooterPlayerState*> Top;
	for (const AShooterPlayerState* Each : State->TopScoringPlayers) if (IsValid(Each)) Top.Add(Each);
	if (Top.Num() == 0)
	{
		OutWinner = TEXT("Nobody scored");
		return (uint8)EMatchOutcome::Draw;
	}
	const int32 Kills = FMath::RoundToInt(Top[0]->GetScore());
	if (Top.Num() == 1)
	{
		const bool bMe = Top[0] == Mine;
		OutWinner = FString::Printf(TEXT("%s with %d %s"), bMe ? TEXT("You win") : *(Top[0]->GetPlayerName() + TEXT(" wins")), Kills, Kills == 1 ? TEXT("kill") : TEXT("kills"));
		return (uint8)(bMe ? EMatchOutcome::Won : EMatchOutcome::Lost);
	}
	OutWinner = Top[0]->GetPlayerName();
	for (int32 i = 1; i < FMath::Min(Top.Num(), 4); ++i) OutWinner += TEXT(", ") + Top[i]->GetPlayerName();
	OutWinner += FString::Printf(TEXT(" tied with %d"), Kills);
	return (uint8)(Top.Contains(Mine) ? EMatchOutcome::Draw : EMatchOutcome::Lost);
}

void AShooterPlayerController::BroadcastElim(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause, uint16 How)
{
	// For the levels: the gun, but only of kills that count
	const AShooterCharacter* Body = Victim ? Victim->GetPawn<AShooterCharacter>() : nullptr;
	const AGameState* State = GetWorld()->GetGameState<AGameState>();
	const bool bCounts = Body && Attacker && Attacker != Victim && !Attacker->IsMateOf(Victim) && State && State->GetMatchState() == MatchState::InProgress;
	ClientElimAnnoucement(Attacker, Victim, bHeadShot, Cause, bCounts ? Body->LastDamageGun : LevelGuns::NotCounted, Victim ? Victim->GetWorth() : 0, How, Attacker ? (uint8)FMath::Min(Attacker->Streak, 255) : 0);
}
void AShooterPlayerController::SetHudDamageIndicator(float Angle)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->DeathAmount &&
		ShooterHUD->CharaterOverlay->DamageIndicator;
	if (bHudValid)
	{
		ShooterHUD->CharaterOverlay->DamageIndicator->SetRenderTransformAngle(Angle);
	}
}
void AShooterPlayerController::ClientElimAnnoucement_Implementation(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause, uint8 Gun, uint8 Worth, uint16 How, uint8 Streak)
{
	if (ULevelSubsystem* Levels = UGameInstance::GetSubsystem<ULevelSubsystem>(GetGameInstance())) Levels->CountKill(GetWorld(), Attacker, bHeadShot, Gun, Worth, How, Streak);
	APlayerState* Self = GetPlayerState<APlayerState>();
	if (Victim && Victim == Self)
	{
		SideChangedAt = -100.f;
		LastKiller = Attacker && Attacker != Self ? Attacker->GetPlayerName() : FString();
		bLastHeadShot = bHeadShot;
	}
	if (Attacker && Victim && Self)
	{
		ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
		if (ShooterHUD)
		{
			ShooterHUD->NextElimHeadShot = bHeadShot;
			ShooterHUD->NextElimCause = Cause;
			const AShooterPlayerState* Mine = Cast<AShooterPlayerState>(Self);
			auto SideOf = [&](const AShooterPlayerState* Who)
			{
				if (!IsTeamMatch() || Mine == nullptr || Mine->GetTeam() == ETeam::ET_NoTeam) return EFeedSide::None;
				return Who->GetTeam() == Mine->GetTeam() ? EFeedSide::Friend : EFeedSide::Enemy;
			};
			ShooterHUD->NextKillerSide = SideOf(Attacker);
			ShooterHUD->NextVictimSide = SideOf(Victim);
			if (Attacker == Self && Victim != Self)
			{
				const bool bMate = Attacker->IsMateOf(Victim);
				if (bHeadShot && !bMate)
				{
					if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Headshot_Kill"));
				}
				ShooterHUD->AddKill(Victim->GetPlayerName(), bHeadShot, bMate);
				ShooterHUD->AddElimAnnouncement("You", Victim->GetPlayerName(), !bMate);
				return;
			}
			if (Victim == Self && Attacker != Self)
			{
				ShooterHUD->AddElimAnnouncement(Attacker->GetPlayerName(), "you");
				return;
			}
			if (Attacker == Victim && Attacker == Self)
			{
				ShooterHUD->AddElimAnnouncement("You", "yourself");
				return;
			}
			if (Self != Attacker && Attacker == Victim)
			{
				ShooterHUD->AddElimAnnouncement(Attacker->GetPlayerName(), "themselves");
				return;
			}

			ShooterHUD->AddElimAnnouncement(Attacker->GetPlayerName(), Victim->GetPlayerName());
		}
	}
}

void AShooterPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason)
{
	if (!HasAuthority())
	{
		if (UGameInstance* GI = GetGameInstance())
		{
			if (UMultiplayerSessionsSubsystem* Sessions = GI->GetSubsystem<UMultiplayerSessionsSubsystem>())
			{
				Sessions->BeginHostMigration();
			}
		}
	}
	Super::ClientReturnToMainMenuWithTextReason_Implementation(ReturnReason);
}

void AShooterPlayerController::ClientFeedMessage_Implementation(const FString& Message)
{
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (ShooterHUD)
	{
		ShooterHUD->AddFeedMessage(Message);
	}
}

void AShooterPlayerController::ClientShowResult_Implementation(uint8 Outcome, const FString& Winner)
{
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (ShooterHUD == nullptr) return;
	UMatchBoardWidget* Screen = GetBoard();
	if (Screen == nullptr) return;
	const bool bAgain = Screen->IsResult();
	if (!bAgain)
	{
		Screen->ShowResult((EMatchOutcome)Outcome, Winner);
	}
	if (ShooterHUD->CharaterOverlay) ShooterHUD->CharaterOverlay->RemoveFromParent();
	if (ShooterHUD->AnnouncementWidget) ShooterHUD->AnnouncementWidget->SetVisibility(ESlateVisibility::Hidden);
	if (!Screen->IsInViewport()) Screen->AddToViewport(10);
}

UMatchBoardWidget* AShooterPlayerController::GetBoard()
{
	if (Board == nullptr) Board = CreateWidget<UMatchBoardWidget>(this, UMatchBoardWidget::StaticClass());
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (Board && ShooterHUD && ShooterHUD->CharaterOverlay && ShooterHUD->CharaterOverlay->WeaponAmmoAmount) Board->SetBaseFont(ShooterHUD->CharaterOverlay->WeaponAmmoAmount->GetFont());
	return Board;
}

void AShooterPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	// Re-arm the server ping check if the controller survived seamless travel (BeginPlay doesn't run again)
	if (HasAuthority() && !GetWorldTimerManager().IsTimerActive(ServerPingTimerHandle))
	{
		GetWorldTimerManager().SetTimer(ServerPingTimerHandle, this, &AShooterPlayerController::ServerCheckHighPing, CheckPingFrequency, true);
	}
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(InPawn);
	if (ShooterCharacter)
	{
		// Health bar removed - commented out
		// SetHudHealth(ShooterCharacter->getHealth(), ShooterCharacter->getMaxHealth());

		// Initialize damage overlay on spawn
		SetHudDamageOverlay(ShooterCharacter->getHealth(), ShooterCharacter->getMaxHealth());
	}
}

void AShooterPlayerController::SetHudDeaths(int32 Deaths)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->DeathAmount;
	if (bHudValid)
	{
		FString DeathText = FString::Printf(TEXT("%d"), Deaths);
		ShooterHUD->CharaterOverlay->DeathAmount->SetText(FText::FromString(DeathText));
	}
	else
	{
		bIntializeCharacterOverlay = true;
		bCachedDeaths = true;
		HudDeaths = Deaths;
	}
}

void AShooterPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (InputComponent == nullptr) return;

	InputComponent->BindAction("Quit", IE_Pressed, this, &AShooterPlayerController::ShowReturnToMainMenu);
	// On a controller both share the View button: a tap is the map, holding it the leaderboard
	FTapHold View;
	View.TapAction = "Map";
	View.HoldAction = "Scoreboard";
	View.HoldTime = 0.18f;
	View.Tap = [this] { ToggleMap(); };
	View.Hold = [this] { ShowScoreboard(); };
	View.HoldEnd = [this] { HideScoreboard(); };
	FTapHold::Bind(*InputComponent, *this, MoveTemp(View));
	// And these two D-pad up: a tap pings, holding it talks
	FTapHold Voice;
	Voice.TapAction = "Ping";
	Voice.HoldAction = "Talk";
	Voice.Tap = [this] { PingPressed(); };
	Voice.Hold = [this] { if (UMatchChat* Chat = UMatchChat::Of(this)) Chat->Talk(true); };
	Voice.HoldEnd = [this] { if (UMatchChat* Chat = UMatchChat::Of(this)) Chat->Talk(false); };
	FTapHold::Bind(*InputComponent, *this, MoveTemp(Voice));
	FTapHold::OnPressed(*InputComponent, *this, "Chat", [this] { if (UMatchChat* Chat = UMatchChat::Of(this)) Chat->OpenBox(); });
}

bool AShooterPlayerController::IsBoardOpen() const { return Board && Board->IsInViewport(); }

void AShooterPlayerController::ShowScoreboard()
{
	UMatchBoardWidget* Screen = GetBoard();
	if (Screen && Screen->IsResult()) Screen->SkipMoment();
	if (Screen == nullptr || Screen->IsResult() || Screen->IsInViewport()) return;
	Screen->Open();
	Screen->AddToViewport(10);   // above the game HUD
}

void AShooterPlayerController::ToggleMap()
{
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (ShooterHUD && ShooterHUD->CharaterOverlay && !(Board && Board->IsResult())) ShooterHUD->CharaterOverlay->ToggleMap();
}

void AShooterPlayerController::HideScoreboard()
{
	if (Board && !Board->IsResult()) Board->RemoveFromParent();
}

//void AShooterPlayerController::SetHudHealth(float Health, float MaxHealth)
//{
//	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
//	bool bHudValid = ShooterHUD &&
//		ShooterHUD->CharaterOverlay &&
//		ShooterHUD->CharaterOverlay->HealthBar &&
//		ShooterHUD->CharaterOverlay->HealthText;
//	if (bHudValid)
//	{
//		const float HealthPercent = Health / MaxHealth;
//		ShooterHUD->CharaterOverlay->HealthBar->SetPercent(HealthPercent);
//		FString HealthText = FString::Printf(TEXT("%d / %d"), FMath::CeilToInt(Health), FMath::CeilToInt(MaxHealth));
//		ShooterHUD->CharaterOverlay->HealthText->SetText(FText::FromString(HealthText));
//		float factor = 100 - Health;
//		factor /= 100;
//		factor = factor + (factor / 100 * 20);
//		if(ShooterHUD->CharaterOverlay->LowHealth)
//		ShooterHUD->CharaterOverlay->LowHealth->SetOpacity(factor);
//	}
//	else
//	{
//		bIntializeCharacterOverlay = true;
//		HudHealth = Health;
//		HudMaxHealth = MaxHealth;
//	}
//}

void AShooterPlayerController::SetHudDamageOverlay(float Health, float MaxHealth)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->LowHealth;
	if (bHudValid)
	{
		// Calculate opacity based on health percentage (more damage = more opacity)
		float HealthPercent = Health / MaxHealth;
		float DamagePercent = 1.0f - HealthPercent;  // 0 = full health, 1 = dead
		// Scale it up a bit for better visibility
		float Opacity = DamagePercent * 1.2f;  // Multiply by 1.2 for 20% more intensity
		Opacity = FMath::Clamp(Opacity, 0.0f, 1.0f);  // Clamp between 0 and 1

		ShooterHUD->CharaterOverlay->LowHealth->SetOpacity(Opacity);
	}
	else
	{
		bIntializeCharacterOverlay = true;
		bCachedHealth = true;
		HudHealth = Health;
		HudMaxHealth = MaxHealth;
	}
}

void AShooterPlayerController::SetHudScore(float Score)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->ScoreAmount;
	if (bHudValid)
	{
		FString ScoreText = FString::Printf(TEXT("%d"), FMath::FloorToInt(Score));
		ShooterHUD->CharaterOverlay->ScoreAmount->SetText(FText::FromString(ScoreText));
	}
	else
	{
		bIntializeCharacterOverlay = true;
		bCachedScore = true;
		HudScore = Score;
	}
}

void AShooterPlayerController::SetHudWeaponAmmo(int32 Ammo)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->WeaponAmmoAmount;
	if (bHudValid)
	{
		FString AmmoText = FString::Printf(TEXT("%d"), Ammo);
		ShooterHUD->CharaterOverlay->WeaponAmmoAmount->SetText(FText::FromString(AmmoText));
	}
	else
	{
		bIntializeWeaponAmmo = true;
		HudWeaponAmmo = Ammo;
	}
}
void AShooterPlayerController::SetHudCarriedAmmo(int32 Ammo)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->CarriedWeaponAmmount;
	if (bHudValid)
	{
		FString AmmoText = FString::Printf(TEXT("%d"), Ammo);
		ShooterHUD->CharaterOverlay->CarriedWeaponAmmount->SetText(FText::FromString(AmmoText));
	}
	else
	{
		bIntializeCarriedAmmo = true;
		HudCarriedAmmo = Ammo;
	}
}

void AShooterPlayerController::SetHudMatchCountDown(float CountDownTime)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->MatchCountDownText;
	if (bHudValid)
	{ 
		if (CountDownTime < 0.f)
		{
			ShooterHUD->CharaterOverlay->MatchCountDownText->SetText(FText());
			return;

		}
		int32 Minutes = FMath::FloorToInt(CountDownTime / 60.f);
		int32 Seconds = CountDownTime - Minutes * 60;
		FString CountDownText = FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds);
		ShooterHUD->CharaterOverlay->MatchCountDownText->SetText(FText::FromString(CountDownText));
	}
}

void AShooterPlayerController::SetHudAnnouncementCountDown(float CountDownTime)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->AnnouncementWidget &&
		ShooterHUD->AnnouncementWidget->WarmupTime;
	if (bHudValid)
	{
		if (CountDownTime < 0.f)
		{
			ShooterHUD->AnnouncementWidget->WarmupTime->SetText(FText());
			return;

		}
		int32 Minutes = FMath::FloorToInt(CountDownTime / 60.f);
		int32 Seconds = CountDownTime - Minutes * 60;
		FString CountDownText = FString::Printf(TEXT("%02d:%02d"), Minutes, Seconds);
		ShooterHUD->AnnouncementWidget->WarmupTime->SetText(FText::FromString(CountDownText));
	}
}

void AShooterPlayerController::SetHudGernades(int32 Gernades)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->GernadeText;
	if (bHudValid)
	{
		FString GernadeText = FString::Printf(TEXT("%d"), Gernades);
		ShooterHUD->CharaterOverlay->GernadeText->SetText(FText::FromString(GernadeText));
	}
	else
	{
		HudGernades = Gernades;
	}

}

void AShooterPlayerController::SetHudSmokeGernades(int32 SmokeGernades)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->SmokeGernadeText;
	if (bHudValid)
	{
		FString SmokeGernadeText = FString::Printf(TEXT("%d"), SmokeGernades);
		ShooterHUD->CharaterOverlay->SmokeGernadeText->SetText(FText::FromString(SmokeGernadeText));
	}
	else
	{
		HudSmokeGernades = SmokeGernades;
	}

}

void AShooterPlayerController::OnMatchStateSet(FName State, bool bTeamMatch)
{
	MatchState = State;
	if (MatchState == MatchState::InProgress)
	{
		HandleMatchHasStarted(bTeamMatch);
	}
	else if (MatchState == MatchState::Cooldown)
	{
		HandleCooldown();
	}
}

void AShooterPlayerController::HideTeamScores()
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->GreenTeamScore &&
		ShooterHUD->CharaterOverlay->GreyTeamScore &&
		ShooterHUD->CharaterOverlay->ScoreSpacerText;
	if (bHudValid)
	{
		ShooterHUD->CharaterOverlay->GreenTeamScore->SetText(FText());
		ShooterHUD->CharaterOverlay->GreyTeamScore->SetText(FText());
		ShooterHUD->CharaterOverlay->ScoreSpacerText->SetText(FText());
		bTeamScoresHidden = true;
	}
}

void AShooterPlayerController::InitTeamScores()
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->GreenTeamScore &&
		ShooterHUD->CharaterOverlay->GreyTeamScore &&
		ShooterHUD->CharaterOverlay->ScoreSpacerText;
	if (bHudValid)
	{
		// Show the GameState's current scores (late joiners must not see 0|0)
		AShooterGameState* ShooterGameState = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
		const int32 GreenScore = ShooterGameState ? ShooterGameState->GreenTeamScore : 0;
		const int32 GreyScore = ShooterGameState ? ShooterGameState->GreyTeamScore : 0;
		FString Spacer("|");
		bTeamScoresHidden = false;
		ShooterHUD->CharaterOverlay->GreenTeamScore->SetText(FText::FromString(FString::FromInt(GreenScore)));
		ShooterHUD->CharaterOverlay->GreyTeamScore->SetText(FText::FromString(FString::FromInt(GreyScore)));
		ShooterHUD->CharaterOverlay->ScoreSpacerText->SetText(FText::FromString(Spacer));
	}
}

void AShooterPlayerController::SetHudGreenTeamScore(int32 GreenScore)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->GreenTeamScore;
	if (bHudValid)
	{
		FString ScoreText = FString::Printf(TEXT("%d"), GreenScore);
		ShooterHUD->CharaterOverlay->GreenTeamScore->SetText(FText::FromString(ScoreText));
	}
}

void AShooterPlayerController::SetHudGreyTeamScore(int32 GreyScore)
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->GreyTeamScore;
	if (bHudValid)
	{
		FString ScoreText = FString::Printf(TEXT("%d"), GreyScore);
		ShooterHUD->CharaterOverlay->GreyTeamScore->SetText(FText::FromString(ScoreText));
	}
}



void AShooterPlayerController::SetHudTime()
{
	float TimeLeft = 0.f;
	if (MatchState == MatchState::WaitingToStart) TimeLeft = WarmUpTime - GetServerTime() + LevelStartingTime;
	else if (MatchState == MatchState::InProgress) TimeLeft = WarmUpTime + MatchTime - GetServerTime() + LevelStartingTime;
	else if (MatchState == MatchState::Cooldown) TimeLeft = CooldownTime + WarmUpTime + MatchTime - GetServerTime() + LevelStartingTime;
	const AShooterGameState* Rounds = GetWorld()->GetGameState<AShooterGameState>();
	const bool bRounds = Rounds && Rounds->IsSearch();   // the rounds have a clock of their own
	if (bRounds && MatchState != MatchState::WaitingToStart) TimeLeft = FMath::Max(0.f, Rounds->Search.PhaseEnd - GetServerTime());
	PhaseTimeLeft = TimeLeft;
	uint32 SecondsLeft = FMath::CeilToInt(TimeLeft);
	if (HasAuthority())
	{
		if (ShooterGameMode == nullptr)
		{
			ShooterGameMode = Cast<AShooterGameMode>(UGameplayStatics::GetGameMode(this));
			if (ShooterGameMode)
			{
				LevelStartingTime = ShooterGameMode->LevelStartingTime;
			}
		}
		ShooterGameMode = ShooterGameMode == nullptr ? Cast<AShooterGameMode>(UGameplayStatics::GetGameMode(this)) : ShooterGameMode;
		if (ShooterGameMode && !(bRounds && MatchState != MatchState::WaitingToStart))
		{
			PhaseTimeLeft = ShooterGameMode->GetCountdownTime(); // already relative to LevelStartingTime
			SecondsLeft = FMath::CeilToInt(PhaseTimeLeft);
		}
	}
	if (CountDownInt != SecondsLeft)
	{
		if (MatchState == MatchState::WaitingToStart || MatchState == MatchState::Cooldown)
		{
			SetHudAnnouncementCountDown(TimeLeft);
		}
		if (MatchState == MatchState::InProgress)
		{
			SetHudMatchCountDown(TimeLeft);
		}
	}

	CountDownInt = SecondsLeft;
}

void AShooterPlayerController::PollInit()
{
	if (CharacterOverlay == nullptr)
	{
		ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
		if (ShooterHUD && ShooterHUD->CharaterOverlay)
		{
			CharacterOverlay = ShooterHUD->CharaterOverlay;
				if (CharacterOverlay)
				{
					// Health bar removed - commented out
					// SetHudHealth(HudHealth, HudMaxHealth);

					// Only apply values that were actually cached (stale defaults would overwrite live ones)
					if (bCachedHealth) { bCachedHealth = false; SetHudDamageOverlay(HudHealth, HudMaxHealth); }
					if (bCachedScore) { bCachedScore = false; SetHudScore(HudScore); }
					if (bCachedDeaths) { bCachedDeaths = false; SetHudDeaths(HudDeaths); }
					if (bIntializeCarriedAmmo) SetHudCarriedAmmo(HudCarriedAmmo);
					if (bIntializeWeaponAmmo) SetHudWeaponAmmo(HudWeaponAmmo);
					if (bShowTeamScores) InitTeamScores();

							AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(GetPawn());
							if (ShooterCharacter && ShooterCharacter->getCombatComponent())
							{
								SetHudGernades(ShooterCharacter->getCombatComponent()->GetGernades());
								SetHudSmokeGernades(ShooterCharacter->getCombatComponent()->GetSmokeGernades());
							}
						}
					}
					}
				}

float AShooterPlayerController::GetServerTime()
{
	if (HasAuthority())
	{
		return GetWorld()->GetTimeSeconds();
	}
	else return GetWorld()->GetTimeSeconds() + ServerClientDelta;
}

void AShooterPlayerController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	if (IsLocalController())
	{
		// The view outlives the match, and so does "menus only": a menu still open when the last match went took every key along into this one
		SetInputMode(FInputModeGameOnly());
		ServerRequestServerTime(GetWorld()->GetTimeSeconds());
	}
}



void AShooterPlayerController::OnRep_MatchState()
{
	if (MatchState == MatchState::InProgress)
	{
		HandleMatchHasStarted(bShowTeamScores);
	}
	else if (MatchState == MatchState::Cooldown)
	{
		HandleCooldown();
	}
}

void AShooterPlayerController::HandleMatchHasStarted(bool bTeamMatch)
{
	if (HasAuthority())
	{
		bShowTeamScores = bTeamMatch;
	}
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (ShooterHUD)
	{
		if(ShooterHUD->CharaterOverlay == nullptr)
		{
			ShooterHUD->AddCaracterOverlay();
		}
		if (Board)
		{
			Board->RemoveFromParent();
			Board = nullptr;
		}
		if (ShooterHUD->AnnouncementWidget)
		{
			ShooterHUD->AnnouncementWidget->SetVisibility(ESlateVisibility::Hidden);
		}

		// Initialize team scores for both server and clients
		if (bTeamMatch || bShowTeamScores)
		{
			InitTeamScores();
		}
		else
		{
			HideTeamScores();
		}
	}
}

AShooterCharacter* AShooterPlayerController::GetWatched() const { return IsValid(Spectator) ? Spectator->GetWatched() : nullptr; }

void AShooterPlayerController::OnSearchChanged(const FSearchRound& Old, const FSearchRound& New)
{
	if (Old.Phase == New.Phase && Old.Round == New.Round) return;
	SearchPhaseSince = FApp::GetCurrentTime();
	const AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
	const bool bMine = Mine && Mine->GetTeam() == New.Winner;
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	switch (New.Phase)
	{
	case ESearchPhase::Prepare:
		if (New.Round > 1 && PlayerCameraManager) PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.8f, FLinearColor::Black, false, false);
		break;
	case ESearchPhase::Live: if (Audio) Audio->PlayInterface(TEXT("SW_Round_Go")); break;
	case ESearchPhase::Planted: if (Audio) Audio->PlayInterface(TEXT("SW_Bomb_Planted")); break;
	case ESearchPhase::RoundOver:
		if (Audio && New.How == ERoundEnd::Defused) Audio->PlayInterface(TEXT("SW_Bomb_Defused"));
		if (Audio && bMine && New.How != ERoundEnd::Exploded) Audio->PlayInterface(TEXT("SW_Round_Won"), 0.9f);   // after an explosion it would drown
		break;
	default: break;
	}
}


void AShooterPlayerController::Dazzle(float Power)
{
	if (Power < 0.05f || Power < DazzleNow * 0.8f) return;
	DazzlePower = Power;
	DazzleAt = GetWorld()->GetTimeSeconds();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Flash_Ring"), 0.25f + 0.6f * Power);
}

void AShooterPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (DazzlePower > 0.f)
	{
		// White for a while, then the world comes back
		const float T = GetWorld()->GetTimeSeconds() - DazzleAt, Hold = 2.1f * FMath::Square(DazzlePower), Back = 0.7f + 2.3f * DazzlePower;
		const float Left = 1.f - FMath::Clamp((T - Hold) / Back, 0.f, 1.f);
		const AShooterCharacter* Mine = Cast<AShooterCharacter>(GetPawn());
		const bool bOver = Left <= 0.f || ((Mine == nullptr || Mine->IsElimed()) && GetWatched() == nullptr);
		DazzleNow = bOver ? 0.f : FMath::Pow(Left, 1.5f) * FMath::Min(1.f, 0.35f + DazzlePower);
		if (PlayerCameraManager)
		{
			if (bOver) PlayerCameraManager->StopCameraFade();
			else PlayerCameraManager->SetManualCameraFade(DazzleNow, FLinearColor(0.95f, 0.95f, 0.92f), false);
		}
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->SetDeaf(DazzleNow);
		if (bOver) DazzlePower = 0.f;
	}
	if (SideChoice)
	{
		if (!SideChoice->Update()) { SideChoice = nullptr; bSideChoiceDone = true; }
	}
	else if (!bSideChoiceDone && IsValid(Intro) && !Intro->IsRespawn() && (MatchState == MatchState::WaitingToStart || (MatchState == MatchState::InProgress && GetPawn() == nullptr))) SideChoice = UTeamSelectWidget::Begin(this);
	// No soldier while a round is running (joined late): somebody to watch, whatever the opening does
	if (GetPawn() == nullptr && !IsValid(Intro) && !IsValid(Spectator) && GetWorld()->GetTimeSeconds() > 2.f && ASpectateCamera::AnybodyToWatch(this)) ASpectateCamera::Begin(this);

}

void AShooterPlayerController::ServerPickSide_Implementation(ETeam Side)
{
	if (ATeamsGameMode* Mode = GetWorld()->GetAuthGameMode<ATeamsGameMode>()) Mode->PickSide(GetPlayerState<AShooterPlayerState>(), Side);
}

void AShooterPlayerController::ServerChangeSide_Implementation()
{
	if (ATeamsGameMode* Mode = GetWorld()->GetAuthGameMode<ATeamsGameMode>()) Mode->ChangeSide(GetPlayerState<AShooterPlayerState>());
}

void AShooterPlayerController::ClientSideChanged_Implementation(ETeam Side)
{
	Pings.Reset();   // they were for the other team
	SideChangedAt = GetWorld()->GetTimeSeconds();
	// Elsewhere the view from above says it, while the soldier is on the way back
	const AShooterGameState* Rounds = GetWorld()->GetGameState<AShooterGameState>();
	if (Rounds && Rounds->IsSearch()) if (UQuietNote* Note = GetNote()) Note->Say(TEXT("NEW TEAM"), Side == ETeam::ET_GreenTeam ? TEXT("GREEN TEAM") : TEXT("GREY TEAM"));
}

void AShooterPlayerController::ClientWarmUpChanged_Implementation(float WarmUp) { WarmUpTime = WarmUp; }

void AShooterPlayerController::AutoManageActiveCameraTarget(AActor* SuggestedTarget)
{
	// The opening hands over the view itself
	if (IsValid(Intro) && !Intro->IsWithBody()) SetViewTarget(Intro);
	else if (IsValid(Spectator) && !Spectator->IsWithBody()) SetViewTarget(Spectator);
	else Super::AutoManageActiveCameraTarget(SuggestedTarget);
}

void AShooterPlayerController::SetViewTarget(AActor* NewViewTarget, FViewTargetTransitionParams Transition)
{
	if (HeldView.IsValid()) WaitingView = NewViewTarget;
	else Super::SetViewTarget(NewViewTarget, Transition);
}

void AShooterPlayerController::HoldView(AActor* At)
{
	AActor* Before = GetViewTarget();
	SetViewTarget(At);
	HeldView = At;
	WaitingView = Before;
	// The host decides by the place of the camera what it still tells this player about: for the host it stays where the player is
	if (PlayerCameraManager) PlayerCameraManager->bUseClientSideCameraUpdates = false;
}

void AShooterPlayerController::LetViewGo()
{
	AActor* Back = WaitingView.IsValid() && WaitingView != this ? WaitingView.Get() : GetPawn();
	HeldView = WaitingView = nullptr;
	if (PlayerCameraManager) PlayerCameraManager->bUseClientSideCameraUpdates = true;
	if (Back) SetViewTarget(Back);
	else AutoManageActiveCameraTarget(this);
}

void AShooterPlayerController::HighPingWarning()
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->HighPingImage &&
		ShooterHUD->CharaterOverlay->HighPingAnimation;
	if (bHudValid)
	{
		ShooterHUD->CharaterOverlay->HighPingImage->SetOpacity(1.f);
		ShooterHUD->CharaterOverlay->PlayAnimation(ShooterHUD->CharaterOverlay->HighPingAnimation, 0.f, 5);
	}
}

void AShooterPlayerController::StopHighPingWarning()
{
	ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	bool bHudValid = ShooterHUD &&
		ShooterHUD->CharaterOverlay &&
		ShooterHUD->CharaterOverlay->HighPingImage &&
		ShooterHUD->CharaterOverlay->HighPingAnimation;
	if (bHudValid)
	{
		ShooterHUD->CharaterOverlay->HighPingImage->SetOpacity(0.f);
		if (ShooterHUD->CharaterOverlay->IsAnimationPlaying(ShooterHUD->CharaterOverlay->HighPingAnimation))
		{
			ShooterHUD->CharaterOverlay->StopAnimation(ShooterHUD->CharaterOverlay->HighPingAnimation);
		}
 	}
}

void AShooterPlayerController::ClientJoinMidGame_Implementation(FName StateOfMatch, float WarmUp, float Match, float StartingTime, float Cooldown)
{
	WarmUpTime = WarmUp;
	MatchTime = Match;
	LevelStartingTime = StartingTime;
	MatchState = StateOfMatch;
	CooldownTime = Cooldown;
	OnMatchStateSet(MatchState);
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	// The level from above until the match starts; whoever joins later dives straight in
	if (Intro == nullptr && GetWorld() && MatchState != MatchState::Cooldown && !ARangeGameMode::Is(this)) Intro = AMatchIntroCamera::Begin(this);
	FadeFromBlack();
}

void AShooterPlayerController::ServerCheckMatchState_Implementation()
{
	AShooterGameMode* GameMode = Cast<AShooterGameMode>(UGameplayStatics::GetGameMode(this));
	if (GameMode)
	{
		WarmUpTime = GameMode->WarmUpTime;
		MatchTime = GameMode->MatchTime;
		LevelStartingTime = GameMode->LevelStartingTime;
		CooldownTime = GameMode->CooldownTime;
		MatchState = GameMode->GetMatchState();
		bShowTeamScores = GameMode->bTeamMatch;
		ClientJoinMidGame(MatchState, WarmUpTime, MatchTime, LevelStartingTime, CooldownTime);
		if (MatchState == MatchState::Cooldown)
		{
			HandleCooldown(); // joined during cooldown: send this player its winner announcement
		}
	}
}

void AShooterPlayerController::ServerRequestServerTime_Implementation(float TimeOfClientRequest)
{
	// Packets are handled before the world clock moves on to this frame
	float ServerTime = GetWorld()->GetTimeSeconds() + GetWorld()->GetDeltaSeconds();
	ClientReportServerTime(TimeOfClientRequest, ServerTime);
}

void AShooterPlayerController::ClientReportServerTime_Implementation(float TimeOfClientRequest, float TimeServerRecieveClientRequest)
{
	const float Now = GetWorld()->GetTimeSeconds() + GetWorld()->GetDeltaSeconds();
	const float RoundTripTime = Now - TimeOfClientRequest;
	if (RoundTripTime < 0.f) return;   // asked before a map change
	const float Trip = 0.5f * RoundTripTime;
	if (ClockSamples.Num() >= 8) ClockSamples.RemoveAt(0);
	ClockSamples.Add(FVector2D(RoundTripTime, TimeServerRecieveClientRequest + Trip - Now));
	FVector2D Best = ClockSamples[0];
	for (const FVector2D& Sample : ClockSamples) if (Sample.X <= Best.X) Best = Sample;
	ServerClientDelta = Best.Y;
	// The trip follows the last few answers only: a ping can change, but one late packet must not shift every hit
	float Quickest = RoundTripTime;
	for (int32 i = FMath::Max(0, ClockSamples.Num() - 3); i < ClockSamples.Num(); ++i) Quickest = FMath::Min(Quickest, (float)ClockSamples[i].X);
	SingleTripTime = 0.5f * Quickest;
}
