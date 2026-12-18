// Fill out your copyright notice in the Description page of Project Settings.


#include "CombatComponent.h"
#include "FirstPersonRigComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "DrawDebugHelpers.h"
#include "Components/LineBatchComponent.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/ShooterHUD.h"
#include "Camera/CameraComponent.h"
#include "TimerManager.h"
#include "Shooter/ShooterAnimInstance.h"
#include "Sound/SoundCue.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/Weapon/Shotgun.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "Shooter/Interfaces/BotAimInterface.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStaticsTypes.h"



UCombatComponent::UCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// PERF-011: only the locally controlled pawn needs the tick; enabled on possession changes
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

void UCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
		
	DOREPLIFETIME(UCombatComponent, EquippedWeapon);
	DOREPLIFETIME(UCombatComponent, SecondaryWeapon);
	DOREPLIFETIME(UCombatComponent, bAiming);
	DOREPLIFETIME_CONDITION(UCombatComponent, CarriedAmmo, COND_OwnerOnly);
	DOREPLIFETIME(UCombatComponent, CombatState);
	DOREPLIFETIME(UCombatComponent, Gerandes);
	DOREPLIFETIME(UCombatComponent, SmokeGerandes);
	DOREPLIFETIME(UCombatComponent, bHoldingTheFlag);

}

void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Controller)
	{
		Character = Character == nullptr ? Cast<AShooterCharacter>(Controller->GetCharacter()) : Character;
	}

	if (Character)
	{
		Character->ReceiveControllerChangedDelegate.AddUniqueDynamic(this, &UCombatComponent::OnPawnControllerChanged);
		// Tick = crosshair trace, HUD, FOV, grenade arc: human-only. Bots are locally controlled on the server but
		// get their aim point on demand (UpdateBotHitTarget).
		SetComponentTickEnabled(IsHumanControlled());
		if (Character->GetFollowCamera())
		{
			DefualtFov = GetSavedFov();
			CurrentFov = DefualtFov;
		}

		// Initialize ammo if on server
		if (Character->HasAuthority())
		{
			IntializeCarriedAmmo();
		}
	}
}

void UCombatComponent::OnPawnControllerChanged(APawn* Pawn, AController* OldController, AController* NewController)
{
	if (Character)
	{
		SetComponentTickEnabled(IsHumanControlled());
	}
}

bool UCombatComponent::IsHumanControlled() const
{
	return Character && Character->IsLocallyControlled() && Character->IsPlayerControlled();
}

void UCombatComponent::UpdateBotHitTarget()
{
	if (Character == nullptr || Character->IsPlayerControlled()) return;
	// Never deproject the viewport for a non-player pawn: on a listen server that is the host's camera
	const IBotAimInterface* BotAim = Cast<IBotAimInterface>(Character->GetController());
	if (BotAim)
	{
		HitTarget = BotAim->GetBotAimPoint();
	}
}

void UCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (IsHumanControlled())
	{
		FHitResult HitResult;
		TraceUnderCrosshairs(HitResult);
		HitTarget = HitResult.ImpactPoint;
		UpdateShotBlocked();
		SetHudCrosshairs(DeltaTime);
		InterpFov(DeltaTime);

		// Update grenade trajectory while aiming
		UpdateGrenadeTrajectory();
	}
}

void UCombatComponent::SetHudCrosshairs(float DeltaTime)
{
	if (Character == nullptr || Character->Controller == nullptr) return;

	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		HUD = HUD == nullptr ? Cast<AShooterHud>(Controller->GetHUD()) : HUD;
		if (HUD)
		{
			if (EquippedWeapon && !Character->IsSprinting())
			{
				HUDPackage.CrosshairsCenter = EquippedWeapon->CrosshairsCenter;
				HUDPackage.CrosshairsLeft = EquippedWeapon->CrosshairsLeft;
				HUDPackage.CrosshairsRight = EquippedWeapon->CrosshairsRight;
				HUDPackage.CrosshairsBottom = EquippedWeapon->CrosshairsBottom;
				HUDPackage.CrosshairsTop = EquippedWeapon->CrosshairsTop;
			}
			else
			{
				HUDPackage.CrosshairsCenter = nullptr;
				HUDPackage.CrosshairsLeft = nullptr;
				HUDPackage.CrosshairsRight = nullptr;
				HUDPackage.CrosshairsBottom = nullptr;
				HUDPackage.CrosshairsTop = nullptr;
			}
			// Aiming: in first person the gun's own sights do the job, and the sniper has its scope. Over the shoulder keeps only the dot.
			const bool bOwnSights = bAiming && (Character->IsInFirstPersonView() || Character->IsScoped());
			HUDPackage.bShowCrosshair = EquippedWeapon && !Character->IsSprinting() && !Character->IsElimed() && !bOwnSights;
			HUDPackage.bDotOnly = bAiming;
			HUDPackage.OpticAlpha = EquippedWeapon && EquippedWeapon->bOpticReticle && Character->FirstPersonRig ? Character->FirstPersonRig->GetSightAlpha() : 0.f;
			HUDPackage.WeaponType = EquippedWeapon ? (uint8)EquippedWeapon->GetWeaponType() : 0;
			//Calculate Crosshair Spread
			FVector2D WalkSpeedRange(0.f, FMath::Max(Character->GetCharacterMovement()->GetMaxSpeed(), 1.f)); // predicted sprint/aim speed (T-0012)
			FVector2D VelocityMultiplierRange(0.f, 1.f);
			FVector Velocity = Character->GetVelocity();
			Velocity.Z = 0.f;
			CrosshairVelocityFactor = FMath::GetMappedRangeValueClamped(WalkSpeedRange, VelocityMultiplierRange, Velocity.Size());
			if (Character->GetCharacterMovement()->IsFalling())
			{
				CrosshairInAirFactor = FMath::FInterpTo(CrosshairInAirFactor, 2.25f, DeltaTime, 2.25f);
			}
			else
			{
				CrosshairInAirFactor = FMath::FInterpTo(CrosshairInAirFactor, 0.f, DeltaTime, 30.f);
			}

			if (bAiming)
			{
				CrosshairAimFactor = FMath::FInterpTo(CrosshairAimFactor, 0.58f, DeltaTime, 30.f);
			}
			else
			{
				CrosshairAimFactor = FMath::FInterpTo(CrosshairAimFactor, 0.f, DeltaTime, 30.f);
			}

			CrosshairShootingFactor = FMath::FInterpTo(CrosshairShootingFactor, 0.f, DeltaTime, 25.f);

			// The crosshair shows the real shot cone (same value Fire uses), eased so it doesn't jitter
			const float TargetSpread = GetCurrentSpreadDeg();
			DisplayedSpreadDeg = FMath::FInterpTo(DisplayedSpreadDeg, TargetSpread, DeltaTime, TargetSpread > DisplayedSpreadDeg ? 30.f : 12.f);
			HUDPackage.CrosshairSpreadDeg = DisplayedSpreadDeg;
			HUDPackage.CrosshairKickPx = CrosshairShootingFactor * 5.f;   // small visual punch per shot

			HUD->setHUDPackage(HUDPackage);
		}
	}
}
void UCombatComponent::InterpFov(float DeltaTime)
{
	if (EquippedWeapon == nullptr || Character == nullptr) return;
	if (bAiming)
	{
		if (!Character->inFirst)
		{
			CurrentFov = FMath::FInterpTo(CurrentFov, EquippedWeapon->GetZoomedFov(), DeltaTime, EquippedWeapon->GetZoomInterpSpeed());
		}
		if (Character->inFirst && EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle)
		{
			CurrentFov = FMath::FInterpTo(CurrentFov, EquippedWeapon->GetZoomedFov(), DeltaTime, EquippedWeapon->GetZoomInterpSpeed());
		}
	}
	else
	{

		CurrentFov = FMath::FInterpTo(CurrentFov, DefualtFov, DeltaTime, ZoomInterpSpeed);

		
	}
	
	if (Character && Character->GetFollowCamera())
	{
		Character->GetFollowCamera()->SetFieldOfView(CurrentFov);
	}
}
float UCombatComponent::GetSavedFov()
{
	float Fov = 120.f;
	if (GConfig) GConfig->GetFloat(TEXT("Shooter.Settings"), TEXT("FieldOfView"), Fov, GGameUserSettingsIni);
	return FMath::Clamp(Fov, 80.f, 120.f);
}

