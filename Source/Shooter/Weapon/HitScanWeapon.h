// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Weapon.h"
#include "HitScanWeapon.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AHitScanWeapon : public AWeapon
{
	GENERATED_BODY()

public:
	virtual void Fire(const FVector& HitTarget) override;
protected:

	/** OutHit is where the bullet ends. Through: the soldiers it went through before that, nearest first (only a gun that GoesThroughBodies) */
	void WeaponTraceHit(const FVector& TraceStart, const FVector& HitTarget, FHitResult& OutHit, TArray<FHitResult>* Through = nullptr);
	/** What a bullet in a soldier does: marker, blood, and damage here or a request to the server */
	void HitSoldier(const FHitResult& Hit, const FVector& Start, const FVector& HitTarget);

	UPROPERTY(EditAnywhere)
		class UParticleSystem* ImpactParticle;

	UPROPERTY(EditAnywhere)
		USoundBase* HitSound;
private:



	UPROPERTY(EditAnywhere)
		UParticleSystem* BeamParticle;

	UPROPERTY(EditAnywhere)
		UParticleSystem* MuzzleFlash;

	UPROPERTY(EditAnywhere)
		class USoundCue* FireSound;

};