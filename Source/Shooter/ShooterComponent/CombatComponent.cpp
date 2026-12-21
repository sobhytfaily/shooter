// Fill out your copyright notice in the Description page of Project Settings.


#include "CombatComponent.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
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
#include "AnimationRuntime.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Shooter/ShooterAnimInstance.h"
#include "Sound/SoundCue.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/Input/ShooterBindings.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/Weapon/Shotgun.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "Shooter/Interfaces/BotAimInterface.h"
#include "Components/SplineComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Shooter/Weapon/ProjectileGranade.h"
#include "Components/DecalComponent.h"
#include "Kismet/GameplayStaticsTypes.h"
#include "Shooter/Weapon/SmokeCloud.h"



UCombatComponent::UCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// PERF-011: only the locally controlled pawn needs the tick; enabled on possession changes
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
	static ConstructorHelpers::FClassFinder<AProjectile> Flash(TEXT("/Game/BluePrints/Weapon/Projectile/BP_FlashGrenade"));
	if (Flash.Succeeded()) FlashClass = Flash.Class;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Case(TEXT("/Game/MilitaryPolygon/Models/SM_Chr_Attach_Holster_01_SM_Chr_Attach_Holster_01"));
	HolsterMesh = Case.Object;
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
	DOREPLIFETIME(UCombatComponent, bFlash);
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