void UCombatComponent::RefreshFovSetting()
{
	DefualtFov = GetSavedFov();
}

void UCombatComponent::FireTimerFinished()
{
	// Always restore bCanFire first — a null weapon or any early-return below
	// must never leave the player permanently unable to fire.
	bCanFire = true;

	if (EquippedWeapon == nullptr || Character == nullptr) return;

	if (bFireButtonPressed && EquippedWeapon->bAutomatic)
	{
		Fire();
	}
	ReloadEmptyWeapon();
}
void UCombatComponent::StartFireTimer()
{
	if (EquippedWeapon == nullptr || Character == nullptr ) return;
	Character->GetWorldTimerManager().SetTimer(
		FireTimer,
		this,
		&UCombatComponent::FireTimerFinished,
		EquippedWeapon->FireDelay
	);
}
void UCombatComponent::OnRep_EuippedWeapon()
{
	if (EquippedWeapon && Character)
	{
		EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);

		AttachActorToRightHand(EquippedWeapon);

		if (EquippedWeapon->GetWeaponMesh())
		{
			EquippedWeapon->GetWeaponMesh()->SetVisibility(true, true);
			EquippedWeapon->SetWeaponOwnerNoSee(false);
			EquippedWeapon->GetWeaponMesh()->MarkRenderStateDirty();
		}

		// Ensure pickup widget stays hidden after mesh visibility changes
		EquippedWeapon->ShowPickUpWidget(false);

		Character->GetCharacterMovement()->bOrientRotationToMovement = false;
		Character->bUseControllerRotationYaw = true;
		PlayEquipedWeaponSound(EquippedWeapon);
		EquippedWeapon->SetHudAmmo();
		if (Character->IsLocallyControlled()) ReloadEmptyWeapon();
	}
}
void UCombatComponent::OnRep_SecondaryWeapon()
{
	if (SecondaryWeapon && Character)
	{
		SecondaryWeapon->SetWeaponState(EWeaponState::EWS_EquippedSecondary);

		AttachActorToBackPack(SecondaryWeapon);

		if (SecondaryWeapon->GetWeaponMesh())
		{
			SecondaryWeapon->GetWeaponMesh()->SetVisibility(true, true);
			SecondaryWeapon->GetWeaponMesh()->MarkRenderStateDirty();
		}

		// Ensure pickup widget stays hidden
		SecondaryWeapon->ShowPickUpWidget(false);

		PlayEquipedWeaponSound(SecondaryWeapon);
	}
}
void UCombatComponent::Fire()
{
	// Pressing fire on an empty weapon starts a reload (fallback for any missed auto-reload trigger)
	if (EquippedWeapon && EquippedWeapon->IsEmpty())
	{
		ReloadEmptyWeapon();
		return;
	}
	if(CanFire())
	{
		bCanFire = false;
		UpdateBotHitTarget();
		if (IsHumanControlled())
		{
			// Input runs before this component's tick: take the aim point of the view the player is looking at right now
			FHitResult AimHit;
			TraceUnderCrosshairs(AimHit);
			HitTarget = AimHit.ImpactPoint;
		}
		if (EquippedWeapon)
		{
			// This shot uses the cone as it is now; then the spray blooms for the next one
			ShotSpreadDeg = GetCurrentSpreadDeg();
			EquippedWeapon->AddShotBloom(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
			CrosshairShootingFactor = 1.f;
			switch (EquippedWeapon->FireType)
			{
			case EFireType::EFT_Projectile:
				FireProjectileWeapon();
				break;
			case EFireType::EFT_HitScan:
				FireHitScanWeapon();
				break;
			case EFireType::EFT_Shotgun:
				FireShotgun();
				break;
			default:
				break;
			}
		}
		StartFireTimer();
	}
}
void UCombatComponent::FireProjectileWeapon()
{
	if (EquippedWeapon)
	{
		// Check if scatter should be applied based on aiming state
		// Spread turns the shot but keeps its distance: lofted grenades need to know how far the target is
		const FVector Origin = EquippedWeapon->GetShotOrigin();
		const double Range = FVector::Dist(Origin, FVector(HitTarget));
		const FVector Spread = EquippedWeapon->TraceEndWithSpread(HitTarget, ShotSpreadDeg);
		// HitTarget itself stays on the crosshair: the body aims the gun at it, and must not jerk toward each shot's spread
		const FVector ShotTarget = Origin + (Spread - Origin).GetSafeNormal() * Range;
		if(Character && !Character->HasAuthority())	LocalFire(ShotTarget);
		ServerFire(ShotTarget, EquippedWeapon->FireDelay);
	}

}
void UCombatComponent::FireHitScanWeapon()
{
	if (EquippedWeapon)
	{
		// Check if scatter should be applied based on aiming state
		const FVector ShotTarget = EquippedWeapon->TraceEndWithSpread(HitTarget, ShotSpreadDeg);
		if (Character && !Character->HasAuthority())	LocalFire(ShotTarget);
		ServerFire(ShotTarget, EquippedWeapon->FireDelay);
	}
}
void UCombatComponent::FireShotgun()
{
	Ashotgun* Shotgun = Cast<Ashotgun>(EquippedWeapon);
	if (Shotgun)
	{
		TArray<FVector_NetQuantize> HitTargets;
		Shotgun->ShotgunTraceEndWithScatter(HitTarget, HitTargets, ShotSpreadDeg);
		if (Character && !Character->HasAuthority())	LocalShotgunFire(HitTargets);
		ServerShotgunFire(HitTargets, EquippedWeapon->FireDelay);
	}
}
void UCombatComponent::FireButtonPressed(bool bPressed)
{
	bFireButtonPressed = bPressed;
	if(bFireButtonPressed)
	{
		
		Fire();
	}
}
void UCombatComponent::ShotgunShellReload()
{
	if (Character && Character->HasAuthority())
	{
		UpdateShotgunAmmoValues();
	}
}
void UCombatComponent::JumpToShotgunEnd()
{
	if (Character == nullptr)  return;
	UAnimInstance* AnimInstance = Character->GetMesh()->GetAnimInstance();
	if (AnimInstance)
	{
		if (Character->GetReloadMontage())
		{
			AnimInstance->Montage_JumpToSection(FName("ShotgunEnd"));
		}
	}
}
bool UCombatComponent::PickUpAmmo(EWeaponType weaponType, int32 AmmoAmount)
{
	int32* Carried = CarriedAmmoMap.Find(weaponType);
	if (Carried == nullptr || AmmoAmount <= 0 || *Carried >= MaxCarriedAmmo) return false;
	*Carried = FMath::Clamp(*Carried + AmmoAmount, 0, MaxCarriedAmmo);
	UpdateCarriedAmmo();
	// Remote owners react through OnRep_CarriedAmmo -> ReloadEmptyWeapon; only the locally controlled host reloads here
	if (Character && Character->IsLocallyControlled() &&
		EquippedWeapon && EquippedWeapon->IsEmpty() && EquippedWeapon->GetWeaponType() == weaponType)
	{
		Reload();
	}
	return true;
}
void UCombatComponent::UpdateShotBlocked()
{
	HUDPackage.bShotBlocked = false;
	if (EquippedWeapon == nullptr || Character == nullptr || GetWorld() == nullptr || Character->IsSprinting()) return;
	const FVector Origin = EquippedWeapon->GetShotOrigin();
	const FVector ToTarget = FVector(HitTarget) - Origin;
	if (ToTarget.SizeSquared() < 1.f) return;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotBlocked), false, Character);
	Params.AddIgnoredActor(EquippedWeapon);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, FVector(HitTarget), ECC_Visibility, Params)
		&& FVector::DistSquared(Hit.ImpactPoint, FVector(HitTarget)) > FMath::Square(ShotBlockedMinGap))
	{
		HUDPackage.bShotBlocked = true;
		HUDPackage.BlockedLocation = Hit.ImpactPoint;
	}
}

