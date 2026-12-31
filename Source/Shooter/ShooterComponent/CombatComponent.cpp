// Fill out your copyright notice in the Description page of Project Settings.


#include "CombatComponent.h"
#include "EngineUtils.h"
#include "Shooter/Loadout/PlayerGuns.h"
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
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Search/SearchHands.h"
#include "Shooter/Search/SearchShop.h"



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
	DOREPLIFETIME_CONDITION(UCombatComponent, OtherTactical, COND_OwnerOnly);
	DOREPLIFETIME(UCombatComponent, bLaserOn);
	DOREPLIFETIME(UCombatComponent, bHoldingTheFlag);

}

void UCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetWorld()) GetWorld()->GetTimerManager().SetTimer(StuckTimer, this, &UCombatComponent::FreeStuckHands, 0.25f, true);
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
		if (UKnifeComponent* Knife = Character->GetKnife()) Knife->OwnerTick(DeltaTime);
		UpdateShotBlocked();
		UpdateAirShare(DeltaTime);
		SetHudCrosshairs(DeltaTime);
		InterpFov(DeltaTime);
		RaiseSights(DeltaTime);

		if (!bFlashKnown && Character->IsPlayerControlled())
		{
			bFlashKnown = true;
			if (UPlayerGuns::WantsFlash(Character->GetController(), ShooterBindings::GetFlag(TEXT("UseFlash"))) != bFlash && !SearchShop::IsHere(GetWorld())) SetFlash(!bFlash);
			if (ShooterBindings::GetFlag(TEXT("LaserOff")) == bLaserOn) SetLaser(!bLaserOn);
		}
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
			// With the knife in the hand nothing of the gun on the back counts: only the dot, also on the run
			const bool bKnife = KnifeOut();
			// Aiming: in first person the gun's own sights do the job, and the sniper has its scope. Over the shoulder keeps only the dot.
			// In the air they do not: the marks open round them. The scope opens its own cross
			HUDPackage.AirShare = bKnife ? 0.f : GetAirShare();
			const bool bOwnSights = bAiming && ((Character->IsInFirstPersonView() && HUDPackage.AirShare <= 0.f) || Character->IsScoped());
			HUDPackage.bShowCrosshair = (bKnife || (EquippedWeapon && !Character->IsSprinting())) && !Character->IsElimed() && !Character->IsUsingBomb() && !Character->IsClimbing() && !bOwnSights;
			HUDPackage.bDotOnly = bKnife || (bAiming && HUDPackage.AirShare <= 0.f);   // in the air the marks open round the sights as well
			HUDPackage.OpticAlpha = !bKnife && EquippedWeapon && EquippedWeapon->bOpticReticle && Character->FirstPersonRig ? Character->FirstPersonRig->GetSightAlpha() : 0.f;
			HUDPackage.OpticLabel = EquippedWeapon ? EquippedWeapon->OpticLabel : FString();
			if (EquippedWeapon) { HUDPackage.Reticle = EquippedWeapon->Reticle; HUDPackage.ReticleTone = EquippedWeapon->ReticleTone; HUDPackage.ReticleSize = EquippedWeapon->ReticleSize; }
			const bool bHasScope = !bKnife && Character->FirstPersonRig && EquippedWeapon && EquippedWeapon->bThroughScope;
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
			const float TargetSpread = bKnife ? 0.f : GetCurrentSpreadDeg();
			DisplayedSpreadDeg = FMath::FInterpTo(DisplayedSpreadDeg, TargetSpread, DeltaTime, TargetSpread > DisplayedSpreadDeg ? 30.f : 12.f);
			HUDPackage.CrosshairSpreadDeg = DisplayedSpreadDeg;
			HUDPackage.CrosshairKickPx = CrosshairShootingFactor * 5.f;   // small visual punch per shot

			HUD->setHUDPackage(HUDPackage);
		}
	}
}
int32 UCombatComponent::GetScopeSteps() const
{
	return EquippedWeapon && EquippedWeapon->ScopeTimes.Num() > 0 ? EquippedWeapon->ScopeTimes.Num() : (int32)UE_ARRAY_COUNT(ScopeFovs);
}
int32 UCombatComponent::GetScopeTimes() const
{
	const int32 Step = FMath::Min(ScopeStep, GetScopeSteps() - 1);
	return EquippedWeapon && EquippedWeapon->ScopeTimes.IsValidIndex(Step) ? EquippedWeapon->ScopeTimes[Step] : ScopeTimes[Step];
}
float UCombatComponent::GetScopeFov() const
{
	const int32 Times = GetScopeTimes();
	for (int32 i = 0; i < UE_ARRAY_COUNT(ScopeFovs); ++i) if (ScopeTimes[i] == Times) return ScopeFovs[i];
	return 2.f * FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(ScopeFovs[0] * 0.5f)) * ScopeTimes[0] / FMath::Max(Times, 1)));
}
void UCombatComponent::StepScope(int32 Way)
{
	const int32 Last = GetScopeSteps() - 1, Now = FMath::Min(ScopeStep, Last);
	if (Last <= 0) return;
	const int32 Next = Way == 0 ? (Now + 1) % (Last + 1) : FMath::Clamp(Now + Way, 0, Last);
	ScopeSteppedAt = FPlatformTime::Seconds();
	bKnowsScopeZoom = bKnowsScopeZoom || Next != ScopeStep;
	ScopeStep = Next;
}
bool UCombatComponent::CanStepSight() const
{
	if (Character == nullptr || !bAiming || EquippedWeapon == nullptr || bHoldingTheFlag || KnifeOut()) return false;
	return EquippedWeapon->AimViews.Num() > 1 || (Character->IsScoped() && GetScopeSteps() > 1);
}
bool UCombatComponent::StepSight(int32 Way)
{
	if (!CanStepSight()) return false;
	const int32 View = EquippedWeapon->GetAimView(), Views = FMath::Max(EquippedWeapon->AimViews.Num(), 1);
	const bool bZooms = EquippedWeapon->bThroughScope && GetScopeSteps() > 1;
	const int32 Zoom = FMath::Min(ScopeStep, GetScopeSteps() - 1);
	if (bZooms && (Views < 2 || Way > 0 || (Way < 0 && Zoom > 0) || (Way == 0 && Zoom < GetScopeSteps() - 1))) { StepScope(Way); return true; }
	const int32 Next = Way == 0 ? (View + 1) % Views : FMath::Clamp(View - Way, 0, Views - 1);
	if (Next == View) return true;
	const bool bFolds = EquippedWeapon->AimViews[0].Of == EAttachSlot::Magnifier && (Next == 0) != (View == 0);
	EquippedWeapon->SetAimView((uint8)Next);
	if (!Character->HasAuthority()) ServerSetAimView(EquippedWeapon, (uint8)Next);
	if (Way == 0 && EquippedWeapon->bThroughScope) ScopeStep = 0;   // round again from the widest
	ScopeSteppedAt = FPlatformTime::Seconds();
	bKnowsSights = true;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this))
	{
		if (bFolds) Audio->PlayBody(Character, Next == 0 ? TEXT("Magnifier_Up") : TEXT("Magnifier_Away"), 0.5f, 0.6f, ECarry::Tiny);
		else if (USoundBase* Over = Audio->Hand(Next > View ? TEXT("AimIn") : TEXT("AimOut"), EquippedWeapon)) UGameplayStatics::PlaySound2D(this, Over, 0.8f, FMath::FRandRange(0.97f, 1.03f));
	}
	if (Character->FirstPersonRig) Character->FirstPersonRig->Jolt(bFolds ? 2.2f : 0.8f);
	return true;
}
void UCombatComponent::ServerSetAimView_Implementation(AWeapon* Gun, uint8 View)
{
	if (Gun && (Gun == EquippedWeapon || Gun == SecondaryWeapon) && Gun->AimViews.IsValidIndex(View)) Gun->SetAimView(View);
}
int32 UCombatComponent::GetMagnification() const
{
	if (EquippedWeapon == nullptr || !bAiming || Character == nullptr || Character->AreHandsOffSights()) return 1;
	if (EquippedWeapon->bThroughScope) return Character->IsScoped() ? GetScopeTimes() : 1;
	return Character->IsInFirstPersonView() ? FMath::Max(1, FCString::Atoi(*EquippedWeapon->OpticLabel)) : 1;
}
void UCombatComponent::InterpFov(float DeltaTime)
{
	if (Character == nullptr) return;
	if (bAiming && EquippedWeapon && !Character->AreHandsOffSights())   // a gun that is gone while aiming, or a reload: the view goes back out
	{
		const bool bShoulder = EquippedWeapon->ShoulderZoomFov > 0.f && !Character->IsInFirstPersonView();   // no scope at the eye, no scope zoom
		// Never wider than the player's own field of view
		CurrentFov = FMath::FInterpTo(CurrentFov, FMath::Min(EquippedWeapon->bThroughScope ? (Character->IsScoped() ? GetScopeFov() : DefualtFov) : bShoulder ? EquippedWeapon->ShoulderZoomFov : EquippedWeapon->GetZoomedFov(), DefualtFov), DeltaTime, (bShoulder ? ZoomInterpSpeed : EquippedWeapon->GetZoomInterpSpeed()) * EquippedWeapon->GetAimSpeed());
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
	else TryWaitingShot();   // pulled again a moment too soon
	ReloadEmptyWeapon();
}
void UCombatComponent::StartFireTimer()
{
	if (EquippedWeapon == nullptr || Character == nullptr ) return;
	// A breath after each burst
	float Pause = EquippedWeapon->FireDelay + (GetFireMode() == EFireMode::Burst && BurstLeft == 0 ? 0.14f : 0.f);
	// The last round of a bolt gun: no bolt to wait for, a look at the hit and the reload begins
	if (EquippedWeapon->bSpentInside) Pause = FMath::Min(Pause, 0.6f);
	const double Now = GetWorld()->GetTimeSeconds();
	// The timer goes off with the picture after its time. What it was late comes off the next pause, or a rifle of ten shots a second fires eight at 60 frames
	const double Late = Now - NextShotAt;
	if (IsHumanControlled() && Late > 0.0 && Late < FMath::Min(0.05f, Pause * 0.5f)) Pause -= (float)Late;
	NextShotAt = Now + Pause;
	Character->GetWorldTimerManager().SetTimer(FireTimer, this, &UCombatComponent::FireTimerFinished, Pause);
}
void UCombatComponent::ReadyTrigger(float AtLeast)
{
	if (EquippedWeapon == nullptr || Character == nullptr) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const float Left = FMath::Max((float)(EquippedWeapon->FiredAt + EquippedWeapon->FireDelay - Now), AtLeast);
	FTimerManager& Timers = Character->GetWorldTimerManager();
	bCanFire = Left <= 0.01f;
	if (bCanFire)
	{
		Timers.ClearTimer(FireTimer);
		return;
	}
	NextShotAt = Now + Left;
	Timers.SetTimer(FireTimer, this, &UCombatComponent::FireTimerFinished, Left);
}
void UCombatComponent::TryWaitingShot()
{
	if (EquippedWeapon == nullptr || Character == nullptr || GetWorld() == nullptr || !Character->IsLocallyControlled()) return;
	const bool bGoesOn = EquippedWeapon->bAutomatic && GetFireMode() == EFireMode::Auto;
	const bool bHeld = bFireButtonPressed && (bGoesOn || !bPressSpent);
	// Let go of already: it still counts for a blink, longer than that and a shot would come out of nowhere. Bots pull again by themselves
	const bool bTapped = !bPressSpent && IsHumanControlled() && GetWorld()->GetTimeSeconds() - PressedAt < 0.2;
	if ((bHeld || bTapped) && !EquippedWeapon->IsEmpty() && CanFire()) Fire();
}
EFireMode UCombatComponent::GetFireMode() const
{
	// Bots hold the trigger as long as they like
	return EquippedWeapon && EquippedWeapon->HasFireModes() && IsHumanControlled() ? EquippedWeapon->FireMode : EFireMode::Auto;
}
void UCombatComponent::NextFireMode()
{
	if (EquippedWeapon == nullptr || !EquippedWeapon->HasFireModes() || bHoldingTheFlag || KnifeOut()) return;
	BurstLeft = 0;
	EquippedWeapon->FireMode = EquippedWeapon->FireMode == EFireMode::Auto ? EFireMode::Burst : EquippedWeapon->FireMode == EFireMode::Burst ? EFireMode::Single : EFireMode::Auto;
	EquippedWeapon->FireModeChanged = FPlatformTime::Seconds();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayBody(Character, TEXT("Switch"), 0.3f, 0.45f, ECarry::Tiny, 0.9f);
}
void UCombatComponent::SetLaser(bool bNew)
{
	bLaserOn = bNew;
	if (Character && !Character->HasAuthority()) ServerSetLaser(bNew);
}
void UCombatComponent::ServerSetLaser_Implementation(bool bNew)
{
	bLaserOn = bNew;
}
void UCombatComponent::ToggleLaser()
{
	if (EquippedWeapon == nullptr || !(EquippedWeapon->bHasLaser || EquippedWeapon->bHasLight) || bHoldingTheFlag || KnifeOut()) return;
	SetLaser(!bLaserOn);
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayBody(Character, EquippedWeapon->bHasLight ? (bLaserOn ? TEXT("Light_On") : TEXT("Light_Off")) : (bLaserOn ? TEXT("Laser_On") : TEXT("Laser_Off")), 0.4f, 0.6f, ECarry::Tiny);
	LaserChanged = FPlatformTime::Seconds();
	ShooterBindings::SetFlag(TEXT("LaserOff"), !bLaserOn);
	if (Character && Character->FirstPersonRig) Character->FirstPersonRig->Jolt(1.5f);   // the thumb on the switch
}
void UCombatComponent::OnRep_EuippedWeapon()
{
	// Somebody else took another gun in the middle of a reload: their hands stop loading the old one
	if (Character && !Character->IsLocallyControlled())
	{
		UAnimInstance* Anim = Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
		if (UAnimMontage* Montage = Character->GetReloadMontage(); Anim && Montage && Anim->Montage_IsPlaying(Montage))
		{
			Anim->Montage_Stop(0.15f, Montage);
			if (CombatState == ECombatState::ECS_Reloading) HandleReload();
		}
	}
	// The player here: the server put another gun into the hands in the middle of a reload
	else if (Character && (bLocallyReloading || CombatState == ECombatState::ECS_Reloading) && ReloadingGun.Get() != EquippedWeapon) CancelReload();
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
		if (!KnifeOut()) PlayEquipedWeaponSound(EquippedWeapon);   // on the back: heard once it comes up
		EquippedWeapon->SetHudAmmo();
		if (Character->IsLocallyControlled())
		{
			// Not in this very moment: the gun may not know yet whose it is. After letting go of the other one this one has to come up first
			if (CombatState == ECombatState::ECS_Unoccupied) ReadyTrigger(LettingGo.IsValid() ? KnifeRules::GunReady : 0.1f);
			LettingGo.Reset();
			ReloadEmptyWeapon();
		}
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
	if (KnifeOut()) return;
	// Pressing fire on an empty weapon starts a reload (fallback for any missed auto-reload trigger)
	if (EquippedWeapon && EquippedWeapon->IsEmpty())
	{
		// Heard on every pull, but not from the hands that are already loading, swapping or throwing
		if (IsHumanControlled() && bCanFire && !bLocallyReloading && CombatState == ECombatState::ECS_Unoccupied && !Character->IsUsingBomb()) EquippedWeapon->PlayDryClick();
		bPressSpent = true;
		ReloadEmptyWeapon();
		return;
	}
	if(CanFire())
	{
		bCanFire = false;
		bPressSpent = true;
		UpdateBotHitTarget();
		if (IsHumanControlled())
		{
			// Input runs before this component's tick: take the aim point of the view the player is looking at right now
			FHitResult AimHit;
			TraceUnderCrosshairs(AimHit);
			HitTarget = AimHit.ImpactPoint;
			// Something right before the eye (the gun on somebody's back): the shot goes the way one looks, not across to it
			if (const APlayerController* Own = Character->IsInFirstPersonView() ? Cast<APlayerController>(Character->GetController()) : nullptr)
			{
				FVector From;
				FRotator Look;
				Own->GetPlayerViewPoint(From, Look);
				const double Ahead = FVector::DotProduct(FVector(HitTarget) - Character->GetShotEye(), Look.Vector());
				if (Ahead < NearestAim) HitTarget = FVector(HitTarget) + Look.Vector() * (NearestAim - Ahead);
			}
		}
		if (GetFireMode() != EFireMode::Burst) BurstLeft = 0;
		else if (BurstLeft > 0) --BurstLeft;
		else { BurstLeft = 2; BurstGun = EquippedWeapon; }
		if (EquippedWeapon)
		{
			// This shot uses the cone as it is now; then the spray blooms for the next one
			ShotSpreadDeg = GetCurrentSpreadDeg();
			UE_LOG(LogTemp, Verbose, TEXT("[Shot] spread %.2f aiming %d %s"), ShotSpreadDeg, bAiming, *GetNameSafe(EquippedWeapon));
			UE_LOG(LogTemp, Verbose, TEXT("[Shot] air %.2f"), GetAirShare());
			EquippedWeapon->AddShotBloom(GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f);
			CrosshairShootingFactor = 1.f;
			if (IsHumanControlled()) UE_LOG(LogTemp, Verbose, TEXT("[Shot] fired %s of %d"), *GetNameSafe(EquippedWeapon->GetClass()), EquippedWeapon->GetAmmo());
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
UCombatComponent::FOwnShot UCombatComponent::OnOwnShot;

void UCombatComponent::TellShot(const TArray<FVector_NetQuantize>& Targets) const
{
	if (!OnOwnShot.IsBound() || EquippedWeapon == nullptr || !IsHumanControlled()) return;
	const FVector Origin = EquippedWeapon->GetShotOrigin();
	TArray<FVector> Ways;
	for (const FVector_NetQuantize& Target : Targets) Ways.Add((FVector(Target) - Origin).GetSafeNormal());
	OnOwnShot.Broadcast(*EquippedWeapon, (FVector(HitTarget) - Origin).GetSafeNormal(), Ways, ShotSpreadDeg);
}

void UCombatComponent::FireProjectileWeapon()
{
	if (EquippedWeapon)
	{
		// Check if scatter should be applied based on aiming state
		// Spread turns the shot but keeps its distance: lofted grenades need to know how far the target is
		const FVector Origin = EquippedWeapon->GetShotOrigin();
		const double Range = FVector::Dist(Origin, FVector(HitTarget));
		const FVector Spread = EquippedWeapon->TraceEndWithSpread(HitTarget, ShotSpreadDeg, GetAirShare());
		// HitTarget itself stays on the crosshair: the body aims the gun at it, and must not jerk toward each shot's spread
		const FVector ShotTarget = Origin + (Spread - Origin).GetSafeNormal() * Range;
		TellShot({ ShotTarget });
		if(Character && !Character->HasAuthority())	LocalFire(ShotTarget);
		ServerFire(ShotTarget, EquippedWeapon->FireDelay);
	}

}
void UCombatComponent::FireHitScanWeapon()
{
	if (EquippedWeapon)
	{
		// Check if scatter should be applied based on aiming state
		const FVector ShotTarget = EquippedWeapon->TraceEndWithSpread(HitTarget, ShotSpreadDeg, GetAirShare());
		TellShot({ ShotTarget });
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
		TellShot(HitTargets);
		if (Character && !Character->HasAuthority())	LocalShotgunFire(HitTargets);
		ServerShotgunFire(HitTargets, EquippedWeapon->FireDelay);
	}
}
void UCombatComponent::FireButtonPressed(bool bPressed)
{
	bFireButtonPressed = bPressed;
	if(bFireButtonPressed)
	{
		PressedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		bPressSpent = false;
		if (IsHumanControlled()) UE_LOG(LogTemp, Verbose, TEXT("[Shot] pressed, state %d ready %d"), (int32)CombatState, bCanFire);
		Fire();
	}
	// The trigger of a pistol or a bolt gun comes forward again: a tick only its shooter hears
	else if (IsHumanControlled() && EquippedWeapon && !EquippedWeapon->bAutomatic && !EquippedWeapon->IsEmpty() && Character && GetWorld()->GetTimeSeconds() - Character->GetLastShotTime() < 1.f)
	{
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayGun(Character, EquippedWeapon, TEXT("Reset"), 0.f, 0.35f);
	}
}
void UCombatComponent::LoopShellReload()
{
	// The clip puts in four shells; a bigger magazine goes round again from the first one
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	const UAnimMontage* Montage = Character ? Character->GetReloadMontage() : nullptr;
	if (Anim == nullptr || Montage == nullptr || EquippedWeapon == nullptr || !Anim->Montage_IsPlaying(Montage)) return;
	// Others don't know how many shells are left in the pockets: they go on as long as it is a reload
	const bool bWatching = !Character->HasAuthority() && !Character->IsLocallyControlled();
	const bool bMore = EquippedWeapon->GetAmmo() + 1 < EquippedWeapon->GetMagCapacity() && (bWatching ? CombatState == ECombatState::ECS_Reloading : CarriedAmmo > 1);
	if (!bMore)
	{
		if (EquippedWeapon->LoadsShells()) JumpToShotgunEnd();   // at once, not a round trip later
		return;
	}
	const int32 Section = Montage->GetSectionIndexFromPosition(Anim->Montage_GetPosition(Montage));
	float First = TNumericLimits<float>::Max(), Last = 0.f;
	for (const FAnimNotifyEvent& Event : Montage->Notifies)
	{
		if (!Event.NotifyName.ToString().Contains(TEXT("Shell")) || Montage->GetSectionIndexFromPosition(Event.GetTriggerTime()) != Section) continue;
		First = FMath::Min(First, Event.GetTriggerTime());
		Last = FMath::Max(Last, Event.GetTriggerTime());
	}
	if (Last > First && Anim->Montage_GetPosition(Montage) > Last - 0.1f) Anim->Montage_SetPosition(Montage, First + 0.03f);
}

void UCombatComponent::ShotgunShellReload()
{
	if (CombatState == ECombatState::ECS_SwapingWeapons || WasJustCut()) return;
	LoopShellReload();
	if (Character && Character->HasAuthority())
	{
		UpdateShotgunAmmoValues();
	}
	else if (Character && EquippedWeapon && EquippedWeapon->LoadsShells() && !Character->IsLocallyControlled()) EquippedWeapon->CountShell();
}
void UCombatComponent::JumpToShotgunEnd()
{
	if (Character == nullptr)  return;
	UAnimInstance* AnimInstance = Character->GetMesh()->GetAnimInstance();
	if (AnimInstance)
	{
		if (EquippedWeapon && EquippedWeapon->LoadsShells())
		{
			// Right behind the last shell of its own reload; already there, it just goes on
			UAnimMontage* Montage = Character->GetReloadMontage();
			const int32 Section = Montage ? Montage->GetSectionIndex(EquippedWeapon->GetReloadSection()) : INDEX_NONE;
			if (Section == INDEX_NONE || !AnimInstance->Montage_IsPlaying(Montage)) return;
			float Last = 0.f;
			for (const FAnimNotifyEvent& Event : Montage->Notifies)
			{
				if (Event.NotifyName.ToString().Contains(TEXT("Shell")) && Montage->GetSectionIndexFromPosition(Event.GetTriggerTime()) == Section) Last = FMath::Max(Last, Event.GetTriggerTime());
			}
			if (Last > 0.f && AnimInstance->Montage_GetPosition(Montage) < Last) AnimInstance->Montage_SetPosition(Montage, Last + 0.02f);
		}
		else if (Character->GetReloadMontage())
		{
			AnimInstance->Montage_JumpToSection(FName("ShotgunEnd"));
		}
	}
}
EWeaponType UCombatComponent::AmmoGoesTo(EWeaponType Type) const
{
	// For the gun they are made for if it is carried, or else for one they fit
	for (const bool bOnlyOwn : { true, false })
		for (const AWeapon* Gun : { static_cast<const AWeapon*>(EquippedWeapon), static_cast<const AWeapon*>(SecondaryWeapon) })
			if (Gun && (bOnlyOwn ? Gun->GetWeaponType() == Type : RoundsFit(Type, Gun->GetWeaponType()))) return Gun->GetWeaponType();
	return Type;
}

bool UCombatComponent::PredictAmmo(const AActor* From, EWeaponType Type, int32 Amount)
{
	if (Character == nullptr || Character->HasAuthority() || !Character->IsLocallyControlled() || Character->IsElimed() || Amount <= 0) return false;
	const EWeaponType Made = Type;
	Type = AmmoGoesTo(Made);
	Amount = RoundsOutOf(Made, Type, Amount);
	if (EquippedWeapon == nullptr || EquippedWeapon->GetWeaponType() != Type)
	{
		const int32* Last = LastCarried.Find(Type);
		return Last == nullptr || *Last < MaxCarriedAmmo;
	}
	if (CarriedAmmo >= MaxCarriedAmmo) return false;
	const int32 Added = FMath::Min(Amount, MaxCarriedAmmo - CarriedAmmo);
	EarlyAmmo.Add({ From, Type, Added, CarriedAmmo });
	CarriedAmmo += Added;
	Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller) Controller->SetHudCarriedAmmo(CarriedAmmo);
	ReloadEmptyWeapon();
	return true;
}

void UCombatComponent::ForgetAmmo(const AActor* From)
{
	for (int32 i = EarlyAmmo.Num() - 1; i >= 0; --i)
	{
		if (EarlyAmmo[i].From.Get() != From) continue;
		if (EquippedWeapon && EquippedWeapon->GetWeaponType() == EarlyAmmo[i].Type)
		{
			CarriedAmmo = FMath::Max(0, CarriedAmmo - EarlyAmmo[i].Added);
			if (Controller) Controller->SetHudCarriedAmmo(CarriedAmmo);
		}
		EarlyAmmo.RemoveAt(i);
	}
}

bool UCombatComponent::PickUpAmmo(EWeaponType weaponType, int32 AmmoAmount)
{
	const EWeaponType Made = weaponType;
	weaponType = AmmoGoesTo(Made);
	AmmoAmount = RoundsOutOf(Made, weaponType, AmmoAmount);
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
	if (EquippedWeapon == nullptr || Character == nullptr || GetWorld() == nullptr || Character->IsSprinting() || KnifeOut()) return;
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
				const FVector Beside = Start + CrosshairWorldDirection * FMath::Max(0., FVector::DotProduct(Character->GetShotEye() - Start, CrosshairWorldDirection));
				Start += CrosshairWorldDirection * (DistanceToCharacter + 100.f);
				// But not somebody face to face with the player
				for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
				{
					FHitResult Close;
					if (*It == Character || It->IsElimed() || It->GetMesh() == nullptr || FVector::DistSquared(It->GetActorLocation(), Character->GetActorLocation()) > FMath::Square(300.f)) continue;
					if (It->GetMesh()->LineTraceComponent(Close, Beside, Start, FCollisionQueryParams(SCENE_QUERY_STAT(CrosshairClose), false))) { Start = Beside; break; }
				}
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
	if (EquippedWeapon == nullptr || EquippedWeapon->IsEmpty() || KnifeOut()) return false;
	if (CombatState == ECombatState::ECS_Unoccupied) return true;
	return bShotgun && CombatState == ECombatState::ECS_Reloading;
}
bool UCombatComponent::ConsumeServerFireBudget()
{
	if (EquippedWeapon == nullptr || GetWorld() == nullptr) return false;
	// The listen-server host's own pawn is the authority; never rate-limit it
	if (Character && Character->IsLocallyControlled()) return true;
	const float Cost = EquippedWeapon->FireDelay * MinFireIntervalScale;
	return EquippedWeapon->ShotPace.Take(GetWorld()->GetTimeSeconds(), Cost, FMath::Max(FireJitterTolerance, BurstShots * Cost));
}
void UCombatComponent::SettleReload(bool bMayCut)
{
	if (Character == nullptr || EquippedWeapon == nullptr || !Character->HasAuthority() || Character->IsLocallyControlled() || CombatState != ECombatState::ECS_Reloading) return;
	if (ReloadDueAt > 0.0 && GetWorld()->GetTimeSeconds() >= ReloadDueAt - ReloadGrace) { bReloadHeld = false; FinishReloading(); }
	// An empty gun has nothing to gain from being cut short
	else if (bMayCut && !EquippedWeapon->IsEmpty()) CancelReload();
}
void UCombatComponent::ServerFire_Implementation(const FVector_NetQuantize& TraceHitTarget, float FireDelay)
{
	// NET-001: validate against server state; ignore the client-supplied FireDelay
	SettleReload(true);
	const bool bReady = CanServerAcceptShot(false), bTaken = bReady && ConsumeServerFireBudget();
	if (Character && !Character->IsLocallyControlled()) UE_LOG(LogTemp, Verbose, TEXT("[Shot] server %s %s of %d, state %d"), bTaken ? TEXT("took") : bReady ? TEXT("REFUSED (pace)") : TEXT("REFUSED (state)"), *GetNameSafe(EquippedWeapon ? EquippedWeapon->GetClass() : nullptr), EquippedWeapon ? EquippedWeapon->GetAmmo() : -1, (int32)CombatState);
	if (!bTaken)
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
	const bool bReady = CanServerAcceptShot(true) && TraceHitTargets.Num() > 0 && TraceHitTargets.Num() <= PelletCap, bTaken = bReady && ConsumeServerFireBudget();
	if (Character && !Character->IsLocallyControlled()) UE_LOG(LogTemp, Verbose, TEXT("[Shot] server %s %s of %d, state %d"), bTaken ? TEXT("took") : bReady ? TEXT("REFUSED (pace)") : TEXT("REFUSED (state)"), *GetNameSafe(EquippedWeapon ? EquippedWeapon->GetClass() : nullptr), EquippedWeapon ? EquippedWeapon->GetAmmo() : -1, (int32)CombatState);
	if (!bTaken)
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
	if (Character == nullptr || ((EquippedWeapon == nullptr || KnifeOut()) && bisAiming)) return;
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
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		USoundBase* Raise = Audio ? Audio->Hand(bisAiming ? TEXT("AimIn") : TEXT("AimOut"), EquippedWeapon) : nullptr;   // the sniper has none: its scope brings its own
		UGameplayStatics::PlaySound2D(this, Raise ? Raise : (bisAiming ? EquippedWeapon->ScopeInSound : EquippedWeapon->ScopeOutSound).Get(), 1.f, FMath::FRandRange(0.97f, 1.03f));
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
	// In the middle of a reload as well: the gun in the hands is dropped as it is. One that goes to the back lets the reload go on
	const bool bToBack = EquippedWeapon && SecondaryWeapon == nullptr && WeaponToEquip->GetWeaponType() != EWeaponType::EWT_Flag;
	SettleReload(false);
	if (CombatState == ECombatState::ECS_Reloading && !bToBack) CancelReload();
	if (CombatState != ECombatState::ECS_Unoccupied && CombatState != ECombatState::ECS_Reloading) return;
	if (UKnifeComponent* Knife = Character->GetKnife()) Knife->Force(false);   // the hands are needed
	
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
		if (SearchShop::IsHere(GetWorld())) FSearchHands::Take(this, WeaponToEquip, !FSearchHands::IsPistol(WeaponToEquip));   // there every kind has its own place
		else if (EquippedWeapon != nullptr && SecondaryWeapon == nullptr)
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
void UCombatComponent::ReplaceStartPistol(AWeapon* Old, AWeapon* New)
{
	if (Character == nullptr || Old == nullptr || New == nullptr) return;
	// The other one was heard a moment ago
	USoundBase* Sound = New->EquipeSound;
	New->EquipeSound = nullptr;
	if (Old == EquippedWeapon)
	{
		EquippedWeapon = nullptr;
		Old->Destroy();
		EquipPrimaryWeapon(New);
		UpdateCarriedAmmo();
		UpdateAmmoValues();
	}
	else if (Old == SecondaryWeapon)
	{
		SecondaryWeapon = nullptr;
		Old->Destroy();
		EquipSecondayWeapon(New);
	}
	New->EquipeSound = Sound;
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
	constexpr float Near = 25.f, Far = 160.f, Heard = 420.f;
	if (Close > Heard) return;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayFlyby(Passed, 1.f - FMath::SmoothStep(Near, Heard, Close));
	if (Close > Far) return;
	Me->NoteNearMiss(1.f - FMath::SmoothStep(Near, Far, Close), Passed);
}

bool UCombatComponent::WasJustCut() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() - ReloadCutAt < 0.25f;
}

void UCombatComponent::CancelReload()
{
	bReloadAfterSwap = false;
	bLocallyReloading = false;
	StopReloadClock();
	ReloadCutAt = GetWorld()->GetTimeSeconds();
	UAnimInstance* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	if (UAnimMontage* Montage = Character ? Character->GetReloadMontage() : nullptr; Anim && Montage && Anim->Montage_IsPlaying(Montage)) Anim->Montage_Stop(0.15f, Montage);
	if (Character == nullptr || CombatState != ECombatState::ECS_Reloading || !(Character->HasAuthority() || Character->IsLocallyControlled())) return;
	CombatState = ECombatState::ECS_Unoccupied;
	UE_LOG(LogTemp, Verbose, TEXT("[Reload] %s of %s cut short"), *GetNameSafe(EquippedWeapon), *GetNameSafe(Character));
	// Should the owner have counted the new magazine in already: here is what is really there
	if (Character->HasAuthority() && Character->IsPlayerControlled() && !Character->IsLocallyControlled() && EquippedWeapon)
	{
		EquippedWeapon->TellOwnerAmmo();
		ClientReloadCut(CarriedAmmo);
	}
}

void UCombatComponent::ClientReloadCut_Implementation(int32 Carried)
{
	CarriedAmmo = Carried;
	Controller = Controller == nullptr && Character ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
	if (Controller) Controller->SetHudCarriedAmmo(CarriedAmmo);
}

void UCombatComponent::SwapWeapon()
{
	if (KnifeOut()) return;   // both hang there: UKnifeComponent::PutAway
	bReloadAfterSwap = false;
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
	SettleReload(false);   // the new magazine stays in the gun that goes to the back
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
	StopReloadClock();
	if (Character->HasAuthority() && CombatState == ECombatState::ECS_Reloading)
	{
		CombatState = ECombatState::ECS_Unoccupied;
	}
	DropEquippedWeapon();
	UPlayerGuns::Taken(WeaponToEquip, Character);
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
	UPlayerGuns::Taken(WeaponToEquip, Character);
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
	if (Character == nullptr || !Character->IsLocallyControlled() || KnifeOut()) return;
	if (EquippedWeapon && EquippedWeapon->IsEmpty())
	{
		if (IsSwapping()) WaitForSwap(); else Reload();
	}
}
void UCombatComponent::PlayEquipedWeaponSound(AWeapon* WeaponToEquip)
{
	
	if (Character && WeaponToEquip && WeaponToEquip->EquipeSound)
	{
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(Character);
		if (Audio && Audio->PlayGun(Character, WeaponToEquip, TEXT("Draw"), 0.8f, 0.7f)) return;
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
/** Sockets give everything the body's own scale; a gun that was made too big gets its own on top */
static void SizeInHands(AActor* Item)
{
	if (const AWeapon* Gun = Cast<AWeapon>(Item)) Item->SetActorRelativeScale3D(FVector(Gun->CarriedSize));
}
void UCombatComponent::AttachActorToRightHand(AActor* ActorToAttach)
{
	// Not to the dead: a late moment of a swap or a throw took a gun back that lay on the ground
	if (Character == nullptr || Character->IsElimed() || ActorToAttach == nullptr || Character->GetMesh() == nullptr) return;
	// The knife is in that hand: the gun hangs where the other ones hang, whoever asks
	if (ActorToAttach == EquippedWeapon && KnifeOut()) { AttachActorToBackPack(ActorToAttach); return; }
	const USkeletalMeshSocket* HandSocket = Character->GetMesh()->GetSocketByName(FName("RightHandSocket"));
	if (HandSocket)
	{
		HandSocket->AttachActor(ActorToAttach, Character->GetMesh());
		SizeInHands(ActorToAttach);
	}
}
void UCombatComponent::AttachActorToLeftHand(AActor* ActorToAttach)
{
	if (Character == nullptr || Character->IsElimed() || ActorToAttach == nullptr || Character->GetMesh() == nullptr || EquippedWeapon == nullptr) return;
	bool bUsePistolSocket = EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Pistol || EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SMG;
	FName SocketName = bUsePistolSocket ? FName("PistolSocket") : FName("LeftHandSocket");
	const USkeletalMeshSocket* HandSocket =  Character->GetMesh()->GetSocketByName(SocketName);
	if (HandSocket)
	{
		HandSocket->AttachActor(ActorToAttach, Character->GetMesh());
		SizeInHands(ActorToAttach);
	}
}
void UCombatComponent::AttachActorToBackPack(AActor* ActorToAttach)
{
	if (Character == nullptr || Character->IsElimed() || ActorToAttach == nullptr || Character->GetMesh() == nullptr) return;
	const AWeapon* Gun = Cast<AWeapon>(ActorToAttach);
	// Back and right thigh hold one gun each. While the knife is out there can be two of a kind: the second pistol goes on the other leg
	const bool bSecond = Gun && Gun == EquippedWeapon && KnifeOut() && IsValid(SecondaryWeapon) && GoesOnThigh(SecondaryWeapon) == GoesOnThigh(Gun);
	if (GoesOnThigh(Gun))
	{
		const FVector Place = Gun->GetWeaponType() == EWeaponType::EWT_SMG ? HolsterSmg : HolsterPistol;
		// Guns point along +Y with their top at +Z: muzzle down, top to the front
		FTransform OnBone;
		if (OnThigh(FRotationMatrix::MakeFromYZ(-FVector::UpVector, FVector::YAxisVector).ToQuat(), Place, OnBone, bSecond))
		{
			ActorToAttach->AttachToComponent(Character->GetMesh(), FAttachmentTransformRules(EAttachmentRule::KeepRelative, EAttachmentRule::KeepRelative, EAttachmentRule::KeepWorld, true), bSecond ? TEXT("thigh_l") : TEXT("thigh_r"));
			ActorToAttach->SetActorRelativeLocation(OnBone.GetLocation());
			ActorToAttach->SetActorRelativeRotation(OnBone.GetRotation());
			SizeInHands(ActorToAttach);
			return;
		}
	}
	const USkeletalMeshSocket* BackPackSocket = Character->GetMesh()->GetSocketByName(FName("BackSocket"));
	if (BackPackSocket)
	{
		BackPackSocket->AttachActor(ActorToAttach, Character->GetMesh());
		SizeInHands(ActorToAttach);
		if (bSecond) CrossOnBack(ActorToAttach);
	}

}
void UCombatComponent::CrossOnBack(AActor* Gun) const
{
	const USkeletalMesh* Body = Character->GetMesh()->GetSkeletalMeshAsset();
	const USkeletalMeshSocket* Socket = Character->GetMesh()->GetSocketByName(FName("BackSocket"));
	const int32 Bone = Body && Socket ? Body->GetRefSkeleton().FindBoneIndex(Socket->BoneName) : INDEX_NONE;
	if (Bone == INDEX_NONE) return;
	// On the standing figure (it faces +Y, its right is -X): the mirror image of the way the first one hangs, a hand's breadth behind it
	FTransform Hangs = Socket->GetSocketLocalTransform() * FAnimationRuntime::GetComponentSpaceTransformRefPose(Body->GetRefSkeleton(), Bone);
	Hangs.SetScale3D(FVector::OneVector);
	auto Other = [](FVector Way) { Way.X = -Way.X; return Way; };
	const FQuat Turn = FRotationMatrix::MakeFromYZ(Other(Hangs.GetUnitAxis(EAxis::Y)), Other(Hangs.GetUnitAxis(EAxis::Z))).ToQuat();
	const FTransform There = FTransform(Turn, Other(Hangs.GetLocation()) - FVector(0.f, SecondGunOut, 0.f)).GetRelativeTransform(Hangs);
	Gun->SetActorRelativeLocation(There.GetLocation());
	Gun->SetActorRelativeRotation(There.GetRotation());
}
bool UCombatComponent::OnThigh(const FQuat& Turn, const FVector& Place, FTransform& Out, bool bLeft) const
{
	const USkeletalMesh* Body = Character && Character->GetMesh() ? Character->GetMesh()->GetSkeletalMeshAsset() : nullptr;
	const int32 Bone = Body ? Body->GetRefSkeleton().FindBoneIndex(bLeft ? TEXT("thigh_l") : TEXT("thigh_r")) : INDEX_NONE;
	if (Bone == INDEX_NONE) return false;
	// Placed on the standing figure (it faces +Y, its right is -X); from there it moves with the leg
	const FTransform Leg = FAnimationRuntime::GetComponentSpaceTransformRefPose(Body->GetRefSkeleton(), Bone);
	const FQuat Tilt = FQuat(FVector::YAxisVector, FMath::DegreesToRadians(bLeft ? -HolsterTilt.Y : HolsterTilt.Y)) * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-HolsterTilt.X));
	Out = FTransform(Tilt * Turn, Leg.GetLocation() + FVector(bLeft ? Place.X : -Place.X, Place.Y, Place.Z)).GetRelativeTransform(Leg);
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
	// Clothes with a picture of their own have a holster that is cut for it
	const FTeamLook* Look = Character->GetWornLook(Character->GetLookTeam());
	UStaticMesh* Case = Look && Look->Holster ? Look->Holster.Get() : HolsterMesh.Get();
	if (Holster->GetStaticMesh() != Case) Holster->SetStaticMesh(Case);
	if (Holster->GetMaterial(0) != Body->GetMaterial(0)) Holster->SetMaterial(0, Body->GetMaterial(0));
	const AWeapon* Big = SecondaryWeapon && SecondaryWeapon->GetWeaponType() == EWeaponType::EWT_SMG ? SecondaryWeapon : (Character->IsClimbing() || Character->IsUsingBomb() || (KnifeOut() && !GoesOnThigh(SecondaryWeapon))) && EquippedWeapon && EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SMG ? EquippedWeapon : nullptr;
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
bool UCombatComponent::KnifeOut() const
{
	const UKnifeComponent* Knife = Character ? Character->GetKnife() : nullptr;
	return Knife && Knife->IsOut();
}
void UCombatComponent::TurnGuns()
{
	if (Character == nullptr || !IsValid(EquippedWeapon) || !IsValid(SecondaryWeapon)) return;
	Swap(EquippedWeapon, SecondaryWeapon);
	EquippedWeapon->SetWeaponState(EWeaponState::EWS_Equipped);
	SecondaryWeapon->SetWeaponState(EWeaponState::EWS_EquippedSecondary);
	AttachActorToBackPack(SecondaryWeapon);
	AttachActorToRightHand(EquippedWeapon);
	if (Character->HasAuthority()) UpdateCarriedAmmo();
	else if (const int32* Last = LastCarried.Find(EquippedWeapon->GetWeaponType())) CarriedAmmo = *Last;
	EquippedWeapon->SetHudAmmo();
}
bool UCombatComponent::IsLettingGo() const
{
	return LettingGo.IsValid() && LettingGo.Get() == EquippedWeapon && GetWorld()->GetTimeSeconds() < LetGoUntil;
}
bool UCombatComponent::CanDropWeapon() const
{
	if (Character == nullptr || !IsValid(EquippedWeapon) || EquippedWeapon->GetWeaponType() == EWeaponType::EWT_Flag || KnifeOut() || bHoldingTheFlag || bGrenadeHeld) return false;
	if (Character->IsElimed() || Character->AreHandsLocked() || Character->AreHandsBusy() || Character->IsOnLadderState()) return false;
	return CombatState == ECombatState::ECS_Unoccupied || CombatState == ECombatState::ECS_Reloading;
}
void UCombatComponent::DropWeapon()
{
	if (!CanDropWeapon() || !Character->IsLocallyControlled() || IsLettingGo()) return;
	Character->StopInspect();
	FireButtonPressed(false);
	SetAiming(false);
	CancelReload();
	if (Character->HasAuthority()) { LetGo(); return; }
	LettingGo = EquippedWeapon;
	LetGoUntil = GetWorld()->GetTimeSeconds() + 1.0;
	ServerDropWeapon(EquippedWeapon);
}
void UCombatComponent::ServerDropWeapon_Implementation(AWeapon* Gun)
{
	SettleReload(false);
	if (Gun == nullptr || Gun != EquippedWeapon || !CanDropWeapon()) return;
	if (CombatState == ECombatState::ECS_Reloading) CancelReload();
	LetGo();
}
void UCombatComponent::LetGo()
{
	AWeapon* Gun = EquippedWeapon;
	// A starting pistol goes with its owner. On the ground it is a gun like any other: it lies there as long as every dropped one, then it is gone.
	// None comes back in its place, that is for guns of the map
	Gun->bDestroyWeapon = false;
	EquippedWeapon = nullptr;
	Gun->Dropped();
	// Thrown where they look, as one hands it to a mate, not let fall on the own feet
	{
		const FRotator Aim = Character->GetBaseAimRotation();
		const FVector Eye = Character->GetPawnViewLocation(), Way = Aim.Vector(), Side = FRotationMatrix(Aim).GetUnitAxis(EAxis::Y);
		const FVector At = Eye + Way * 45. + Side * 14. - FVector(0., 0., 22.);
		FHitResult Wall;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(ThrowGun), false, Character);
		Params.AddIgnoredActor(Gun);
		const bool bRoom = !GetWorld()->SweepSingleByChannel(Wall, Eye, At, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(16.f), Params);
		Gun->Throw(bRoom ? At : Eye - FVector(0., 0., 30.), Way * (bRoom ? 480. : 120.) + FVector(0., 0., 170.) + Character->GetVelocity() * 0.8, Side * -190. + FVector(0., 0., FMath::FRandRange(-90., 90.)));
	}
	if (!IsValid(SecondaryWeapon))
	{
		SecondaryWeapon = nullptr;
		if (UKnifeComponent* Knife = Character->GetKnife()) Knife->Force(true);
		return;
	}
	EquippedWeapon = SecondaryWeapon;
	SecondaryWeapon = nullptr;
	FinishSwapWeapons();
	if (Character->IsLocallyControlled()) ReadyTrigger(KnifeRules::GunReady);
}
bool UCombatComponent::IsSwapping() const
{
	return CombatState == ECombatState::ECS_SwapingWeapons || (Character && Character->IsPlayingSwap());
}
void UCombatComponent::StartSwapClock(const UAnimMontage& Clip, float Rate)
{
	if (Character == nullptr || !(Character->HasAuthority() || Character->IsLocallyControlled())) return;
	bSwapAttachDone = false;
	float Attach = Clip.GetPlayLength() * 0.5f, End = Clip.GetPlayLength();
	for (const FAnimNotifyEvent& Event : Clip.Notifies)
	{
		const FString Name = Event.NotifyName.ToString();
		if (Name.Contains(TEXT("Attach"))) Attach = Event.GetTriggerTime();
		else if (Name.Contains(TEXT("Finish"))) End = Event.GetTriggerTime();
	}
	Rate *= Clip.RateScale;   // the clip has a pace of its own on top
	// A blink behind the clip's own marks: normally those come first and there is nothing left to do
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.SetTimer(SwapAttachTimer, FTimerDelegate::CreateUObject(this, &UCombatComponent::SwapIsDue, false), Attach / FMath::Max(Rate, 0.1f) + 0.05f, false);
	Timers.SetTimer(SwapEndTimer, FTimerDelegate::CreateUObject(this, &UCombatComponent::SwapIsDue, true), End / FMath::Max(Rate, 0.1f) + 0.05f, false);
}
void UCombatComponent::SwapIsDue(bool bEnd)
{
	if (Character == nullptr || Character->IsElimed() || CombatState != ECombatState::ECS_SwapingWeapons) return;
	UE_LOG(LogTemp, Verbose, TEXT("[Swap] by the clock, end %d attached %d clip %d"), bEnd, bSwapAttachDone, Character->IsPlayingSwap());
	if (!bSwapAttachDone) FinishSwapWeapons();
	if (bEnd) FinishSwap();
}
void UCombatComponent::FreeStuckHands()
{
	if (Character == nullptr || Character->IsElimed() || !(Character->HasAuthority() || Character->IsLocallyControlled())) return;
	const bool bBusy = CombatState != ECombatState::ECS_Unoccupied || bLocallyReloading;
	// A grenade in the hand waits for its button, and has its own limit; a reload with its clock running ends by that
	const bool bWaits = bBusy && !bGrenadeHeld && ReloadDueAt <= 0.0 && !Character->HasHandsClip();
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bWaits) { HandsWaitSince = -1.f; return; }
	if (HandsWaitSince < 0.f) HandsWaitSince = Now;
	if (Now - HandsWaitSince < 1.5f) return;   // well behind the swap's own clock and the grenade's
	HandsWaitSince = -1.f;
	UE_LOG(LogTemp, Warning, TEXT("[Hands] %s was stuck in state %d, set free"), *GetNameSafe(Character), (int32)CombatState);
	if (CombatState == ECombatState::ECS_SwapingWeapons) FinishSwap();
	else if (CombatState == ECombatState::ECS_ThrowingGernade)
	{
		if (Character->HasAuthority()) CancelGrenade(); else ClientCancelGrenade_Implementation();
		CombatState = ECombatState::ECS_Unoccupied;
		AttachActorToRightHand(EquippedWeapon);
	}
	else
	{
		bLocallyReloading = false;
		CombatState = ECombatState::ECS_Unoccupied;
		ReloadEmptyWeapon();
	}
}
void UCombatComponent::WaitForSwap()
{
	if (Character == nullptr || Character->GetWorldTimerManager().IsTimerActive(SwapWaitTimer)) return;
	SwapWaitUntil = GetWorld()->GetTimeSeconds() + 2.f;
	Character->GetWorldTimerManager().SetTimer(SwapWaitTimer, this, &UCombatComponent::ReloadAfterSwap, 0.03f, true);
}
void UCombatComponent::ReloadAfterSwap()
{
	const bool bLate = GetWorld()->GetTimeSeconds() > SwapWaitUntil;
	if (Character == nullptr || (IsSwapping() && !bLate)) return;
	Character->GetWorldTimerManager().ClearTimer(SwapWaitTimer);
	const bool bAsked = bReloadAfterSwap;
	bReloadAfterSwap = false;
	UE_LOG(LogTemp, Verbose, TEXT("[Swap] %s is up, reload asked %d empty %d late %d"), *GetNameSafe(EquippedWeapon), bAsked, EquippedWeapon && EquippedWeapon->IsEmpty(), bLate);
	if (!Character->IsElimed() && EquippedWeapon && (bAsked || EquippedWeapon->IsEmpty())) StartReload();
}
void UCombatComponent::Reload()
{
	if (KnifeOut()) return;
	// Drawing a gun comes first: the reload follows as soon as it is up
	if (IsSwapping()) { bReloadAfterSwap = true; WaitForSwap(); }
	else StartReload();
}
void UCombatComponent::StartReload()
{
	if (CarriedAmmo > 0 && CombatState == ECombatState::ECS_Unoccupied && EquippedWeapon && !EquippedWeapon->IsFull() && !bLocallyReloading && !KnifeOut() && !IsLettingGo())
	{
		ServerReload();
		HandleReload();
		bLocallyReloading = true;
		if (Character && !Character->HasAuthority()) CombatState = ECombatState::ECS_Reloading;   // see PostNetReceive
	}
}
float UCombatComponent::ReloadTime(const UAnimMontage& Clip, AWeapon& Gun, bool bEmpty)
{
	// Up to the mark that says the magazine is in; the sniper's lies in a part of the clip behind its own
	float Wait = 0.f;
	bool bFound = false;
	int32 Section = Clip.GetSectionIndex(AShooterCharacter::ReloadSectionOf(Gun));
	if (Gun.LoadsShells() && Clip.CompositeSections.IsValidIndex(Section))
	{
		float From = 0.f, To = 0.f, First = TNumericLimits<float>::Max(), Second = TNumericLimits<float>::Max();
		Clip.GetSectionStartAndEndTime(Section, From, To);
		for (const FAnimNotifyEvent& Event : Clip.Notifies)
		{
			const float At = Event.GetTriggerTime();
			if (At < From || At >= To || !Event.NotifyName.ToString().Contains(TEXT("Shell"))) continue;
			if (At < First) { Second = First; First = At; }
			else Second = FMath::Min(Second, At);
		}
		if (Second < To) return (First - From + (Second - First) * FMath::Max(Gun.GetMagCapacity() - 1, 0)) / FMath::Max(Clip.RateScale, 0.1f);
	}
	for (int32 Part = 0; Part < 3 && !bFound && Clip.CompositeSections.IsValidIndex(Section); ++Part)
	{
		float From = 0.f, To = 0.f;
		Clip.GetSectionStartAndEndTime(Section, From, To);
		float End = To;
		for (const FAnimNotifyEvent& Event : Clip.Notifies)
		{
			const float At = Event.GetTriggerTime();
			if (At < From || At >= To || !Event.NotifyName.ToString().Contains(TEXT("Finish"))) continue;
			End = FMath::Min(End, At);
			bFound = true;
		}
		Wait += End - From;
		Section = Clip.GetSectionIndex(Clip.CompositeSections[Section].NextSectionName);
	}
	if (bEmpty) Wait = FMath::Max(Wait, Gun.GetRackDone());
	return Wait / FMath::Max(Clip.RateScale, 0.1f);
}

void UCombatComponent::StartReloadClock()
{
	StopReloadClock();
	ReloadingGun = EquippedWeapon;
	ReloadBegan = GetWorld()->GetTimeSeconds();
	const UAnimMontage* Clip = Character ? Character->GetReloadMontage() : nullptr;
	if (Clip == nullptr || EquippedWeapon == nullptr || EquippedWeapon->GetWeaponType() == EWeaponType::EWT_ShotGun || !(Character->HasAuthority() || Character->IsLocallyControlled())) return;
	// A shot fired between the magazine and the bolt broke the hand off halfway to the handle
	const float Marked = ReloadTime(*Clip, *EquippedWeapon);
	float Wait = ReloadTime(*Clip, *EquippedWeapon, EquippedWeapon->IsEmpty());
	bReloadHeld = Wait > Marked + 0.01f;
	if (Wait <= 0.f) return;
	Wait /= FMath::Max(EquippedWeapon->ReloadSpeed, 0.1f);
	ReloadDueAt = GetWorld()->GetTimeSeconds() + Wait;
	GetWorld()->GetTimerManager().SetTimer(ReloadTimer, this, &UCombatComponent::ReloadIsDue, Wait + 0.05f, false);   // a blink behind the mark: normally that comes first
}
void UCombatComponent::StopReloadClock()
{
	ReloadDueAt = 0.0;
	bReloadHeld = false;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ReloadTimer);
}
void UCombatComponent::ReloadIsDue()
{
	ReloadDueAt = 0.0;
	if (Character == nullptr || Character->IsElimed() || (CombatState != ECombatState::ECS_Reloading && !bLocallyReloading)) return;
	UE_LOG(LogTemp, Verbose, TEXT("[Reload] %s by the clock"), *GetNameSafe(EquippedWeapon));
	FinishReloading();
}
void UCombatComponent::ServerReload_Implementation()
{
	if (Character == nullptr || EquippedWeapon == nullptr || KnifeOut()) return;
	SettleReload(false);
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
		StartReloadClock();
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
	if (CombatState != ECombatState::ECS_Unoccupied || Gerandes == 0) return;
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
	SettleReload(true);
	if (Character == nullptr || Gerandes <= 0 || CombatState != ECombatState::ECS_Unoccupied ||
		bHoldingTheFlag || Character->IsElimed() || Character->getDisabledGameplay())
	{
		if (Character && !Character->IsLocallyControlled()) ClientCancelGrenade();
		return;
	}
	if (UKnifeComponent* Knife = Character->GetKnife()) Knife->StowNow();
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

void UCombatComponent::PreNetReceive()
{
	Super::PreNetReceive();
	OwnState = CombatState;
}
void UCombatComponent::PostNetReceive()
{
	Super::PostNetReceive();
	// Before any OnRep runs: a gun handed over in the middle of a reload came in the same packet, ended the reload and got it back a line later
	if (Character && Character->IsLocallyControlled() && !Character->HasAuthority()) CombatState = OwnState;
}
void UCombatComponent::OnRep_CombatState(ECombatState Before)
{
	// The player's own hands are led from here: every swap, reload and throw begins and ends on this machine first. What the server says of them
	// is a trip old. It kept the trigger locked for that long after each reload, and could lock a gun again that was just up. PostNetReceive has
	// put the own state back already
	if (Character && Character->IsLocallyControlled()) return;
	switch (CombatState)
	{
	case ECombatState::ECS_Unoccupied:
		// Remote view of a grenade thrown on release: cut the throw montage short like the owner did.
		if (Character && !Character->IsLocallyControlled() && bGrenadeHeld)
		{
			bGrenadeHeld = false;
			Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
			Character->StopGrenadeMontage();
			ShowAttachedGernade(false);
			AttachActorToRightHand(EquippedWeapon);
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
	if (SearchShop::IsHere(GetWorld()))
	{
		// The other kind comes forward if there is any; the server says so
		if (OtherTactical <= 0 || Character == nullptr) return;
		if (!Character->HasAuthority()) { ServerSetFlash(bNew); return; }
		Swap(SmokeGerandes, OtherTactical);
		bFlash = bNew;
		UpdateHudSmokeGerandes();
		return;
	}
	bFlash = bNew;
	if (Character && !Character->HasAuthority()) ServerSetFlash(bNew);
}

void UCombatComponent::ServerSetFlash_Implementation(bool bNew)
{
	if (SearchShop::IsHere(GetWorld())) SetFlash(bNew);
	else if (CombatState != ECombatState::ECS_ThrowingGernade) bFlash = bNew;
}

void UCombatComponent::SwitchTactical()
{
	if (SearchShop::IsHere(GetWorld()))
	{
		if (OtherTactical <= 0) return;
		SetFlash(!bFlash);
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Cook_Tick"));
		return;
	}
	const bool bWas = bFlash;
	SetFlash(!bFlash);
	if (bWas == bFlash) return;
	TacticalChanged = FPlatformTime::Seconds();
	if (!UPlayerGuns::HasClasses(Cast<APlayerController>(Character->GetController()))) ShooterBindings::SetFlag(TEXT("UseFlash"), bFlash);   // a class brings its own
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
	// A reload cut short still reports its end while it fades: that must not fill the gun being drawn, nor end the swap
	if (Character == nullptr || CombatState == ECombatState::ECS_SwapingWeapons || WasJustCut()) return;
	if (bReloadHeld && ReloadDueAt > 0.0 && GetWorld()->GetTimeSeconds() < ReloadDueAt) return;
	// Once per reload: the mark in the clip and the clock both come here, and a remote player's next shot may have ended it already
	if (Character->HasAuthority() ? CombatState != ECombatState::ECS_Reloading : Character->IsLocallyControlled() && !bLocallyReloading) return;
	UE_LOG(LogTemp, Verbose, TEXT("[Reload] %s of %s is in after %.3f s, clock left %.2f"), *GetNameSafe(EquippedWeapon), *GetNameSafe(Character), GetWorld()->GetTimeSeconds() - ReloadBegan, ReloadDueAt > 0.0 ? ReloadDueAt - GetWorld()->GetTimeSeconds() : 0.0);
	StopReloadClock();
	bLocallyReloading = false;
	if(Character->HasAuthority())
	{
		CombatState = ECombatState::ECS_Unoccupied;
		UpdateAmmoValues();
	}
	else if (Character->IsLocallyControlled())
	{
		CombatState = ECombatState::ECS_Unoccupied;
		// The rounds are in as well: the server does the same sum in this moment, and its word on it takes a trip. Shells were counted one by one
		if (EquippedWeapon && EquippedWeapon->GetWeaponType() != EWeaponType::EWT_ShotGun)
		{
			const int32 Rounds = FMath::Clamp(EquippedWeapon->GetMagCapacity() - EquippedWeapon->GetAmmo(), 0, FMath::Max(CarriedAmmo, 0));
			EquippedWeapon->PredictAmmo(Rounds);
			CarriedAmmo -= Rounds;
			Controller = Controller == nullptr ? Cast<AShooterPlayerController>(Character->Controller) : Controller;
			if (Controller) Controller->SetHudCarriedAmmo(CarriedAmmo);
		}
	}
	if(bFireButtonPressed)
	{
		Fire();
	}
	else TryWaitingShot();
}
void UCombatComponent::FinishSwap()
{
	// A clip that was cut short still reports its end while it fades. By then the hands may be loading: that must not end as well
	if (Character && CombatState != ECombatState::ECS_SwapingWeapons && (Character->HasAuthority() || Character->IsLocallyControlled()))
	{
		Character->bFinishedSwaping = true;
		return;
	}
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
	if (Character && Character->IsLocallyControlled())
	{
		ReadyTrigger();
		TryWaitingShot();
	}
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
	TryWaitingShot();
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
	if (CombatState != ECombatState::ECS_Unoccupied) return;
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
	SettleReload(true);
	if (Character == nullptr || SmokeGerandes <= 0 || CombatState != ECombatState::ECS_Unoccupied ||
		bHoldingTheFlag || Character->IsElimed() || Character->getDisabledGameplay())
	{
		if (Character && !Character->IsLocallyControlled()) ClientCancelGrenade();
		return;
	}
	if (UKnifeComponent* Knife = Character->GetKnife()) Knife->StowNow();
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
	if (EquippedWeapon == nullptr || KnifeOut() || IsLettingGo()) return false;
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
	if (EquippedWeapon && Character->IsLocallyControlled())
	{
		const EWeaponType Type = EquippedWeapon->GetWeaponType();
		LastCarried.Add(Type, CarriedAmmo);
		UE_LOG(LogTemp, Verbose, TEXT("[Ammo] the server says %d, %d early"), CarriedAmmo, EarlyAmmo.Num());
		// A number from before the server saw the owner at the box: the rounds stay counted in. Any other has them in it
		for (int32 i = EarlyAmmo.Num() - 1; i >= 0; --i)
		{
			if (EarlyAmmo[i].From.IsValid() && EarlyAmmo[i].Type == Type && CarriedAmmo <= EarlyAmmo[i].Before) CarriedAmmo = FMath::Min(CarriedAmmo + EarlyAmmo[i].Added, MaxCarriedAmmo);
			else EarlyAmmo.RemoveAt(i);
		}
	}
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
	CarriedAmmoMap.Emplace(EWeaponType::EWT_Marksman, StartingMarksmanAmmo);
	CarriedAmmoMap.Emplace(EWeaponType::EWT_GranadeLuncher, StartingGranadeLuncherAmmo);
}

// ==================== GRENADE TRAJECTORY SYSTEM ====================

void UCombatComponent::GrenadeButtonPressed()
{
	if (!Character || !Character->IsLocallyControlled()) return;
	if (Gerandes <= 0) return;
	if (CombatState != ECombatState::ECS_Unoccupied) return;   // without a gun as well
	if (bHoldingTheFlag || bLocallyReloading) return;
	if (Character->IsElimed() || Character->getDisabledGameplay()) return;

	if (UKnifeComponent* Knife = Character->GetKnife()) Knife->StowNow();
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
	if (CombatState != ECombatState::ECS_Unoccupied) return;   // without a gun as well
	if (bHoldingTheFlag || bLocallyReloading) return;
	if (Character->IsElimed() || Character->getDisabledGameplay()) return;

	if (UKnifeComponent* Knife = Character->GetKnife()) Knife->StowNow();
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
	GrenadePressedAt = GetWorld()->GetTimeSeconds();
	Character->GetWorldTimerManager().ClearTimer(GrenadeTapTimer);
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
	const float Early = MinGrenadeHoldTime - (GetWorld()->GetTimeSeconds() - GrenadePressedAt);
	if (Early > 0.01f)
	{
		Character->GetWorldTimerManager().SetTimer(GrenadeTapTimer, this, &UCombatComponent::ReleaseGrenade, Early, false);
		return;
	}
	Character->GetWorldTimerManager().ClearTimer(GrenadeTapTimer);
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
		ServerReleaseGrenade(HitTarget);   // first: what the free hands do next must not get there before it
		FinishGrenadeThrow(); // predict locally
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

void UCombatComponent::DropLiveGrenade()
{
	// The pin is out: whoever is hit now lets it fall, and it goes off when its time is up. A smoke or flash has no such time and stays unused
	if (Character == nullptr || !Character->HasAuthority() || bLiveGrenadeFell || bGrenadeLaunched || bThrowingSmokeGernade || CombatState != ECombatState::ECS_ThrowingGernade) return;
	const UStaticMeshComponent* Hand = Character->GetAttachedGernade();
	UWorld* World = GetWorld();
	if (World == nullptr || GernadeClass == nullptr || Hand == nullptr) return;
	const FVector Chest = Character->GetActorLocation() + FVector(0.f, 0.f, 30.f);
	FVector From = Hand->GetComponentLocation();
	if (FVector::DistSquared(From, Chest) > FMath::Square(120.f)) From = Chest;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LiveGrenade), true, Character);
	Params.AddIgnoredActor(EquippedWeapon);
	FHitResult Wall;
	if (World->LineTraceSingleByChannel(Wall, Chest, From, ECC_Visibility, Params)) From = Wall.Location + (Chest - Wall.Location).GetSafeNormal() * 12.f;   // a hand can be in a wall
	const FTransform At(FRotator(0.f, Character->GetActorRotation().Yaw, 0.f), From);
	AProjectile* Grenade = World->SpawnActorDeferred<AProjectile>(GernadeClass, At, Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (Grenade == nullptr) return;
	Grenade->SetFuse(FMath::Max(GetFragFuseLeft(), 0.05f));
	// Out of the fingers, not thrown: a little of the way they were running
	if (AProjectileGranade* Frag = Cast<AProjectileGranade>(Grenade)) Frag->Falls = Character->GetVelocity().GetClampedToMaxSize(500.f) * 0.35f + Character->GetActorForwardVector() * 40.f + FVector(0.f, 0.f, 30.f);
	Grenade->FinishSpawning(At);
	Grenade->ForceNetUpdate();
	bLiveGrenadeFell = true;
	UE_LOG(LogTemp, Verbose, TEXT("[Throw] %s dies with a live grenade in the hand, %.2f s left"), *GetNameSafe(Character), GetFragFuseLeft());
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
		Character->GetWorldTimerManager().ClearTimer(GrenadeTapTimer);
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
	Character->GetWorldTimerManager().ClearTimer(GrenadeTapTimer);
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
			if (!bLiveGrenadeFell) RefundGrenade(bThrowingSmokeGernade);
			if (CombatState == ECombatState::ECS_ThrowingGernade)
			{
				CombatState = ECombatState::ECS_Unoccupied;
			}
		}
		else if (Character->IsLocallyControlled() && CombatState == ECombatState::ECS_ThrowingGernade) CombatState = ECombatState::ECS_Unoccupied;
	}
	bGrenadeHeld = false;
	bGrenadeLaunched = false;
	bLiveGrenadeFell = false;
	bThrowingSmokeGernade = false;
}

void UCombatComponent::FinishGrenadeThrow()
{
	if (Character)
	{
		Character->GetWorldTimerManager().ClearTimer(GrenadeMaxHoldTimer);
		Character->GetWorldTimerManager().ClearTimer(GrenadeHoldTimer);
		Character->GetWorldTimerManager().ClearTimer(GrenadeTapTimer);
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

	// One hairline that grows out of nothing at the hand, and a small ring where it lands. As thick on screen near and far.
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

	const FLinearColor White = bSmoke ? FLinearColor(0.80f, 0.92f, 1.f) : FLinearColor(1.f, 0.97f, 0.92f);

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

	const float StartClear = FMath::Min(45.f, Total * 0.2f);          // keep the hand clear
	const float Step = FMath::Max((Total - StartClear) / 36.f, 12.f);   // shorter than a pixel far away, the pieces look like beads
	for (float S = StartClear; S < Total - 1.f; S += Step)
	{
		const float Alpha = 0.75f * FMath::SmoothStep(0.f, 0.45f, (S - StartClear) / (Total - StartClear));
		if (Alpha < 0.03f) continue;
		LineBatcher->DrawLine(PointAt(S), PointAt(S + Step), White.CopyWithNewOpacity(Alpha), SDPG_World, Thin(PointAt(S), ThrowLinePixels), 0.f);
	}

	UE_LOG(LogTemp, VeryVerbose, TEXT("[Throw] lands at %s on %s"), *PathPoints.Last().ToCompactString(), *GetNameSafe(Landing.GetActor()));
	if (!bHit) return;

	// Where it lands: a small ring lying on the surface, as big on screen near and far
	const FVector Normal = Landing.ImpactNormal.GetSafeNormal(KINDA_SMALL_NUMBER, FVector::UpVector);
	const FVector Center = Landing.ImpactPoint + Normal * 3.f;
	FVector AxisX, AxisY;
	Normal.FindBestAxisVectors(AxisX, AxisY);
	const float Radius = FMath::Clamp(Thin(Center, 13.f), 8.f, 60.f);
	constexpr int32 Sides = 28;
	FVector Last = Center + AxisX * Radius;
	for (int32 k = 1; k <= Sides; ++k)
	{
		const float Angle = k * UE_TWO_PI / Sides;
		const FVector Next = Center + (AxisX * FMath::Cos(Angle) + AxisY * FMath::Sin(Angle)) * Radius;
		LineBatcher->DrawLine(Last, Next, White.CopyWithNewOpacity(0.7f), SDPG_World, Thin(Next, ThrowRingPixels), 0.f);
		Last = Next;
	}
}

void UCombatComponent::RaiseSights(float DeltaTime)
{
	const float Before = GetAimedShare();
	if (bAiming && AimPressedAt == 0.) AimPressedAt = GetWorld()->GetTimeSeconds() - DeltaTime;
	if (!bAiming) AimPressedAt = 0.;
	AimUp = FMath::FInterpTo(AimUp, bAiming ? 1.f : 0.f, DeltaTime, 16.f * (EquippedWeapon ? EquippedWeapon->GetAimSpeed() : 1.f));   // the arms' own pace, FirstPersonRigComponent
	if (bAiming && Before < 1.f && GetAimedShare() >= 1.f) UE_LOG(LogTemp, Verbose, TEXT("[Aim] %s up after %.3f s"), *GetNameSafe(EquippedWeapon), GetWorld()->GetTimeSeconds() - AimPressedAt);
}

float UCombatComponent::GetAimedShare() const
{
	// Bots wait for their sights by themselves (BotBrainAiming)
	return !bAiming ? 0.f : IsHumanControlled() ? FMath::Min(AimUp / 0.88f, 1.f) : 1.f;
}

float UCombatComponent::GetCurrentSpreadDeg() const
{
	const float Share = GetAimedShare();
	return Share <= 0.f ? GetSpreadDeg(false) : Share >= 1.f ? GetSpreadDeg(true) : FMath::Lerp(GetSpreadDeg(false), GetSpreadDeg(true), Share);
}

float UCombatComponent::GetAirShare() const
{
	const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (Move == nullptr) return 0.f;
	if (!IsHumanControlled()) return Move->IsFalling() ? 1.f : 0.f;
	return Move->IsFalling() && Move->Velocity.Z > 150.f ? 1.f : AirShare;   // off the ground by a jump: from the first moment
}

void UCombatComponent::UpdateAirShare(float DeltaTime)
{
	const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	if (Move == nullptr) return;
	const bool bAir = Move->IsFalling();
	AirTime = bAir ? AirTime + DeltaTime : 0.f;
	if (bAir && Move->Velocity.Z > 150.f) AirShare = 1.f;
	// A kerb or a stair is no jump: walking off something counts after a moment
	else if (bAir) AirShare = FMath::Max(AirShare, FMath::Clamp((AirTime - 0.12f) / 0.15f, 0.f, 1.f));
	else AirShare = FMath::Max(0.f, AirShare - DeltaTime / (EquippedWeapon ? EquippedWeapon->GetLandingTime() : 0.2f));
}

float UCombatComponent::GetSpreadDeg(bool bAimed) const
{
	if (EquippedWeapon == nullptr || Character == nullptr) return 0.f;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	float Penalty = EquippedWeapon->GetBloomDeg(Now);
	if (const UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		const float RefSpeed = FMath::Max(Character->GetGroundMoveSpeed(false, false), 1.f);   // walk speed
		const float MoveAlpha = FMath::Clamp(Character->GetVelocity().Size2D() / RefSpeed, 0.f, 1.f);
		Penalty += EquippedWeapon->MoveSpreadDeg * MoveAlpha;
	}
	if (bAimed) Penalty *= EquippedWeapon->AimedPenaltyScale;
	// Sights do not help in the air. Bots keep their old share, they have an error of their own for it
	Penalty += EquippedWeapon->AirSpreadDeg * GetAirShare() * (!bAimed ? 1.f : IsHumanControlled() ? EquippedWeapon->GetAimedAirShare() : EquippedWeapon->AimedPenaltyScale);
	float Spread = EquippedWeapon->GetBaseSpreadDeg(bAimed) + Penalty;
	if (!bAimed && EquippedWeapon->bHasLaser && bLaserOn) Spread *= EquippedWeapon->LaserSpread;
	Spread *= EquippedWeapon->GetAttachSpread(bAimed);
	if (bAimed && !IsHumanControlled()) Spread += EquippedWeapon->BotAimedSpreadDeg;
	const UCharacterMovementComponent* CrouchMove = Character->GetCharacterMovement();
	if (Character->bIsCrouched && CrouchMove && CrouchMove->IsMovingOnGround() && !Character->IsSliding())
	{
		Spread *= CrouchSpreadScale;
	}
	return Spread;
}
