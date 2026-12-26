// The shooting range: one player, every gun, targets that never shoot back.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterGameMode.h"
#include "RangeGameMode.generated.h"

/**
 * No clock, no score to win, no end. Always alone and offline (UBotMatchSubsystem::StartRange), so everything of the range
 * lives on this machine only. The guns and targets stand in the map: ARangeGunPlace, ARangeTargetPlace.
 */
UCLASS()
class SHOOTER_API ARangeGameMode : public AShooterGameMode
{
	GENERATED_BODY()
public:
	ARangeGameMode();
	/** Is this level the range? */
	static bool Is(const UObject* Context);
	/** A target was hit. KillSeconds: from its first hit to its fall, below 0 while it stands */
	void ShowHit(const class AShooterCharacter& Target, AController* By, float Damage, bool bHead, float KillSeconds);

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaTime) override;
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController) override;
	virtual void RequestRespawn(class ACharacter* ElimmedCharacter, AController* ElimmedController) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	static constexpr float DownSeconds = 1.f;       // the player is back this soon after a fall
	static constexpr float PutDownSeconds = 1.f;    // a gun put down goes away; a fresh one is on the table
	static constexpr float FarAway = 16000.f;       // from the start: over the walls, or out of the level

	void LookAfter();
	void Again();
	/** The player's own shot: onto the spray panel; a new spray starts on a clean board */
	void OwnShot(class AWeapon& Gun, const FVector& Aim, const TArray<FVector>& Ways, float SpreadDeg);
	void WipeBoard(const class AWeapon& Gun, const TArray<FVector>& Ways);

	UPROPERTY()
	FTeamLook PlayerLook;   // the pilot in plain black: docs/characters/make_range_pilot.py
	UPROPERTY(Transient)
	TObjectPtr<class URangeWidget> Screen;
	TMap<TWeakObjectPtr<class AWeapon>, float> PutDown;   // since when each lies there
	TWeakObjectPtr<AActor> Board;   // the spray wall
	FVector Home = FVector::ZeroVector;
	FTimerHandle CareTimer;
	FTimerHandle AgainTimer;
};