void UCombatComponent::TraceUnderCrosshairs(FHitResult& TraceHitResult)
{
	FVector2D ViewportSize(0.f, 0.f);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
	}

	FVector2D CrosshairLocation(ViewportSize.X / 2.f, ViewportSize.Y / 2.f);
	FVector CrosshairWorldPosition;
	FVector CrosshairWorldDirection;
	bool bScreenToWorld = UGameplayStatics::DeprojectScreenToWorld(
		UGameplayStatics::GetPlayerController(this, 0),
		CrosshairLocation,
		CrosshairWorldPosition,
		CrosshairWorldDirection
	);

	if (bScreenToWorld)
	{
		FVector Start = CrosshairWorldPosition;

		if (Character)
		{
			// Over the shoulder: skip whatever stands between the camera and the player. First person sees everything in front of the eye.
			if (!Character->IsInFirstPersonView())
			{
				float DistanceToCharacter = (Character->GetActorLocation() - Start).Size();
				Start += CrosshairWorldDirection * (DistanceToCharacter + 100.f);
			}
		}
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CrosshairTrace), false, Character);
		if (EquippedWeapon) Params.AddIgnoredActor(EquippedWeapon);

		FVector End = Start + CrosshairWorldDirection * TRACE_LENGHT;

		GetWorld()->LineTraceSingleByChannel(
			TraceHitResult,
			Start,
			End,
			ECollisionChannel::ECC_Visibility,
			Params
		);
		if (TraceHitResult.GetActor() && TraceHitResult.GetActor()->Implements<UInteractWithCrosshairInterface>())
		{
			HUDPackage.CrosshairColor = FLinearColor::Red;
		}
		else
		{
			HUDPackage.CrosshairColor = FLinearColor::White;
		}
		if (!TraceHitResult.bBlockingHit) TraceHitResult.ImpactPoint = End;
	}
	

}
bool UCombatComponent::CanServerAcceptShot(bool bShotgun) const
{
	if (Character && (Character->IsElimed() || Character->getDisabledGameplay())) return false;
	if (EquippedWeapon == nullptr || EquippedWeapon->IsEmpty()) return false;
	if (CombatState == ECombatState::ECS_Unoccupied) return true;
	return bShotgun && CombatState == ECombatState::ECS_Reloading;
}
bool UCombatComponent::ConsumeServerFireBudget()
{
	if (EquippedWeapon == nullptr || GetWorld() == nullptr) return false;
	// The listen-server host's own pawn is the authority; never rate-limit it
	if (Character && Character->IsLocallyControlled()) return true;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Cost = EquippedWeapon->FireDelay * MinFireIntervalScale;
	// Drain the debt by the real time since the last accepted shot, then add this shot's cost
	const float Elapsed = static_cast<float>(FMath::Max(Now - LastAcceptedServerFireTime, 0.0));
	const float NewDebt = FMath::Max(ServerFireDebt - Elapsed, 0.f) + Cost;
	if (NewDebt > Cost + FMath::Max(FireJitterTolerance, BurstShots * Cost)) return false;
	ServerFireDebt = NewDebt;
	LastAcceptedServerFireTime = Now;
	return true;
}
void UCombatComponent::ServerFire_Implementation(const FVector_NetQuantize& TraceHitTarget, float FireDelay)
{
	// NET-001: validate against server state; ignore the client-supplied FireDelay
	if (!CanServerAcceptShot(false) || !ConsumeServerFireBudget())
	{
		// Reconcile the client's predicted (now rejected) round
		if (EquippedWeapon && Character && !Character->IsLocallyControlled()) EquippedWeapon->ResyncOwnerAmmo();
		return;
	}
	// Match this real shot against an earlier hitscan score request (prevents score-only "infinite magazine").
	// Projectile credits are granted in AProjectileWeapon::Fire, only for server-spawned rewind bullets.
	if (Character && Character->GetLagCompansationComponent())
	{
		Character->GetLagCompansationComponent()->NoteServerShot();
	}
	MulticastFire(TraceHitTarget);
}
void UCombatComponent::MulticastFire_Implementation(const FVector_NetQuantize& TraceHitTarget)
{
	if (Character && Character->IsLocallyControlled() && !Character->HasAuthority()) return;
	LocalFire(TraceHitTarget);
}
void UCombatComponent::ServerShotgunFire_Implementation(const TArray<FVector_NetQuantize>& TraceHitTargets, float FireDelay)
{
	// NET-001: validate against server state; ignore the client-supplied FireDelay
	const Ashotgun* ServerShotgun = Cast<Ashotgun>(EquippedWeapon);
	const int32 PelletCap = ServerShotgun ? FMath::Min(MaxShotgunPellets, static_cast<int32>(ServerShotgun->GetNumberOfPellets())) : 0;
	if (!CanServerAcceptShot(true) || TraceHitTargets.Num() == 0 || TraceHitTargets.Num() > PelletCap || !ConsumeServerFireBudget())
	{
		// Reconcile the client's predicted (now rejected) round
		if (EquippedWeapon && Character && !Character->IsLocallyControlled()) EquippedWeapon->ResyncOwnerAmmo();
		return;
	}
	if (Character && Character->GetLagCompansationComponent())
	{
		Character->GetLagCompansationComponent()->NoteServerShot();
	}
	MulticastShotgunFire(TraceHitTargets);
}
void UCombatComponent::MulticastShotgunFire_Implementation(const TArray<FVector_NetQuantize>& TraceHitTargets)
{
	if (Character && Character->IsLocallyControlled() && !Character->HasAuthority()) return;
	LocalShotgunFire(TraceHitTargets);
}
void UCombatComponent::LocalFire(const FVector_NetQuantize& TraceHitTarget)
{	
	if (EquippedWeapon == nullptr) return;
	// The server already accepted other players' shots; their combat state can arrive later than the shot itself
	if (Character && (CombatState == ECombatState::ECS_Unoccupied || Character->GetLocalRole() == ROLE_SimulatedProxy))
	{
		Character->PlayFireMontage(bAiming);
		EquippedWeapon->Fire(TraceHitTarget);
	}
}

void UCombatComponent::LocalShotgunFire(const TArray<FVector_NetQuantize>& TraceHitTargets)
{
	Ashotgun* Shotgun = Cast<Ashotgun>(EquippedWeapon);
	if (Shotgun == nullptr || Character == nullptr) return;
	if (CombatState == ECombatState::ECS_Reloading || CombatState == ECombatState::ECS_Unoccupied || Character->GetLocalRole() == ROLE_SimulatedProxy)
	{
		bLocallyReloading = false;
		Character->PlayFireMontage(bAiming);
		Shotgun->FireShotgun(TraceHitTargets);
		CombatState = ECombatState::ECS_Unoccupied;
	}
}

