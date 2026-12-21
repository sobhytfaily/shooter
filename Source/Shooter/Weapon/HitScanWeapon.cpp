#include "HitScanWeapon.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Shooter/ShooterCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "particles/ParticleSystemComponent.h"
#include "Sound/SoundCue.h"
#include "Kismet/KismetMathLibrary.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "DrawDebugHelpers.h"
#include "Net/UnrealNetwork.h"
#include "Shooter/Shooter.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"

void AHitScanWeapon::Fire(const FVector& HitTarget)
{
	Super::Fire(HitTarget);

	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	if (OwnerPawn == nullptr) return;
	AController* InstigatorController = OwnerPawn->GetController();

	const USkeletalMeshSocket* MuzzleFlashSocket = GetWeaponMesh()->GetSocketByName("MuzzleFlash");
	if (MuzzleFlashSocket)
	{
		FTransform SocketTransform = MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh());
		FVector Start = GetShotOrigin();

		FHitResult FireHit;
		WeaponTraceHit(Start, HitTarget, FireHit);
		ASmashProps::Shot(OwnerPawn, Start, FireHit.ImpactPoint, FMath::Clamp(Damage / 25.f, 0.8f, 2.f));

		AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(FireHit.GetActor());
		if (ShooterCharacter && InstigatorController && ShooterCharacter != OwnerPawn)  // Don't hit self!
		{
			PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(GetOwner()) : PlayerCharacter;
			if (PlayerCharacter && PlayerCharacter->IsLocallyControlled() && PlayerCharacter->IsPlayerControlled())
			{
				PlayerCharacter->NotifyHit(FireHit.BoneName == FName("head") || FireHit.BoneName == FName("neck_01"), FireHit.GetActor());
			}
			bool bCauseAuthDamage = !bUseServerSideRewind || OwnerPawn->IsLocallyControlled();
			if (HasAuthority() && bCauseAuthDamage)
			{
				const bool bHeadShot = FireHit.BoneName == FName("head") || FireHit.BoneName == FName("neck_01");
				const float BaseDamage = bHeadShot ? HeadShotDamage : Damage;
				const float Distance = (FireHit.ImpactPoint - Start).Size();
				const float damageToCause = CalculateDamageWithFalloff(Distance, BaseDamage);

				UGameplayStatics::ApplyDamage(
					ShooterCharacter,
					damageToCause,
					InstigatorController,
					this,
					UHeadshotDamage::Type(bHeadShot)
				);


			}
			if(!HasAuthority() && bUseServerSideRewind)
			{
				PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerPawn) : PlayerCharacter;
				PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(InstigatorController) : PlayerController;
				if (PlayerCharacter && PlayerController && PlayerCharacter->GetLagCompansationComponent())
				{
					UE_LOG(LogTemp, Verbose, TEXT("Hit Rewing"));
					PlayerCharacter->GetLagCompansationComponent()->ServerScoreRequest(
						ShooterCharacter,
						Start,
						HitTarget,
						PlayerController->GetServerTime() - PlayerController->SingleTripTime,
						FireHit.BoneName == FName("head") || FireHit.BoneName == FName("neck_01")
					);
				}
			}
			
		}
		// A wall gets a hole and a few chips, a soldier the old effect
		if (ShooterCharacter == nullptr) AShotMarks::Hit(this, FireHit, FMath::Clamp(Damage / 28.f, 0.75f, 1.7f));
		else if (ImpactParticle)
		{
			UGameplayStatics::SpawnEmitterAtLocation(
				GetWorld(),
				ImpactParticle,
				FireHit.ImpactPoint,
				FireHit.ImpactNormal.Rotation()
			);
		}
		if (HitSound)
		{
			UGameplayStatics::PlaySoundAtLocation(
				this,
				HitSound,
				FireHit.ImpactPoint
			);
		}

		const AShooterCharacter* Holder = Cast<AShooterCharacter>(OwnerPawn);
		if (Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->IsOwnView()) Holder->FirstPersonRig->Flash(MuzzleFlash);
		else if (MuzzleFlash)
		{
			UGameplayStatics::SpawnEmitterAtLocation(
				GetWorld(),
				MuzzleFlash,
				GetEffectTransform(SocketTransform)
			);
		}
		if (FireSound)
		{
			PlayShotSound(FireSound);
		}
	}
}

void AHitScanWeapon::WeaponTraceHit(const FVector& TraceStart, const FVector& HitTarget, FHitResult& OutHit)
{
	UWorld* World = GetWorld();
	if (World)
	{
		FVector End = TraceStart + (HitTarget - TraceStart) * 1.25f;

		// Setup collision query params to ignore owner
		FCollisionQueryParams QueryParams;
		QueryParams.bTraceComplex = true;   // hits what is drawn, not the rough box around it
		QueryParams.AddIgnoredActor(GetOwner());
		QueryParams.AddIgnoredActor(this);

		World->LineTraceSingleByChannel(
			OutHit,
			TraceStart,
			End,
			ECC_Visibility,
			QueryParams  // Now ignores owner!
		);
		FVector BeamEnd = End;
		if (OutHit.bBlockingHit)
		{
			BeamEnd = OutHit.ImpactPoint;
		}
		else
		{
			OutHit.ImpactPoint = End;
		}
		FVector BeamStart = GetEffectTransform(FTransform(GetMuzzleLocation())).GetLocation();
		// Aiming, the barrel is right behind the sight: the trail starts further out or it seems to come from the sight
		const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
		const bool bBehindSight = Holder && Holder->IsAimingConst() && Holder->IsInFirstPersonView() && Holder->IsLocallyControlled() && Holder->IsPlayerControlled();
		if (bBehindSight) BeamStart += (BeamEnd - BeamStart).GetSafeNormal() * 1200.f;
		const bool bRoom = !bBehindSight || FVector::DotProduct(BeamEnd - BeamStart, End - TraceStart) > 0.f;
		if (BeamParticle && bRoom)
		{
			UParticleSystemComponent* Beam = UGameplayStatics::SpawnEmitterAtLocation(
				World,
				BeamParticle,
				// The shot starts on the aim line; its smoke has to leave the barrel the shooter sees
				BeamStart,
				FRotator::ZeroRotator,
				true
			);
			if (Beam)
			{
				Beam->SetVectorParameter(FName("Target"), BeamEnd);
				if (!bBehindSight && Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->IsOwnView()) Holder->FirstPersonRig->AddTrail(Beam);
			}
		}
	}
}