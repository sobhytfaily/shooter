// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "PickUp.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "AmmoPickUp.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AAmmoPickUp : public APickUp
{
	GENERATED_BODY()

public:
	// Read by bot item scoring (T-0025)
	EWeaponType GetAmmoWeaponType() const { return weaponType; }
	int32 GetAmmoAmount() const { return AmmoAmount; }
protected:
	virtual const TCHAR* GetPickSound() const override
	{
		switch (weaponType)
		{
		case EWeaponType::EWT_Pistol:
		case EWeaponType::EWT_SMG:            return TEXT("Small");
		case EWeaponType::EWT_ShotGun:        return TEXT("Shell");
		case EWeaponType::EWT_LMG:
		case EWeaponType::EWT_RocketLuncher:
		case EWeaponType::EWT_GranadeLuncher: return TEXT("Heavy");
		default:                              return TEXT("Rifle");
		}
	}
	virtual void OnSphereOverlap(
			UPrimitiveComponent* OverlappedComponent,
			AActor* OtherActor,
			UPrimitiveComponent* OtherComp,
			int32 OtherBodyIndex,
			bool bFromSweep,
			const FHitResult& SweepResult) override;
	virtual void GiveBack() override;
	TWeakObjectPtr<class AShooterCharacter> EarlyBy;
private:
	UPROPERTY(EditAnywhere)
	int32 AmmoAmount = 30.f;
	UPROPERTY(EditAnywhere)
	EWeaponType weaponType;

	
};