void UCombatComponent::SeverSetAiming_Implementation(bool bisAiming)
{
	// Speed comes from the predicted aim move flag (UShooterMovementComponent), not from this RPC
	bAiming = bisAiming;
}
void UCombatComponent::SetAiming(bool bisAiming)
{
	// Releasing aim must always work (even with no weapon) so the aim state can't stick
	if (Character == nullptr || (EquippedWeapon == nullptr && bisAiming)) return;
	if (bisAiming && (Character->IsElimed() || Character->getDisabledGameplay())) return;   // no scope / ADS while dead
	bAiming = bisAiming;
	SeverSetAiming(bisAiming);
	if (Character->IsLocallyControlled())
	{
		Character->SetAimMoveFlag(bisAiming); // predicted by the CMC (NET-012)
	}
	if (IsHumanControlled() && !bisAiming)
	{
		Character->SetSniperScopeVisible(false);
	}
	else if (IsHumanControlled() && (EquippedWeapon == nullptr || EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle))
	{
		Character->SetSniperScopeVisible(bisAiming && EquippedWeapon != nullptr && !Character->IsElimed());
	}
	if (Character->IsLocallyControlled())
	{
		bAimButtonPressed = bisAiming;
	}
}
void UCombatComponent::EquipWeapon(AWeapon* WeaponToEquip)
{
	if (Character == nullptr || WeaponToEquip == nullptr) return;
	// Already carried: equipping it again would put one gun in the hand and on the back at once
	if (WeaponToEquip == EquippedWeapon || WeaponToEquip == SecondaryWeapon) return;
	if (CombatState != ECombatState::ECS_Unoccupied) return;
	
	if (WeaponToEquip->GetWeaponType() == EWeaponType::EWT_Flag)
	{
		Character->Crouch();
		bHoldingTheFlag = true;
		WeaponToEquip->SetWeaponState(EWeaponState::EWS_Equipped);
		AttachFlagToLeftHand(WeaponToEquip);
		WeaponToEquip->SetOwner(Character);
		Character->GetCharacterMovement()->bOrientRotationToMovement = true;
		Character->bUseControllerRotationYaw = false;

	}
	else
	{
		if (EquippedWeapon != nullptr && SecondaryWeapon == nullptr)
		{
			EquipSecondayWeapon(WeaponToEquip);
		}
		else
		{
			EquipPrimaryWeapon(WeaponToEquip);
			UpdateCarriedAmmo();
			UpdateAmmoValues();
		}

		Character->GetCharacterMovement()->bOrientRotationToMovement = false;
		Character->bUseControllerRotationYaw = true;
	}

}
void UCombatComponent::SwapWeapon()
{
	if (CombatState != ECombatState::ECS_Unoccupied || Character == nullptr || EquippedWeapon == nullptr || SecondaryWeapon == nullptr) return;

	Character->PlaySwapMontage();
	Character->bFinishedSwaping = false;
	bSwapAttachDone = false;
	CombatState = ECombatState::ECS_SwapingWeapons;

	AWeapon* TempWeapon = EquippedWeapon;
	EquippedWeapon = SecondaryWeapon;
	SecondaryWeapon = TempWeapon;
}
void UCombatComponent::ServerSwapWeapon_Implementation()
{
	if (ShouldSwapWeapons())
	{
		SwapWeapon();
	}
}
void UCombatComponent::ServerFinishSwap_Implementation()
{
	if (CombatState == ECombatState::ECS_SwapingWeapons)
	{
		if (!bSwapAttachDone) FinishSwapWeapons();
		CombatState = ECombatState::ECS_Unoccupied;
	}
}
void UCombatComponent::EquipPrimaryWeapon(AWeapon* WeaponToEquip)
{
	if (WeaponToEquip == nullptr || Character == nullptr) return;
	// Clear any stuck fire-timer or reload state from the previously equipped weapon.
	// If a reload montage was interrupted (elim, swap, respawn), FinishReloading never
	// fires and both bLocallyReloading and CombatState stay locked. Reset them here.
	bCanFire = true;
	bLocallyReloading = false;
	if (Character->HasAuthority() && CombatState == ECombatState::ECS_Reloading)
	{
		CombatState = ECombatState::ECS_Unoccupied;
	}
	DropEquippedWeapon();
	EquippedWeapon = WeaponToEquip;
	EquippedWeapon->SetOwner(Character);
	EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);

	AttachActorToRightHand(EquippedWeapon);

	// Ensure weapon is visible when equipped - AFTER attachment
	if (EquippedWeapon->GetWeaponMesh())
	{
		EquippedWeapon->GetWeaponMesh()->SetVisibility(true, true);
		EquippedWeapon->SetWeaponOwnerNoSee(false);
		EquippedWeapon->GetWeaponMesh()->MarkRenderStateDirty();
	}

	// Hide pickup widget AFTER visibility propagation
	EquippedWeapon->ShowPickUpWidget(false);

	EquippedWeapon->SetHudAmmo();
	UpdateCarriedAmmo();
	PlayEquipedWeaponSound(EquippedWeapon);
	// Auto-reload an empty weapon (owner only). Reload() is guarded by CombatState / bLocallyReloading.
	if (Character->IsLocallyControlled()) ReloadEmptyWeapon();
	EquippedWeapon->EnableCustomDepth(false);
}
void UCombatComponent::EquipSecondayWeapon(AWeapon* WeaponToEquip)
{
	if (WeaponToEquip == nullptr || Character == nullptr) return;
	SecondaryWeapon = WeaponToEquip;
	SecondaryWeapon->SetOwner(Character);
	SecondaryWeapon->SetWeaponState(EWeaponState::EWS_EquippedSecondary);

	AttachActorToBackPack(WeaponToEquip);

	// Ensure weapon is visible when equipped as secondary - AFTER attachment
	if (SecondaryWeapon->GetWeaponMesh())
	{
		SecondaryWeapon->GetWeaponMesh()->SetVisibility(true, true);
		SecondaryWeapon->GetWeaponMesh()->MarkRenderStateDirty();
	}

	// Hide pickup widget AFTER visibility propagation
	SecondaryWeapon->ShowPickUpWidget(false);

	PlayEquipedWeaponSound(SecondaryWeapon);
}
void UCombatComponent::OnRep_Aiming()
{
	if (Character && Character->IsLocallyControlled())
	{
		bAiming = bAimButtonPressed;
	}
}
void UCombatComponent::ReloadEmptyWeapon()
{
	// Event-driven auto-reload (PERF-005); only the owning player starts reloads
	if (Character == nullptr || !Character->IsLocallyControlled()) return;
	if (EquippedWeapon && EquippedWeapon->IsEmpty())
	{
		Reload();
	}
}
void UCombatComponent::PlayEquipedWeaponSound(AWeapon* WeaponToEquip)
{
	
	if (Character && WeaponToEquip && WeaponToEquip->EquipeSound)
	{
		Character->PlayCharacterSound(WeaponToEquip->EquipeSound);
	}
}
void UCombatComponent::UpdateCarriedAmmo()
{
	if (EquippedWeapon == nullptr) return;
	if (CarriedAmmoMap.Contains(EquippedWeapon->GetWeaponType()))
	{
		CarriedAmmo = CarriedAmmoMap[EquippedWeapon->GetWeaponType()];
	}

	if (Character == nullptr) return;
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudCarriedAmmo(CarriedAmmo);
	}
}
void UCombatComponent::AttachActorToRightHand(AActor* ActorToAttach)
{
	if (Character == nullptr || ActorToAttach == nullptr || Character->GetMesh() == nullptr) return;
	const USkeletalMeshSocket* HandSocket = Character->GetMesh()->GetSocketByName(FName("RightHandSocket"));
	if (HandSocket)
	{
		HandSocket->AttachActor(ActorToAttach, Character->GetMesh());
	}
}
void UCombatComponent::AttachActorToLeftHand(AActor* ActorToAttach)
{
	if (Character == nullptr || ActorToAttach == nullptr || Character->GetMesh() == nullptr || EquippedWeapon == nullptr) return;
	bool bUsePistolSocket = EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Pistol || EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SMG;
	FName SocketName = bUsePistolSocket ? FName("PistolSocket") : FName("LeftHandSocket");
	const USkeletalMeshSocket* HandSocket =  Character->GetMesh()->GetSocketByName(SocketName);
	if (HandSocket)
	{
		HandSocket->AttachActor(ActorToAttach, Character->GetMesh());
	}
}
void UCombatComponent::AttachActorToBackPack(AActor* ActorToAttach)
{
	if (Character == nullptr || ActorToAttach == nullptr || Character->GetMesh() == nullptr) return;
	const USkeletalMeshSocket* BackPackSocket = Character->GetMesh()->GetSocketByName(FName("BackSocket"));
	if (BackPackSocket)
	{
		BackPackSocket->AttachActor(ActorToAttach, Character->GetMesh());
	}

}
void UCombatComponent::AttachFlagToLeftHand(AWeapon* Flag)
{
	if (Character == nullptr || Flag == nullptr || Character->GetMesh() == nullptr) return;
	const USkeletalMeshSocket* HandSocket = Character->GetMesh()->GetSocketByName(FName("FlagSocket"));
	if (HandSocket)
	{
		HandSocket->AttachActor(Flag, Character->GetMesh());
	}
}
void UCombatComponent::DropEquippedWeapon()	
{
	if (EquippedWeapon)
	{
		EquippedWeapon->Dropped();
	}
}
void UCombatComponent::Reload()
{
	if (CarriedAmmo > 0 && CombatState == ECombatState::ECS_Unoccupied && EquippedWeapon && !EquippedWeapon->IsFull() && !bLocallyReloading)
	{
		ServerReload();
		HandleReload();
		bLocallyReloading = true;
	}
}
void UCombatComponent::ServerReload_Implementation()
{
	if (Character == nullptr || EquippedWeapon == nullptr) return;
	// Reject if already reloading — prevents double-reload from race conditions
	if (CombatState == ECombatState::ECS_Reloading) return;

	CombatState = ECombatState::ECS_Reloading;
	if (!Character->IsLocallyControlled())
	{
		HandleReload();
	}
}
void UCombatComponent::HandleReload()
{
	if (Character)
	{
		Character->PlayReloadMontage();
	}
}
int32 UCombatComponent::AmountToReload() 
{
	if (EquippedWeapon == nullptr) return 0;
	int32 RoomInMag = EquippedWeapon->GetMagCapacity() - EquippedWeapon->GetAmmo();
	if (CarriedAmmoMap.Contains(EquippedWeapon->GetWeaponType()))
	{
		int32 AmmountCarried = CarriedAmmoMap[EquippedWeapon->GetWeaponType()];
		int32 Least = FMath::Min(RoomInMag, AmmountCarried);
		return FMath::Clamp(RoomInMag, 0, Least);
	}
	return 0;
}
void UCombatComponent::ThrowGernade()
{
	if (CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr || Gerandes == 0) return;
	// Still holding (e.g. server auto-threw but its ClientCancelGrenade hasn't arrived yet): don't start a new throw
	if (bGrenadeHeld || bLocallyReloading || bHoldingTheFlag) return;
	if (Character && (Character->IsElimed() || Character->getDisabledGameplay())) return;

	bThrowingSmokeGernade = false;  // Regular grenade
	bGrenadeHeld = true;
	bGrenadeLaunched = false;
	CombatState = ECombatState::ECS_ThrowingGernade;
	if (Character)
	{
		Character->PlayGernadeMontage();
		AttachActorToLeftHand(EquippedWeapon);
		ShowAttachedGernade(true);
	}
	StartGrenadeHoldTimer();
	if (Character && !Character->HasAuthority())
	{
		ServerThrowGernade();
	}
	if (Character && Character->HasAuthority())
	{
		Gerandes = FMath::Clamp(Gerandes - 1, 0, MaxGerandes);
		UpdateHudGerandes();
		Character->GetWorldTimerManager().SetTimer(GrenadeMaxHoldTimer, this, &UCombatComponent::GrenadeMaxHoldTimerFinished, FMath::Max(MaxGrenadeHoldTime, 0.5f), false);
	}

}

