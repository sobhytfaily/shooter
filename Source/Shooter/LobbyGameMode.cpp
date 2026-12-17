// Fill out your copyright notice in the Description page of Project Settings.


#include "LobbyGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "MultiplayerSessionsSubsystem.h"
#include "TimerManager.h"

ALobbyGameMode::ALobbyGameMode()
{
	// Travel is StartTravelToMatch (no longer hides AGameMode::StartMatch), so the engine's normal match start just
	// spawns lobby pawns. bDelayedStart stays false so players can move around the lobby while waiting.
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

	// Match is starting: stop advertising the lobby so late players don't find it (BUG-078)
	if (Subsystem)
	{
		Subsystem->StopAdvertisingSession();
	}

	if (MatchType == "Teams")
	{
		world->ServerTravel(FString("/Game/Maps/Teams?listen"));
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
