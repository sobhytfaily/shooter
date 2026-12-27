#pragma once

#include "CoreMinimal.h"
#include "ProjectileGranade.h"
#include "ProjectileSmokeGranade.generated.h"

/**
 * Smoke grenade: no damage, leaves a cloud (ASmokeCloud) half a second after it has touched the ground
 */
UCLASS()
class SHOOTER_API AProjectileSmokeGranade : public AProjectileGranade
{
	GENERATED_BODY()

public:
	AProjectileSmokeGranade();
	virtual void Destroyed() override;

protected:
	virtual void BeginPlay() override;
	UPROPERTY(EditAnywhere, Category = "Smoke")
	class USoundCue* SmokeDeploySound;
};
