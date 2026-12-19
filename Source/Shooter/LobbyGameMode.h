// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "LobbyGameMode.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API ALobbyGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	ALobbyGameMode();
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* newPlayer) override;
	virtual void BeginPlay() override;
	// The engine calls StartMatch as soon as the first player (the host) arrives: travel to the match right away.
	virtual void StartMatch() override;

	// Timer-based lobby transition settings
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lobby")
	float LobbyWaitTime = 30.f;  // Seconds to wait before starting match

private:
	FTimerHandle LobbyTimerHandle;
	void StartTravelToMatch();
	bool bMatchStarted = false;
};
