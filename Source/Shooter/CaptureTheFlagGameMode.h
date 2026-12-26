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
	virtual EBotMatchMode GetMode() const override;
	// Controllers may be player or AI controllers (bots); either may be null
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter,
		AController* VictemController,
		AController* AttackerController) override;	
	virtual void Logout(AController* Exiting) override;
	void FlagCaptured(class AFlag* Flag, class AFlagZone* Zone);
};
