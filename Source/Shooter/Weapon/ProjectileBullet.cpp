// Fill out your copyright notice in the Description page of Project Settings.


#include "ProjectileBullet.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Components/CapsuleComponent.h"

AProjectileBullet::AProjectileBullet()
{
	// The one speed of every rifle bullet (cm/s): the shooter's own, the server's, everybody else's and the check afterwards. See BeginPlay
	InitialSpeed = 90000.f;
	bReplicates = false;
	InitialLifeSpan = 1.5f;   // into the sky: gone after more than a kilometre
	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Projectile Movement Component"));
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	// Bullets are client-predicted; movement replication is unnecessary bandwidth.
	// The server spawns the authoritative projectile; only the hit result matters.
	ProjectileMovementComponent->SetIsReplicated(false);
	ProjectileMovementComponent->InitialSpeed = InitialSpeed;
	ProjectileMovementComponent->MaxSpeed = InitialSpeed;
}

#if WITH_EDITOR
void AProjectileBullet::PostEditChangeProperty(FPropertyChangedEvent& event)
{
	Super::PostEditChangeProperty(event);

	FName PropertyName = event.Property != nullptr ? event.Property->GetFName() : NAME_None;
	if (PropertyName == GET_MEMBER_NAME_CHECKED(AProjectileBullet, InitialSpeed))
	{
		if (ProjectileMovementComponent)
		{
			ProjectileMovementComponent->InitialSpeed = InitialSpeed;
			ProjectileMovementComponent->MaxSpeed = InitialSpeed;
		}
	}
}
#endif
void AProjectileBullet::OnHit(UPrimitiveComponent *HitCom, AActor *OtherActor, UPrimitiveComponent *OtherComp, FVector NormalImpulse, const FHitResult &FirstHit)
{
	// Bullets don't damage owner
	if (OtherActor == GetOwner() || OtherActor == GetInstigator())
	{
		return;
	}

	// The capsule round a soldier stops the bullet before it reaches the body, and a capsule has no bones:
	// rifle bullets almost never counted as headshots. Follow the bullet on into the body to find the bone it really hits.
	FHitResult Hit = FirstHit;
	// Started inside somebody, muzzle against the chest: a hit like any other. It bled and did nothing
	if (Hit.bBlockingHit && Hit.bStartPenetrating && Cast<AShooterCharacter>(OtherActor))
	{
		Hit.bStartPenetrating = false;
		Hit.ImpactPoint = Hit.Location = GetActorLocation();
	}
	if (const AShooterCharacter* Body = Cast<AShooterCharacter>(OtherActor); Body && OtherComp == Body->GetCapsuleComponent() && Body->GetMesh())
	{
		const FVector Way = GetActorForwardVector();
		const float Through = Body->GetCapsuleComponent()->GetScaledCapsuleRadius() * 2.f + 30.f;
		FHitResult OnBody;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BulletIntoBody), false);
		if (Body->GetMesh()->LineTraceComponent(OnBody, Hit.ImpactPoint - Way * 10.f, Hit.ImpactPoint + Way * Through, Params) && OnBody.BoneName != NAME_None)
		{
			Hit.BoneName = OnBody.BoneName;
			Hit.ImpactPoint = OnBody.ImpactPoint;
			Hit.Location = OnBody.Location;
			Hit.ImpactNormal = OnBody.ImpactNormal;
			Hit.Component = Body->GetMesh();
		}
	}

	if (Hit.IsValidBlockingHit()) Stopped = Hit;
	if (Hit.IsValidBlockingHit()) ASmashProps::Shot(GetInstigator(), FVector(TraceStart), Hit.ImpactPoint, FMath::Clamp(damage / 25.f, 0.8f, 2.f));

	// Always destroy on any valid blocking hit — prevents bullets sticking in the world
	if (!OtherActor || !Hit.IsValidBlockingHit())
	{
		Super::OnHit(HitCom, OtherActor, OtherComp, NormalImpulse, Hit);
		Destroy();
		return;
	}

	// Owner chain: this projectile's Owner is the AWeapon, the weapon's Owner is the AShooterCharacter
	AShooterCharacter* OwnerCharacter = Cast<AShooterCharacter>(GetOwner()) ;
	if (OwnerCharacter == nullptr)
	{
		AWeapon* OwnerWeapon = Cast<AWeapon>(GetOwner());
		if (OwnerWeapon)
		{
			OwnerCharacter = Cast<AShooterCharacter>(OwnerWeapon->GetOwner());
		}
	}

	// Hit marker for the shooter's own screen (projectile weapons had none)
	if (OwnerCharacter && OwnerCharacter->IsLocallyControlled() && OwnerCharacter->IsPlayerControlled())
	{
		AShooterCharacter* Victim = Cast<AShooterCharacter>(OtherActor);
		if (Victim && Victim != OwnerCharacter && !Victim->IsElimed())
		{
			const bool bHeadMarker = Hit.BoneName == FName("head") || Hit.BoneName == FName("neck_01");
			OwnerCharacter->NotifyHit(bHeadMarker, Victim);
		}
	}

	if (OwnerCharacter)
	{
		// Generic controller: a bot's AI controller must still deal damage and get kill credit (T-0018)
		AController* OwnerController = OwnerCharacter->Controller;
		if (OwnerController == nullptr && HasAuthority())
		{
			// Shooter died before the bullet landed: fall back to the controller cached at spawn
			OwnerController = GetFiringController();
		}
		if (OwnerController)
		{
			if (OwnerCharacter->HasAuthority() && !bUseServerSideRewind)
			{
				const bool bHeadShot = Hit.BoneName == FName("head") || Hit.BoneName == FName("neck_01");
				const float BaseDamage = bHeadShot ? headShotDamage : damage;

				AWeapon* OwnerWeapon = SourceWeapon.Get() != nullptr ? SourceWeapon.Get() : Cast<AWeapon>(GetOwner());
				float DamageToCause = BaseDamage;
				if (OwnerWeapon)
				{
					const float Distance = (Hit.ImpactPoint - TraceStart).Size();
					DamageToCause = OwnerWeapon->CalculateDamageWithFalloff(Distance, BaseDamage);
				}

				UGameplayStatics::ApplyDamage(OtherActor, DamageToCause, OwnerController, this, UHeadshotDamage::Type(bHeadShot));
				Super::OnHit(HitCom, OtherActor, OtherComp, NormalImpulse, Hit);
				Destroy();
				return;
			}
			// SSR claims only come from a remote human client (bots and the host never spawn SSR bullets)
			AShooterCharacter* HitCharacter = Cast<AShooterCharacter>(OtherActor);
			AShooterPlayerController* OwnerPlayerController = Cast<AShooterPlayerController>(OwnerController);
			if (bUseServerSideRewind && OwnerPlayerController && OwnerCharacter->GetLagCompansationComponent() && OwnerCharacter->IsLocallyControlled() && HitCharacter)
			{
				UE_LOG(LogTemp, Verbose, TEXT("[Claim] sent: %s"), *Hit.BoneName.ToString());
				OwnerCharacter->GetLagCompansationComponent()->ProjectileServerScoreRequest(
					HitCharacter, TraceStart, InitialVelocity,
					OwnerPlayerController->GetServerTime() - OwnerPlayerController->SingleTripTime,
					Hit.BoneName == FName("head") || Hit.BoneName == FName("neck_01"));
			}
		}
	}
	else if (HasAuthority() && !bUseServerSideRewind && !bOnlyShow)
	{
		// Shooter's pawn/weapon chain is gone (died, weapon dropped): still apply damage with the controller cached at
		// spawn so the bullet keeps its damage and kill credit (BUG-067).
		if (AController* FiringController = GetFiringController())
		{
			const bool bHeadShot = Hit.BoneName == FName("head") || Hit.BoneName == FName("neck_01");
			const float BaseDamage = bHeadShot ? headShotDamage : damage;
			float DamageToCause = BaseDamage;
			if (AWeapon* FiringWeapon = SourceWeapon.Get())
			{
				DamageToCause = FiringWeapon->CalculateDamageWithFalloff((Hit.ImpactPoint - TraceStart).Size(), BaseDamage);
			}
			UGameplayStatics::ApplyDamage(OtherActor, DamageToCause, FiringController, this, UHeadshotDamage::Type(bHeadShot));
		}
	}

	// Always call Super and Destroy — handles world/static hits and cosmetic effects
	Super::OnHit(HitCom, OtherActor, OtherComp, NormalImpulse, Hit);
	Destroy();
}

