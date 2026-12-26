// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Projectile.generated.h"

UCLASS()
class SHOOTER_API AProjectile : public AActor
{
	GENERATED_BODY()
	
public:	

	AProjectile();
	virtual void Tick(float DeltaTime) override;
	/** Cosmetic: everything visible starts here (the barrel on screen) and slides onto the real path within a moment */
	void StartVisualsAt(const FVector& From, float DarkFor = 0.f);
	const class UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovementComponent; }
	const UStaticMeshComponent* GetMesh() const { return ProjectileMesh; }
	virtual void Destroyed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	// The server's rewind bullet for a remote shooter is hidden from that shooter, who already sees their own
	// predicted cosmetic bullet (BUG-036). Everyone else still receives it.
	virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;

	//Used with Server side Rewind
	bool bUseServerSideRewind = false;
	/** This machine's own copy of somebody's shot, to be seen and heard: it neither hurts nor claims a hit */
	bool bOnlyShow = false;
	FVector_NetQuantize TraceStart;
	FVector_NetQuantize100 InitialVelocity;

	// Weapon that fired this projectile (not replicated); used for damage fall-off
	TWeakObjectPtr<class AWeapon> SourceWeapon;

	UPROPERTY(EditAnywhere)
		float InitialSpeed = 15000.f;

	//Only set this for gernades and rockets
	UPROPERTY(EditAnywhere)
		float damage = 20;

	//Doesnt Matter for gernades and rockets
	UPROPERTY(EditAnywhere)
		float headShotDamage = 40.f;
protected:
	UPROPERTY(VisibleAnywhere)
		UStaticMeshComponent* ProjectileMesh;
	UPROPERTY(EditAnywhere)
		class UNiagaraSystem* TrailSystem;
	UPROPERTY()
		class UNiagaraComponent* TrailComponent;
	virtual void BeginPlay() override;
	UFUNCTION()
	virtual void OnHit(UPrimitiveComponent* HitCom, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	UPROPERTY(EditAnywhere)
	class UParticleSystem* ImpactParticles;
	UPROPERTY(EditAnywhere)
	class USoundCue* ImpactSound;
	bool bBlastHeard = false;   // the explosion played already
	UPROPERTY(EditAnywhere)
	class UBoxComponent* CollisionBox;
	UPROPERTY(VisibleAnywhere) 
	class UProjectileMovementComponent* ProjectileMovementComponent;

	void SpawnTrailSystem();
	void StartDestroyTimer();
	void DestroyTimerFinshed();
	void ExplodeDamage();
	/** Share of the body the blast can reach, 0..1: cover that hides the legs takes some of it off */
	float GetExposure(const FVector& Origin, const class AShooterCharacter* Target) const;

	void ReEnableInstigatorCollision();

	// Instigator's controller cached at spawn (server) so damage/kill credit survives the thrower dying
	TWeakObjectPtr<AController> CachedInstigatorController;
	AController* GetFiringController() const;

	UPROPERTY(EditAnywhere)
	float DamageInnerRadius = 200.f;
	UPROPERTY(EditAnywhere)
	float DamageOuterRadius = 500.f;
	/** What is left at the outer radius */
	UPROPERTY(EditAnywhere)
	float MinExplosionDamage = 15.f;
	/** Share of the damage the shooter takes from their own blast */
	UPROPERTY(EditAnywhere)
	float SelfDamageScale = 1.f;

	// Time before projectile is destroyed (can be overridden in child classes)
	UPROPERTY(EditAnywhere)
	float DestroyTime = 3.f;

private:

	struct FVisual { TWeakObjectPtr<USceneComponent> Component; FVector Home; };
	TArray<FVisual> Visuals;
	FVector VisualOffset = FVector::ZeroVector;
	FVector VisualFrom = FVector::ZeroVector;
	float DarkUntil = 0.f;   // flown this far before it can be seen: aiming, the barrel is right behind the sight
	FVector DarkFrom = FVector::ZeroVector;
	float VisualAge = 0.f;

	FTimerHandle DestroyTimerHandle;
	FTimerHandle InstigatorIgnoreTimerHandle;

protected:
	UPROPERTY(EditAnywhere)
	UParticleSystem* Tracer;

private:
	class UParticleSystemComponent* TracerComponent;



	
public:	
	float GetDamageOuterRadius() const { return DamageOuterRadius; }
	float GetDamageInnerRadius() const { return DamageInnerRadius; }
	/** Seconds from the start to the explosion (grenades) */
	float GetFuse() const { return DestroyTime; }
	void SetFuse(float Seconds) { DestroyTime = Seconds; }
};
