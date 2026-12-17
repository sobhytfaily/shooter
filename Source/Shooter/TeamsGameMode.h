// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ShooterGameMode.h"
#include "TeamsGameMode.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API ATeamsGameMode : public AShooterGameMode
{
	GENERATED_BODY()
public:
	ATeamsGameMode();
	virtual void PostLogin(APlayerController* newPlayer) override;
	// Puts a player state without a team on the smaller team. Used for human players (PostLogin, match start)
	// and for bots, which never go through PostLogin.
	void AssignTeam(class AShooterPlayerState* ShooterState);
	virtual void Logout(AController* Exiting) override;
	virtual float CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage) override;
	// Controllers may be player or AI controllers (bots); either may be null
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter,
		AController* VictemController,
		AController* AttackerController) override;
protected:
	virtual void HandleMatchHasStarted() override;
};