void AProjectileBullet::Destroyed()
{
	if (GetWorld() && !GetWorld()->bIsTearingDown && GetNetMode() != NM_DedicatedServer)
	{
		if (!Stopped.bBlockingHit)
		{
			// Somebody else's bullet: the server stopped it, this machine looks for the wall itself
			FCollisionQueryParams Params(SCENE_QUERY_STAT(BulletWall), true, this);
			Params.AddIgnoredActor(GetInstigator());
			const FVector Dir = GetActorForwardVector();
			GetWorld()->LineTraceSingleByChannel(Stopped, GetActorLocation() - Dir * 250.f, GetActorLocation() + Dir * 150.f, ECC_Visibility, Params);
		}
		if (Cast<AShooterCharacter>(Stopped.GetActor()) == nullptr)
		{
			AShotMarks::Hit(this, Stopped, FMath::Clamp(damage / 28.f, 0.75f, 1.7f));
		}
		else
		{
			AShotMarks::Blood(this, Stopped, GetActorForwardVector(), FMath::Clamp(damage / 28.f, 0.8f, 1.3f));
		}
		ImpactParticles = nullptr;   // the old sparks: walls have their marks, soldiers bleed a little
		// The marks and the blood play what the bullet hit: the old sound of every bullet came on top of it
		if (const UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this); Audio && Audio->HasSet(TEXT("Hit_Stone"))) ImpactSound = nullptr;
	}
	Super::Destroyed();
}

