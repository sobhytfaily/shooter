#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GunLight.generated.h"

class AWeapon;
class USpotLightComponent;
class UStaticMeshComponent;

/**
 * The flashlight on a gun: a cone of light out of its lens and the glare for whoever looks into it. Like the laser every machine makes its own
 * for every gun that has one, and only the switch travels (UCombatComponent::bLaserOn, one switch for both).
 */
UCLASS(NotPlaceable, Transient)
class SHOOTER_API AGunLight : public AActor
{
	GENERATED_BODY()

public:
	AGunLight();
	static AGunLight* Attach(AWeapon* Weapon);
	virtual void Tick(float DeltaTime) override;

	UPROPERTY(EditAnywhere, Category = "Light") float Brightness = 1100.f;   // candela
	UPROPERTY(EditAnywhere, Category = "Light") float OnWall = 6.f;          // lux on what is near
	float Shown = 0.f;
	UPROPERTY(EditAnywhere, Category = "Light") float Reach = 3200.f;

private:
	UPROPERTY() TObjectPtr<USpotLightComponent> Light;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Glare;
	TWeakObjectPtr<AWeapon> For;
	float Glow = 0.f;
};
