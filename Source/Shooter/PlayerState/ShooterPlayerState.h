// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Team.h"
#include "Shooter/Search/SearchMvp.h"
#include "GameFramework/PlayerState.h"
#include "ShooterPlayerState.generated.h"

USTRUCT()
struct FGunDamage
{
	GENERATED_BODY()
	UPROPERTY()
	uint8 Gun = 0;      // ELevelGun
	UPROPERTY()
	uint8 Worth = 0;    // whom: 0 players, 1 to 4 bots from recruit to elite
	UPROPERTY()
	float Amount = 0.f;
};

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
	void AddDamageDealt(float Amount, const AShooterPlayerState* To = nullptr, uint8 Gun = 255);
	/** For the levels: how much with which gun, and to whom (GetWorth) */
	const TArray<FGunDamage>& GetGunDamage() const { return GunDamage; }
	/** 0 a player, 1 to 4 a bot from recruit to elite */
	uint8 GetWorth() const { return Worth; }
	void SetWorth(uint8 New) { Worth = New; }

	/** Enemies this player had hurt shortly before somebody else killed them. No score: kills alone decide who wins */
	FORCEINLINE int32 GetAssists() const { return Assists; }
	/** Server: a teammate fell to this player, that costs one of their kills, if they have any. The levels still count every kill that was made */
	void LoseKill();
	int32 GetKillsMade() const { return FMath::RoundToInt(GetScore()) + KillsLost; }
	/** Server: one more, and the player hears of it */
	void AddAssist(AShooterPlayerState* Victim);
	/** Server: health taken from them in the last seconds. Older damage has healed again */
	float GetHurtLately(const AShooterPlayerState* Whom) const;
	void ForgetHurt(const AShooterPlayerState* Whom);
	static constexpr float AssistSeconds = 8.f;
	static constexpr float AssistDamage = 25.f;

	/** Server: kills since the last death, and who that was */
	int32 Streak = 0;
	TWeakObjectPtr<const AShooterPlayerState> KilledBy;
	/** The bomb, planted and defused this match */
	UPROPERTY(Replicated)
	uint8 Plants = 0;
	UPROPERTY(Replicated)
	uint8 Defuses = 0;
	/** Rounds of Search and Destroy as MVP, and (server) what this player did for it */
	UPROPERTY(Replicated)
	uint8 MvpStars = 0;
	FMvpTally Mvp;

	/** Dead, or waiting for the next round. Known here because the soldier of somebody far away is not on every machine */
	FORCEINLINE bool IsDown() const { return bDown; }
	void SetDown(bool bNew);

	virtual void PostInitializeComponents() override;
	virtual void Reset() override;
protected:
	virtual void CopyProperties(APlayerState* PlayerState) override;
private:
	UPROPERTY(Replicated)
	float DamageDealt = 0.f;
	UPROPERTY(Replicated)
	TArray<FGunDamage> GunDamage;
	UPROPERTY(Replicated)
	uint8 Worth = 0;
	UPROPERTY(Replicated)
	int32 Assists = 0;
	UPROPERTY(Replicated)
	int32 KillsLost = 0;
	UPROPERTY(Replicated)
	bool bDown = false;
	struct FHurt { TWeakObjectPtr<const AShooterPlayerState> Whom; float Amount = 0.f; float Time = 0.f; };
	TArray<FHurt> Hurt;   // server only
	UFUNCTION(Client, Reliable)
	void ClientAssist(AShooterPlayerState* Victim);
	/** A new soldier: alive again */
	UFUNCTION()
	void OnSoldierSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn);
public:
	/** The player whose machine runs the match */
	UPROPERTY(Replicated)
	bool bIsHost = false;
	/** Chose a side before the match, instead of being put on one */
	UPROPERTY(Replicated)
	bool bPickedSide = false;
	/** Search and Destroy: goes over to the other team when the next round begins */
	UPROPERTY(Replicated)
	bool bChangesSide = false;
	/** From when on this player may change teams again, server clock */
	UPROPERTY(Replicated)
	float NextSideChange = 0.f;
	/** Server: when they asked. Who asked first has the place */
	double AskedForSide = 0.0;

};
