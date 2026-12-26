// Fill out your copyright notice in the Description page of Project Settings.


#include "LobbyGameMode.h"
#include "ShooterGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ALobbyGameMode::ALobbyGameMode()
{
	// bDelayedStart stays false: the engine calls StartMatch as soon as the host arrives, and StartMatch travels.
}

void ALobbyGameMode::StartMatch()
{
	Super::StartMatch();
#if !UE_BUILD_SHIPPING
	// Tests: -PlaytestLobbyWait=12 keeps the host in the lobby, so somebody can travel along
	float Wait = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("-PlaytestLobbyWait="), Wait) && Wait > 0.f)
	{
		GetWorldTimerManager().SetTimer(LobbyTimerHandle, this, &ALobbyGameMode::StartTravelToMatch, Wait, false);
		return;
	}
#endif
	// 0.1.0 behaviour (restored in 0.2.1): the host goes straight to the match map; others join mid-match.
	StartTravelToMatch();
}

void ALobbyGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Start the lobby timer when the lobby map loads
	GetWorldTimerManager().SetTimer(
		LobbyTimerHandle,
		this,
		&ALobbyGameMode::StartTravelToMatch,
		LobbyWaitTime,
		false  // Don't loop
	);
}

void ALobbyGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	if (ErrorMessage.IsEmpty() && !AShooterGameMode::IsThemselves(Address, UniqueId)) ErrorMessage = TEXT("Steam could not verify your account");
	if (ErrorMessage.IsEmpty() && Sessions && !Sessions->IsWelcome(Options)) ErrorMessage = TEXT("This match is private");
}

void ALobbyGameMode::PostLogin(APlayerController* newPlayer)
{
	Super::PostLogin(newPlayer);

	int32 numberOfPlayers = GameState.Get()->PlayerArray.Num();

	// Optional: Start match early if lobby is full
	UGameInstance* GameInstance = GetGameInstance();
	if (GameInstance)
	{
		UMultiplayerSessionsSubsystem* Subsystem = GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>();
		if (Subsystem && Subsystem->DesiredNumPublicConnections > 0 && numberOfPlayers >= Subsystem->DesiredNumPublicConnections)
		{
			// Lobby is full, start match immediately
			if (!bMatchStarted)
			{
				// Clear the timer and start now
				GetWorldTimerManager().ClearTimer(LobbyTimerHandle);
				StartTravelToMatch();
			}
		}
	}
}

void ALobbyGameMode::StartTravelToMatch()
{
	if (bMatchStarted) return;  // Prevent multiple calls

	UWorld* world = GetWorld();
	if (world == nullptr) return;

	// Unknown/empty match type (or missing subsystem) falls back to FreeForAll
	FString MatchType = "FreeForAll";
	UGameInstance* GameInstance = GetGameInstance();
	UMultiplayerSessionsSubsystem* Subsystem = GameInstance ? GameInstance->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	if (Subsystem)
	{
		MatchType = Subsystem->DesiredMatchType;
	}
#if !UE_BUILD_SHIPPING
	// Tests: -PlaytestMatch=Teams goes through the lobby like a hosted match, without the menu
	FParse::Value(FCommandLine::Get(), TEXT("-PlaytestMatch="), MatchType);
#endif

	bMatchStarted = true;
	bUseSeamlessTravel = true;

	// Keep advertising the session: the host travels at once, so players join the match in progress (0.1.0 design).

	// Every address names its rules: a map can stand for one mode only
	const EBotMatchMode Mode = MatchType == TEXT("Teams") ? EBotMatchMode::Teams : MatchType == TEXT("SearchAndDestroy") ? EBotMatchMode::SearchAndDestroy
		: MatchType == TEXT("CaptureTheFlag") ? EBotMatchMode::CaptureTheFlag : EBotMatchMode::FreeForAll;
	const UBotMatchSubsystem* Bots = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	if (Bots == nullptr) return;
	const FName Map = UBotMatchSubsystem::TakeNextMap(Mode, Bots->GetMapChoice(Mode, true));
	world->ServerTravel(FString::Printf(TEXT("/Game/Maps/%s?listen?game=%s"), *Map.ToString(), *Bots->GetGameModeFor(Mode).ToString()));
}
