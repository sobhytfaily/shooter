#include "HitScanWeapon.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Shooter/ShooterCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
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

	const USkeletalMeshSocket* MuzzleFlashSocket = GetWeaponMesh()->GetSocketByName("MuzzleFlash");
	if (MuzzleFlashSocket)
	{
		FTransform SocketTransform = MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh());
		FVector Start = GetShotOrigin();

		FHitResult FireHit;
		TArray<FHitResult> Through;   // everybody is found before anybody is hurt: a body that falls would be out of the way
		WeaponTraceHit(Start, HitTarget, FireHit, GoesThroughBodies() ? &Through : nullptr);
		ASmashProps::Shot(OwnerPawn, Start, FireHit.ImpactPoint, FMath::Clamp(Damage / 25.f, 0.8f, 2.f));

		for (const FHitResult& Hit : Through) HitSoldier(Hit, Start, Hit.ImpactPoint);
		// A wall gets a hole and a few chips, a soldier a little blood
		if (Cast<AShooterCharacter>(FireHit.GetActor())) HitSoldier(FireHit, Start, Through.Num() > 0 ? FVector(FireHit.ImpactPoint) : HitTarget);
		else AShotMarks::Hit(this, FireHit, FMath::Clamp(Damage / 28.f, 0.75f, 1.7f));
		const UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		if (HitSound && !(Audio && Audio->HasSet(TEXT("Hit_Stone"))))   // the marks play what the bullet hit
		{
			UGameplayStatics::PlaySoundAtLocation(
				this,
				HitSound,
				FireHit.ImpactPoint
			);
		}

		const AShooterCharacter* Holder = Cast<AShooterCharacter>(OwnerPawn);
		if (Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->IsOwnView()) Holder->FirstPersonRig->Flash(MuzzleFlash);
		else if (MuzzleFlash && GetFlashShare() > 0.f)
		{
			UGameplayStatics::SpawnEmitterAtLocation(
				GetWorld(),
				MuzzleFlash,
				GetEffectTransform(GetMuzzleTip())
			);
		}
		if (FireSound)
		{
			PlayShotSound(FireSound);
		}
	}
}

void AHitScanWeapon::HitSoldier(const FHitResult& Hit, const FVector& Start, const FVector& HitTarget)
{
	APawn* OwnerPawn = Cast<APawn>(GetOwner());
	AShooterCharacter* Victim = Cast<AShooterCharacter>(Hit.GetActor());
	if (OwnerPawn == nullptr || Victim == nullptr) return;
	AController* InstigatorController = OwnerPawn->GetController();
	const bool bHeadShot = Hit.BoneName == FName("head") || Hit.BoneName == FName("neck_01");
	if (InstigatorController && Victim != OwnerPawn)  // Don't hit self!
	{
		PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerPawn) : PlayerCharacter;
		if (PlayerCharacter && PlayerCharacter->IsLocallyControlled() && PlayerCharacter->IsPlayerControlled()) PlayerCharacter->NotifyHit(bHeadShot, Victim);
		if (HasAuthority() && (!bUseServerSideRewind || OwnerPawn->IsLocallyControlled()))
		{
			const float Hurt = CalculateDamageWithFalloff((Hit.ImpactPoint - Start).Size(), bHeadShot ? HeadShotDamage : Damage);
			UGameplayStatics::ApplyDamage(Victim, Hurt, InstigatorController, this, UHeadshotDamage::Type(bHeadShot));
		}
		if (!HasAuthority() && bUseServerSideRewind)
		{
			PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(InstigatorController) : PlayerController;
			if (PlayerCharacter && PlayerController && PlayerCharacter->GetLagCompansationComponent())
			{
				UE_LOG(LogTemp, Verbose, TEXT("[Claim] sent: %s"), *Hit.BoneName.ToString());
				PlayerCharacter->GetLagCompansationComponent()->ServerScoreRequest(Victim, Start, HitTarget, PlayerController->GetServerTime() - PlayerController->SingleTripTime, bHeadShot);
			}
		}
	}
	AShotMarks::Blood(this, Hit, Hit.ImpactPoint - Start, FMath::Clamp(Damage / 28.f, 0.8f, 1.3f));
}

void AHitScanWeapon::WeaponTraceHit(const FVector& TraceStart, const FVector& HitTarget, FHitResult& OutHit, TArray<FHitResult>* Through)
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
		// On through the bodies: from the start again past each one, until a wall or nobody
		while (Through && Through->Num() < MostBodies - 1)
		{
			AShooterCharacter* Body = OutHit.bBlockingHit ? Cast<AShooterCharacter>(OutHit.GetActor()) : nullptr;
			if (Body == nullptr) break;
			Through->Add(OutHit);
			TArray<AActor*> Carried;
			Body->GetAttachedActors(Carried, true, true);
			QueryParams.AddIgnoredActor(Body);
			QueryParams.AddIgnoredActors(Carried);
			End = TraceStart + (End - TraceStart).GetSafeNormal() * 50000.f;
			World->LineTraceSingleByChannel(OutHit, TraceStart, End, ECC_Visibility, QueryParams);
		}
		FVector BeamEnd = End;
		if (OutHit.bBlockingHit)
		{
			BeamEnd = OutHit.ImpactPoint;
		}
		else
		{
			OutHit.ImpactPoint = End;
		}
		FVector BeamStart = GetEffectTransform(GetMuzzleTip()).GetLocation();
		// Aiming, the barrel is right behind the sight: the trail starts further out or it seems to come from the sight
		const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
		const bool bBehindSight = Holder && Holder->IsAimingConst() && Holder->IsInFirstPersonView() && Holder->IsLocallyControlled() && Holder->IsPlayerControlled();
		// A big pistol jumps away from its own trail: the cut end would hang in the air next to the smoke
		const bool bJumps = IsHandCannon() && Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->IsOwnView();
		if (bBehindSight || bJumps) BeamStart += (BeamEnd - BeamStart).GetSafeNormal() * 1200.f;
		const bool bRoom = !(bBehindSight || bJumps) || FVector::DotProduct(BeamEnd - BeamStart, End - TraceStart) > 0.f;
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
				if (!bBehindSight && !bJumps && Holder && Holder->FirstPersonRig && Holder->FirstPersonRig->IsOwnView()) Holder->FirstPersonRig->AddTrail(Beam);
			}
		}
	}
}