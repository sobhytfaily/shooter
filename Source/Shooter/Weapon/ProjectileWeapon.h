// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Weapon.h"
#include "ProjectileWeapon.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AProjectileWeapon : public AWeapon
{
	GENERATED_BODY()
public:
	virtual void Fire(const FVector& HitTarget) override;
private:

	UPROPERTY(EditAnywhere)
	TSubclassOf<class AProjectile> ProjectileClass;

	UPROPERTY(EditAnywhere)
	TSubclassOf<AProjectile> ServerSideRewindProjectileClass;
	/** Direction that lands an arcing projectile on the aim point */
	FRotator GetLaunchRotation(const FVector& From, const FVector& Target) const;

	// Arcing projectiles are lofted to land on the aim point up to this far away (cm); beyond it they fall short. 0 = fired straight.
	UPROPERTY(EditAnywhere, Category = "Projectile")
	float LoftRange = 0.f;
};
