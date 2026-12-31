// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Projectile.h"
#include "ProjectileGranade.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AProjectileGranade : public AProjectile
{
	GENERATED_BODY()

public:
	AProjectileGranade();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** Let fall instead of thrown, with this speed. Sent along: everybody works out the way it takes on their own, and saw it thrown far away */
	UPROPERTY(Replicated)
	FVector_NetQuantize Falls = FVector::ZeroVector;
	virtual void Destroyed() override;
	virtual void Tick(float DeltaTime) override;
	/** Where a throw of this class goes until it first touches something, with the shape and the collision of the real one */
	static bool PredictThrow(UWorld* World, TSubclassOf<AProjectile> Class, const FVector& Start, const FVector& Direction, const TArray<AActor*>& Ignore, TArray<FVector>& OutPath, FHitResult& OutHit);

protected:
	virtual void BeginPlay() override;
	/** Smoke: seconds from touching the ground to going off, however long it was in the air. 0 = the clock runs from the throw */
	float FuseOnGround = 0.f;
	bool bBounced = false;
	UFUNCTION()
	void OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity);
private:
	/** What touches the world: hugs the mesh, whatever mesh the blueprint has. The base class box is off */
	UPROPERTY(VisibleAnywhere)
	class UCapsuleComponent* Body;
	/** The capsule around this mesh, and where its middle is */
	void FitBody(float& OutRadius, float& OutHalf, FVector& OutMiddle) const;

	UPROPERTY(EditAnywhere)
	USoundCue* BounceSound;

	// Bounce sound settings
	UPROPERTY(EditAnywhere, Category = "Bounce")
	float MinBounceVelocity = 200.f;  // Minimum velocity to play sound

	UPROPERTY(EditAnywhere, Category = "Bounce")
	float BounceSoundCooldown = 0.2f;  // Cooldown between bounce sounds

	float LastBounceSoundTime = 0.f;

	// Launcher grenades; hand-thrown ones leave these off
	// Goes off the moment it hits a player
	UPROPERTY(EditAnywhere, Category = "Launcher")
	bool bExplodeOnCharacter = false;
	// Seconds from the first bounce to the explosion (0 = only the normal destroy time counts)
	UPROPERTY(EditAnywhere, Category = "Launcher")
	float FuseAfterBounce = 0.f;
	// Nose first in the air, then tumbling end over end once it has bounced
	UPROPERTY(EditAnywhere, Category = "Launcher")
	bool bTumbleAfterBounce = false;

	FTimerHandle FuseTimerHandle;
	bool bOnGround = false;

};
