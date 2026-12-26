#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LaserBeam.generated.h"

class AWeapon;
class UStaticMeshComponent;

/**
 * The laser under a pistol: a thin beam, the dot where a shot would go, and the glint of the lens. Every machine draws its own for every gun;
 * only the switch travels (UCombatComponent::bLaserOn). An actor of its own, so nothing that copies, hides or outlines the parts of a gun
 * touches it. Materials: docs/weapons/make_laser.py
 */
UCLASS(NotPlaceable, Transient)
class SHOOTER_API ALaserBeam : public AActor
{
	GENERATED_BODY()

public:
	ALaserBeam();
	static ALaserBeam* Attach(AWeapon* Weapon);
	virtual void Tick(float DeltaTime) override;

	/** The switch is on, in somebody's hands and to be seen. The flashlight goes by it too */
	static bool IsLit(const AWeapon& Gun);

private:
	void Show(UStaticMeshComponent* Part, bool bShow);

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Dot;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lens;
	TWeakObjectPtr<AWeapon> For;
	/** A bot's look jumps a little now and then. Other people's is smooth already (GetSeenAimLine) */
	FVector SmoothAim = FVector::ZeroVector;
	/** 0..1: somebody else holds the gun up. Lowered in a run or a reload the beam goes out: on the ground it claimed they aim there */
	float Held = 0.f;
	/** 0..1: the gun is being looked at, reloaded, swapped or a grenade is thrown: the beam follows the barrel, however little that is off */
	float Free = 0.f;
	/** 0..1: flickers up as it is switched on */
	float Glow = 0.f;
};
