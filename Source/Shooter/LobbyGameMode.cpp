// Fill out your copyright notice in the Description page of Project Settings.


#include "LobbyGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "MultiplayerSessionsSubsystem.h"
#include "TimerManager.h"

ALobbyGameMode::ALobbyGameMode()
{
	// bDelayedStart stays false: the engine calls StartMatch as soon as the host arrives, and StartMatch travels.
}

void ALobbyGameMode::StartMatch()
{
	Super::StartMatch();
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

	bMatchStarted = true;
	bUseSeamlessTravel = true;

	// Keep advertising the session: the host travels at once, so players join the match in progress (0.1.0 design).

	if (MatchType == "Teams")
	{
		world->ServerTravel(FString("/Game/Maps/Teams?listen"));
	}
	else if (MatchType == "SearchAndDestroy")
	{
		world->ServerTravel(FString("/Game/Maps/OilTown?listen?game=/Game/BluePrints/GameModes/BP_SearchGameMode.BP_SearchGameMode_C"));
	}
	else if (MatchType == "CaptureTheFlag")
	{
		world->ServerTravel(FString("/Game/Maps/CaptureTheFlag?listen"));
	}
	else
	{
		world->ServerTravel(FString("/Game/Maps/ShooterMap?listen"));
	}
}
