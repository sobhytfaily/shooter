// Fill out your copyright notice in the Description page of Project Settings.


#include "ProjectileGranade.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundCue.h"
#include "Shooter/ShooterCharacter.h"

AProjectileGranade::AProjectileGranade()
{
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Granade mesh"));
	ProjectileMesh->SetupAttachment(RootComponent);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Projectile Movement Component"));
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	ProjectileMovementComponent->SetIsReplicated(true);
	ProjectileMovementComponent->bShouldBounce = true;
	// Replicate actor position/rotation so all clients see the grenade bouncing correctly
	SetReplicateMovement(true);
	ProjectileMovementComponent->Bounciness = 0.15f;  // Very low bounce (barely bounces)
	ProjectileMovementComponent->Friction = 0.8f;     // High friction to stop quickly
}


void AProjectileGranade::BeginPlay()
{
	Super::BeginPlay();

	StartDestroyTimer();
	SpawnTrailSystem();

	ProjectileMovementComponent->OnProjectileBounce.AddDynamic(this, &AProjectileGranade::OnBounce);

}

void AProjectileGranade::OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	if (HasAuthority() && bExplodeOnCharacter && Cast<AShooterCharacter>(ImpactResult.GetActor()))
	{
		Destroy();   // Destroyed deals the damage
		return;
	}
	if (!bBounced)
	{
		bBounced = true;
		if (bTumbleAfterBounce)
		{
			ProjectileMovementComponent->bRotationFollowsVelocity = false;
			SetActorTickEnabled(true);
		}
		if (HasAuthority() && FuseAfterBounce > 0.f)
		{
			GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &AProjectileGranade::DestroyTimerFinshed, FuseAfterBounce);
		}
	}
	float CurrentTime = GetWorld()->GetTimeSeconds();
	float VelocityMagnitude = ImpactVelocity.Size();

	// Check if sound is set and velocity is sufficient before playing
	if (BounceSound != nullptr && 
		VelocityMagnitude >= MinBounceVelocity && 
		(CurrentTime - LastBounceSoundTime) >= BounceSoundCooldown)
	{
		UGameplayStatics::SpawnSoundAtLocation(
			this,
			BounceSound,
			GetActorLocation(),
			FRotator::ZeroRotator
		);
		LastBounceSoundTime = CurrentTime;
	}
}

void AProjectileGranade::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bBounced || !bTumbleAfterBounce || ProjectileMesh == nullptr) return;
	SetActorTickEnabled(true);   // the base class stops ticking once its own work is done
	const FVector Velocity = ProjectileMovementComponent->Velocity;
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, Velocity).GetSafeNormal();
	if (Axis.IsNearlyZero()) return;
	const float Spin = FMath::Min(Velocity.Size() / 12.f, 18.f);   // rolls with the ground when slow, flips when fast
	ProjectileMesh->AddWorldRotation(FQuat(Axis, Spin * DeltaTime));
}

void AProjectileGranade::Destroyed()
{
	ExplodeDamage();
	Super::Destroyed();

}