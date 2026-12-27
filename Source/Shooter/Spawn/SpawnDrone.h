// A small drone prints the soldiers into the world, feet first. The fallen stay on the ground (FallenBody.h).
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
	static ASpawnDrone* Send(class AShooterCharacter* Soldier);
	/** Look with the picture and the colour of the clothes in Own */
	static class UMaterialInstanceDynamic* Dress(class UMaterialInterface* Look, UMaterialInterface* Own, UObject* Outer);
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Everything solid at once; the drone leaves */
	void Finish();

private:
	// Coming down, scanning, done: seconds from the start
	static constexpr float PrintStart = 0.1f;
	static constexpr float PrintEnd = 0.85f;
	static constexpr float LeaveSeconds = 1.1f;

	void Wrap(class UMeshComponent* Mesh, TObjectPtr<UMaterialInterface>& Own, TObjectPtr<UMaterialInstanceDynamic>& Copy);
	void WrapSleeves(AShooterCharacter* Who);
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
	/** Sleeves with other clothes than the body */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SleeveCopy;
	TWeakObjectPtr<UMaterialInstanceDynamic> SleevesFor;

	TWeakObjectPtr<AShooterCharacter> Soldier;
	TWeakObjectPtr<class AWeapon> Held;
	bool bDone = false;
	float Age = 0.f;
	float LeftAt = 0.f;
	float Hover = 255.f;    // above the feet; lower under a roof
	float Side = 1.f;
	FVector Feet = FVector::ZeroVector;
	FVector LeaveFrom = FVector::ZeroVector;
};