void UCombatComponent::RefreshLocalControl()
{
	const bool bWanted = IsHumanControlled();
	if (IsComponentTickEnabled() != bWanted) SetComponentTickEnabled(bWanted);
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

		if (!bFlashKnown && Character->IsPlayerControlled())
		{
			bFlashKnown = true;
			if (ShooterBindings::GetFlag(TEXT("UseFlash")) != bFlash) SetFlash(!bFlash);
		}
		// Update grenade trajectory while aiming
		UpdateGrenadeTrajectory();

		// The fuse can be heard: once a second, then faster when it is time to let go
		float Left = 0.f, Fuse = 0.f;
		const bool bCooking = GetCooking(Left, Fuse);
		const int32 Beat = !bCooking ? -1 : Left > 1.2f ? FMath::FloorToInt(Fuse - Left) : 100 + FMath::FloorToInt((1.2f - Left) / 0.2f);
		if (Beat > LastCookBeat && Beat > 0)
		{
			if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"), Beat >= 100 ? 0.8f : 0.6f, Beat >= 100 ? 1.25f : 1.f);
		}
		LastCookBeat = Beat;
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
			HUDPackage.bShowCrosshair = EquippedWeapon && !Character->IsSprinting() && !Character->IsElimed() && !Character->IsUsingBomb() && !Character->IsClimbing() && !bOwnSights;
			HUDPackage.bDotOnly = bAiming;
			HUDPackage.OpticAlpha = EquippedWeapon && EquippedWeapon->bOpticReticle && Character->FirstPersonRig ? Character->FirstPersonRig->GetSightAlpha() : 0.f;
			HUDPackage.OpticLabel = EquippedWeapon ? EquippedWeapon->OpticLabel : FString();
			const bool bHasScope = Character->FirstPersonRig && EquippedWeapon && EquippedWeapon->bThroughScope;
			HUDPackage.ScopeAlpha = bHasScope && Character->IsScoped() ? Character->FirstPersonRig->GetSightAlpha() : 0.f;
			HUDPackage.ScopeKick = bHasScope ? Character->FirstPersonRig->GetKick() : 0.f;
			HUDPackage.ScopeRadius = bHasScope ? Character->FirstPersonRig->ScopeSize : 0.f;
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
void UCombatComponent::StepScope(int32 Way)
{
	const int32 Last = UE_ARRAY_COUNT(ScopeFovs) - 1;
	const int32 Next = Way == 0 ? (ScopeStep + 1) % (Last + 1) : FMath::Clamp(ScopeStep + Way, 0, Last);
	ScopeSteppedAt = FPlatformTime::Seconds();
	bKnowsScopeZoom = bKnowsScopeZoom || Next != ScopeStep;
	ScopeStep = Next;
}
void UCombatComponent::InterpFov(float DeltaTime)
{
	if (EquippedWeapon == nullptr || Character == nullptr) return;
	if (bAiming)
	{
		const bool bShoulder = EquippedWeapon->ShoulderZoomFov > 0.f && !Character->IsInFirstPersonView();   // no scope at the eye, no scope zoom
		// Never wider than the player's own field of view
		CurrentFov = FMath::FInterpTo(CurrentFov, FMath::Min(Character->IsScoped() && EquippedWeapon->bThroughScope ? ScopeFovs[ScopeStep] : bShoulder ? EquippedWeapon->ShoulderZoomFov : EquippedWeapon->GetZoomedFov(), DefualtFov), DeltaTime, bShoulder ? ZoomInterpSpeed : EquippedWeapon->GetZoomInterpSpeed());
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

	// The trigger still held as the magazine runs dry: a click where the next shot would have been, although the reload has begun
	if (bFireButtonPressed && EquippedWeapon->bAutomatic && EquippedWeapon->IsEmpty() && IsHumanControlled()) EquippedWeapon->PlayDryClick();

	if (BurstLeft > 0)
	{
		// The burst goes on by itself, whether or not the trigger is still held
		const int32 Before = BurstLeft;
		if (BurstGun.Get() == EquippedWeapon && !EquippedWeapon->IsEmpty()) Fire();
		if (BurstLeft == Before) BurstLeft = 0;   // sprinting, swapping or out of rounds: over
	}
	else if (bFireButtonPressed && EquippedWeapon->bAutomatic && GetFireMode() == EFireMode::Auto)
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
		// A breath after each burst
		EquippedWeapon->FireDelay + (GetFireMode() == EFireMode::Burst && BurstLeft == 0 ? 0.14f : 0.f)
	);
}
EFireMode UCombatComponent::GetFireMode() const
{
	// Bots hold the trigger as long as they like
	return EquippedWeapon && EquippedWeapon->HasFireModes() && IsHumanControlled() ? EquippedWeapon->FireMode : EFireMode::Auto;
}
void UCombatComponent::NextFireMode()
{
	if (EquippedWeapon == nullptr || !EquippedWeapon->HasFireModes() || bHoldingTheFlag) return;
	BurstLeft = 0;
	EquippedWeapon->FireMode = EquippedWeapon->FireMode == EFireMode::Auto ? EFireMode::Burst : EquippedWeapon->FireMode == EFireMode::Burst ? EFireMode::Single : EFireMode::Auto;
	EquippedWeapon->FireModeChanged = FPlatformTime::Seconds();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"));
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
		// Heard on every pull, but not from the hands that are already loading, swapping or throwing
		if (IsHumanControlled() && bCanFire && !bLocallyReloading && CombatState == ECombatState::ECS_Unoccupied && !Character->IsUsingBomb()) EquippedWeapon->PlayDryClick();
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
		if (GetFireMode() != EFireMode::Burst) BurstLeft = 0;
		else if (BurstLeft > 0) --BurstLeft;
		else { BurstLeft = 2; BurstGun = EquippedWeapon; }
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
void UCombatComponent::LoopShellReload()
{
	// The clip puts in four shells; a bigger magazine goes round again from the first one
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = Character ? Character->GetReloadMontage() : nullptr;
	if (Anim == nullptr || Montage == nullptr || EquippedWeapon == nullptr || !Anim->Montage_IsPlaying(Montage)) return;
	if (EquippedWeapon->GetAmmo() + 1 >= EquippedWeapon->GetMagCapacity() || CarriedAmmo <= 1) return;
	float First = TNumericLimits<float>::Max(), Last = 0.f;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (!Event.NotifyName.ToString().Contains(TEXT("Shell"))) continue;
		First = FMath::Min(First, Event.GetTriggerTime());
		Last = FMath::Max(Last, Event.GetTriggerTime());
	}
	if (Last > First && Anim->Montage_GetPosition(Montage) > Last - 0.1f) Anim->Montage_SetPosition(Montage, First + 0.03f);
}

void UCombatComponent::ShotgunShellReload()
{
	LoopShellReload();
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
	// Rifle rounds fit the belt: whoever carries the machine gun and no rifle gets them for it
	auto Has = [this](EWeaponType Type) { return (EquippedWeapon && EquippedWeapon->GetWeaponType() == Type) || (SecondaryWeapon && SecondaryWeapon->GetWeaponType() == Type); };
	if (weaponType == EWeaponType::EWT_AssualtRifle && Has(EWeaponType::EWT_LMG) && !Has(EWeaponType::EWT_AssualtRifle)) weaponType = EWeaponType::EWT_LMG;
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

	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotBlocked), true, Character);
	Params.AddIgnoredActor(EquippedWeapon);
	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, FVector(HitTarget), ECC_Visibility, Params)
		&& Hit.Distance <= ShotBlockedMaxRange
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
		FCollisionQueryParams Params(SCENE_QUERY_STAT(CrosshairTrace), true, Character);
		if (EquippedWeapon) Params.AddIgnoredActor(EquippedWeapon);

		FVector End = Start + CrosshairWorldDirection * TRACE_LENGHT;

		GetWorld()->LineTraceSingleByChannel(
			TraceHitResult,
			Start,
			End,
			ECollisionChannel::ECC_Visibility,
			Params
		);
		if (TraceHitResult.GetActor() && TraceHitResult.GetActor()->Implements<UInteractWithCrosshairInterface>() && !ASmokeCloud::Hides(GetWorld(), Start, TraceHitResult.ImpactPoint))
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
		Character->LastShotTime = GetWorld()->GetTimeSeconds();
		EquippedWeapon->Fire(TraceHitTarget);
		CheckNearMiss(TraceHitTarget);
	}
}

