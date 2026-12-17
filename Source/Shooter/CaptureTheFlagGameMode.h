// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "TeamsGameMode.h"
#include "CaptureTheFlagGameMode.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API ACaptureTheFlagGameMode : public ATeamsGameMode
{
	GENERATED_BODY()
public:
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter,
		class AShooterPlayerController* VictemController,
		AShooterPlayerController* AttackerController) override;	
	virtual void Logout(AController* Exiting) override;
	void FlagCaptured(class AFlag* Flag, class AFlagZone* Zone);
};
