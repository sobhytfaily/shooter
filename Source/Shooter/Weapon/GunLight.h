#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GunLight.generated.h"

class AWeapon;
class USpotLightComponent;
class UStaticMeshComponent;

/**
 * The flashlight on a gun: a cone of light out of its lens and the glare for whoever looks into it. Like the laser every machine makes its own
 * for every gun that has one. Pointed at an enemy it covers a good part of his view (bots aim worse); mates only see the glare. Only the switch travels (UCombatComponent::bLaserOn, one switch for both).
 */
UCLASS(NotPlaceable, Transient)
class SHOOTER_API AGunLight : public AActor
{
	GENERATED_BODY()

public:
	AGunLight();
	static AGunLight* Attach(AWeapon* Weapon);
	virtual void Tick(float DeltaTime) override;
	/** How much a flashlight at From, pointing along Way, blinds an eye: 1 = right in the face within twelve metres, 0 = not at all */
	static float Blinds(const FVector& From, const FVector& Way, const FVector& Eye);
	/** The same for a bot who looks at this soldier (server) */
	static float Blinds(const class AShooterCharacter& Holder, const APawn& Looking);

	UPROPERTY(EditAnywhere, Category = "Light") float Brightness = 1100.f;   // candela
	UPROPERTY(EditAnywhere, Category = "Light") float OnWall = 6.f;          // lux on what is near
	float Shown = 0.f;
	UPROPERTY(EditAnywhere, Category = "Light") float Reach = 3200.f;

private:
	UPROPERTY() TObjectPtr<USpotLightComponent> Light;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Glare;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Veil;   // the white-out over the view of an enemy
	TWeakObjectPtr<AWeapon> For;
	float Dazzle = 0.f;
	void ShowVeil(const APlayerController& Viewer, const FVector& Eye, const FVector& From, float Want, float DeltaTime);
	float Glow = 0.f;
};