void UCombatComponent::ServerThrowGernade_Implementation()
{
	// NET-011: only a valid, idle, armed, living player may start a throw
	if (Character == nullptr || Gerandes <= 0 || CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr ||
		bHoldingTheFlag || Character->IsElimed() || Character->getDisabledGameplay())
	{
		if (Character && !Character->IsLocallyControlled()) ClientCancelGrenade();
		return;
	}
	bThrowingSmokeGernade = false;  // Regular grenade
	bGrenadeHeld = true;
	bGrenadeLaunched = false;
	CombatState = ECombatState::ECS_ThrowingGernade;
	Character->PlayGernadeMontage();
	AttachActorToLeftHand(EquippedWeapon);
	ShowAttachedGernade(true);
	Gerandes = FMath::Clamp(Gerandes - 1, 0, MaxGerandes);
	UpdateHudGerandes();
	Character->GetWorldTimerManager().SetTimer(GrenadeMaxHoldTimer, this, &UCombatComponent::GrenadeMaxHoldTimerFinished, FMath::Max(MaxGrenadeHoldTime, 0.5f), false);
}
void UCombatComponent::UpdateHudGerandes()
{
	if (Character == nullptr) return;
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudGernades(Gerandes);
	}
}

void UCombatComponent::UpdateHudSmokeGerandes()
{
	if (Character == nullptr) return;
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudSmokeGernades(SmokeGerandes);
	}
}

void UCombatComponent::OnRep_CombatState()
{
	switch (CombatState)
	{
	case ECombatState::ECS_Unoccupied:
		ClearStaleLocalReloading();
		// Remote view of a grenade thrown on release: cut the throw montage short like the owner did.
		if (Character && !Character->IsLocallyControlled() && Character->StopGrenadeMontage())
		{
			ShowAttachedGernade(false);
			AttachActorToRightHand(EquippedWeapon);
		}
		if (bFireButtonPressed)
		{
			Fire();
		}
		break; 
	case ECombatState::ECS_Reloading:
		if (Character && !Character->IsLocallyControlled())
		{
			HandleReload();
		}
		break;
		case ECombatState::ECS_ThrowingGernade:
			if (Character && !Character->IsLocallyControlled())
			{
				Character->PlayGernadeMontage();
				AttachActorToLeftHand(EquippedWeapon);	
				ShowAttachedGernade(true);
			}
		break;
		case ECombatState::ECS_SwapingWeapons:
			if (Character && !Character->IsLocallyControlled())
			{
				Character->PlaySwapMontage();
			}
			break;
	default:
		break;
	}
}
void UCombatComponent::UpdateAmmoValues()
{
	if (Character == nullptr || EquippedWeapon == nullptr) return;
	int32 ReloadAmount = AmountToReload();
	if (CarriedAmmoMap.Contains(EquippedWeapon->GetWeaponType()))
	{
		CarriedAmmoMap[EquippedWeapon->GetWeaponType()] -= ReloadAmount;
		CarriedAmmo = CarriedAmmoMap[EquippedWeapon->GetWeaponType()];
	}
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudCarriedAmmo(CarriedAmmo);
	}
	EquippedWeapon->AddAmmo(ReloadAmount);
}
void UCombatComponent::UpdateShotgunAmmoValues()
{
	if (Character == nullptr || EquippedWeapon == nullptr) return;
	if (CarriedAmmoMap.Contains(EquippedWeapon->GetWeaponType()))
	{

		CarriedAmmoMap[EquippedWeapon->GetWeaponType()] -= 1;
		CarriedAmmo = CarriedAmmoMap[EquippedWeapon->GetWeaponType()];
	}
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudCarriedAmmo(CarriedAmmo);
	}

	EquippedWeapon->AddAmmo(1);
	bCanFire = true;
	if (EquippedWeapon->IsFull() || CarriedAmmo == 0)
	{
		JumpToShotgunEnd();
	}
}
void UCombatComponent::ShowAttachedGernade(bool bShowGerande)
{
	if (Character && Character->GetAttachedGernade())
	{
		Character->GetAttachedGernade()->SetVisibility(bShowGerande);
	}
}
bool UCombatComponent::PickUpGrenades(bool bSmoke, int32 Amount)
{
	int32& Count = bSmoke ? SmokeGerandes : Gerandes;
	const int32 Max = bSmoke ? MaxSmokeGerandes : MaxGerandes;
	if (Count >= Max || Amount <= 0) return false;
	Count = FMath::Min(Count + Amount, Max);
	if (bSmoke) UpdateHudSmokeGerandes(); else UpdateHudGerandes();
	return true;
}

void UCombatComponent::OnRep_Gernades()
{
	UpdateHudGerandes();
}

void UCombatComponent::OnRep_SmokeGernades()
{
	UpdateHudSmokeGerandes();
}

