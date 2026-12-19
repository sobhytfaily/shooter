// A small drone prints the soldiers into the world, feet first, and takes the fallen apart again.
// Looks only: every machine makes its own, nothing is replicated.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpawnDrone.generated.h"

UCLASS()
class SHOOTER_API ASpawnDrone : public AActor
{
	GENERATED_BODY()
public:
	ASpawnDrone();
	/** Print: builds the soldier up. Otherwise it takes a fallen one apart */
	static ASpawnDrone* Send(class AShooterCharacter* Soldier, bool bPrint);
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Everything solid at once; the drone leaves */
	void Finish();

private:
	// Coming down, scanning, done: seconds from the start
	static constexpr float PrintStart = 0.1f;
	static constexpr float PrintEnd = 0.85f;
	static constexpr float TakeStart = 1.0f;
	static constexpr float TakeEnd = 2.2f;
	static constexpr float LeaveSeconds = 1.1f;

	void Wrap(class UMeshComponent* Mesh, TObjectPtr<class UMaterialInterface>& Own, TObjectPtr<class UMaterialInstanceDynamic>& Copy);
	void Unwrap();
	void SetFront(float Z);

	UPROPERTY()
	TObjectPtr<class USceneComponent> Root;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Drone;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Cone;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> PrintLook;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> ConeLook;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> BodyOwn;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BodyCopy;
	UPROPERTY()
	TObjectPtr<UMaterialInterface> HeadOwn;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HeadCopy;
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> ConeCopy;

	TWeakObjectPtr<AShooterCharacter> Soldier;
	TWeakObjectPtr<class AWeapon> Held;
	bool bPrint = true;
	bool bDone = false;
	float Age = 0.f;
	float LeftAt = 0.f;
	float Hover = 255.f;    // above the feet; lower under a roof
	float Side = 1.f;
	FVector Feet = FVector::ZeroVector;
	FVector LeaveFrom = FVector::ZeroVector;
};
