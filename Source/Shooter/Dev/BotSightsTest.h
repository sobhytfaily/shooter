// Tests for bots who aim, and for how everybody else holds the gun. Needs -Playtest, never in Shipping.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BotSightsTest.generated.h"

class AShooterCharacter;
class AWeapon;

/**
 * Console commands on the host (from a playtest script: "con bot.Pose ..."):
 *   bot.Pose take x y [height slope]   the nearest free bot stands there, seen from the player, and only does what it is told
 *   bot.Pose row x spacing [behind first]   all bots side by side (or one behind the other), each with another gun, from that one on
 *   bot.Pose gun BP_Name | look me | look other (who has joined) | look pitch yaw | aim 0/1 | crouch 0/1 | fire 0/1 | reload | run 0/1 | lift height (the player) | log text
 *   bot.Stats arm BP_Name              every bot fights with that gun, also after a respawn
 *   bot.Stats start | print            shots, hits, time in the sights and kills, apart for bot.Sights 0 and 1
 *   bot.Looks start | print            how long bots look up, look down or run backwards, by reason, apart for bot.CalmEyes 0 and 1
 */
UCLASS()
class SHOOTER_API UBotSightsTest : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	void Pose(const TArray<FString>& A);
	void Stats(const TArray<FString>& A);
	void Looks(const TArray<FString>& A);

private:
	struct FPosed { TWeakObjectPtr<AShooterCharacter> Bot; FVector From = FVector::ZeroVector; float Way = 1.f; };
	TArray<FPosed> Posed;
	FString ArmAll;
	float NextArm = 0.f;
	bool bLookAtMe = true, bLookAtOther = false, bRun = false;
	FRotator LookTo = FRotator::ZeroRotator;
	void Take(AShooterCharacter* Bot, const FVector& Offset, float Height, float Slope);
	void Arm(AShooterCharacter* Bot, const FString& Name);
	void LogPose(const FString& Text);

	struct FTally { int32 Shots = 0, Aimed = 0, Hits = 0, AimedHits = 0, Deadly = 0; float Damage = 0.f; };
	struct FTotals
	{
		TMap<FString, FTally> Guns;
		float Seconds = 0.f, Alive = 0.f, InSights = 0.f, Fight = 0.f, FightInSights = 0.f, Still = 0.f, LongestStill = 0.f, Way = 0.f, Damage = 0.f;
		int32 Ups = 0, QuickDown = 0, QuickUp = 0, Kills = 0;
		TArray<float> Settle, Lower, First, Gap;   // sniper: up to shot, shot to down, first sight to shot, shot to shot
	};
	FTotals Totals[2];
	struct FWatched
	{
		TWeakObjectPtr<AWeapon> Gun;
		float FiredAt = -100.f, ChangedAt = -100.f, SeenSince = -1.f, LastSeen = -100.f, StillSince = 0.f;
		bool bUp = false, bShotAimed = false, bShotSinceSeen = false, bWaitsForDown = false;
		FString Key;
		FVector At = FVector::ZeroVector;
	};
	TMap<TWeakObjectPtr<AShooterCharacter>, FWatched> Watched;
	bool bCounting = false;

	struct FLook { float All = 0.f, Up = 0.f, Down = 0.f, Back = 0.f; int32 Ups = 0, Backs = 0; };
	struct FEpisode { float Up = 0.f, Back = 0.f; bool bUpTold = false, bBackTold = false; };
	TMap<FString, FLook> LookTotals[2];
	TMap<TWeakObjectPtr<AShooterCharacter>, FEpisode> Episodes;
	bool bWatching = false;
	void Watch(float DeltaTime);
	int32 Deaths = -1;
	void Count(float DeltaTime);
	UFUNCTION()
	void OnHit(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);
};