void UCombatComponent::FinishReloading()
{
	if (Character == nullptr) return;
	bLocallyReloading = false;
	if(Character->HasAuthority())
	{
		CombatState = ECombatState::ECS_Unoccupied;
		UpdateAmmoValues();
	}
	if(bFireButtonPressed)
	{
		Fire();
	}
}
void UCombatComponent::FinishSwap()
{
	if (Character && Character->HasAuthority())
	{
		// BUG-043: the server may never run the mid-montage FinishSwapWeapons notify; make sure the re-attach happened
		if (CombatState == ECombatState::ECS_SwapingWeapons && !bSwapAttachDone)
		{
			FinishSwapWeapons();
		}
		CombatState = ECombatState::ECS_Unoccupied;
	}
	ClearStaleLocalReloading();
	// For locally-controlled non-authority clients: reset the state we set locally
	// and tell the server to reset too (in case the server-side anim notify didn't fire).
	if (Character && !Character->HasAuthority() && Character->IsLocallyControlled())
	{
		CombatState = ECombatState::ECS_Unoccupied;
		ServerFinishSwap();
	}
	if (Character)
	{
		Character->bFinishedSwaping = true;
	}
	ReloadEmptyWeapon(); // swapped to an empty weapon: state is Unoccupied now, so Reload() can run
}
void UCombatComponent::ClearStaleLocalReloading()
{
	// A reload interrupted by another montage (swap/grenade) never reaches FinishReloading; unlock it
	// once the reload montage is no longer playing.
	if (!bLocallyReloading || Character == nullptr) return;
	UAnimInstance* AnimInstance = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	UAnimMontage* ReloadMontage = Character->GetReloadMontage();
	if (AnimInstance == nullptr || ReloadMontage == nullptr || !AnimInstance->Montage_IsPlaying(ReloadMontage))
	{
		bLocallyReloading = false;
	}
}
void UCombatComponent::FinishSwapWeapons()
{
	bSwapAttachDone = true;
	if (EquippedWeapon)
	{
		EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
		AttachActorToRightHand(EquippedWeapon);

		if (EquippedWeapon->GetWeaponMesh())
		{
			EquippedWeapon->GetWeaponMesh()->SetVisibility(true, true);
			EquippedWeapon->SetWeaponOwnerNoSee(false);
			EquippedWeapon->GetWeaponMesh()->MarkRenderStateDirty();
		}

		// Ensure pickup widget stays hidden
		EquippedWeapon->ShowPickUpWidget(false);

		EquippedWeapon->SetHudAmmo();
		UpdateCarriedAmmo();
		PlayEquipedWeaponSound(EquippedWeapon);
		if (Character && Character->IsLocallyControlled()) ReloadEmptyWeapon();
	}

	if (SecondaryWeapon)
	{
		SecondaryWeapon->SetWeaponState(EWeaponState::EWS_EquippedSecondary);
		AttachActorToBackPack(SecondaryWeapon);

		if (SecondaryWeapon->GetWeaponMesh())
		{
			SecondaryWeapon->GetWeaponMesh()->SetVisibility(true, true);
			SecondaryWeapon->GetWeaponMesh()->MarkRenderStateDirty();
		}

		// Ensure pickup widget stays hidden
		SecondaryWeapon->ShowPickUpWidget(false);
	}
}
void UCombatComponent::ThrowGernadeFinish()
{
	// Montage notify; also called directly by FinishGrenadeThrow. Ignore late calls (e.g. during blend-out)
	// so we never clobber a state the player has already moved on to.
	if (CombatState != ECombatState::ECS_ThrowingGernade) return;
	CombatState = ECombatState::ECS_Unoccupied;
	ClearStaleLocalReloading();
	AttachActorToRightHand(EquippedWeapon);
	bThrowingSmokeGernade = false;  // Reset flag
	ReloadEmptyWeapon(); // e.g. the throw interrupted a reload of an empty weapon
}
void UCombatComponent::LunchGernade()
{
	// Montage notify at the hand-release frame of the throw.
	if (bGrenadeHeld)
	{
		// Safety net (normally the hold timer froze the montage earlier): keep waiting for release.
		if (Character) Character->PauseGrenadeMontage();
		return;
	}
	if (bGrenadeLaunched) return;

	bIsAimingGrenade = false;
	bIsAimingSmokeGrenade = false;
	if (Character && Character->IsLocallyControlled())
	{
		LaunchGrenadeNow(); // button was released; the throw just reached the release frame
	}
	else
	{
		ShowAttachedGernade(false); // remote view: the grenade has left the hand
	}
}

void UCombatComponent::OnRep_HoldingTheFlag()
{
	if (bHoldingTheFlag && Character && Character->IsLocallyControlled())
	{
		Character->Crouch();
	}
}
bool UCombatComponent::ShouldSwapWeapons()
{
	return EquippedWeapon != nullptr && SecondaryWeapon != nullptr && !bLocallyReloading;
}

void UCombatComponent::ThrowSmokeGernade()
{
	if (SmokeGerandes == 0) return;
	if (CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr) return;
	if (bGrenadeHeld || bLocallyReloading || bHoldingTheFlag) return;
	if (Character && (Character->IsElimed() || Character->getDisabledGameplay())) return;

	bThrowingSmokeGernade = true;  // Set flag for smoke grenade
	bGrenadeHeld = true;
	bGrenadeLaunched = false;
	CombatState = ECombatState::ECS_ThrowingGernade;
	if (Character)
	{
		Character->PlayGernadeMontage();
		AttachActorToLeftHand(EquippedWeapon);
		ShowAttachedGernade(true);
	}
	StartGrenadeHoldTimer();
	if (Character && !Character->HasAuthority())
	{
		ServerThrowSmokeGernade();
	}
	if (Character && Character->HasAuthority())
	{
		SmokeGerandes = FMath::Clamp(SmokeGerandes - 1, 0, MaxSmokeGerandes);
		UpdateHudSmokeGerandes();
		Character->GetWorldTimerManager().SetTimer(GrenadeMaxHoldTimer, this, &UCombatComponent::GrenadeMaxHoldTimerFinished, FMath::Max(MaxGrenadeHoldTime, 0.5f), false);
	}
}

void UCombatComponent::ServerThrowSmokeGernade_Implementation()
{
	// NET-011: only a valid, idle, armed, living player may start a throw
	if (Character == nullptr || SmokeGerandes <= 0 || CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr ||
		bHoldingTheFlag || Character->IsElimed() || Character->getDisabledGameplay())
	{
		if (Character && !Character->IsLocallyControlled()) ClientCancelGrenade();
		return;
	}
	bThrowingSmokeGernade = true;  // Set flag for smoke grenade
	bGrenadeHeld = true;
	bGrenadeLaunched = false;
	CombatState = ECombatState::ECS_ThrowingGernade;
	Character->PlayGernadeMontage();
	AttachActorToLeftHand(EquippedWeapon);
	ShowAttachedGernade(true);
	SmokeGerandes = FMath::Clamp(SmokeGerandes - 1, 0, MaxSmokeGerandes);
	UpdateHudSmokeGerandes();
	Character->GetWorldTimerManager().SetTimer(GrenadeMaxHoldTimer, this, &UCombatComponent::GrenadeMaxHoldTimerFinished, FMath::Max(MaxGrenadeHoldTime, 0.5f), false);
}

bool UCombatComponent::CanFire()
{
	if (EquippedWeapon == nullptr) return false;
	// No shooting while sprinting (local check only: the server's sprint state lags the client's by a round trip)
	if (Character && Character->IsLocallyControlled() && Character->IsSprinting()) return false;
	if (!EquippedWeapon->IsEmpty() &&
		bCanFire &&
		CombatState == ECombatState::ECS_Reloading &&
		EquippedWeapon->GetWeaponType() == EWeaponType::EWT_ShotGun
		)
	{
		return true;
	}
	if (bLocallyReloading) return false;
	return !EquippedWeapon->IsEmpty() && bCanFire && CombatState == ECombatState::ECS_Unoccupied;
}
void UCombatComponent::OnRep_CarriedAmmo()
{
	if (Character == nullptr) return;
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller)
	{
		Controller->SetHudCarriedAmmo(CarriedAmmo);
	}
	bool bJumpToShotgunEnd =
		CombatState == ECombatState::ECS_Reloading &&
		EquippedWeapon != nullptr &&
		EquippedWeapon->GetWeaponType() == EWeaponType::EWT_ShotGun &&
		CarriedAmmo == 0;
	if (bJumpToShotgunEnd)
	{
		JumpToShotgunEnd();
	}
	else if (Character->IsLocallyControlled())
	{
		ReloadEmptyWeapon();
	}
}
void UCombatComponent::IntializeCarriedAmmo()
{
	CarriedAmmoMap.Emplace(EWeaponType::EWT_AssualtRifle, StartingAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_RocketLuncher, StartingRocketAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_Pistol, StartingPistolAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_SMG, StartingSMGAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_ShotGun, StartingShotGunAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_SniperRifle, StartingSniperRifleAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_GranadeLuncher, StartingGranadeLuncherAmmo);
}

// ==================== GRENADE TRAJECTORY SYSTEM ====================

void UCombatComponent::GrenadeButtonPressed()
{
	if (!Character || !Character->IsLocallyControlled()) return;
	if (Gerandes <= 0) return;
	if (CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr) return;
	if (bHoldingTheFlag || bLocallyReloading) return;
	if (Character->IsElimed() || Character->getDisabledGameplay()) return;

	bIsAimingGrenade = true;
	bIsAimingSmokeGrenade = false;
	ShowGrenadeTrajectory(true);
	// Start the throw animation immediately so windup plays while the player aims.
	// LunchGernade notify fires naturally during the animation.
	ThrowGernade();
}

void UCombatComponent::GrenadeButtonReleased()
{
	if (!bIsAimingGrenade) return;

	bIsAimingGrenade = false;
	ShowGrenadeTrajectory(false);
	ReleaseGrenade();
}

