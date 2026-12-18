// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterPlayerController.h"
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
#include "Shooter/HUD/ReturnToMainMenu.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Components/Image.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/HUD/ScoreboardWidget.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "MultiplayerSessionsSubsystem.h"
#include "TimerManager.h"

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

	if (HasAuthority())
	{
		// Server measures each connection's ping itself (the client's report can't be trusted)
		GetWorldTimerManager().SetTimer(ServerPingTimerHandle, this, &AShooterPlayerController::ServerCheckHighPing, CheckPingFrequency, true);
	}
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
	UpdateFarWar(DeltaTime);
}

void AShooterPlayerController::UpdateFarWar(float DeltaTime)
{
	if (FarWarSounds.Num() == 0) return;
	FarWarWait -= DeltaTime;
	if (FarWarWait > 0.f) return;
	FarWarWait = FMath::FRandRange(FarWarSilence.X, FarWarSilence.Y);
	int32 Pick = FMath::RandHelper(FarWarSounds.Num());
	if (Pick == LastFarWar) Pick = (Pick + 1) % FarWarSounds.Num();
	LastFarWar = Pick;
	UGameplayStatics::PlaySound2D(this, FarWarSounds[Pick], FarWarVolume * FMath::FRandRange(0.5f, 1.f), FMath::FRandRange(0.92f, 1.04f));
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
	if (ReturnToMainMenuWidget == nullptr) return;
	if (ReturnToMainMenu == nullptr)
	{
		ReturnToMainMenu = CreateWidget<UReturnToMainMenu>(this, ReturnToMainMenuWidget);
	}
	if (ReturnToMainMenu)
	{
		// Derive open state from the widget itself (a stale flag survived level travel)
		if (!ReturnToMainMenu->IsInViewport())
		{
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
			FString AnnouncementText = Announcement::NewMatchStartsIn;
			FString InfoTextString;

			// Decide team vs FFA from the game mode: bShowTeamScores isn't set for players who joined mid-match.
			AShooterGameMode* AuthGameMode = GetWorld() ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : nullptr;
			const bool bTeamMatch = AuthGameMode ? AuthGameMode->bTeamMatch : bShowTeamScores;
			if (bTeamMatch)
			{
				InfoTextString = GetTeamsInfoText(ShooterGameState);
			}
			else
			{
				TArray<AShooterPlayerState*> TopPlayers = ShooterGameState->TopScoringPlayers;
				InfoTextString = GetInfoText(TopPlayers);
			}

			// OnMatchStateSet calls HandleCooldown on every PC, so only send to this one
			ClientShowCooldownAnnouncement(AnnouncementText, InfoTextString);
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

FString AShooterPlayerController::GetInfoText(const TArray<class AShooterPlayerState*>& Players)
{
	AShooterPlayerState* CurrentPlayerState = GetPlayerState<AShooterPlayerState>();
	if (CurrentPlayerState == nullptr) return FString();
	// Skip stale entries (a top player who disconnected without using the leave menu).
	TArray<AShooterPlayerState*> ValidPlayers;
	for (AShooterPlayerState* TopPlayer : Players)
	{
		if (IsValid(TopPlayer)) ValidPlayers.Add(TopPlayer);
	}
	FString InfoTextString;
	if (ValidPlayers.Num() == 0)
	{
		InfoTextString = Announcement::ThereIsNoWinner;
	}
	else if (ValidPlayers.Num() == 1 && ValidPlayers[0] == CurrentPlayerState)
	{
		InfoTextString = Announcement::YouAreTheWinner;
	}
	else if (ValidPlayers.Num() == 1)
	{
		InfoTextString = FString::Printf(TEXT("Winner: \n%s"), *ValidPlayers[0]->GetPlayerName());
	}
	else
	{
		InfoTextString = Announcement::PlayersTiedForTheWin;
		InfoTextString.Append(FString("\n"));
		for (AShooterPlayerState* TiedPlayer : ValidPlayers)
		{
			InfoTextString.Append(FString::Printf(TEXT("%s\n"), *TiedPlayer->GetPlayerName()));
		}
	}
	return InfoTextString;
}

FString AShooterPlayerController::GetTeamsInfoText(AShooterGameState* ShooterGameState)
{
	if (ShooterGameState == nullptr) return FString();
	FString InfoTextString;

	const int32 GreenTeamScore = ShooterGameState->GreenTeamScore;
	const int32 GreyTeamScore = ShooterGameState->GreyTeamScore;

	if (GreenTeamScore == 0 && GreyTeamScore == 0)
	{
		InfoTextString = Announcement::ThereIsNoWinner;
	}
	else if (GreenTeamScore == GreyTeamScore)
	{
		InfoTextString = FString::Printf(TEXT("%s\n"), *Announcement::TeamsTiedForTheWin);
		InfoTextString.Append(Announcement::GreenTeam);
		InfoTextString.Append(TEXT("\n"));
		InfoTextString.Append(Announcement::GreyTeam);
		InfoTextString.Append(TEXT("\n"));
	}
	else if (GreenTeamScore > GreyTeamScore)
	{
		InfoTextString = Announcement::GreenTeamWins;
		InfoTextString.Append(TEXT("\n"));
		InfoTextString.Append(FString::Printf(TEXT("%s: %d\n"), *Announcement::GreenTeam, GreenTeamScore));
		InfoTextString.Append(FString::Printf(TEXT("%s: %d\n"), *Announcement::GreyTeam, GreyTeamScore));
	}
	else if (GreenTeamScore < GreyTeamScore)
	{
		InfoTextString = Announcement::GreyTeamWins;
		InfoTextString.Append(TEXT("\n"));
		InfoTextString.Append(FString::Printf(TEXT("%s: %d\n"), *Announcement::GreyTeam, GreyTeamScore));
		InfoTextString.Append(FString::Printf(TEXT("%s: %d\n"), *Announcement::GreenTeam, GreenTeamScore));
	}
	return InfoTextString; 
}

void AShooterPlayerController::BroadcastElim(AShooterPlayerState* Attacker, AShooterPlayerState* Victim)
{
	ClientElimAnnoucement(Attacker, Victim);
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
void AShooterPlayerController::ClientElimAnnoucement_Implementation(AShooterPlayerState* Attacker, AShooterPlayerState* Victim)
{
	APlayerState* Self = GetPlayerState<APlayerState>();
	if (Attacker && Victim && Self)
	{
		ShooterHUD = ShooterHUD == nullptr ? ShooterHUD = Cast<AShooterHud>(GetHUD()) : ShooterHUD;
		if (ShooterHUD)
		{
			if (Attacker == Self && Victim != Self)
			{
				ShooterHUD->AddElimAnnouncement("You", Victim->GetPlayerName(), true);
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

void AShooterPlayerController::ClientShowCooldownAnnouncement_Implementation(const FString& AnnouncementText, const FString& InfoText)
{
	ShooterHUD = ShooterHUD == nullptr ? Cast<AShooterHud>(GetHUD()) : ShooterHUD;
	if (ShooterHUD == nullptr) return;

	// Remove character overlay
	if (ShooterHUD->CharaterOverlay)
	{
		ShooterHUD->CharaterOverlay->RemoveFromParent();
	}

	// Lazily create the announcement widget if it wasn't created during warmup.
	// This is the common case on clients that joined after WaitingToStart ended.
	if (ShooterHUD->AnnouncementWidget == nullptr)
	{
		ShooterHUD->AddAnnouncement();
	}

	// Show announcement widget with match results
	if (ShooterHUD->AnnouncementWidget &&
		ShooterHUD->AnnouncementWidget->AnnouncementText &&
		ShooterHUD->AnnouncementWidget->infoText)
	{
		ShooterHUD->AnnouncementWidget->SetVisibility(ESlateVisibility::Visible);
		ShooterHUD->AnnouncementWidget->AnnouncementText->SetText(FText::FromString(AnnouncementText));
		ShooterHUD->AnnouncementWidget->infoText->SetText(FText::FromString(InfoText));
	}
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
	InputComponent->BindAction("Scoreboard", IE_Pressed,  this, &AShooterPlayerController::ShowScoreboard);
	InputComponent->BindAction("Scoreboard", IE_Released, this, &AShooterPlayerController::HideScoreboard);
}

void AShooterPlayerController::ShowScoreboard()
{
	if (ScoreboardClass == nullptr) return;

	if (ScoreboardWidget == nullptr)
	{
		ScoreboardWidget = CreateWidget<UScoreboardWidget>(this, ScoreboardClass);
	}
	if (ScoreboardWidget)
	{
		ScoreboardWidget->RefreshScoreboard();
		ScoreboardWidget->AddToViewport(10); // zorder above the game HUD
	}
}

void AShooterPlayerController::HideScoreboard()
{
	if (ScoreboardWidget && ScoreboardWidget->IsInViewport())
	{
		ScoreboardWidget->RemoveFromParent();
	}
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
		if (ShooterGameMode)
		{
			SecondsLeft = FMath::CeilToInt(ShooterGameMode->GetCountdownTime()); // already relative to LevelStartingTime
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
	if (ShooterHUD && MatchState == MatchState::WaitingToStart)
	{
		ShooterHUD->AddAnnouncement();
	}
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