void AProjectileBullet::BeginPlay()
{
	Tracer = nullptr;   // hung on the bullet nobody ever saw it: AShotMarks::Streak
	Super::BeginPlay();
	// Bullets fly straight to the aim point; with drop they landed over a metre low at 100 m. The rewind check assumes the same.
	if (ProjectileMovementComponent)
	{
		ProjectileMovementComponent->ProjectileGravityScale = 0.f;
		// The blueprints had a speed each in here (200 and 450 m/s) and the rewind check a third one: the same shot was three shots
		ProjectileMovementComponent->InitialSpeed = ProjectileMovementComponent->MaxSpeed = InitialSpeed;
		ProjectileMovementComponent->Velocity = GetActorForwardVector() * InitialSpeed;
		ProjectileMovementComponent->UpdateComponentVelocity();
	}

	//FPredictProjectilePathParams PathParams;
	//PathParams.bTraceWithChannel = true;
	//PathParams.bTraceWithCollision = true;
	//PathParams.DrawDebugTime = 5.f;
	//PathParams.DrawDebugType = EDrawDebugTrace::ForDuration;
	//PathParams.LaunchVelocity = GetActorForwardVector() * IntialSpeed;
	//PathParams.MaxSimTime = 4.f;
	//PathParams.ProjectileRadius = 5.f;
	//PathParams.SimFrequency = 30.f;
	//PathParams.StartLocation = GetActorLocation();
	//PathParams.TraceChannel = ECollisionChannel::ECC_Visibility;
	//PathParams.ActorsToIgnore.Add(this);
	//FPredictProjectilePathResult PathResult;
	//UGameplayStatics::PredictProjectilePath(this, PathParams, PathResult);
}