void UCombatComponent::SmokeGrenadeButtonPressed()
{
	if (!Character || !Character->IsLocallyControlled()) return;
	if (SmokeGerandes <= 0) return;
	if (CombatState != ECombatState::ECS_Unoccupied || EquippedWeapon == nullptr) return;
	if (bHoldingTheFlag || bLocallyReloading) return;
	if (Character->IsElimed() || Character->getDisabledGameplay()) return;

	bIsAimingSmokeGrenade = true;
	bIsAimingGrenade = false;
	ShowGrenadeTrajectory(true);
	// Start the throw animation immediately so windup plays while the player aims.
	ThrowSmokeGernade();
}

void UCombatComponent::SmokeGrenadeButtonReleased()
{
	if (!bIsAimingSmokeGrenade) return;

	bIsAimingSmokeGrenade = false;
	ShowGrenadeTrajectory(false);
	ReleaseGrenade();
}

void UCombatComponent::StartGrenadeHoldTimer()
{
	// Owner only: freeze the wind-up at GrenadeHoldPoseTime while the button is held.
	if (Character == nullptr || !Character->IsLocallyControlled()) return;
	Character->GetWorldTimerManager().SetTimer(GrenadeHoldTimer, this, &UCombatComponent::GrenadeHoldTimerFinished, FMath::Max(GrenadeHoldPoseTime, 0.01f), false);
}

void UCombatComponent::GrenadeHoldTimerFinished()
{
	if (bGrenadeHeld && Character)
	{
		Character->PauseGrenadeMontage();
	}
}

void UCombatComponent::ReleaseGrenade()
{
	// Owning client (or listen-server host): play the throw; the grenade launches at the LunchGernade notify.
	if (Character == nullptr || !bGrenadeHeld) return;
	bGrenadeHeld = false;
	Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);

	if (!Character->ResumeGrenadeMontage(GrenadeReleasePlayRate))
	{
		LaunchGrenadeNow(); // montage missing/ended: don't lose the throw
	}
}

void UCombatComponent::LaunchGrenadeNow()
{
	// Owner only. Spawns on the server and cuts the rest of the montage so the player can act right away.
	if (Character == nullptr || bGrenadeLaunched) return;
	bGrenadeLaunched = true;
	UpdateBotHitTarget();
	if (Character->HasAuthority())
	{
		SpawnGrenade(HitTarget, bThrowingSmokeGernade);
		FinishGrenadeThrow();
	}
	else
	{
		FinishGrenadeThrow(); // predict locally
		ServerReleaseGrenade(HitTarget);
	}
}

void UCombatComponent::ServerReleaseGrenade_Implementation(const FVector_NetQuantize& Target)
{
	if (bGrenadeLaunched || CombatState != ECombatState::ECS_ThrowingGernade) return;
	// Only death cancels a release. A release during cooldown (gameplay disabled) still throws, like the host's own
	// release and the max-hold auto-throw, so server and owner never disagree about the held grenade.
	if (Character == nullptr || Character->IsElimed()) return;
	bGrenadeHeld = false;
	bGrenadeLaunched = true;
	SpawnGrenade(Target, bThrowingSmokeGernade); // server's own flag decides the grenade type
	FinishGrenadeThrow();
}

void UCombatComponent::SpawnGrenade(const FVector_NetQuantize& Target, bool bSmoke)
{
	// Server only. The grenade was already consumed on press: spawn it, or refund if it can't be spawned.
	if (Character == nullptr || !Character->HasAuthority()) return;
	if (Character->IsElimed() || !SpawnGrenadeProjectile(Target, bSmoke))
	{
		RefundGrenade(bSmoke);
	}
}

bool UCombatComponent::SpawnGrenadeProjectile(const FVector_NetQuantize& Target, bool bSmoke)
{
	TSubclassOf<AProjectile> ProjectileClass = bSmoke ? SmokeGernadeClass : GernadeClass;
	UWorld* World = GetWorld();
	if (Character == nullptr || World == nullptr || ProjectileClass == nullptr || Character->GetAttachedGernade() == nullptr) return false;

	const FVector StartingLocation = Character->GetAttachedGernade()->GetComponentLocation();
	FVector ToTarget = Target - StartingLocation;
	FVector ThrowDirection = ToTarget.GetSafeNormal();

	// Spawn grenade with forward offset to clear character's body
	FVector SpawnLocation = StartingLocation + FVector(0.f, 0.f, 20.f) + (ThrowDirection * 50.f);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	return World->SpawnActor<AProjectile>(ProjectileClass, SpawnLocation, ToTarget.Rotation(), SpawnParams) != nullptr;
}

void UCombatComponent::RefundGrenade(bool bSmoke)
{
	if (Character == nullptr || !Character->HasAuthority()) return;
	if (bSmoke)
	{
		SmokeGerandes = FMath::Clamp(SmokeGerandes + 1, 0, MaxSmokeGerandes);
		UpdateHudSmokeGerandes();
	}
	else
	{
		Gerandes = FMath::Clamp(Gerandes + 1, 0, MaxGerandes);
		UpdateHudGerandes();
	}
}

void UCombatComponent::GrenadeMaxHoldTimerFinished()
{
	// Server only: the owner held the grenade too long (or never sent a release) - throw it so it is never lost.
	if (Character == nullptr || !Character->HasAuthority()) return;
	if (!bGrenadeHeld || bGrenadeLaunched || CombatState != ECombatState::ECS_ThrowingGernade) return;

	if (Character->IsLocallyControlled())
	{
		// Host: same path as releasing the button
		bIsAimingGrenade = false;
		bIsAimingSmokeGrenade = false;
		ShowGrenadeTrajectory(false);
		ReleaseGrenade();
		return;
	}

	// Remote owner: aim along the pawn's view rotation, since the owner's crosshair target is not known here
	const FVector Start = Character->GetAttachedGernade() ? Character->GetAttachedGernade()->GetComponentLocation() : Character->GetActorLocation();
	const FVector Target = Start + Character->GetBaseAimRotation().Vector() * 5000.f;
	bGrenadeHeld = false;
	bGrenadeLaunched = true;
	SpawnGrenade(Target, bThrowingSmokeGernade);
	FinishGrenadeThrow();
	ClientCancelGrenade();
}

void UCombatComponent::ClientCancelGrenade_Implementation()
{
	// Owning client: the server rejected or already finished our throw; drop the local hold state
	if (!bGrenadeHeld && CombatState != ECombatState::ECS_ThrowingGernade) return;
	bIsAimingGrenade = false;
	bIsAimingSmokeGrenade = false;
	bGrenadeHeld = false;
	bGrenadeLaunched = false;
	bThrowingSmokeGernade = false;
	if (Character)
	{
		Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
		Character->StopGrenadeMontage();
	}
	ShowAttachedGernade(false);
	AttachActorToRightHand(EquippedWeapon);
	if (CombatState == ECombatState::ECS_ThrowingGernade)
	{
		CombatState = ECombatState::ECS_Unoccupied;
	}
}

void UCombatComponent::CancelGrenade()
{
	// Elimination: forget any held grenade on every machine. The server also returns the unthrown grenade.
	if (Character == nullptr) return;
	const bool bWasHolding = (bGrenadeHeld || CombatState == ECombatState::ECS_ThrowingGernade) && !bGrenadeLaunched;
	Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
	Character->GetWorldTimerManager().ClearTimer(GrenadeMaxHoldTimer);
	bIsAimingGrenade = false;
	bIsAimingSmokeGrenade = false;
	ShowGrenadeTrajectory(false);
	if (bWasHolding)
	{
		Character->StopGrenadeMontage();
		ShowAttachedGernade(false);
		if (Character->HasAuthority())
		{
			RefundGrenade(bThrowingSmokeGernade);
			if (CombatState == ECombatState::ECS_ThrowingGernade)
			{
				CombatState = ECombatState::ECS_Unoccupied;
			}
		}
	}
	bGrenadeHeld = false;
	bGrenadeLaunched = false;
	bThrowingSmokeGernade = false;
}

void UCombatComponent::FinishGrenadeThrow()
{
	if (Character)
	{
		Character->GetWorldTimerManager().ClearTimer(GrenadeMaxHoldTimer);
	}
	ShowAttachedGernade(false);
	if (Character)
	{
		Character->StopGrenadeMontage();
	}
	ThrowGernadeFinish(); // back to Unoccupied, weapon to right hand
}

