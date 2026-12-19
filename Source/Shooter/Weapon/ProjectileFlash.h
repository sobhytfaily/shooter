// Flashbang: no damage. Whoever sees it go off is blind for a moment and hears little but a ringing.

#pragma once

#include "CoreMinimal.h"
#include "ProjectileSmokeGranade.h"
#include "ProjectileFlash.generated.h"

UCLASS()
class SHOOTER_API AProjectileFlash : public AProjectileSmokeGranade
{
	GENERATED_BODY()
public:
	virtual void Destroyed() override;
	/** How badly a flash at At hits somebody looking from Eye along Look: 0 not at all, 1 fully */
	static float PowerAt(const UWorld* World, const FVector& At, const FVector& Eye, const FVector& Look, const AActor* Who, const AActor* Grenade);

	static constexpr float Reach = 2400.f;

private:
	/** Teammates of the thrower are spared, the thrower is not */
	bool Spares(const class AShooterCharacter* Who) const;
};

/** The burst itself: a light and a white ball, gone within a blink */
UCLASS()
class SHOOTER_API AFlashPop : public AActor
{
	GENERATED_BODY()
public:
	AFlashPop();
	virtual void Tick(float DeltaTime) override;
private:
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Ball;
	UPROPERTY()
	TObjectPtr<class UPointLightComponent> Light;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Look;
	UPROPERTY()
	TObjectPtr<class UMaterialInstanceDynamic> Copy;
	float Age = 0.f;
};
