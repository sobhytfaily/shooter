// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Team.h"
#include "GameFramework/PlayerState.h"
#include "ShooterPlayerState.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AShooterPlayerState : public APlayerState
{
	GENERATED_BODY()
public:
	virtual void GetLifetimeReplicatedProps(TArray< FLifetimeProperty >& OutLifetimeProps) const override;
	virtual void OnRep_Score() override;
	UFUNCTION()
	virtual void OnRep_Deaths();
	void AddToScore(float ScoreAmount);
	void AddToDeaths(int32 DeathsAmount);
	UPROPERTY()
	class AShooterCharacter* Character;
private:
	UPROPERTY()
	class AShooterPlayerController* Controller;
	UPROPERTY(ReplicatedUsing = OnRep_Deaths)
	int32 Deaths;

	UPROPERTY(ReplicatedUsing = OnRep_Team)
	ETeam Team = ETeam::ET_NoTeam;	

	UFUNCTION()
	void OnRep_Team();

public:
	FORCEINLINE ETeam GetTeam() const { return Team; }
	/** Somebody else on the same side */
	bool IsMateOf(const AShooterPlayerState* Other) const { return Other && Other != this && Team != ETeam::ET_NoTeam && Team == Other->Team; }
	void SetTeam(ETeam TeamToSet);
	FORCEINLINE int32 GetDeaths() const { return Deaths; }
	/** Health taken from enemies this match, for the scoreboard */
	FORCEINLINE int32 GetDamageDealt() const { return FMath::RoundToInt(DamageDealt); }
	void AddDamageDealt(float Amount) { if (HasAuthority() && Amount > 0.f) DamageDealt += Amount; }
private:
	UPROPERTY(Replicated)
	float DamageDealt = 0.f;
public:
	/** The player whose machine runs the match */
	UPROPERTY(Replicated)
	bool bIsHost = false;
	/** Chose a side before the match, instead of being put on one */
	UPROPERTY(Replicated)
	bool bPickedSide = false;

};