void UCombatComponent::ShowGrenadeTrajectory(bool bShow)
{
	// Lines are drawn with LifeTime=0 (single frame) in UpdateGrenadeTrajectory,
	// so they self-clear when we stop calling it. Nothing to flush.
}

void UCombatComponent::UpdateGrenadeTrajectory()
{
	if (!bIsAimingGrenade && !bIsAimingSmokeGrenade) return;
	if (!Character) return;

	// Get starting position (from hand socket, offset up a bit)
	FVector StartLocation;
	if (Character->GetAttachedGernade())
	{
		StartLocation = Character->GetAttachedGernade()->GetComponentLocation() + FVector(0.f, 0.f, 20.f);
	}
	else
	{
		StartLocation = Character->GetActorLocation() + FVector(0, 0, 70);
	}

	// Calculate throw direction - same as actual grenade launch
	FVector ToTarget = HitTarget - StartLocation;
	FVector LaunchDirection = ToTarget.GetSafeNormal();

	// Use the correct speed and gravity based on grenade type
	float ThrowSpeed = bIsAimingSmokeGrenade ? SmokeGrenadeThrowSpeed : GrenadeThrowSpeed;
	float GravityScale = bIsAimingSmokeGrenade ? SmokeGrenadeGravityScale : GrenadeGravityScale;
	FVector LaunchVelocity = LaunchDirection * ThrowSpeed;

	// Predict projectile path
	FPredictProjectilePathParams PredictParams;
	PredictParams.StartLocation = StartLocation;
	PredictParams.LaunchVelocity = LaunchVelocity;
	PredictParams.bTraceWithCollision = true;
	PredictParams.ProjectileRadius = 10.f;
	PredictParams.MaxSimTime = 4.f;
	PredictParams.bTraceWithChannel = true;
	PredictParams.TraceChannel = ECollisionChannel::ECC_Visibility;
	PredictParams.ActorsToIgnore.Add(Character);
	PredictParams.SimFrequency = 30.f;
	PredictParams.DrawDebugType = EDrawDebugTrace::None;

	// Apply custom gravity scale
	PredictParams.OverrideGravityZ = GetWorld()->GetGravityZ() * GravityScale;

	FPredictProjectilePathResult PredictResult;
	bool bHit = UGameplayStatics::PredictProjectilePath(this, PredictParams, PredictResult);

	// Arc in the UI's colours: amber for frag, cool white for smoke. Even dashes that march toward the target and grow
	// brighter / thicker with distance, plus a landing marker lying on the hit surface that shows the blast radius.
	// Uses the world line batcher because DrawDebug* is stripped from Shipping builds (ENABLE_DRAW_DEBUG=0).
	const TArray<FPredictProjectilePathPointData>& PathPoints = PredictResult.PathData;
	UWorld* World = GetWorld();
	ULineBatchComponent* LineBatcher = World ? World->GetLineBatcher(UWorld::ELineBatcherType::World) : nullptr;
	const int32 NumPoints = PathPoints.Num();
	if (!LineBatcher || NumPoints < 2) return;

	const bool bSmoke = bIsAimingSmokeGrenade;
	const FLinearColor Bright = bSmoke ? FLinearColor(0.70f, 0.88f, 1.f, 1.f) : FLinearColor(1.f, 0.55f, 0.05f, 1.f);
	const FLinearColor Dim(Bright.R * 0.3f, Bright.G * 0.3f, Bright.B * 0.3f, 1.f);
	const FLinearColor Hot = bSmoke ? FLinearColor(1.f, 1.f, 1.f, 1.f) : FLinearColor(1.f, 0.85f, 0.45f, 1.f);
	const float Now = World->GetTimeSeconds();

	// Distance along the path for every point
	TArray<float> Along;
	Along.SetNumUninitialized(NumPoints);
	Along[0] = 0.f;
	for (int32 i = 1; i < NumPoints; ++i)
	{
		Along[i] = Along[i - 1] + FVector::Dist(PathPoints[i - 1].Location, PathPoints[i].Location);
	}
	const float Total = Along.Last();
	if (Total < 1.f) return;

	auto PointAt = [&](float D) -> FVector
	{
		D = FMath::Clamp(D, 0.f, Total);
		int32 i = 1;
		while (i < NumPoints - 1 && Along[i] < D) ++i;
		const float SegLen = FMath::Max(Along[i] - Along[i - 1], KINDA_SMALL_NUMBER);
		return FMath::Lerp(PathPoints[i - 1].Location, PathPoints[i].Location, (D - Along[i - 1]) / SegLen);
	};

	// Marching dashes
	const float DashLen = 26.f;
	const float GapLen = 18.f;
	const float Period = DashLen + GapLen;
	const float StartClear = 45.f;                                    // keep the hand / grenade clear
	const float Scroll = FMath::Fmod(Now * 140.f, Period);
	for (float S = StartClear - Period + Scroll; S < Total; S += Period)
	{
		const float D0 = FMath::Max(S, StartClear);
		const float D1 = FMath::Min(S + DashLen, Total);
		if (D1 <= D0) continue;
		const float T = FMath::Clamp(D0 / Total, 0.f, 1.f);
		const FLinearColor Color = FLinearColor::LerpUsingHSV(Dim, Bright, FMath::Clamp(T * 1.6f, 0.f, 1.f));
		LineBatcher->DrawLine(PointAt(D0), PointAt(D1), Color, SDPG_World, FMath::Lerp(1.2f, 3.2f, T), 0.f);
	}

	if (!bHit) return;

	// Landing marker, flat on the surface it hits
	const FVector Normal = PredictResult.HitResult.ImpactNormal.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::UpVector);
	const FVector Center = PredictResult.HitResult.ImpactPoint + Normal * 3.f;
	FVector AxisX, AxisY;
	Normal.FindBestAxisVectors(AxisX, AxisY);

	TSubclassOf<AProjectile> ThrownClass = bSmoke ? SmokeGernadeClass : GernadeClass;
	const AProjectile* ThrownCDO = ThrownClass ? ThrownClass->GetDefaultObject<AProjectile>() : nullptr;
	const float BlastRadius = (ThrownCDO && ThrownCDO->GetDamageOuterRadius() > 0.f) ? ThrownCDO->GetDamageOuterRadius() : (bSmoke ? 350.f : 500.f);

	// One thin circle for the blast and a dot where it lands
	constexpr int32 Sides = 64;
	FVector Last = Center + AxisX * BlastRadius;
	for (int32 k = 1; k <= Sides; ++k)
	{
		const float Angle = k * UE_TWO_PI / Sides;
		const FVector Next = Center + (AxisX * FMath::Cos(Angle) + AxisY * FMath::Sin(Angle)) * BlastRadius;
		LineBatcher->DrawLine(Last, Next, Bright, SDPG_World, 1.5f, 0.f);
		Last = Next;
	}
	LineBatcher->DrawPoint(Center, Hot, 8.f, SDPG_World, 0.f);
}

float UCombatComponent::GetCurrentSpreadDeg() const
{
	if (EquippedWeapon == nullptr || Character == nullptr) return 0.f;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	float Penalty = EquippedWeapon->GetBloomDeg(Now);
	if (const UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		const float RefSpeed = FMath::Max(Character->GetGroundMoveSpeed(false, false), 1.f);   // walk speed
		const float MoveAlpha = FMath::Clamp(Character->GetVelocity().Size2D() / RefSpeed, 0.f, 1.f);
		Penalty += EquippedWeapon->MoveSpreadDeg * MoveAlpha;
		if (Move->IsFalling()) Penalty += EquippedWeapon->AirSpreadDeg;
	}
	if (bAiming) Penalty *= EquippedWeapon->AimedPenaltyScale;
	float Spread = EquippedWeapon->GetBaseSpreadDeg(bAiming) + Penalty;
	if (bAiming && !IsHumanControlled()) Spread += EquippedWeapon->BotAimedSpreadDeg;
	const UCharacterMovementComponent* CrouchMove = Character->GetCharacterMovement();
	if (Character->bIsCrouched && CrouchMove && CrouchMove->IsMovingOnGround() && !Character->IsSliding())
	{
		Spread *= CrouchSpreadScale;
	}
	return Spread;
}
