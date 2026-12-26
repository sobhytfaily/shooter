// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Projectile.h"
#include "ProjectileRocket.generated.h"

/**
 * 
 */
UCLASS()
class SHOOTER_API AProjectileRocket : public AProjectile
{
	GENERATED_BODY()
public:
	AProjectileRocket();
	virtual void Destroyed() override;
protected:
	virtual void OnHit(UPrimitiveComponent* HitCom, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit) override;
	virtual void BeginPlay() override;;


	UPROPERTY(EditAnywhere) 
	USoundCue* ProjectileLoop;

	UPROPERTY() 
	UAudioComponent* ProjectileLoopComponent;

	UPROPERTY(EditAnywhere) 
	USoundAttenuation* LoopAttenuation;

	UPROPERTY(VisibleAnywhere)
	class URocketMovementComponent* RocketMovementComponent;

	/** How much bigger than its effect the explosion is drawn: about as far as it kills */
	UPROPERTY(EditAnywhere)
	float BlastSize = 1.7f;
	void ShowBlast();
private:
	// Guards against running the impact logic twice (cosmetic hit on clients, authoritative hit on server)
	bool bExploded = false;
	// Client mirror of the server's 0.5 s instigator-ignore window
	FTimerHandle ClientInstigatorIgnoreTimer;

};
