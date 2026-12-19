// Fill out your copyright notice in the Description page of Project Settings.


#include "ProjectileWeapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Projectile.h"
#include "ProjectileBullet.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"

FRotator AProjectileWeapon::GetLaunchRotation(const FVector& From, const FVector& Target) const
{
	const FVector Straight = Target - From;
	const AProjectile* Shot = ProjectileClass ? ProjectileClass->GetDefaultObject<AProjectile>() : nullptr;
	const UProjectileMovementComponent* Move = Shot ? Shot->GetProjectileMovement() : nullptr;
	if (LoftRange <= 0.f || Move == nullptr || GetWorld() == nullptr) return Straight.Rotation();
	const double Speed = Move->InitialSpeed, Gravity = -GetWorld()->GetGravityZ() * Move->ProjectileGravityScale;
	const FVector Aim = Straight.GetClampedToMaxSize(LoftRange);
	const double Flat = Aim.Size2D();
	if (Flat < 50. || Gravity <= 0. || Speed <= 0.) return Straight.Rotation();
	// Low arc through the aim point
	const double V2 = Speed * Speed;
	const double Inside = V2 * V2 - Gravity * (Gravity * Flat * Flat + 2. * Aim.Z * V2);
	if (Inside < 0.) return Straight.Rotation();
	FRotator Out = Straight.Rotation();
	Out.Pitch = FMath::RadiansToDegrees(FMath::Atan2(V2 - FMath::Sqrt(Inside), Gravity * Flat));
	return Out;
}

void AProjectileWeapon::Fire(const FVector& HitTarget)
{
	Super::Fire(HitTarget);
	APawn* InstigatorPawn = Cast<APawn>(GetOwner());
	const USkeletalMeshSocket* MuzzleFlashSocket =  GetWeaponMesh()->GetSocketByName(FName("MuzzleFlash"));
	UWorld* world = GetWorld();

	if (!InstigatorPawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("AProjectileWeapon::Fire - InstigatorPawn is null!"));
		return;
	}

	if (MuzzleFlashSocket && world)
	{
		FTransform SocketTransform = MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh());
		// The local shooter's bullets start on the aim line (see GetShotOrigin); server copies use the muzzle
		const FVector SpawnLocation = InstigatorPawn->IsLocallyControlled() ? GetShotOrigin() : SocketTransform.GetLocation();
		const FRotator TargetRotation = GetLaunchRotation(SpawnLocation, HitTarget);
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = GetOwner();
		SpawnParams.Instigator = InstigatorPawn;

		AProjectile* SpawnedProjectile = nullptr;
		if (bUseServerSideRewind)
		{
			if (InstigatorPawn->HasAuthority())
			{
				if (InstigatorPawn->IsLocallyControlled())
				{
					if (ProjectileClass)
					{
						SpawnedProjectile = world->SpawnActor<AProjectile>(ProjectileClass, SpawnLocation, TargetRotation, SpawnParams);
						if (SpawnedProjectile)
						{
							SpawnedProjectile->bUseServerSideRewind = false;
							SpawnedProjectile->damage = Damage;
							SpawnedProjectile->headShotDamage = HeadShotDamage;
							SpawnedProjectile->SourceWeapon = this;
							SpawnedProjectile->TraceStart = SpawnLocation;
							SpawnedProjectile->InitialVelocity = SpawnedProjectile->GetActorForwardVector() * SpawnedProjectile->InitialSpeed;
						}
					}
				}
				else
				{
					if (ServerSideRewindProjectileClass)
					{
						SpawnedProjectile = world->SpawnActor<AProjectile>(ServerSideRewindProjectileClass, SpawnLocation, TargetRotation, SpawnParams);
						if (SpawnedProjectile)
						{
							SpawnedProjectile->bUseServerSideRewind = true;
							SpawnedProjectile->SourceWeapon = this;
							SpawnedProjectile->TraceStart = SpawnLocation;
							SpawnedProjectile->InitialVelocity = SpawnedProjectile->GetActorForwardVector() * SpawnedProjectile->InitialSpeed;

							// This server bullet deals no damage; the remote shooter will claim its hit via
							// ProjectileServerScoreRequest. Grant exactly one credit for that claim.
							AShooterCharacter* ShooterOwner = Cast<AShooterCharacter>(InstigatorPawn);
							if (Cast<AProjectileBullet>(SpawnedProjectile) && ShooterOwner && ShooterOwner->GetLagCompansationComponent())
							{
								ShooterOwner->GetLagCompansationComponent()->GrantProjectileCredit(SpawnedProjectile->TraceStart, SpawnedProjectile->InitialVelocity, this);
							}
						}
					}
				}
			}
			else
			{
				// !HasAuthority(): client machine
				if (InstigatorPawn->IsLocallyControlled())
				{
					// Locally controlled client: spawn a cosmetic (non-authority) projectile for visual prediction.
					// The server will spawn the real replicated projectile via ServerFire → MulticastFire.
					if (ServerSideRewindProjectileClass)
					{
						SpawnedProjectile = world->SpawnActor<AProjectile>(ServerSideRewindProjectileClass, SpawnLocation, TargetRotation, SpawnParams);
						if (SpawnedProjectile)
						{
							SpawnedProjectile->bUseServerSideRewind = true;
							SpawnedProjectile->SourceWeapon = this;
							SpawnedProjectile->TraceStart = SpawnLocation;
							SpawnedProjectile->InitialVelocity = SpawnedProjectile->GetActorForwardVector() * SpawnedProjectile->InitialSpeed;
						}
					}
				}
				// Simulated proxy: do NOT spawn anything locally.
				// The server-spawned replicated projectile will appear here automatically via Actor replication.
			}
		}
		else
		{
			if (InstigatorPawn->HasAuthority())
			{
				if (ProjectileClass)
				{
					SpawnedProjectile = world->SpawnActor<AProjectile>(ProjectileClass, SpawnLocation, TargetRotation, SpawnParams);
					if (SpawnedProjectile)
					{
						SpawnedProjectile->bUseServerSideRewind = false;
						SpawnedProjectile->damage = Damage;	
						SpawnedProjectile->headShotDamage = HeadShotDamage;
						SpawnedProjectile->Owner = InstigatorPawn;
						SpawnedProjectile->SourceWeapon = this;
						// Set TraceStart so damage falloff calculation in OnHit uses correct distance
						SpawnedProjectile->TraceStart = SpawnLocation;
						SpawnedProjectile->InitialVelocity = SpawnedProjectile->GetActorForwardVector() * SpawnedProjectile->InitialSpeed;
					}
				}
			}
		}

		if (SpawnedProjectile && InstigatorPawn->IsLocallyControlled())
		{
			const AShooterCharacter* Shooter = Cast<AShooterCharacter>(InstigatorPawn);
			const bool bBehindSight = Shooter && Shooter->IsAimingConst() && Shooter->IsInFirstPersonView() && Shooter->IsPlayerControlled() && Cast<AProjectileBullet>(SpawnedProjectile) != nullptr;
			SpawnedProjectile->StartVisualsAt(GetEffectTransform(SocketTransform).GetLocation(), bBehindSight ? 1200.f : 0.f);
		}

		// Only the authority is expected to spawn a projectile; clients/proxies legitimately spawn none
		if (!SpawnedProjectile && InstigatorPawn->HasAuthority())
		{
			UE_LOG(LogTemp, Warning, TEXT("AProjectileWeapon::Fire - Failed to spawn projectile! Check if ProjectileClass is set in Blueprint."));
		}
	}
}
