// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Weapon.h"
#include "Flag.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AFlag : public AWeapon
{
	GENERATED_BODY()
public:
	AFlag();
	virtual void Dropped() override;
	void ResetFlag();
	// Server: returns a loose (dropped) flag to its base; no-op for a carried or already-home flag
	void ReturnToBaseIfDropped();
protected:
	virtual void OnWeaponEquipped() override;
	virtual void OnWeaponDropped() override;
	virtual void OnWeaponStateSet() override;
	virtual void BeginPlay() override;
private:
	// Runs on every machine when the flag is back at its base (state neither equipped nor dropped)
	void ApplyAtBaseState();
	// Server: carrier tracking so a flag is never stranded on a dead / destroyed carrier
	void CheckCarrier();
	void ReleaseCarrier();
	UFUNCTION()
	void OnCarrierDestroyed(AActor* DestroyedActor);
	FTimerHandle CarrierCheckTimer;
	TWeakObjectPtr<AActor> BoundCarrier;
	bool bCarried = false;
	// Set by OnWeaponEquipped/OnWeaponDropped so OnWeaponStateSet can tell the base (initial) state apart
	bool bStateHandled = false;
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* FlagMesh;
	FTransform IntialTransform;

	// Seconds a dropped flag stays loose before returning to its base (<= 0 disables the timer)
	UPROPERTY(EditAnywhere, Category = "Flag")
	float FlagReturnTime = 20.f;
	FTimerHandle FlagReturnTimer;
	// Server only: true while the flag lies loose after being dropped
	bool bFlagDropped = false;


public:
	FORCEINLINE FTransform GetIntialTransform() const { return IntialTransform; }
};
