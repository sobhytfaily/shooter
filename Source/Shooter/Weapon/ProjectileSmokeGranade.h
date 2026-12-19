#pragma once

#include "CoreMinimal.h"
#include "ProjectileGranade.h"
#include "ProjectileSmokeGranade.generated.h"

/**
 * Smoke grenade: no damage, leaves a cloud (ASmokeCloud) where it comes to rest
 */
UCLASS()
class SHOOTER_API AProjectileSmokeGranade : public AProjectileGranade
{
	GENERATED_BODY()

public:
	AProjectileSmokeGranade();
	virtual void Destroyed() override;

protected:
	UPROPERTY(EditAnywhere, Category = "Smoke")
	class USoundCue* SmokeDeploySound;
};
