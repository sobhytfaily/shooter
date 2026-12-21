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
	/** Before the match starts: this player wants to be on that side. False when it is full or too late */
	bool PickSide(AShooterPlayerState* ShooterState, ETeam Side);
	/** May this player go to that side of a running match? Real players stay spread evenly; the bots follow */
	static bool HasRoom(const class AGameStateBase* GS, const AShooterPlayerState* For, ETeam Side);
	/** Joined a running match: the choice first, the soldier after it */
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	static constexpr float JoinPickSeconds = 10.f;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaTime) override;
	virtual void Logout(AController* Exiting) override;
	virtual float CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage) override;
	// Controllers may be player or AI controllers (bots); either may be null
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter,
		AController* VictemController,
		AController* AttackerController) override;
	/** Time to choose a side. Over sooner when everybody has */
	UPROPERTY(EditDefaultsOnly, Category = "Sides")
	float PickSeconds = 20.f;
	UPROPERTY(EditDefaultsOnly, Category = "Sides")
	float PickedSeconds = 4.f;
	UPROPERTY(EditDefaultsOnly, Category = "Sides")
	int32 MaxPerSide = 6;
	/** How much of a hit a teammate takes: 0 nothing, 1 the same as an enemy */
	UPROPERTY(EditDefaultsOnly, Category = "Sides")
	float FriendlyDamage = 0.f;
protected:
	void MoveToTeam(AShooterPlayerState* ShooterState, ETeam Side);
	/** Nobody fills the gaps: real players are spread evenly, whatever they picked */
	void EvenOutSides();
	bool bPicking = false;
	bool bSides = false;   // players choose
	void LetIn(APlayerController* Player);
	TSet<TWeakObjectPtr<APlayerController>> Choosing;
	bool bMenuSide = false;
	virtual void HandleMatchHasStarted() override;
};