void UCombatComponent::LocalShotgunFire(const TArray<FVector_NetQuantize>& TraceHitTargets)
{
	Ashotgun* Shotgun = Cast<Ashotgun>(EquippedWeapon);
	if (Shotgun == nullptr || Character == nullptr) return;
	Character->LastShotTime = GetWorld()->GetTimeSeconds();
	if (CombatState == ECombatState::ECS_Reloading || CombatState == ECombatState::ECS_Unoccupied || Character->GetLocalRole() == ROLE_SimulatedProxy)
	{
		bLocallyReloading = false;
		Character->PlayFireMontage(bAiming);
		Shotgun->FireShotgun(TraceHitTargets);
		for (const FVector_NetQuantize& Pellet : TraceHitTargets) CheckNearMiss(Pellet);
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
	const bool bWasAiming = bAiming;
	bAiming = bisAiming;
	SeverSetAiming(bisAiming);
	if (Character->IsLocallyControlled())
	{
		Character->SetAimMoveFlag(bisAiming); // predicted by the CMC (NET-012)
	}
	if (IsHumanControlled() && bWasAiming != bisAiming && EquippedWeapon)
	{
		// The scope itself is drawn by the first-person rig
		UGameplayStatics::PlaySound2D(this, bisAiming ? EquippedWeapon->ScopeInSound : EquippedWeapon->ScopeOutSound);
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
void UCombatComponent::TakeStartRifle(AWeapon* Rifle)
{
	if (Character == nullptr || Rifle == nullptr || SecondaryWeapon) return;
	Rifle->bRespawnAfterPickup = false;
	AWeapon* Pistol = EquippedWeapon;
	EquippedWeapon = nullptr;
	EquipPrimaryWeapon(Rifle);
	if (Pistol) EquipSecondayWeapon(Pistol);
	PickUpAmmo(Rifle->GetWeaponType(), Rifle->GetMagCapacity() * 2);
	UpdateCarriedAmmo();
	UpdateAmmoValues();
	Character->GetCharacterMovement()->bOrientRotationToMovement = false;
	Character->bUseControllerRotationYaw = true;
}

void UCombatComponent::CheckNearMiss(const FVector& Target) const
{
	const UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (Me == nullptr || Me == Character || Character == nullptr || EquippedWeapon == nullptr || !Me->IsLocallyControlled() || Me->IsElimed() || PC->PlayerCameraManager == nullptr) return;
	// Teammates' fire is no threat (no teams: everyone is)
	const ETeam Mine = Me->GetTeam(), Theirs = Character->GetTeam();
	if (Mine != ETeam::ET_NoTeam && Mine == Theirs) return;
	const FVector From = EquippedWeapon->GetMuzzleLocation();
	const FVector Head = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Body = Me->GetActorLocation();
	// It hit this player: the blood says so
	if (FVector::DistSquared2D(Target, Body) < FMath::Square(55.f) && FMath::Abs(Target.Z - Body.Z) < 110.f) return;
	const FVector Way = Target - From;
	const float Long = Way.Size();
	if (Long < 100.f) return;
	const float Along = FVector::DotProduct(Head - From, Way / Long);
	if (Along < 100.f || Along > Long + 60.f) return;   // stopped short of the player, or fired from right beside them
	const FVector Passed = From + Way / Long * FMath::Min(Along, Long);
	const float Close = FVector::Dist(Passed, Head);
	constexpr float Near = 25.f, Far = 160.f;
	if (Close > Far) return;
	Me->NoteNearMiss(1.f - FMath::SmoothStep(Near, Far, Close), Passed);
}

void UCombatComponent::CancelReload()
{
	bLocallyReloading = false;
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (UAnimMontage* Montage = Character ? Character->GetReloadMontage() : nullptr; Anim && Montage && Anim->Montage_IsPlaying(Montage)) Anim->Montage_Stop(0.15f, Montage);
	if (Character && Character->HasAuthority() && CombatState == ECombatState::ECS_Reloading) CombatState = ECombatState::ECS_Unoccupied;
}

void UCombatComponent::SwapWeapon()
{
	if (CombatState == ECombatState::ECS_Reloading && EquippedWeapon && SecondaryWeapon) CancelReload();
	if (CombatState != ECombatState::ECS_Unoccupied || Character == nullptr || EquippedWeapon == nullptr || SecondaryWeapon == nullptr) return;

	Character->PlaySwapMontage();
	Character->bFinishedSwaping = false;
	bSwapAttachDone = false;
	CombatState = ECombatState::ECS_SwapingWeapons;

	AWeapon* TempWeapon = EquippedWeapon;
	EquippedWeapon = SecondaryWeapon;
	SecondaryWeapon = TempWeapon;
	if (Character->HasAuthority()) UpdateCarriedAmmo();   // or the display counts the old gun's magazines until the new one is up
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
	const AWeapon* Gun = Cast<AWeapon>(ActorToAttach);
	if (GoesOnThigh(Gun))
	{
		const FVector Place = Gun->GetWeaponType() == EWeaponType::EWT_SMG ? HolsterSmg : HolsterPistol;
		// Guns point along +Y with their top at +Z: muzzle down, top to the front
		FTransform OnBone;
		if (OnThigh(FRotationMatrix::MakeFromYZ(-FVector::UpVector, FVector::YAxisVector).ToQuat(), Place, OnBone))
		{
			ActorToAttach->AttachToComponent(Character->GetMesh(), FAttachmentTransformRules(EAttachmentRule::KeepRelative, EAttachmentRule::KeepRelative, EAttachmentRule::KeepWorld, true), TEXT("thigh_r"));
			ActorToAttach->SetActorRelativeLocation(OnBone.GetLocation());
			ActorToAttach->SetActorRelativeRotation(OnBone.GetRotation());
			return;
		}
	}
	const USkeletalMeshSocket* BackPackSocket = Character->GetMesh()->GetSocketByName(FName("BackSocket"));
	if (BackPackSocket)
	{
		BackPackSocket->AttachActor(ActorToAttach, Character->GetMesh());
	}

}
bool UCombatComponent::OnThigh(const FQuat& Turn, const FVector& Place, FTransform& Out) const
{
	const USkeletalMesh* Body = Character && Character->GetMesh() ? Character->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	const int32 Bone = Body ? Body->GetRefSkeleton().FindBoneIndex(TEXT("thigh_r")) : INDEX_NONE;
	if (Bone == INDEX_NONE) return false;
	// Placed on the standing figure (it faces +Y, its right is -X); from there it moves with the leg
	const FTransform Leg = FAnimationRuntime::GetComponentSpaceTransformRefPose(Body->GetRefSkeleton(), Bone);
	const FQuat Tilt = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(HolsterTilt.Y)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-HolsterTilt.X));
	Out = FTransform(Tilt * Turn, Leg.GetLocation() + FVector(-Place.X, Place.Y, Place.Z)).GetRelativeTransform(Leg);
	return true;
}

void UCombatComponent::UpdateHolster()
{
	USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	if (Body == nullptr || HolsterMesh == nullptr || GetNetMode() == NM_DedicatedServer) return;
	if (Holster == nullptr)
	{
		FTransform At;
		// The case is made with its front at +X and its outside at +Y
		if (!OnThigh(FQuat(FVector::UpVector, UE_HALF_PI), HolsterCase, At)) return;
		Holster = NewObject<UStaticMeshComponent>(Character, NAME_None, RF_Transient);
		Holster->SetMobility(EComponentMobility::Movable);
		Holster->SetStaticMesh(HolsterMesh);
		Holster->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Holster->SetCanEverAffectNavigation(false);
		Holster->SetupAttachment(Body, TEXT("thigh_r"));
		Holster->SetRelativeTransform(At);
		Holster->RegisterComponent();
	}
	// Painted like the soldier; an SMG hangs there without it
	if (Holster->GetMaterial(0) != Body->GetMaterial(0)) Holster->SetMaterial(0, Body->GetMaterial(0));
	const AWeapon* Big = SecondaryWeapon && SecondaryWeapon->GetWeaponType() == EWeaponType::EWT_SMG ? SecondaryWeapon : (Character->IsClimbing() || Character->IsUsingBomb()) && EquippedWeapon && EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SMG ? EquippedWeapon : nullptr;
	const bool bSeen = Body->IsVisible() && !Big;
	if (Holster->IsVisible() != bSeen) Holster->SetVisibility(bSeen);
	if (Holster->bOwnerNoSee != Body->bOwnerNoSee) Holster->SetOwnerNoSee(Body->bOwnerNoSee);
}

bool UCombatComponent::GoesOnThigh(const AWeapon* Weapon)
{
	return Weapon && (Weapon->GetWeaponType() == EWeaponType::EWT_Pistol || Weapon->GetWeaponType() == EWeaponType::EWT_SMG);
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
	FragPulledAt = GetWorld()->GetTimeSeconds();
	StartGrenadeHoldTimer();
	if (Character && !Character->HasAuthority())
	{
		ServerThrowGernade();
	}
	if (Character && Character->HasAuthority())
	{
		Gerandes = FMath::Clamp(Gerandes - 1, 0, MaxGerandes);
		UpdateHudGerandes();
		StartMaxHoldTimer(false);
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
	FragPulledAt = GetWorld()->GetTimeSeconds();
	StartGrenadeHoldTimer();
	StartMaxHoldTimer(false);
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
		if (Character && !Character->IsLocallyControlled() && bGrenadeHeld)
		{
			bGrenadeHeld = false;
			Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
			Character->StopGrenadeMontage();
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
				// Others hold the wind-up too, or the throw plays to its end and the gun hangs in the wrong hand
				bGrenadeHeld = true;
				Character->PlayGernadeMontage();
				AttachActorToLeftHand(EquippedWeapon);	
				ShowAttachedGernade(true);
				StartGrenadeHoldTimer();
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
		// The one in the hand is the one that flies
		const AProjectile* Thrown = bShowGerande && GetSlotClass(bThrowingSmokeGernade) ? GetSlotClass(bThrowingSmokeGernade)->GetDefaultObject<AProjectile>() : nullptr;
		if (Thrown && Thrown->GetMesh() && Thrown->GetMesh()->GetStaticMesh()) 
		{
			Character->GetAttachedGernade()->SetStaticMesh(Thrown->GetMesh()->GetStaticMesh());
			Character->GetAttachedGernade()->SetMaterial(0, Thrown->GetMesh()->GetMaterial(0));
			// As big too, and held by its lower part, so the top looks out of the fist
			const FVector Size = Thrown->GetMesh()->GetRelativeScale3D();
			const FBox Box = Thrown->GetMesh()->GetStaticMesh()->GetBoundingBox();
			constexpr float BelowPalm = 3.5f;
			Character->GetAttachedGernade()->SetRelativeScale3D(Size);
			Character->GetAttachedGernade()->SetRelativeLocation(FVector(-Box.GetCenter().X * Size.X, -Box.GetCenter().Y * Size.Y, -BelowPalm - Box.Min.Z * Size.Z));
		}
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

TSubclassOf<AProjectile> UCombatComponent::GetSlotClass(bool bSlot) const
{
	return !bSlot ? GernadeClass : bFlash && FlashClass ? FlashClass : SmokeGernadeClass;
}

void UCombatComponent::SetFlash(bool bNew)
{
	if (bFlash == bNew || CombatState == ECombatState::ECS_ThrowingGernade || bGrenadeHeld) return;
	bFlash = bNew;
	if (Character && !Character->HasAuthority()) ServerSetFlash(bNew);
}

void UCombatComponent::ServerSetFlash_Implementation(bool bNew)
{
	if (CombatState != ECombatState::ECS_ThrowingGernade) bFlash = bNew;
}

void UCombatComponent::SwitchTactical()
{
	const bool bWas = bFlash;
	SetFlash(!bFlash);
	if (bWas == bFlash) return;
	TacticalChanged = FPlatformTime::Seconds();
	ShooterBindings::SetFlag(TEXT("UseFlash"), bFlash);
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"));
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
	return EquippedWeapon != nullptr && SecondaryWeapon != nullptr;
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
		StartMaxHoldTimer(true);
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
	StartGrenadeHoldTimer();
	StartMaxHoldTimer(true);
}

bool UCombatComponent::CanFire()
{
	if (EquippedWeapon == nullptr) return false;
	// No shooting while sprinting (local check only: the server's sprint state lags the client's by a round trip)
	if (Character && Character->IsLocallyControlled() && Character->IsSprinting()) return false;
	if (Character && Character->IsUsingBomb()) return false;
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
	CarriedAmmoMap.Emplace(EWeaponType::EWT_LMG, StartingLMGAmmo);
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
	// On every machine: freeze the wind-up at GrenadeHoldPoseTime while the button is held. Left running, the clip starts its
	// blend-out before the release frame, can no longer be paused, and its last notify ends the throw: the server then refused the release.
	if (Character == nullptr) return;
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
		return;
	}
	// The notify launches it at the right frame; if that frame never comes (another clip took over), the grenade still leaves
	Character->GetWorldTimerManager().SetTimer(GrenadeLaunchTimer, this, &UCombatComponent::LaunchGrenadeNow, 0.75f, false);
}

void UCombatComponent::LaunchGrenadeNow()
{
	// Owner only. Spawns on the server and cuts the rest of the montage so the player can act right away.
	if (Character == nullptr) return;
	Character->GetWorldTimerManager().ClearTimer(GrenadeLaunchTimer);
	if (bGrenadeLaunched || CombatState != ECombatState::ECS_ThrowingGernade) return;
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

void UCombatComponent::GetThrowStart(const FVector& Target, FVector& OutStart, FVector& OutDirection) const
{
	// Beside the eyes, where the hand lets go. Not the hand itself: it is still held low while the line is drawn, so the line was never quite true
	const FVector Eye = Character->GetPawnViewLocation();
	const FRotator Aim = Character->GetBaseAimRotation();
	const FVector Shoulder = Eye + FRotator(0.f, Aim.Yaw, 0.f).RotateVector(FVector(0.f, 20.f, 0.f));
	OutDirection = FVector::DistSquared(Target, Shoulder) < FMath::Square(80.f) ? Aim.Vector() : (Target - Shoulder).GetSafeNormal();
	OutStart = Shoulder + OutDirection * 35.f;
	// Standing against a wall: not on its far side
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GrenadeStart), true, Character);
	Params.AddIgnoredActor(EquippedWeapon);
	FHitResult Wall;
	if (GetWorld()->LineTraceSingleByChannel(Wall, Eye, OutStart, ECC_Visibility, Params)) OutStart = Wall.Location + (Eye - Wall.Location).GetSafeNormal() * 15.f;
}

bool UCombatComponent::SpawnGrenadeProjectile(const FVector_NetQuantize& Target, bool bSmoke)
{
	TSubclassOf<AProjectile> ProjectileClass = GetSlotClass(bSmoke);
	UWorld* World = GetWorld();
	if (Character == nullptr || World == nullptr || ProjectileClass == nullptr || Character->GetAttachedGernade() == nullptr) return false;

	FVector SpawnLocation, ThrowDirection;
	GetThrowStart(Target, SpawnLocation, ThrowDirection);
	const FTransform At(ThrowDirection.Rotation(), SpawnLocation);
	AProjectile* Grenade = World->SpawnActorDeferred<AProjectile>(ProjectileClass, At, Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Grenade == nullptr) return false;
	const float FuseLeft = bSmoke ? 0.f : GetFragFuseLeft();
	if (!bSmoke) Grenade->SetFuse(FMath::Max(FuseLeft, 0.05f));
	Grenade->FinishSpawning(At);
	if (!bSmoke && FuseLeft <= 0.05f) Grenade->Destroy();   // held too long: goes off right here
	return true;
}

float UCombatComponent::GetFragFuse() const
{
	const AProjectile* Frag = GernadeClass ? GernadeClass->GetDefaultObject<AProjectile>() : nullptr;
	return Frag ? FMath::Max(Frag->GetFuse(), 0.5f) : 3.f;
}

float UCombatComponent::GetFragFuseLeft() const
{
	return GetFragFuse() - (GetWorld() ? GetWorld()->GetTimeSeconds() - FragPulledAt : 0.f);
}

bool UCombatComponent::GetCooking(float& OutLeft, float& OutFuse) const
{
	OutFuse = GetFragFuse();
	OutLeft = FMath::Clamp(GetFragFuseLeft(), 0.f, OutFuse);
	return CombatState == ECombatState::ECS_ThrowingGernade && !bThrowingSmokeGernade && !bGrenadeLaunched;
}

void UCombatComponent::StartMaxHoldTimer(bool bSmoke)
{
	const float Limit = bSmoke ? FMath::Max(MaxGrenadeHoldTime, 0.5f) : GetFragFuse();
	Character->GetWorldTimerManager().SetTimer(GrenadeMaxHoldTimer, this, &UCombatComponent::GrenadeMaxHoldTimerFinished, Limit, false);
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
	if (bGrenadeLaunched || CombatState != ECombatState::ECS_ThrowingGernade) return;

	if (Character->IsLocallyControlled() && bThrowingSmokeGernade)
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
	bIsAimingGrenade = false;
	bGrenadeHeld = false;
	bGrenadeLaunched = true;
	SpawnGrenade(Target, bThrowingSmokeGernade);   // a frag's fuse has run out: it goes off in the hand
	if (Character == nullptr || Character->IsElimed()) return;
	FinishGrenadeThrow();
	if (!Character->IsLocallyControlled()) ClientCancelGrenade();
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
	Character->GetWorldTimerManager().ClearTimer(GrenadeLaunchTimer);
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
		Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
		Character->GetWorldTimerManager().ClearTimer(GrenadeLaunchTimer);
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

	const bool bSmoke = bIsAimingSmokeGrenade;
	FVector StartLocation, LaunchDirection;
	GetThrowStart(HitTarget, StartLocation, LaunchDirection);

	TArray<FVector> PathPoints;
	FHitResult Landing;
	const bool bHit = AProjectileGranade::PredictThrow(GetWorld(), GetSlotClass(bSmoke), StartLocation, LaunchDirection, { Character, EquippedWeapon }, PathPoints, Landing);

	// A hairline in the UI's colours: amber for frag, cool white for smoke. Short dashes march toward the target,
	// a thin ring on the surface shows how far the blast reaches. All as thick on screen near and far.
	// Uses the world line batcher because DrawDebug* is stripped from Shipping builds (ENABLE_DRAW_DEBUG=0).
	UWorld* World = GetWorld();
	ULineBatchComponent* LineBatcher = World ? World->GetLineBatcher(UWorld::ELineBatcherType::World) : nullptr;
	const int32 NumPoints = PathPoints.Num();
	if (!LineBatcher || NumPoints < 2) return;

	// World size of one pixel of a 1080p picture, one centimetre away from the eye
	const APlayerCameraManager* Eye = Controller ? Controller->PlayerCameraManager.Get() : nullptr;
	const FVector EyeAt = Eye ? Eye->GetCameraLocation() : StartLocation;
	const float Pixel = 2.f * FMath::Tan(FMath::DegreesToRadians((Eye ? Eye->GetFOVAngle() : 90.f) * 0.5f)) / 1920.f;
	auto Thin = [&](const FVector& At, float Pixels) { return FVector::Dist(EyeAt, At) * Pixel * Pixels; };

	const FLinearColor Bright = bSmoke ? FLinearColor(0.70f, 0.88f, 1.f, 1.f) : FLinearColor(1.f, 0.72f, 0.16f, 1.f);
	const FLinearColor Dim(Bright.R * 0.55f, Bright.G * 0.55f, Bright.B * 0.55f, 1.f);
	const FLinearColor Hot = bSmoke ? FLinearColor(1.f, 1.f, 1.f, 1.f) : FLinearColor(1.f, 0.85f, 0.45f, 1.f);
	const float Now = World->GetTimeSeconds();

	// Distance along the path for every point
	TArray<float> Along;
	Along.SetNumUninitialized(NumPoints);
	Along[0] = 0.f;
	for (int32 i = 1; i < NumPoints; ++i)
	{
		Along[i] = Along[i - 1] + FVector::Dist(PathPoints[i - 1], PathPoints[i]);
	}
	const float Total = Along.Last();
	if (Total < 1.f) return;

	auto PointAt = [&](float D) -> FVector
	{
		D = FMath::Clamp(D, 0.f, Total);
		int32 i = 1;
		while (i < NumPoints - 1 && Along[i] < D) ++i;
		const float SegLen = FMath::Max(Along[i] - Along[i - 1], KINDA_SMALL_NUMBER);
		return FMath::Lerp(PathPoints[i - 1], PathPoints[i], (D - Along[i - 1]) / SegLen);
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
		LineBatcher->DrawLine(PointAt(D0), PointAt(D1), Color, SDPG_World, Thin(PointAt(D0), ThrowLinePixels), 0.f);
	}

	UE_LOG(LogTemp, VeryVerbose, TEXT("[Throw] lands at %s on %s"), *PathPoints.Last().ToCompactString(), *GetNameSafe(Landing.GetActor()));
	if (!bHit) return;

	// Landing marker, flat on the surface it hits
	const FVector Normal = Landing.ImpactNormal.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::UpVector);
	const FVector Center = Landing.ImpactPoint + Normal * 3.f;
	LineBatcher->DrawPoint(Center, Hot, 5.f, SDPG_World, 0.f);
	if (Normal.Z < 0.6f) return;   // off a wall or a soldier it falls on: the dot is enough, the circle would stand in the air
	FVector AxisX, AxisY;
	Normal.FindBestAxisVectors(AxisX, AxisY);

	TSubclassOf<AProjectile> ThrownClass = GetSlotClass(bSmoke);
	const AProjectile* ThrownCDO = ThrownClass ? ThrownClass->GetDefaultObject<AProjectile>() : nullptr;
	const float BlastRadius = (ThrownCDO && ThrownCDO->GetDamageOuterRadius() > 0.f) ? ThrownCDO->GetDamageOuterRadius() : (bSmoke ? 350.f : 500.f);

	// One faint circle for the blast
	const FLinearColor Faint = FLinearColor::LerpUsingHSV(Dim, Bright, 0.45f);
	constexpr int32 Sides = 64;
	FVector Last = Center + AxisX * BlastRadius;
	for (int32 k = 1; k <= Sides; ++k)
	{
		const float Angle = k * UE_TWO_PI / Sides;
		const FVector Next = Center + (AxisX * FMath::Cos(Angle) + AxisY * FMath::Sin(Angle)) * BlastRadius;
		LineBatcher->DrawLine(Last, Next, Faint, SDPG_World, Thin(Next, ThrowRingPixels), 0.f);
		Last = Next;
	}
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
