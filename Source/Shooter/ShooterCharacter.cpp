// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterCharacter.h"
#include "Shooter/Game/SoldierWardrobe.h"
#include "Components/PostProcessComponent.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Spawn/FallenBody.h"
#include "Shooter/Spawn/SpawnDrone.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/Input/TapHold.h"
#include "Shooter/Weapon/Projectile.h"
#include "Shooter/Weapon/ProjectileBullet.h"
#include "Sound/SoundAttenuation.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/WidgetComponent.h"
#include "Net/UnrealNetwork.h"
#include "Weapon.h"
#include "ShooterAnimInstance.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/BuffComponent.h"
#include "Shooter/ShooterComponent/DeathFallComponent.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/KismetMathLibrary.h"
#include "Shooter/Shooter.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "ShooterGameMode.h"
#include "TimerManager.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundCue.h"
#include "Components/AudioComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Components/boxComponent.h"
#include "Particles/ParticleSystemComponent.h"
#include "Shooter/ShooterComponent/LagCompensationComponent.h"
#include "OverheadWidget.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Shooter/ShooterComponent/InspectMoves.h"
#include "Misc/ScopeExit.h"
#include "Perception/AISense_Hearing.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Shooter/Game/MapSoldiers.h"

bool AShooterCharacter::bPrefersFirstPerson = false;

AShooterCharacter::AShooterCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UShooterMovementComponent>(ACharacter::CharacterMovementComponentName))
{

	PrimaryActorTick.bCanEverTick = true;

	// Default movement sounds (the Blueprint can override them)
	static ConstructorHelpers::FObjectFinder<USoundBase> FootstepFinder(TEXT("/Game/Sound/Footsteps/SCue_FS_Tile.SCue_FS_Tile"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideStartFinder(TEXT("/Game/Sound/Foley/S_Slide_Whoosh.S_Slide_Whoosh"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideScrapeFinder(TEXT("/Game/Sound/Foley/S_Slide_Whoosh.S_Slide_Whoosh"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideEndFinder(TEXT("/Game/Sound/Foley/SCue_Foley_Run.SCue_Foley_Run"));
	SprintFootstepSound = FootstepFinder.Object;
	static ConstructorHelpers::FClassFinder<AWeapon> GlockFinder(TEXT("/Game/BluePrints/Weapon/BP_Glock"));
	AttackerWeaponClass = GlockFinder.Class;
	SlideStartSound = nullptr; // the whoosh below is the slide sound
	SlideScrapeSound = SlideScrapeFinder.Object;
	SlideEndSound = SlideEndFinder.Object;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetMesh());
	CameraBoom->bUsePawnControlRotation = true;
	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	OverheadWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("OverheadWidget"));
	OverheadWidget->SetupAttachment(RootComponent); 

	Combat = CreateDefaultSubobject<UCombatComponent>(TEXT("CombatComponent"));
	Buff = CreateDefaultSubobject<UBuffComponent>(TEXT("BuffComponent"));
	Buff->SetIsReplicated(true);

	LagCompensation = CreateDefaultSubobject<ULagCompensationComponent>(TEXT("LagCompensation"));
	FirstPersonRig = CreateDefaultSubobject<UFirstPersonRigComponent>(TEXT("FirstPersonRig"));
	DeathFall = CreateDefaultSubobject<UDeathFallComponent>(TEXT("DeathFall"));
	Knife = CreateDefaultSubobject<UKnifeComponent>(TEXT("Knife"));

	GetCapsuleComponent()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECollisionResponse::ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Ignore);

	GetMesh()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Visibility, ECollisionResponse::ECR_Block);
	GetMesh()->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECollisionResponse::ECR_Ignore);
	GetMesh()->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Ignore);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetMesh()->SetReceivesDecals(false);   // site letters and bullet holes were painted over the body
	GetMesh()->SetCollisionObjectType(ECollisionChannel::ECC_Pawn);

	// Movement component settings
	GetCharacterMovement()->RotationRate = FRotator(0.f, 0.f, 850.f);
	GetCharacterMovement()->bUseControllerDesiredRotation = false;
	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
	// Glide over small seams / misaligned meshes instead of catching on them
	GetCharacterMovement()->bUseFlatBaseForFloorChecks = true;
	GetCharacterMovement()->MaxStepHeight = 50.f;
	GetCharacterMovement()->PerchRadiusThreshold = 8.f;

	// How other players glide between network updates. Measured with 45 ms lag, 15 ms jitter and 2% loss: Linear makes
	// them jump in about 20% of the frames, Exponential in 1-2%.
	GetCharacterMovement()->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
	GetCharacterMovement()->NetworkSimulatedSmoothLocationTime = 0.1f;
	GetCharacterMovement()->NetworkSimulatedSmoothRotationTime = 0.05f;
	GetCharacterMovement()->NetworkMaxSmoothUpdateDistance = 256.f;  // Increased from default 64
	GetCharacterMovement()->NetworkNoSmoothUpdateDistance = 512.f;   // Increased from default 128
	GetCharacterMovement()->ListenServerNetworkSimulatedSmoothLocationTime = 0.1f;   // only what the host sees; hits use the true position
	GetCharacterMovement()->ListenServerNetworkSimulatedSmoothRotationTime = 0.05f;

	TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	SetNetUpdateFrequency(66.f);
	SetMinNetUpdateFrequency(33.f);
	bAlwaysRelevant = true;   // the maps are longer than the default 150 m, beyond which players would vanish
	
	DesolveTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("DesolveTimelineComponent"));
	AttachedGernade = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GernadeMesh"));
	AttachedGernade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AttachedGernade->SetupAttachment(GetMesh(), FName("RightHandSocket"));
	MaskMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MaskMesh"));
	MaskMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MaskMesh->SetupAttachment(GetMesh(), FName("headSocket"));
	static ConstructorHelpers::FObjectFinderOptional<USoldierWardrobe> NewClothes(TEXT("/Game/BluePrints/Characters/Renovated/DA_Wardrobe"));
	Wardrobe = NewClothes.Get();
	MaskMesh->SetVisibility(true);

	//HitBoxies for server side rewind

	head = CreateDefaultSubobject<UBoxComponent>(TEXT("head"));
	head->SetupAttachment(GetMesh(), FName("head"));
	HitCollisionBoxies.Add(FName("head"), head);


	pelvis = CreateDefaultSubobject<UBoxComponent>(TEXT("pelvis"));
	pelvis->SetupAttachment(GetMesh(), FName("pelvis"));
	HitCollisionBoxies.Add(FName("pelvis"), pelvis);

	spine_02 = CreateDefaultSubobject<UBoxComponent>(TEXT("spine_02"));
	spine_02->SetupAttachment(GetMesh(), FName("spine_02"));
	HitCollisionBoxies.Add(FName("spine_02"), spine_02);

	spine_03 = CreateDefaultSubobject<UBoxComponent>(TEXT("spine_03"));
	spine_03->SetupAttachment(GetMesh(), FName("spine_03"));
	HitCollisionBoxies.Add(FName("spine_03"), spine_03);

	upperarm_l = CreateDefaultSubobject<UBoxComponent>(TEXT("upperarm_l"));
	upperarm_l->SetupAttachment(GetMesh(), FName("upperarm_l"));
	HitCollisionBoxies.Add(FName("upperarm_l"), upperarm_l);

	upperarm_r = CreateDefaultSubobject<UBoxComponent>(TEXT("upperarm_r"));
	upperarm_r->SetupAttachment(GetMesh(), FName("upperarm_r"));
	HitCollisionBoxies.Add(FName("upperarm_r"), upperarm_r);

	lowerarm_l = CreateDefaultSubobject<UBoxComponent>(TEXT("lowerarm_l"));
	lowerarm_l->SetupAttachment(GetMesh(), FName("lowerarm_l"));
	HitCollisionBoxies.Add(FName("lowerarm_l"), lowerarm_l);

	lowerarm_r = CreateDefaultSubobject<UBoxComponent>(TEXT("lowerarm_r"));
	lowerarm_r->SetupAttachment(GetMesh(), FName("lowerarm_r"));
	HitCollisionBoxies.Add(FName("lowerarm_r"), lowerarm_r);

	hand_l = CreateDefaultSubobject<UBoxComponent>(TEXT("hand_l"));
	hand_l->SetupAttachment(GetMesh(), FName("hand_l"));
	HitCollisionBoxies.Add(FName("hand_l"), hand_l);

	hand_r = CreateDefaultSubobject<UBoxComponent>(TEXT("hand_r"));
	hand_r->SetupAttachment(GetMesh(), FName("hand_r"));
	HitCollisionBoxies.Add(FName("hand_r"), hand_r);

	thigh_l = CreateDefaultSubobject<UBoxComponent>(TEXT("thigh_l"));
	thigh_l->SetupAttachment(GetMesh(), FName("thigh_l"));
	HitCollisionBoxies.Add(FName("thigh_l"), thigh_l);

	thigh_r = CreateDefaultSubobject<UBoxComponent>(TEXT("thigh_r"));
	thigh_r->SetupAttachment(GetMesh(), FName("thigh_r"));
	HitCollisionBoxies.Add(FName("thigh_r"), thigh_r);

	calf_l = CreateDefaultSubobject<UBoxComponent>(TEXT("calf_l"));
	calf_l->SetupAttachment(GetMesh(), FName("calf_l"));
	HitCollisionBoxies.Add(FName("calf_l"), calf_l);

	calf_r = CreateDefaultSubobject<UBoxComponent>(TEXT("calf_r"));
	calf_r->SetupAttachment(GetMesh(), FName("calf_r"));
	HitCollisionBoxies.Add(FName("calf_r"), calf_r);

	foot_l = CreateDefaultSubobject<UBoxComponent>(TEXT("foot_l"));
	foot_l->SetupAttachment(GetMesh(), FName("foot_l"));
	HitCollisionBoxies.Add(FName("foot_l"), foot_l);

	foot_r = CreateDefaultSubobject<UBoxComponent>(TEXT("foot_r"));
	foot_r->SetupAttachment(GetMesh(), FName("foot_r"));
	HitCollisionBoxies.Add(FName("foot_r"), foot_r);

	for (auto Box : HitCollisionBoxies)
	{
		if (Box.Value)
		{
			Box.Value->SetCollisionObjectType(ECC_HitBox);
			Box.Value->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
			Box.Value->SetCollisionResponseToChannel(ECC_HitBox, ECollisionResponse::ECR_Block);
			Box.Value->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECollisionResponse::ECR_Block);
			// Only the check of a hit turns them on, the head alone first. Left on, the first hit on any part counted as the head
			Box.Value->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}


void AShooterCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	
	DOREPLIFETIME_CONDITION(AShooterCharacter, OverlappingWeapon, COND_OwnerOnly);
	DOREPLIFETIME(AShooterCharacter, Health);
	DOREPLIFETIME(AShooterCharacter, bDisableGameplay);
	DOREPLIFETIME(AShooterCharacter, bUsingBomb);
	DOREPLIFETIME_CONDITION(AShooterCharacter, bIsSprinting, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AShooterCharacter, LeanWish, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AShooterCharacter, bSlideFx, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AShooterCharacter, bShoulderView, COND_SkipOwner);
	DOREPLIFETIME(AShooterCharacter, bLastDamageEnvironmental);
	DOREPLIFETIME(AShooterCharacter, ProtectedUntil);
}
void AShooterCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (Combat)
	{ 
		Combat->Character = this;
	}
	if (Buff)
	{
		Buff->Character = this;	
	}
	if (LagCompensation)
	{
		LagCompensation->Character = this;
		if (Controller)
		{
			LagCompensation->Controller = Cast<AShooterPlayerController>(Controller);
		}
	}
	
}

void AShooterCharacter::BeginPlay()
{
	Super::BeginPlay();
	// This name tag was there for everybody, enemies too. The match HUD marks the own team now (MatchHudMarks.cpp)
	if (OverheadWidget)
	{
		OverheadWidget->SetVisibility(false);
		OverheadWidget->SetHiddenInGame(true);
		OverheadWidget->SetComponentTickEnabled(false);
	}
	if (FollowCamera)
	{
		// The level's lens blur put everything close to the eye out of focus, the sights above all
		FollowCamera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
		FollowCamera->PostProcessSettings.DepthOfFieldFocalDistance = 0.f;
	}
	SpawnedAtTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	// One-time read (not gated on IsLocallyControlled: the controller may not be possessed yet on clients)
	RefreshMouseSensitivity();
	// The server's hit boxes ride the mesh bones. A listen server only refreshes bones for characters on the host's
	// screen, so boxes of off-screen players were left in an old pose and headshots failed to confirm.
	if (HasAuthority() && GetMesh())
	{
		GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
	// Invalidate change-driven visibility cache (PERF-002)
	LastCameraVisibilityMode = 255;
	bExtraSkelCompsCached = false;

	// Base value only (engine fallback); actual speed comes from UShooterMovementComponent::GetMaxSpeed, which the
	// crosshair spread also reads
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
	}

	UpdateHudHealth();
	GetMesh()->UnHideBoneByName(FName("neck_01"));

	// Start in third person with known-good camera values
	if (CameraBoom)
	{
		CameraBoom->TargetArmLength = 300.f;
		CameraBoom->SocketOffset    = FVector(0.f, 100.f, 50.f);
	}
	// Human-only (bots are locally controlled on the server, T-0018)
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		inFirst = false;
		SetFirstPersonBodyVisibility(false);
		if (MaskMesh) MaskMesh->SetVisibility(false);
	}

	if (HasAuthority())
	{
		OnTakeAnyDamage.AddDynamic(this, &AShooterCharacter::RecieveDamage);
	}
	StartingAimRotation = FRotator(0.f, GetActorRotation().Yaw, 0.f);
	if (!bOnStage) ASpawnDrone::Send(this);
	if (ElimBotSoundSpawn && !bOnStage)
	{
		UGameplayStatics::SpawnSoundAtLocation(
			this,
			ElimBotSoundSpawn,
			GetActorLocation(),
			FRotator::ZeroRotator,
			0.3f
		);
	}
	// Every machine shows it from the combat state; the Blueprint also had the mesh sent over, which came in between
	if (AttachedGernade && HasAuthority()) AttachedGernade->SetIsReplicated(false);
	if (AttachedGernade)
	{
		AttachedGernade->SetVisibility(false);
	}
	SpawnDefaultWeapon();
	UpdateHudAmmo();
	// Everybody starts over the shoulder; Tick gives a player who left in first person that view back
	Changefov = false;
	inFirst = false;
	IntializedHud = false;
}
bool AShooterCharacter::IsPlayerControlled() const
{
	return Super::IsPlayerControlled() || (GetPlayerState() == nullptr && Cast<APlayerController>(Controller) != nullptr);
}

bool AShooterCharacter::GetVisibleSpot(const FVector& From, const AActor* Observer, FVector& OutSpot, bool bHeadFirst, float ClearNeeded) const
{
	if (GetWorld() == nullptr || GetCapsuleComponent() == nullptr) return false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BodySpot), true, this);
	TArray<AActor*> Own;
	GetAttachedActors(Own);
	Params.AddIgnoredActors(Own);
	if (Observer)
	{
		Params.AddIgnoredActor(Observer);
		Observer->GetAttachedActors(Own);
		Params.AddIgnoredActors(Own);
	}
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const float Heights[] = { bHeadFirst ? 0.8f : 0.45f, bHeadFirst ? 0.45f : 0.8f, 0.f, -0.5f };
	for (const float Height : Heights)
	{
		const FVector Spot = GetActorLocation() + FVector(0.f, 0.f, Half * Height);
		if (!GetWorld()->LineTraceTestByChannel(From, Spot, ECC_Visibility, Params) && ASmokeCloud::ClearView(GetWorld(), From, Spot) >= ClearNeeded)
		{
			OutSpot = Spot;
			return true;
		}
	}
	return false;
}

UAISense_Sight::EVisibilityResult AShooterCharacter::CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation, int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength, int32* UserData, const FOnPendingVisibilityQueryProcessedDelegate* Delegate)
{
	OutNumberOfLoSChecksPerformed = 2;
	OutNumberOfAsyncLosCheckRequested = 0;
	const bool bSeen = GetVisibleSpot(Context.ObserverLocation, Context.IgnoreActor, OutSeenLocation);
	OutSightStrength = bSeen ? 1.f : 0.f;
	return bSeen ? UAISense_Sight::EVisibilityResult::Visible : UAISense_Sight::EVisibilityResult::NotVisible;
}

void AShooterCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	if (Combat) Combat->RefreshLocalControl();
}

void AShooterCharacter::OnRep_Controller()
{
	Super::OnRep_Controller();
	if (Combat) Combat->RefreshLocalControl();
}

void AShooterCharacter::UpdateHudHealth()
{
	PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(Controller) : PlayerController;
	if (PlayerController)
	{
		// Health bar removed - commented out
		// PlayerController->SetHudHealth(Health, MaxHealth);

		// Update damage overlay (blood effect) based on health
		PlayerController->SetHudDamageOverlay(Health, MaxHealth);
	}
}

void AShooterCharacter::RegenerateHealth()
{
	// Only regenerate on server or in single player
	if (!HasAuthority()) return;

	// Don't regenerate if dead or already at full health; the timer is restarted on the next damage
	if (bElimed || Health >= MaxHealth)
	{
		bIsRegeneratingHealth = false;
		GetWorldTimerManager().ClearTimer(HealthRegenTimer);
		return;
	}

	// Increment time since last damage
	TimeSinceLastDamage += HealthRegenStep;

	// Check if we should start regenerating
	if (TimeSinceLastDamage >= HealthRegenDelay)
	{
		bIsRegeneratingHealth = true;

		// Regenerate health
		float HealthToAdd = HealthRegenRate * HealthRegenStep;
		Health = FMath::Clamp(Health + HealthToAdd, 0.f, MaxHealth);

		// Update HUD
		UpdateHudHealth();
	}
	else
	{
		bIsRegeneratingHealth = false;
	}
}

void AShooterCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (NearMiss > 0.f) UpdateNearMiss(DeltaTime);
	// The server said no, or it is done
	if (bUsingBomb && Controller && GetWorld() && GetWorld()->GetTimeSeconds() < LookAtBombUntil && IsLocallyControlled())
	{
		if (const ABomb* Bomb = ABomb::Get(this); Bomb && Bomb->GetAttachParentActor() == nullptr)
		{
			const FRotator View = Controller->GetControlRotation();
			const FRotator Down = (Bomb->GetActorLocation() + FVector(0.f, 0.f, 12.f) - GetPawnViewLocation()).Rotation();
			Controller->SetControlRotation(FMath::RInterpTo(View, FRotator(FMath::Max(Down.Pitch, -62.), Down.Yaw, 0.f), DeltaTime, 9.f));
		}
	}
	// The key is down but it did not work yet: still in the air, a step outside the site, the reload, a teammate at it
	if (bUseHeld && !bUsingBomb && IsLocallyControlled() && GetWorld()->GetTimeSeconds() >= NextUseTry)
	{
		NextUseTry = GetWorld()->GetTimeSeconds() + 0.1f;
		TryUseBomb();
	}
	if (bUsingBomb && !HasAuthority() && IsLocallyControlled())
	{
		const ABomb* Bomb = ABomb::Get(this);
		if (Bomb == nullptr || Bomb->WhatCanDo(this) == EBombUse::None) StopUsingBomb();
	}

	if (Combat && Combat->EquippedWeapon && !IntializedHud)
	{
		Combat->EquippedWeapon->ShowPickUpWidget(false);
		Combat->UpdateCarriedAmmo();
		Combat->UpdateHudGerandes();
		UpdateHudAmmo(); // controller may not have been valid when the weapon first pushed its ammo
		IntializedHud = true;
	}
	// Handle sprint
	UpdateSprint();
	UpdateSprintFootsteps(DeltaTime);
	UpdateGearSounds();
	ValidateLadderState(DeltaTime);
	UpdateClimb();
	if (Combat) Combat->UpdateHolster();
	CheckMovementSanity(DeltaTime);
	TryStepOverSmallLip(DeltaTime);
	UpdateInspect(DeltaTime);
	UpdateMagnifier();
	UpdateLyraGrip(DeltaTime);
	UpdateReloadRound();
	UpdateSpawnProtection();
	UpdateLean(DeltaTime);
	UpdateRecoil(DeltaTime);
	if (HasAuthority())
	{
		const bool bNowSliding = IsSliding();
		if (bSlideFx != bNowSliding) bSlideFx = bNowSliding;
	}

	RotateInPlace(DeltaTime);
	DeltaTimeFov = DeltaTime;
	if (inFirst)
	{
		if (bIsCrouched)
		{
			CameraBoom->SocketOffset.Z = FMath::FInterpTo(CameraBoom->SocketOffset.Z, -15.f, DeltaTime, 20.f); 
		}
		else
		{
			CameraBoom->SocketOffset.Z = FMath::FInterpTo(CameraBoom->SocketOffset.Z, 15.f, DeltaTime, 20.f);
		}
	}
	if (CameraBoom && !inFirst && !Changefov && IsLocallyControlled() && IsPlayerControlled())
	{
		// Aiming through a scope over the shoulder: the camera moves to the eyepiece, and back out afterwards
		const bool bSight = WantsEyeAtSight();
		const bool bScope = (IsScoped() || bSight) && !bElimed;
		if (bScope || bScopePulledIn)
		{
			const FVector Offset = bScope ? FVector(25.f, 10.f, bIsCrouched ? -15.f : 15.f) : FVector(0.f, 100.f, 50.f);
			const float Arm = bScope ? 0.f : 300.f;
			CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, Offset, DeltaTime, bScope ? 24.f : 14.f);
			CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, Arm, DeltaTime, bScope ? 24.f : 14.f);
			bScopePulledIn = bScope || FMath::Abs(CameraBoom->TargetArmLength - Arm) > 1.f;
			if (!bScopePulledIn)
			{
				CameraBoom->SocketOffset = Offset;
				CameraBoom->TargetArmLength = Arm;
			}
		}
		bEyeAtSight = bSight && CameraBoom->TargetArmLength < 40.f;   // not before: gun and arms would hang in front of a camera that is still behind the back
	}
	else bScopePulledIn = bEyeAtSight = false;
	HideCameraWhenCharacterClose();
	ShareView();

	PollInit();
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		if (IsFirstPersonOnly()) Changefov = !inFirst && !bElimed;
		// In its first moment, before the dive from above gets anywhere near: no switch to be seen
		else if (!bViewGiven && bPrefersFirstPerson && !inFirst && !bElimed) Changefov = true;
		bViewGiven = true;
	}
	if (Changefov)
	{
		if (!inFirst)
		{
			// Switching TO First Person
			if (CameraBoom && FollowCamera && GetMesh())
			{
				CameraBoom->SocketOffset = FVector(25, 10, 30);
				CameraBoom->TargetArmLength = 0.f;
				FollowCamera->SetFieldOfView(90.f);
				inFirst = true;

				if (IsLocallyControlled())
					{
						GetMesh()->SetOwnerNoSee(true);
						MaskMesh->SetVisibility(false);

						// Hide any extra skeletal mesh components (face, helmet, etc.) added in Blueprint
						TArray<USkeletalMeshComponent*> SkelMeshComps;
						GetComponents<USkeletalMeshComponent>(SkelMeshComps);
						for (USkeletalMeshComponent* SkelComp : SkelMeshComps)
						{
							if (SkelComp != GetMesh())
							{
								SkelComp->SetOwnerNoSee(true);
							}
						}

						// Hide any extra static mesh components (face/helmet accessories) added in Blueprint
						TArray<UStaticMeshComponent*> StaticMeshComps;
						GetComponents<UStaticMeshComponent>(StaticMeshComps);
						for (UStaticMeshComponent* StaticComp : StaticMeshComps)
						{
							StaticComp->SetOwnerNoSee(true);
						}

						APlayerController* PC = Cast<APlayerController>(GetController());
						if (PC && PC->PlayerCameraManager)
						{
							PC->PlayerCameraManager->ViewPitchMin = -60.f;
							PC->PlayerCameraManager->ViewPitchMax = 70.f;
						}
					}
				Changefov = false;
			}
		}
		else
		{
			// Switching TO Third Person
			// Show meshes immediately at start of transition
			if (IsLocallyControlled() && inFirst)
			{
				GetMesh()->SetOwnerNoSee(false);
				MaskMesh->SetVisibility(true);

				// Restore any extra skeletal mesh components hidden in first person
				TArray<USkeletalMeshComponent*> SkelMeshComps;
				GetComponents<USkeletalMeshComponent>(SkelMeshComps);
				for (USkeletalMeshComponent* SkelComp : SkelMeshComps)
				{
					if (SkelComp != GetMesh())
					{
						SkelComp->SetOwnerNoSee(false);
					}
				}

				// Restore any extra static mesh components hidden in first person
				TArray<UStaticMeshComponent*> StaticMeshComps;
				GetComponents<UStaticMeshComponent>(StaticMeshComps);
				for (UStaticMeshComponent* StaticComp : StaticMeshComps)
				{
					StaticComp->SetOwnerNoSee(false);
				}

				APlayerController* PC = Cast<APlayerController>(GetController());
				if (PC && PC->PlayerCameraManager)
				{
					PC->PlayerCameraManager->ViewPitchMin = -89.9f;
					PC->PlayerCameraManager->ViewPitchMax = 89.9f;
				}
			}

			CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, FVector(0, 100, 50), DeltaTime, 20.f);
			CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, 300.f, DeltaTime, 10.f);

			if (CameraBoom->SocketOffset.Y >= 99)
			{
				Changefov = false;
				inFirst = false;
			}
		}
	}

}
void AShooterCharacter::RotateInPlace(float DeltaTime)
{
	if (Combat && Combat->bHoldingTheFlag)
	{
		bUseControllerRotationYaw = true;
		GetCharacterMovement()->bOrientRotationToMovement = false;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		return;
	}
	if (IsWeaponEquipped())
	{
		GetCharacterMovement()->bOrientRotationToMovement = false;
		bUseControllerRotationYaw = true;
	}
	if (bDisableGameplay)
	{
		bUseControllerRotationYaw = false;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		return;
	}
	if (GetLocalRole() > ENetRole::ROLE_SimulatedProxy && IsLocallyControlled())
	{
		AimOffset(DeltaTime);
	}
	else
	{
		UpdateSeenAim(DeltaTime);
		SimProxiesTurn(DeltaTime);
		CalculateYO_Ptich();
	}
}
void AShooterCharacter::UpdateHudAmmo()
{
	PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(Controller) : PlayerController;
	if (PlayerController && Combat && Combat->EquippedWeapon)
	{
		PlayerController->SetHudCarriedAmmo(Combat->CarriedAmmo);
		PlayerController->SetHudWeaponAmmo(Combat->EquippedWeapon->GetAmmo());
	}

}
void AShooterCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	PlayerInputComponent->BindAction("Jump", IE_Pressed, this, &AShooterCharacter::Jump);

	PlayerInputComponent->BindAxis("MoveForward", this, &AShooterCharacter::MoveForward);
	PlayerInputComponent->BindAxis("MoveRight", this, &AShooterCharacter::MoveRight);
	PlayerInputComponent->BindAxis("Turn", this, &AShooterCharacter::Turn);
	PlayerInputComponent->BindAxis("LookUp", this, &AShooterCharacter::LookUp);
	{
		// On a controller reload and pick up share a button: a tap reloads, holding it picks up, plants and defuses
		auto SomethingHere = [this] { const ABomb* Bomb = ABomb::Get(this); return OverlappingWeapon != nullptr || (Bomb && Bomb->WhatCanDo(this) != EBombUse::None); };
		FTapHold Use;
		Use.TapAction = "Reload";
		Use.HoldAction = "Equip";
		Use.Tap = [this] { ReloadButtonPressed(); };
		Use.Hold = [this] { EquipButtonPressed(); };
		Use.HoldEnd = [this] { EquipButtonReleased(); };
		Use.CanHold = SomethingHere;
		Use.TapAtOnce = [SomethingHere] { return !SomethingHere(); };
		Use.LateTap = [this]
		{
			// Nothing to reload: then a tap is enough for the gun on the ground
			AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
			if (OverlappingWeapon && (Gun == nullptr || Gun->GetAmmo() >= Gun->GetMagCapacity() || Combat->CarriedAmmo <= 0)) { EquipButtonPressed(); EquipButtonReleased(); }
			else ReloadButtonPressed();
		};
		FTapHold::Bind(*PlayerInputComponent, *this, MoveTemp(Use));
	}
	// Looking the gun over has a button of its own there
	FTapHold::OnPressed(*PlayerInputComponent, *this, "Inspect", [this]
	{
		if (Knife && Knife->IsOut()) { Knife->Inspect(); return; }
		if (IsInspecting() || !CanInspect()) return;
		const bool bOver = !bInspectOver;
		StartInspect(bOver);
		if (HasAuthority()) MulticastInspect(bOver);
		else ServerInspect(bOver);
	});
	PlayerInputComponent->BindAction("Crouch", IE_Pressed, this, &AShooterCharacter::CrouchButtonPressed);
	PlayerInputComponent->BindAction("CrouchHold", IE_Pressed, this, &AShooterCharacter::CrouchHoldPressed);
	PlayerInputComponent->BindAction("CrouchHold", IE_Released, this, &AShooterCharacter::CrouchHoldReleased);
	PlayerInputComponent->BindAction("Aim", IE_Pressed, this, &AShooterCharacter::AimButtonPressed);
	PlayerInputComponent->BindAction("Aim", IE_Released, this, &AShooterCharacter::AimButtonReleased);
	PlayerInputComponent->BindAction("Fire", IE_Pressed, this, &AShooterCharacter::FireButtonPressed);
	PlayerInputComponent->BindAction("Fire", IE_Released, this, &AShooterCharacter::FireButtonReleased);

	// Grenade - hold to aim, release to throw
	PlayerInputComponent->BindAction("Gernade", IE_Pressed, this, &AShooterCharacter::GernadeButtonPressed);
	PlayerInputComponent->BindAction("Gernade", IE_Released, this, &AShooterCharacter::GernadeButtonReleased);

	PlayerInputComponent->BindAction("ChangeFOV", IE_Pressed, this, &AShooterCharacter::ChangeFOV);
	{
		// Fire mode and laser share a controller button too: on a gun with both a tap changes the mode and holding it switches the laser, on the others a tap does what there is
		auto HasLamp = [this] { const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr; return Gun && (Gun->bHasLaser || Gun->bHasLight); };
		auto HasModes = [this] { const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr; return Gun && (Gun->HasFireModes() || Combat->CanStepSight()); };
		FTapHold Switch;
		Switch.TapAction = "FireMode";
		Switch.HoldAction = "Laser";
		Switch.Tap = [this, HasLamp, HasModes] { if (HasLamp() && !HasModes() && FTapHold::FromPad(*this, "Laser")) LaserButtonPressed(); else FireModeButtonPressed(); };
		Switch.Hold = [this] { LaserButtonPressed(); };
		Switch.CanHold = HasLamp;
		Switch.TapAtOnce = [HasLamp, HasModes] { return !HasLamp() || !HasModes(); };
		Switch.LateTap = [this] { FireModeButtonPressed(); };
		FTapHold::Bind(*PlayerInputComponent, *this, MoveTemp(Switch));
	}
	PlayerInputComponent->BindAction("SwapToPrimary", IE_Pressed, this, &AShooterCharacter::SwapToPrimaryWeapon);
	PlayerInputComponent->BindAction("SwapToSecondary", IE_Pressed, this, &AShooterCharacter::SwapToSecondaryWeapon);
	// The wheel zooms while a scope is up, a controller's button always changes the gun
	{
		// On a controller a tap changes the gun, holding the same button takes the knife. With the knife out a tap brings the gun back
		FTapHold Next;
		Next.TapAction = "NextWeapon";
		Next.HoldAction = "Knife";
		Next.Tap = [this] { if (!FTapHold::FromPad(*this, "NextWeapon")) WheelSwapWeapon(); else if (!PutKnifeAway(EKnifeThen::InHand)) SwapToPrimaryWeapon(); };
		Next.Hold = [this] { KnifeButtonPressed(); };
		FTapHold::Bind(*PlayerInputComponent, *this, MoveTemp(Next));
	}
	FTapHold::OnPressed(*PlayerInputComponent, *this, "DropWeapon", [this] { if (Combat) Combat->DropWeapon(); });
	FTapHold::OnPressed(*PlayerInputComponent, *this, "Buy", [this] { if (UPlayerPurse* Purse = UPlayerPurse::Of(Cast<APlayerController>(Controller))) Purse->ToggleMenu(); });

	// Smoke Grenade - hold to aim, release to throw
	PlayerInputComponent->BindAction("SmokeGernade", IE_Pressed, this, &AShooterCharacter::SmokeGernadeButtonPressed);
	PlayerInputComponent->BindAction("SmokeGernade", IE_Released, this, &AShooterCharacter::SmokeGernadeButtonReleased);
	PlayerInputComponent->BindAction("SwapTactical", IE_Pressed, this, &AShooterCharacter::SwapTacticalPressed);

	PlayerInputComponent->BindAction("Sprint", IE_Pressed, this, &AShooterCharacter::SprintButtonPressed);
	PlayerInputComponent->BindAction("Sprint", IE_Released, this, &AShooterCharacter::SprintButtonReleased);
	FTapHold::OnPressed(*PlayerInputComponent, *this, "SprintToggle", [this]
	{
		if (!FTapHold::FromPad(*this, "SprintToggle")) { SprintToggleButtonPressed(); return; }
		if (IsAiming()) return;   // the same stick click leans left while aiming
		// A click runs until the stick comes to rest. It also gets up for it, and starts again after a stop to shoot or reload
		bSprintButtonHeld = !IsSprinting();
		if (!bSprintButtonHeld) return;
		if (bIsCrouched && !bDisableGameplay && !bUsingBomb) UnCrouch();
		TSharedRef<FTimerHandle> Watch = MakeShared<FTimerHandle>();
		GetWorldTimerManager().SetTimer(*Watch, FTimerDelegate::CreateWeakLambda(this, [this, Watch]
		{
			if (FMath::Abs(GetInputAxisValue("MoveForward")) + FMath::Abs(GetInputAxisValue("MoveRight")) < 0.05f) bSprintButtonHeld = false;
			if (bSprintButtonHeld) return;
			FTimerHandle Mine = *Watch;   // clearing it takes this lambda and its captures along
			GetWorldTimerManager().ClearTimer(Mine);
		}), 0.15f, true, 0.4f);
	});

	PlayerInputComponent->BindAction("LeanLeft", IE_Pressed, this, &AShooterCharacter::LeanLeftPressed);
	PlayerInputComponent->BindAction("LeanLeft", IE_Released, this, &AShooterCharacter::LeanLeftReleased);
	PlayerInputComponent->BindAction("LeanRight", IE_Pressed, this, &AShooterCharacter::LeanRightPressed);
	PlayerInputComponent->BindAction("LeanRight", IE_Released, this, &AShooterCharacter::LeanRightReleased);

}
void AShooterCharacter::MoveForward(float Value)
{
	if (bDisableGameplay || bUsingBomb)
	{
		return;
	}

	// Handle ladder climbing
	if (bIsOnLadder)
	{
		AddMovementInput(FVector::UpVector, Value);
		return;
	}

	if (Controller != nullptr && Value != 0.f)
	{
		const FRotator YawRotator(0.f, Controller->GetControlRotation().Yaw, 0.f);
		const FVector Direction(FRotationMatrix(YawRotator).GetUnitAxis(EAxis::X));
		AddMovementInput(Direction, Value);
	}
}
void AShooterCharacter::MoveRight(float Value)
{
	if (bDisableGameplay || bUsingBomb)
	{
		return;
	}
	if (Controller != nullptr && Value != 0.f)
	{
		const FRotator YawRotator(0.f, Controller->GetControlRotation().Yaw, 0.f);
		const FVector Direction(FRotationMatrix(YawRotator).GetUnitAxis(EAxis::Y));
		AddMovementInput(Direction, Value);
	}
}
float AShooterCharacter::ScaleLook(float Value, const FKey& Stick, const FKey& SwappedStick)
{
	if (Value == 0.f) return 0.f;
	if (PlayerController == nullptr) PlayerController = Cast<AShooterPlayerController>(Controller);
	const float Tilt = PlayerController ? PlayerController->GetInputAnalogKeyState(bSwapSticks ? SwappedStick : Stick) : 0.f;
	bLookFromPad = !FMath::IsNearlyZero(Tilt);
	bUsingGamepad = bLookFromPad;
	if (!bLookFromPad) return Value * CachedMouseSensitivity * GetAimLookScale();
	// A stick is a rate: scaled by time (BUG-081), gentle near the middle for fine aiming. Mouse movement already is per frame.
	const float Curve = FMath::Lerp(FMath::Min(FMath::Abs(Tilt), 1.f), 1.f, 0.45f);
	return Value * Curve * GamepadLookRate * CachedPadSensitivity * (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f) * GetAimLookScale() * AimAssist.GetSlowdown();
}

void AShooterCharacter::Turn(float Value)
{
	// Called every frame, also without input: the place to run the aim assist
	if (PlayerController == nullptr) PlayerController = Cast<AShooterPlayerController>(Controller);
	if (PlayerController) AimAssist.Update(*this, *PlayerController, bUsingGamepad, GetWorld()->GetDeltaSeconds());
	AddControllerYawInput(ScaleLook(Value, EKeys::Gamepad_RightX, EKeys::Gamepad_LeftX));
}
void AShooterCharacter::KickView(const FVector2D& Kick, float Return, float FireDelay)
{
	// Zoomed in the same angle is a bigger jump on the screen; on one knee the gun sits steadier
	float Share = bIsCrouched ? 0.8f : 1.f;
	if (Combat && Combat->bAiming && FollowCamera)
	{
		const float Hip = FMath::Tan(FMath::DegreesToRadians(UCombatComponent::GetSavedFov() * 0.5f));
		const float Now = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FollowCamera->FieldOfView, 5.f, 170.f) * 0.5f));
		Share *= FMath::Clamp(FMath::Sqrt(Now / Hip), 0.2f, 1.f);
	}
	RecoilWaiting += Kick * Share;
	RecoilToReturn += Kick * Share * Return;
	RecoilRestAt = GetWorld()->GetTimeSeconds() + FMath::Min(FireDelay, 0.25f) + 0.07f;
}

void AShooterCharacter::UpdateRecoil(float DeltaTime)
{
	if (RecoilWaiting.IsNearlyZero(0.001) && RecoilToReturn.IsNearlyZero(0.001)) return;
	if (Controller == nullptr || !IsLocallyControlled() || !IsPlayerControlled() || bElimed)
	{
		RecoilWaiting = RecoilToReturn = FVector2D::ZeroVector;
		return;
	}
	const FRotator View = Controller->GetControlRotation();
	// What the player has pulled back on their own does not come back a second time
	const FRotator Own = (View - ViewAfterRecoil).GetNormalized();
	auto Spend = [](double& Left, double Turned)
	{
		if (Left * Turned < 0.) Left = FMath::Abs(Turned) >= FMath::Abs(Left) ? 0. : Left + Turned;
	};
	if (!ViewAfterRecoil.IsZero())
	{
		Spend(RecoilToReturn.X, Own.Yaw);
		Spend(RecoilToReturn.Y, Own.Pitch);
	}
	FVector2D Step = RecoilWaiting * (1.f - FMath::Exp(-30.f * DeltaTime));
	RecoilWaiting -= Step;
	if (GetWorld()->GetTimeSeconds() > RecoilRestAt)
	{
		const FVector2D Back = RecoilToReturn * (1.f - FMath::Exp(-8.f * DeltaTime));
		RecoilToReturn -= Back;
		Step -= Back;
	}
	RecoilMoved += Step;
	FRotator New = View;
	New.Yaw += Step.X;
	New.Pitch = FMath::Clamp(FRotator::NormalizeAxis(View.Pitch) + Step.Y, -88.f, 88.f);
	Controller->SetControlRotation(New);
	ViewAfterRecoil = RecoilWaiting.IsNearlyZero(0.001) && RecoilToReturn.IsNearlyZero(0.001) ? FRotator::ZeroRotator : New;
}

float AShooterCharacter::GetAimLookScale() const
{
	if (Combat == nullptr || !Combat->bAiming || FollowCamera == nullptr) return 1.f;
	// The closer the picture, the slower the turn, so a target is as easy to follow zoomed in as from the hip
	const float Hip = FMath::Tan(FMath::DegreesToRadians(UCombatComponent::GetSavedFov() * 0.5f));
	const float Now = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(FollowCamera->FieldOfView, 5.f, 170.f) * 0.5f));
	const int32 Times = Combat->GetMagnification();
	const float Scope = Times < 2 ? 1.f : (bLookFromPad ? CachedPadScopeSensitivity : CachedScopeSensitivity)[Times <= 4 ? 0 : Times <= 8 ? 1 : 2];
	return FMath::Clamp(FMath::Sqrt(Now / Hip), 0.15f, 1.f) * (bLookFromPad ? CachedPadAimSensitivity : CachedAimSensitivity) * Scope;
}

void AShooterCharacter::RefreshMouseSensitivity()
{
	float Sensitivity = 1.0f;
	if (GConfig)
	{
		GConfig->GetFloat(TEXT("Shooter.Settings"), TEXT("MouseSensitivity"), Sensitivity, GGameUserSettingsIni);
	}
	CachedMouseSensitivity = Sensitivity;
	CachedAimSensitivity = ShooterBindings::GetValue(TEXT("AimSensitivity"), 1.f);
	CachedPadAimSensitivity = ShooterBindings::GetValue(TEXT("PadAimSensitivity"), CachedAimSensitivity);   // one value for both until 0.10.0
	CachedPadSensitivity = ShooterBindings::GetValue(TEXT("PadSensitivity"), 1.f);
	for (int32 i = 0; i < 3; ++i)
	{
		CachedScopeSensitivity[i] = ShooterBindings::GetValue(ScopeSensitivityKeys[i], 1.f);
		CachedPadScopeSensitivity[i] = ShooterBindings::GetValue(*(FString(TEXT("Pad")) + ScopeSensitivityKeys[i]), 1.f);
	}
	bInvertMouseY = ShooterBindings::GetFlag(TEXT("InvertMouseY"));
	bInvertPadY = ShooterBindings::GetFlag(TEXT("InvertPadY"));
	bSwapSticks = ShooterBindings::GetFlag(TEXT("SwapSticks"));
	AimAssist.SetStrength(ShooterBindings::GetValue(TEXT("AimAssist"), 1.f));
}
void AShooterCharacter::LookUp(float Value)
{
	Value = ScaleLook(Value, EKeys::Gamepad_RightY, EKeys::Gamepad_LeftY);
	// The engine's pitch scale is negative. The mouse axis makes up for it in DefaultInput.ini, the stick doesn't: without
	// the flip here, stick up looked down.
	AddControllerPitchInput((bLookFromPad ? !bInvertPadY : bInvertMouseY) ? -Value : Value);
}
void AShooterCharacter::SetUsingBomb(bool bUse)
{
	if (bUsingBomb == bUse) return;
	bUsingBomb = bUse;
	OnRep_UsingBomb();
}

bool AShooterCharacter::AreHandsBusy() const
{
	return bUsingBomb || bClimbs || (GetWorld() && GetWorld()->GetTimeSeconds() < HandsFreeAt);
}

void AShooterCharacter::OnRep_UsingBomb()
{
	if (bUsingBomb && Knife) Knife->StowNow();
	// The gun goes on the back or into the holster while both hands work, and needs a moment to come back
	StowWeapon(bUsingBomb);
	if (!bUsingBomb)
	{
		if (GetWorld()) HandsFreeAt = GetWorld()->GetTimeSeconds() + 0.35f;
	}
	// On one knee over it; only whoever steers this soldier may ask for that
	if (!IsLocallyControlled()) return;
	if (bUsingBomb && !bIsCrouched) { bKneltForBomb = true; Crouch(); }
	else if (!bUsingBomb && bKneltForBomb) { bKneltForBomb = false; UnCrouch(); }
	if (bUsingBomb && IsPlayerControlled() && GetWorld()) LookAtBombUntil = GetWorld()->GetTimeSeconds() + 0.9f;
	if (bUsingBomb && Combat)
	{
		Combat->FireButtonPressed(false);
		if (bIsSprinting) SprintButtonReleased();
		AimButtonReleased();
	}
}

void AShooterCharacter::StopUsingBomb()
{
	if (!bUsingBomb) return;
	SetUsingBomb(false);
	if (!HasAuthority()) ServerUseBomb(false);
}

void AShooterCharacter::ServerUseBomb_Implementation(bool bUse)
{
	const ABomb* Bomb = ABomb::Get(this);
	SetUsingBomb(bUse && Bomb && Bomb->WhatCanDo(this) != EBombUse::None);
}

bool AShooterCharacter::TryUseBomb()
{
	const ABomb* Bomb = ABomb::Get(this);
	if (Bomb == nullptr || AreHandsLocked() || Bomb->WhatCanDo(this) == EBombUse::None) return false;
	if (GetCombatState() == ECombatState::ECS_Reloading && Combat) Combat->CancelReload();   // the bomb is what matters now
	if (GetCombatState() != ECombatState::ECS_Unoccupied) return false;
	SetUsingBomb(true);
	if (!HasAuthority()) ServerUseBomb(true);
	return true;
}

void AShooterCharacter::EquipButtonReleased()
{
	bUseHeld = false;
	StopUsingBomb();
}

bool AShooterCharacter::AreHandsLocked() const
{
	if (!bDisableGameplay) return false;
	const AShooterGameState* State = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	return bElimed || State == nullptr || State->Search.Phase != ESearchPhase::Prepare;
}

void AShooterCharacter::EquipButtonPressed()
{
	if (AreHandsLocked())
	{
		return;
	}
	bUseHeld = true;
	// The bomb comes before a gun that happens to lie there
	if (TryUseBomb()) return;
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		// Only pick up weapon if overlapping one
		if (OverlappingWeapon && (Combat->CombatState == ECombatState::ECS_Unoccupied || Combat->CombatState == ECombatState::ECS_Reloading))
		{
			// Mid-reload as well: the gun in the hands is dropped for the new one
			if (!HasAuthority() && Combat->SecondaryWeapon && Combat->CombatState == ECombatState::ECS_Reloading) Combat->CancelReload();
			ServerEquipButtonPressed();
		}
		else if (OverlappingWeapon == nullptr && Knife && Knife->IsOut()) Knife->Inspect();
		else if (OverlappingWeapon == nullptr && !IsInspecting() && CanInspect())
		{
			// The two ways take turns
			const bool bOver = !bInspectOver;
			StartInspect(bOver);
			if (HasAuthority()) MulticastInspect(bOver);
			else ServerInspect(bOver);
		}
	}
}

// ---------------------------------------------------------------- looking the gun over
bool AShooterCharacter::CanInspect() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
	if (Gun == nullptr || bElimed || AreHandsLocked() || Combat->bHoldingTheFlag || Combat->CombatState != ECombatState::ECS_Unoccupied || Gun->GetAttachParentSocketName() != FName("RightHandSocket")) return false;
	if (IsAimingConst() || IsSprinting() || IsSliding() || bIsOnLadder || IsClimbing() || IsUsingBomb() || IsPlayingHandsAction()) return false;
	return GetWorld() && GetWorld()->GetTimeSeconds() - Gun->FiredAt > (Gun->GetBoltAge() >= 0.f ? 1.5f : 0.15f);
}

void AShooterCharacter::StopInspect()
{
	InspectTime = -1.f;
	if (AWeapon* Gun = InspectGun.Get()) Gun->ShowInspect(-1.f, bInspectOver);
}

void AShooterCharacter::StartInspect(bool bOver)
{
	StopInspect();
	InspectTime = 0.f;
	bInspectOver = bOver;
	InspectSize = FMath::FRandRange(0.92f, 1.05f);   // never quite the same twice
	InspectGun = Combat ? Combat->EquippedWeapon : nullptr;
}

void AShooterCharacter::ServerInspect_Implementation(bool bOver)
{
	if (CanInspect()) MulticastInspect(bOver);
}

void AShooterCharacter::MulticastInspect_Implementation(bool bOver)
{
	if (!IsLocallyControlled()) StartInspect(bOver);
}

namespace Inspecting
{
	struct FBeat { float At; FVector Move; FVector Turn; };   // seconds; cm forward, right, up; pitch, yaw, roll
	// Small and easy on the wrists: the muzzle comes up and a little to the left, never across to the right, and the gun is
	// tipped to the eyes. Each kind has its own way
	#define REST { 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) }
	static const TArray<FBeat> Rifle = { REST,                                    // a look along the side, then over the top
		{ 0.16f, FVector(-0.8, 0.2, -1.), FVector(-2., 1., 2.) },
		{ 0.60f, FVector(1.5, -3.5, 2.6), FVector(10., -20., 20.) },
		{ 1.35f, FVector(1.8, -3.8, 3.), FVector(12., -23., 24.) },
		{ 1.75f, FVector(0.8, -2.6, 2.2), FVector(9., -10., -7.) },
		{ 2.15f, FVector(0.8, -2.6, 2.4), FVector(10., -11., -9.) },
		{ 2.55f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Kalash = { REST,                                   // muzzle high, magazine to the eyes, and a shake to feel its weight
		{ 0.18f, FVector(-1., 0.4, -1.4), FVector(-3., 1., 3.) },
		{ 0.62f, FVector(-0.4, -3.2, 2.), FVector(18., -12., 25.) },
		{ 1.25f, FVector(-0.4, -3.4, 2.2), FVector(19., -14., 28.) },
		{ 1.40f, FVector(-0.4, -3.3, 0.9), FVector(16., -13., 26.) },
		{ 1.56f, FVector(-0.4, -3.3, 2.5), FVector(20., -13., 27.) },
		{ 1.95f, FVector(-0.4, -3.2, 2.), FVector(18., -12., 25.) },
		{ 2.40f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Heavy = { REST,                                    // too heavy to play with: slowly tipped over to the belt
		{ 0.25f, FVector(-1., 0.3, -1.6), FVector(-2., 1., 2.) },
		{ 0.95f, FVector(1., -3., 1.6), FVector(6., -12., 17.) },
		{ 1.90f, FVector(1.2, -3.2, 1.2), FVector(5., -14., 20.) },
		{ 2.50f, FVector(-0.5, -0.4, -1.2), FVector(-2., -1., 1.) },
		{ 2.85f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Light = { REST,                                    // quick: up, a flick of the wrist, down
		{ 0.12f, FVector(-0.6, 0., -1.), FVector(-3., 0., 2.) },
		{ 0.42f, FVector(0., -3.2, 3.2), FVector(22., -14., 16.) },
		{ 0.95f, FVector(0.2, -3.4, 3.4), FVector(24., -16., 19.) },
		{ 1.18f, FVector(0., -2.8, 3.2), FVector(20., -8., -12.) },
		{ 1.60f, FVector(0., -2.8, 3.4), FVector(21., -9., -14.) },
		{ 1.95f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Pump = { REST,                                     // rolled over for a look into the loading port
		{ 0.16f, FVector(-0.8, 0.2, -1.), FVector(-2., 1., -2.) },
		{ 0.65f, FVector(1.2, -3.2, 3.4), FVector(13., -14., 30.) },
		{ 1.45f, FVector(1.4, -3.4, 3.8), FVector(15., -16., 34.) },
		{ 1.70f, FVector(0.6, -2.4, 1.8), FVector(6., -8., 12.) },
		{ 2.15f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Marksman = { REST,                                 // held out and tipped slowly, like something precious
		{ 0.22f, FVector(-0.8, 0.2, -1.), FVector(-2., 0., 2.) },
		{ 0.85f, FVector(2.5, -3.6, 1.8), FVector(8., -17., 14.) },
		{ 1.80f, FVector(3., -4., 2.2), FVector(9., -21., 20.) },
		{ 2.30f, FVector(1., -1.5, 1.), FVector(4., -7., 5.) },
		{ 2.70f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Launcher = { REST,                                 // lifted off the shoulder a little and turned
		{ 0.22f, FVector(-1., 0.2, -1.4), FVector(-3., 0., 2.) },
		{ 0.85f, FVector(1., -2.4, 2.), FVector(9., -11., 14.) },
		{ 1.60f, FVector(1.2, -2.6, 2.3), FVector(10., -13., 17.) },
		{ 2.20f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Sidearm = { REST,                                  // muzzle up beside the face, a turn of the wrist to the other side
		{ 0.12f, FVector(-0.5, 0., -0.9), FVector(-3., 0., 2.) },
		{ 0.45f, FVector(1.5, -3.6, 3.6), FVector(20., -24., 14.) },
		{ 1.05f, FVector(1.7, -3.9, 3.9), FVector(22., -27., 17.) },
		{ 1.32f, FVector(1.5, -3.2, 3.8), FVector(25., -8., -14.) },
		{ 1.85f, FVector(1.6, -3.3, 4.), FVector(27., -9., -17.) },
		{ 2.25f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	#undef REST
	// The other way: it keeps pointing forward and is rolled over in the hands until its right side looks up
	#define REST { 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) }
	static const TArray<FBeat> RifleOver = { REST,
		{ 0.16f, FVector(-0.8, 0., -0.9), FVector(-1.5, 0., 5.) },
		{ 0.62f, FVector(2, -3.2, 1.35), FVector(19, 10, -55) },
		{ 1.30f, FVector(2.2, -3.5, 1.53), FVector(21.4, 8, -62) },
		{ 1.85f, FVector(2, -3.2, 1.35), FVector(18.2, 11, -57) },
		{ 2.35f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> KalashOver = { REST,
		{ 0.18f, FVector(-1., 0.2, -1.2), FVector(-2., 0., 6.) },
		{ 0.60f, FVector(1.6, -3.4, 1.44), FVector(22.2, 9, -51) },
		{ 1.10f, FVector(1.8, -3.6, 1.57), FVector(23.8, 8, -56) },
		{ 1.24f, FVector(1.8, -3.6, 1.08), FVector(21.4, 9, -53) },      // a knock to seat everything
		{ 1.42f, FVector(1.8, -3.6, 1.62), FVector(24.6, 8, -57) },
		{ 1.80f, FVector(1.6, -3.3, 1.44), FVector(22.2, 9, -53) },
		{ 2.25f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> HeavyOver = { REST,
		{ 0.28f, FVector(-1., 0.2, -1.5), FVector(-2., 0., 4.) },
		{ 0.95f, FVector(1.6, -2.4, 0.81), FVector(10.4, 7, -29) },
		{ 1.80f, FVector(1.8, -2.6, 0.9), FVector(11.2, 6, -33) },
		{ 2.40f, FVector(-0.5, -0.3, -1.1), FVector(-2., 0., 2.) },
		{ 2.75f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> LightOver = { REST,
		{ 0.12f, FVector(-0.6, 0., -0.8), FVector(-2., 0., 6.) },
		{ 0.42f, FVector(1.6, -3, 1.35), FVector(19.8, 9, -61) },
		{ 1.00f, FVector(1.8, -3.2, 1.48), FVector(22.2, 7, -67) },
		{ 1.45f, FVector(1.6, -3, 1.35), FVector(19, 10, -59) },
		{ 1.85f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> PumpOver = { REST,                                 // the port, where the shells fly out
		{ 0.16f, FVector(-0.8, 0., -1.), FVector(-2., 0., 5.) },
		{ 0.65f, FVector(1.4, -3.4, 1.53), FVector(20.6, 10, -57) },
		{ 1.35f, FVector(1.6, -3.7, 1.71), FVector(23, 8, -64) },
		{ 1.75f, FVector(1.4, -3.2, 1.35), FVector(19, 10, -53) },
		{ 2.20f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> MarksmanOver = { REST,
		{ 0.22f, FVector(-0.8, 0., -1.), FVector(-1.5, 0., 3.) },
		{ 0.85f, FVector(2.2, -3, 0.99), FVector(18.2, 10, -43) },
		{ 1.75f, FVector(2.4, -3.2, 1.12), FVector(19.8, 8, -49) },
		{ 2.55f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> LauncherOver = { REST,
		{ 0.22f, FVector(-1., 0., -1.3), FVector(-2., 0., 3.) },
		{ 0.85f, FVector(1.6, -2.5, 0.855), FVector(11.2, 7, -27) },
		{ 1.55f, FVector(1.7, -2.7, 0.945), FVector(12.8, 6, -31) },
		{ 2.15f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> SidearmOver = { REST,
		{ 0.12f, FVector(-0.5, 0., -0.8), FVector(-2., 0., 5.) },
		{ 0.45f, FVector(0.2, -3.8, 1.44), FVector(19.8, 9, -61) },
		{ 1.05f, FVector(0, -4.1, 1.57), FVector(23, 6, -69) },
		{ 1.50f, FVector(0.4, -3.8, 1.44), FVector(19, 11, -59) },
		{ 1.95f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	// The pistol with the slide that moves: the times belong to docs/weapons/make_inspect.py
	static const TArray<FBeat> Racked = { REST,                                   // a look at its side, rolled over to the other hand, one crisp pull at the slide
		{ 0.12f, FVector(-0.5, 0., -0.9), FVector(-3., 0., 2.) },
		{ 0.45f, FVector(1.5, -3.6, 3.6), FVector(20., -24., 14.) },
		{ 0.88f, FVector(1.7, -3.9, 3.9), FVector(22., -27., 17.) },
		{ 1.26f, FVector(3.4, -3.2, 2.), FVector(14., -6., -50.) },
		{ 1.40f, FVector(3.2, -3.1, 2.2), FVector(15., -6., -54.) },
		{ 1.56f, FVector(1.6, -3.2, 3.), FVector(20., -8., -58.) },
		{ 1.62f, FVector(1.6, -3.2, 3.1), FVector(20., -8., -58.) },
		{ 1.72f, FVector(4.4, -2.9, 1.2), FVector(7., -5., -44.) },               // shut: it dives after its own slide
		{ 2.08f, FVector(1.6, -3.3, 3.4), FVector(20., -8., 4.) },
		{ 2.60f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	static const TArray<FBeat> Checked = { REST,                                  // on its side: eased open, a look at the round, and let go
		{ 0.12f, FVector(-0.5, 0., -0.8), FVector(-2., 0., 5.) },
		{ 0.50f, FVector(3.5, -3.5, 1.8), FVector(16., 3., -58.) },
		{ 0.95f, FVector(3., -3.2, 2.2), FVector(15., -4., -60.) },
		{ 1.48f, FVector(2., -3.2, 2.8), FVector(18., -8., -64.) },
		{ 1.84f, FVector(1.4, -3.4, 3.4), FVector(21., -6., -70.) },
		{ 1.95f, FVector(3.8, -3., 1.6), FVector(10., -5., -54.) },
		{ 2.25f, FVector(3., -3.2, 2.3), FVector(14., 2., -56.) },
		{ 2.80f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	#undef REST
	static const TArray<FBeat>& Of(const AWeapon& Gun, bool bOver)
	{
		if (Gun.HasInspectParts(bOver)) return bOver ? Checked : Racked;
		switch (Gun.GetWeaponType())
		{
		case EWeaponType::EWT_Pistol: return bOver ? SidearmOver : Sidearm;
		case EWeaponType::EWT_SMG: return bOver ? LightOver : Light;
		case EWeaponType::EWT_LMG: return bOver ? HeavyOver : Heavy;
		case EWeaponType::EWT_ShotGun: return bOver ? PumpOver : Pump;
		case EWeaponType::EWT_SniperRifle: return bOver ? MarksmanOver : Marksman;
		case EWeaponType::EWT_Marksman: return bOver ? KalashOver : Kalash;
		case EWeaponType::EWT_AssualtRifle: return Gun.bInspectMagazine ? (bOver ? KalashOver : Kalash) : (bOver ? RifleOver : Rifle);
		default: return bOver ? LauncherOver : Launcher;
		}
	}
}

const FInspectLook* AShooterCharacter::GetInspectLook() const
{
	const AWeapon* Gun = InspectGun.Get();
	return InspectTime >= 0.f && Gun ? FInspectMoves::Find(*Gun, bInspectOver) : nullptr;
}

bool AShooterCharacter::GetInspect(FVector& Move, FVector& Turn, bool bFromOutside) const
{
	const AWeapon* Gun = InspectGun.Get();
	if (InspectTime < 0.f || Gun == nullptr) return false;
	if (const FInspectLook* Look = GetInspectLook())
	{
		if (InspectTime >= Look->End) return false;
		FInspectMoves::GunAt(*Look, InspectTime, InspectSize, Move, Turn);
		if (bFromOutside) { Move *= 0.35; Turn *= FVector(0.45, 0.5, 0.8); }   // made for the eyes: as far in front of the chest it would wring the arms, and a launcher would go through the head
		return true;
	}
	const TArray<Inspecting::FBeat>& Beats = Inspecting::Of(*Gun, bInspectOver);
	const int32 Num = Beats.Num();
	if (InspectTime >= Beats[Num - 1].At) return false;
	int32 Next = 1;
	while (Next + 1 < Num && Beats[Next].At <= InspectTime) ++Next;
	const Inspecting::FBeat& From = Beats[Next - 1];
	const Inspecting::FBeat& To = Beats[Next];
	const double T = FMath::SmoothStep(0., 1., double((InspectTime - From.At) / (To.At - From.At)));
	Move = FMath::Lerp(From.Move, To.Move, T);
	Turn = FMath::Lerp(From.Turn, To.Turn, T) * InspectSize;
	return true;
}

void AShooterCharacter::UpdateMagnifier()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
	if (AWeapon* Last = MagnifierGun.Get(); Last && Last != Gun) Last->PushMagnifierUp(false);
	MagnifierGun = Gun;
	if (Gun == nullptr) return;
	const FInspectLook* Look = GetInspectLook();
	// The machine gun: from the grip on the cover until it is slammed shut
	const float Load = Gun->LoadsBelt() ? GetOwnReload() : -1.f;
	const bool bUp = Look && Look->UpTo > 0. ? InspectTime >= Look->UpFrom && InspectTime < Look->UpTo : Load >= 0.015f && Load < 0.865f;
	if (!Gun->PushMagnifierUp(bUp)) return;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayBody(this, bUp ? TEXT("Magnifier_Up") : TEXT("Magnifier_Away"), 0.4f, 0.5f, ECarry::Tiny);
	if (FirstPersonRig) FirstPersonRig->Jolt(1.2f);
}

void AShooterCharacter::UpdateInspect(float DeltaTime)
{
	if (InspectTime < 0.f) return;
	FInspectMoves::Refresh();
	const float Before = InspectTime;
	InspectTime += DeltaTime;
#if !UE_BUILD_SHIPPING
	if (HeldInspect >= 0.f) InspectTime = HeldInspect;
#endif
	const FInspectLook* Look = GetInspectLook();
	if (const AWeapon* Gun = InspectGun.Get(); Gun && GetNetMode() != NM_DedicatedServer)
	{
		if (Look) for (const FInspectLook::FCue& Cue : Look->Cues)
		{
			if (Cue.At <= Before || Cue.At > InspectTime) continue;
			if (USoundBase* Sound = FInspectMoves::FindSound(*Gun, Cue.Sound)) PlayCharacterSound(Sound, Cue.Volume, false, Cue.From, Cue.For, FMath::FRandRange(0.985f, 1.015f));
			if (Cue.Jolt != 0.f && FirstPersonRig) FirstPersonRig->Jolt(Cue.Jolt);
		}
		else for (const FReloadCue& Cue : bInspectOver ? Gun->InspectCuesOver : Gun->InspectCues)
		{
			if (Cue.At <= Before || Cue.At > InspectTime || (Cue.Jolt != 0.f && !Gun->HasInspectParts(bInspectOver))) continue;   // a jolt belongs to a part that moves
			if (Cue.Sound) PlayCharacterSound(Cue.Sound, Cue.Volume);
			if (Cue.Jolt != 0.f && FirstPersonRig) FirstPersonRig->Jolt(Cue.Jolt);
		}
	}
	FVector Move, Turn;
	if (!CanInspect() || Combat->EquippedWeapon != InspectGun.Get() || !GetInspect(Move, Turn)) StopInspect();
	else if (AWeapon* Gun = InspectGun.Get(); Look == nullptr && Gun->HasInspectParts(bInspectOver) && GetNetMode() != NM_DedicatedServer) Gun->ShowInspect(InspectTime, bInspectOver);
}
void AShooterCharacter::ServerEquipButtonPressed_Implementation()
{
	if (Combat)
	{
		if (OverlappingWeapon)
		{
			Combat->EquipWeapon(OverlappingWeapon); 
		}
		else
		{
			if (Combat->ShouldSwapWeapons())
			{
				Combat->SwapWeapon();
			}
		}
	}
}
void AShooterCharacter::CrouchButtonPressed()
{
	if (bDisableGameplay) return;
	if (Combat && Combat->bHoldingTheFlag)
	{
		return;
	}
	if (bIsCrouched)
	{
		UnCrouch();
	}
	else{
		Crouch();
	}
}
void AShooterCharacter::CrouchHoldPressed()
{
	if (bDisableGameplay) return;
	if (Combat && Combat->bHoldingTheFlag) return;
	if (!bIsCrouched)
	{
		Crouch();
	}
}
void AShooterCharacter::CrouchHoldReleased()
{
	if (bIsCrouched || (GetCharacterMovement() && GetCharacterMovement()->bWantsToCrouch))
	{
		UnCrouch();
	}
}
void AShooterCharacter::UpdateSeenAim(float DeltaTime)
{
	// Another player's aim arrives in steps, once per network update: glide between them so the gun and spine don't tick
	const FRotator Aim = GetBaseAimRotation().GetNormalized();
	const bool bFar = FMath::Abs(FMath::FindDeltaAngleDegrees(SeenAim.Yaw, Aim.Yaw)) > 120.f;   // respawn or teleport
	SeenAim = bSeenAimValid && !bFar ? FMath::RInterpTo(SeenAim, Aim, DeltaTime, 25.f) : Aim;
	bSeenAimValid = true;
}

FRotator AShooterCharacter::GetBaseAimRotation() const
{
	// The engine takes the picture's direction. During the respawn dive that is the camera in the sky, and the soldier was twisted round with it
	const APlayerController* PC = Cast<APlayerController>(Controller);
	if (PC && PC->IsLocalController() && PC->GetViewTarget() != this) return PC->GetControlRotation();
	return Super::GetBaseAimRotation();
}

FRotator AShooterCharacter::GetSeenAimRotation() const
{
	return bSeenAimValid && !IsLocallyControlled() ? SeenAim : GetBaseAimRotation();
}

void AShooterCharacter::GetSeenAimLine(FVector& Start, FVector& Way) const
{
	const FRotator Aim = GetSeenAimRotation();
	Way = Aim.Vector();
	Start = GetPawnViewLocation();
	if (!bShoulderView || CameraBoom == nullptr || IsScoped()) return;
	// Where the camera stands (the numbers of the third-person view), then past what is between it and the player, like the crosshair
	const FVector Camera = CameraBoom->GetComponentLocation() + Aim.RotateVector(FVector(-300.f, 100.f, 50.f));
	Start = Camera + Way * (FVector::Dist(Camera, GetActorLocation()) + 100.f);
}

void AShooterCharacter::ShareView()
{
	if (Changefov || bElimed || !IsLocallyControlled() || !IsPlayerControlled() || bShoulderView == !(inFirst || bEyeAtSight)) return;
	bShoulderView = !(inFirst || bEyeAtSight);
	if (!HasAuthority()) ServerSetShoulderView(bShoulderView);
}

void AShooterCharacter::ServerSetShoulderView_Implementation(bool bNew)
{
	bShoulderView = bNew;
}

void AShooterCharacter::CalculateYO_Ptich()
{
	AO_Pitch = GetSeenAimRotation().Pitch;
	if (AO_Pitch > 90.f && !IsLocallyControlled())
	{
		// map pitch from range {270, 360} to { -90, 0} 
		FVector2D InRange(270.f, 360.f);
		FVector2D OutRange(-90.f, 0.f);
		AO_Pitch = FMath::GetMappedRangeValueClamped(InRange, OutRange, AO_Pitch);
	}
}
void AShooterCharacter::AimOffset(float DeltaTime)
{
	// The turn of the body starts from where the soldier looks now. Left at zero, a new soldier stood twisted towards the north of the map
	const FRotator Looks(0.f, GetBaseAimRotation().Yaw, 0.f);
	if (Combat && Combat->EquippedWeapon == nullptr)
	{
		if (!bElimed) StartingAimRotation = Looks;
		return;
	}

	// In first-person, always rotate with controller (no turn-in-place delay)
	if (inFirst)
	{
		bUseControllerRotationYaw = true;
		bRotateRootBone = false;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		AO_Yaw = 0.f;
		StartingAimRotation = Looks;
		return;
	}

	float speed = CalculateSpeed();
	bool bIsInAir = GetCharacterMovement()->IsFalling();
	if (speed == 0.f && !bIsInAir)
	{
		   bRotateRootBone = true;
		   const FRotator CurrentAimRotation = Looks;
		   FRotator DeltaAimRotation = UKismetMathLibrary::NormalizedDeltaRotator(CurrentAimRotation, StartingAimRotation);
		   AO_Yaw = DeltaAimRotation.Yaw;
		   if (TurningInPlace == ETurningInPlace::ETIP_NotTurning)
		   {
			   InterpAO_Yaw = AO_Yaw;
		   }
		   bUseControllerRotationYaw = true;
		   TurnInPlace(DeltaTime);
	}
	if (speed > 0.f || bIsInAir)
	{
		bRotateRootBone = false;
		StartingAimRotation = Looks;
		AO_Yaw = 0.f;
		bUseControllerRotationYaw = true;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	}
	if (TurningInPlace != ETurningInPlace::ETIP_NotTurning)
	{
		InterpAO_Yaw = FMath::FInterpTo(InterpAO_Yaw, 0.f, DeltaTime, 5.f);
		AO_Yaw = InterpAO_Yaw;
		if (FMath::Abs(AO_Yaw) < 15.f)
		{
			TurningInPlace = ETurningInPlace::ETIP_NotTurning;
			StartingAimRotation = Looks;

		}
	}
	CalculateYO_Ptich();
}
void AShooterCharacter::FireModeButtonPressed()
{
	if (bDisableGameplay || bElimed || Combat == nullptr) return;
	if (UPlayerPurse::TakesKey(Cast<APlayerController>(Controller), "FireMode", bUsingGamepad)) return;
	if (Combat->StepSight(0)) return;   // while aiming it is the next zoom or the next sight, where there is one: fire modes change from the hip then
	Combat->NextFireMode();
}
void AShooterCharacter::LaserButtonPressed()
{
	if (bDisableGameplay || bElimed || Combat == nullptr) return;
	Combat->ToggleLaser();
}
void AShooterCharacter::ChangeFOV()
{
	if (IsFirstPersonOnly())
	{
		// The view cannot change here, so the controller's button for it is free
		if (bLookFromPad && !UPlayerPurse::TakesKey(Cast<APlayerController>(Controller), "ChangeFOV", true)) SwapTacticalPressed();
		return;
	}
	Changefov = true;
	if (!bElimed) bPrefersFirstPerson = !inFirst;
}

bool AShooterCharacter::IsFirstPersonOnly() const
{
	const AShooterGameState* GS = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	return GS && GS->IsSearch();
}

void AShooterCharacter::SetFirstPersonBodyVisibility(bool bFirstPerson)
{
	if (!GetMesh()) return;

	EPhysBodyOp PhysOp = EPhysBodyOp::PBO_None;

	if (bFirstPerson)
	{
		// FIRST PERSON: Hide head, neck, and legs only
		// DON'T hide spine - it would hide arms too (children)
		// The camera is inside the body so you won't see the torso anyway

		// Hide head and neck
		GetMesh()->HideBoneByName(FName("head"), PhysOp);
		GetMesh()->HideBoneByName(FName("neck_01"), PhysOp);

		// Hide legs (these don't have arms as children)
		if (!bClimbs && !bUsingBomb)
		{
			GetMesh()->HideBoneByName(FName("thigh_l"), PhysOp);
			GetMesh()->HideBoneByName(FName("thigh_r"), PhysOp);
		}

		// Arms stay visible because we don't hide spine!
	}
	else
	{
		// THIRD PERSON: Show everything
		GetMesh()->UnHideBoneByName(FName("head"));
		GetMesh()->UnHideBoneByName(FName("neck_01"));
		GetMesh()->UnHideBoneByName(FName("thigh_l"));
		GetMesh()->UnHideBoneByName(FName("thigh_r"));
	}
}

float AShooterCharacter::CalculateSpeed() const
{
	FVector Velocity = GetVelocity();
	Velocity.Z = 0.f;
	return Velocity.Size();
}
void AShooterCharacter::SimProxiesTurn(float DeltaTime)
{
	if (Combat == nullptr || Combat->EquippedWeapon == nullptr) return;
	bRotateRootBone = false;
	const float Yaw = GetActorRotation().Yaw;
	const float Turned = FMath::FindDeltaAngleDegrees(ProxyYaw, Yaw);   // positive = to the right
	ProxyYaw = Yaw;
	if (CalculateSpeed() > 0.f || DeltaTime <= KINDA_SMALL_NUMBER)
	{
		ProxyTurnRate = 0.f;
		ProxyTurnHold = 0.f;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		return;
	}
	// The rotation arrives in steps: judge the average turning speed, and let a started turn finish
	ProxyTurnRate = FMath::FInterpTo(ProxyTurnRate, Turned / DeltaTime, DeltaTime, 10.f);
	ProxyTurnHold -= DeltaTime;
	if (FMath::Abs(ProxyTurnRate) > ProxyTurnThreshold)
	{
		TurningInPlace = ProxyTurnRate > 0.f ? ETurningInPlace::ETIP_Right : ETurningInPlace::ETIP_Left;
		ProxyTurnHold = 0.25f;
	}
	else if (ProxyTurnHold <= 0.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
	}
}
void AShooterCharacter::GernadeButtonPressed()
{
	if (bDisableGameplay || bElimed || AreHandsBusy()) return;
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		Combat->GrenadeButtonPressed();
	}
}

void AShooterCharacter::GernadeButtonReleased()
{
	if (Combat)
	{
		Combat->GrenadeButtonReleased();
	}
}

void AShooterCharacter::SmokeGernadeButtonPressed()
{
	if (bDisableGameplay || bElimed || AreHandsBusy()) return;
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		Combat->SmokeGrenadeButtonPressed();
	}
}

void AShooterCharacter::SwapTacticalPressed()
{
	if (!bElimed && Combat && !Combat->bHoldingTheFlag) Combat->SwitchTactical();
}

void AShooterCharacter::SmokeGernadeButtonReleased()
{
	if (Combat)
	{
		Combat->SmokeGrenadeButtonReleased();
	}
}

void AShooterCharacter::NotifyHit(bool bHeadShot, AActor* Victim)
{
	// The mark and its sound belong to the one who shot, on their own screen only
	if (!IsLocallyControlled() || !IsPlayerControlled() || Victim == this) return;
	// No marker for a teammate, hurt or not: it would look like an enemy
	AShooterCharacter* Friend = Cast<AShooterCharacter>(Victim);
	if (Friend && GetTeam() != ETeam::ET_NoTeam && Friend->GetTeam() == GetTeam()) return;
	if (Friend && Friend->GetSpawnProtectionLeft() > 0.f) return;   // only just spawned: it took nothing, and no marker says so
	if (bHeadShot) ShowHeadShotHitMarker(); else ShowHitMarker();
	if (APlayerController* Own = Cast<APlayerController>(Controller)) if (AShooterHud* Hud = Cast<AShooterHud>(Own->GetHUD())) Hud->AddHit(bHeadShot);
	if (!bHeadShot) return;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Headshot"), 0.9f, FMath::FRandRange(0.98f, 1.03f));
}

void AShooterCharacter::RecieveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatorController, AActor* DamageCauser)
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	if (bElimed || GameMode == nullptr) return;

	// Debug: Log damage received
	UE_LOG(LogTemp, Verbose, TEXT("RecieveDamage called: Damage=%f, Health Before=%f"), Damage, Health);

	const bool bEnvironmental = DamageCauser == this && InstigatorController == nullptr;   // fall damage
	// Fresh from the spawn: bullets, grenades and rockets of others do nothing. A fall and the own grenade do
	if (!bEnvironmental && (InstigatorController == nullptr || InstigatorController != Controller) && GetSpawnProtectionLeft() > 0.f)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Shield] %s took nothing from %s, %.2f s left"), *GetName(), *GetNameSafe(InstigatorController), GetSpawnProtectionLeft());
		return;
	}
	bLastDamageEnvironmental = bEnvironmental;
	bLastHitHead = DamageType && DamageType->IsA<UHeadshotDamage>();
	const AProjectile* Shot = Cast<AProjectile>(DamageCauser);
	AWeapon* Gun = Shot ? Shot->SourceWeapon.Get() : Cast<AWeapon>(DamageCauser);
	LastDamageCause = Gun ? (uint8)Gun->GetWeaponTypeConst() : Shot ? CauseGrenade : DamageType && DamageType->IsA<UKnifeDamage>() ? CauseKnife : CauseNone;
	LastDamageGun = (uint8)LevelGuns::Of(Gun, Shot != nullptr);   // a knife is "other": the gun on the back gets nothing of it
	LastPush = UDeathFallComponent::PushOf(*this, InstigatorController, DamageCauser, LastDamageCause);
	Damage = GameMode->CalculateDamage(InstigatorController, Controller ,Damage);

	// Debug: Log calculated damage
	UE_LOG(LogTemp, Verbose, TEXT("Calculated Damage=%f cause %d from %s to %s"), Damage, LastDamageCause, *GetNameSafe(InstigatorController), *GetName());

	// Damage dealt, for the scoreboard: only the health really taken, and only from an enemy
	if (InstigatorController && InstigatorController != Controller && Damage > 0.f)
	{
		AShooterPlayerState* By = InstigatorController->GetPlayerState<AShooterPlayerState>();
		const AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
		SearchMvp::Hurt(By, Mine, FMath::Min(Damage, Health));
		if (By && !(Mine && By->IsMateOf(Mine)))
		{
			By->AddDamageDealt(FMath::Min(Damage, Health), Mine, LastDamageGun);
			if (Gun) Gun->CountCamoDamage(FMath::Min(Damage, Health));
		}
	}
	Health = FMath::Clamp(Health - Damage, 0.f, MaxHealth);

	// Debug: Log health after
	UE_LOG(LogTemp, Verbose, TEXT("Health After=%f"), Health);

	// Reset regeneration timer when taking damage
	TimeSinceLastDamage = 0.f;
	bIsRegeneratingHealth = false;
	if (!GetWorldTimerManager().IsTimerActive(HealthRegenTimer))
	{
		GetWorldTimerManager().SetTimer(HealthRegenTimer, this, &AShooterCharacter::RegenerateHealth, HealthRegenStep, true);
	}

	UpdateHudHealth();
	CryOut(false);
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && !AnimInstance->IsAnyMontagePlaying() && !bEnvironmental)
	{
		PlayHitReactMontage();
	}
	if(Health == 0.f) 
	{
			PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(Controller) : PlayerController;
			// The kill marker comes with the kill feed (AShooterHud::AddElimAnnouncement), for the host as for everybody else: here as well, the host saw and heard it twice
			// Pass the generic controllers so kills by or on bots (AI controllers) still score
			GameMode->PlayerEliminated(this, Controller, InstigatorController);
	}
	if (!bEnvironmental)
	{
		ServerShowDamageIndicator(InstigatorController, DamageCauser, Damage);
	}
}

void AShooterCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	HearKneel(TEXT("Kneel"));
}

void AShooterCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	HearKneel(TEXT("Stand"));
}

void AShooterCharacter::HearKneel(FName Set)
{
	// A slide has its own sounds; a move that is played again after a correction from the server is not heard twice
	const UWorld* World = GetWorld();
	if (World == nullptr || !World->IsGameWorld() || bElimed || IsSliding() || World->GetTimeSeconds() - KneelHeard < 0.25) return;
	KneelHeard = World->GetTimeSeconds();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayBody(this, Set, 0.8f, 0.7f, ECarry::Tiny);
}

void AShooterCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	const AWeapon* Held = Combat ? Combat->EquippedWeapon : nullptr;
	if (!bElimed && GetNetMode() != NM_DedicatedServer)
	{
		const float Hard = FMath::GetMappedRangeValueClamped(FVector2D(250.f, 900.f), FVector2D(0.f, 1.f), FMath::Abs(GetVelocity().Z));
		UShooterAudioSubsystem* Audio = Hard > 0.f ? UShooterAudioSubsystem::Get(this) : nullptr;
		USoundBase* Shaken = Audio && Held ? Audio->Hand(TEXT("LandGun"), Held) : nullptr;
		if (Hard > 0.f && Held) PlayCharacterSound(Shaken ? Shaken : Held->LandRattle.Get(), 0.35f + 0.65f * Hard, false, 0.f, 0.f, FMath::FRandRange(0.96f, 1.04f));
		if (Audio) Audio->PlayLanding(this, Hard);
	}

	// Server-authoritative: only the server applies fall damage.
	if (!HasAuthority()) return;
	if (bElimed) return;

	// Impact speed: |Z velocity| at the moment of landing (falling = negative Z).
	const float FallSpeed = FMath::Abs(GetVelocity().Z);
	if (FallSpeed <= 0.f) return;

	// Convert impact speed back to equivalent free-fall height: h = v^2 / (2g)
	float Gravity = GetCharacterMovement() ? FMath::Abs(GetCharacterMovement()->GetGravityZ()) : 980.f;
	if (Gravity <= 1.f) Gravity = 980.f; // safety
	const float FallHeight = (FallSpeed * FallSpeed) / (2.f * Gravity);

	if (FallHeight < FallDamageMinHeight) return;

	// Linear ramp: 0 damage at MinHeight, MaxHealth (lethal) at LethalHeight, clamped past that.
	const float Range = FMath::Max(1.f, FallDamageLethalHeight - FallDamageMinHeight);
	const float Alpha = FMath::Clamp((FallHeight - FallDamageMinHeight) / Range, 0.f, 1.f);
	const float Damage = Alpha * MaxHealth;

	UE_LOG(LogTemp, Verbose, TEXT("[FallDamage] FallSpeed=%.1f FallHeight=%.1f Damage=%.1f"),
		FallSpeed, FallHeight, Damage);

	// nullptr InstigatorController = no kill credit to anyone. DamageCauser = self (environmental).
	UGameplayStatics::ApplyDamage(this, Damage, nullptr, this, UDamageType::StaticClass());
}

void AShooterCharacter::Jump()
{
	if (const UCharacterMovementComponent* M = GetCharacterMovement())
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s Jump pressed onLadder=%d mode=%d grav=%.2f jumpZ=%.0f vel=%s loc=%s"), *GetName(),
			bIsOnLadder ? 1 : 0, (int32)M->MovementMode.GetValue(), M->GravityScale, M->JumpZVelocity,
			*M->Velocity.ToCompactString(), *GetActorLocation().ToCompactString());
	}
	if (Combat && Combat->bHoldingTheFlag)
	{
		return;
	}
	if (bDisableGameplay)
	{
		return;
	}
	if (bIsCrouched)
	{
		StopUsingBomb();
		UnCrouch();
	}
	else
	{
		Super::Jump();
	}
}
bool AShooterCharacter::CanJumpInternal_Implementation() const
{
	if (bIsOnLadder)
	{
		const UCharacterMovementComponent* Movement = GetCharacterMovement();
		return !bIsCrouched && !bDisableGameplay && Movement && Movement->IsJumpAllowed() && !(Combat && Combat->bHoldingTheFlag);
	}
	return Super::CanJumpInternal_Implementation();
}
void AShooterCharacter::CheckJumpInput(float DeltaTime)
{
	// Pushed off backwards near the top it was a deep fall for whoever wanted onto the platform: there a jump goes up onto it.
	// Part of the predicted move, on the server as well. Lower down a jump still lets go of the ladder
	if (bPressedJump && bIsOnLadder && CanJump() && JumpOffLadderTop()) return;
	Super::CheckJumpInput(DeltaTime);
}
void AShooterCharacter::PollInit()
{
	if (ShooterPlayerState == nullptr)
	{
		ShooterPlayerState = GetPlayerState<AShooterPlayerState>();
		if (ShooterPlayerState)
		{
			OnPlayerStateIntialized();
		}
	}
}

FVector AShooterCharacter::GetHitTarget() const
{
	if (Combat == nullptr) return FVector();
	return Combat->HitTarget;
}

void AShooterCharacter::TurnInPlace(float DeltaTime)
{
	if(AO_Yaw > 90.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_Right;
	}
	else if (AO_Yaw < -90.f)
	{
		TurningInPlace = ETurningInPlace::ETIP_Left;
	}
}
uint8 AShooterCharacter::ComputeVisibilityBits() const
{
	uint8 Bits = 0;
	const AWeapon* Equipped = Combat ? Combat->EquippedWeapon : nullptr;
	const AWeapon* Secondary = Combat ? Combat->SecondaryWeapon : nullptr;
	if (Equipped && Equipped->GetWeaponMesh() && Equipped->GetWeaponMesh()->bOwnerNoSee) Bits |= 1 << 0;
	if (Secondary && Secondary->GetWeaponMesh() && Secondary->GetWeaponMesh()->bOwnerNoSee) Bits |= 1 << 1;
	if (GetMesh() && GetMesh()->bOwnerNoSee) Bits |= 1 << 2;
	if (GetMesh() && GetMesh()->IsVisible()) Bits |= 1 << 3;
	if (MaskMesh && MaskMesh->IsVisible()) Bits |= 1 << 4;
	return Bits;
}

void AShooterCharacter::HideCameraWhenCharacterClose()
{
	// Human-only (bots are locally controlled on the server, T-0018)
	if (!IsLocallyControlled() || !IsPlayerControlled()) return;

	// Switching FPS -> TPS: inFirst stays true until the camera finishes interpolating back.
	// Treat that whole transition as third person so head/legs reappear instantly.
	const bool bExitingFirstPerson = inFirst && Changefov;

	// Cache the Blueprint-added skeletal mesh components once
	if (!bExtraSkelCompsCached)
	{
		TArray<USkeletalMeshComponent*> SkelComps;
		GetComponents<USkeletalMeshComponent>(SkelComps);
		ExtraSkelComps.Reset();
		for (USkeletalMeshComponent* SkelComp : SkelComps)
		{
			if (SkelComp != GetMesh())
			{
				ExtraSkelComps.Add(SkelComp);
			}
		}
		bExtraSkelCompsCached = true;
	}

	// Compute the visibility state; bail out if it matches what was last applied
	// While scoped with a sniper, the scope widget covers the whole screen.
	// Hide weapon + arms/body from the owner so nothing pokes into the lens
	// when pitching down. Other players still see them normally (bOwnerNoSee
	// only hides from the local owner).
	const bool bScopedSniper = IsScoped() && !bExitingFirstPerson;
	const bool bThroughScope = (bScopedSniper || bEyeAtSight) && !inFirst;   // over the shoulder, the eye goes to the scope
	const bool bTPClose = !bExitingFirstPerson && !inFirst && FollowCamera
		&& (FollowCamera->GetComponentLocation() - GetActorLocation()).Size() < CameraThreshold;
	// From above one sees the own soldier like anybody else, with what it wears on its head. The last part of the dive goes through
	// that head: MatchIntro.cpp hides everything there
	const AShooterPlayerController* Own = Cast<AShooterPlayerController>(Controller);
	const bool bFromAbove = inFirst && Own && IsValid(Own->Intro) && (!Own->Intro->IsDiving() || Own->Intro->GetDive() < 0.84f);
	// 0 = FPS, 1 = FPS scoped sniper, 2 = exiting FPS, 3 = TPS close, 4 = TPS far, 7 = FPS, still diving down to it
	uint8 VisibilityMode = 4;
	if (bExitingFirstPerson) VisibilityMode = 2;
	else if (inFirst) VisibilityMode = bFromAbove ? 7 : bClimbs || bUsingBomb ? 6 : bScopedSniper ? 1 : 0;
	else if (bThroughScope) VisibilityMode = 5;
	else if (bTPClose) VisibilityMode = 3;

	AWeapon* CurEquipped = Combat ? Combat->EquippedWeapon : nullptr;
	AWeapon* CurSecondary = Combat ? Combat->SecondaryWeapon : nullptr;
	if (VisibilityMode == LastCameraVisibilityMode
		&& CurEquipped == LastVisibilityEquippedWeapon
		&& CurSecondary == LastVisibilitySecondaryWeapon
		&& ComputeVisibilityBits() == LastAppliedVisBits)
	{
		return;
	}
	LastCameraVisibilityMode = VisibilityMode;
	LastVisibilityEquippedWeapon = CurEquipped;
	LastVisibilitySecondaryWeapon = CurSecondary;
	ON_SCOPE_EXIT { LastAppliedVisBits = ComputeVisibilityBits(); };

	// In first-person mode, always show weapon, hide mask
	if ((inFirst && !bExitingFirstPerson) || bThroughScope)
	{
		if (GetMesh()) GetMesh()->SetVisibility(true);   // only hidden from its owner, so the rig can read its pose
		// The first-person rig draws its own arms and gun; the real ones only cast the shadow then
		// On a ladder the body itself is seen, without its head: whole arms on the rungs, and the boots when looking down. The rig draws that one as well, with its own hands
		const bool bOwnBody = (bClimbs || bUsingBomb) && !bThroughScope && !(FirstPersonRig && FirstPersonRig->IsAvailable());
		const bool bHideBody = !bOwnBody && (bScopedSniper || (FirstPersonRig && FirstPersonRig->IsAvailable()));
		if (!bOwnBody) SetFirstPersonBodyVisibility(false);

		if (Combat && Combat->EquippedWeapon && Combat->EquippedWeapon->GetWeaponMesh())
		{
			Combat->EquippedWeapon->SetWeaponOwnerNoSee(bHideBody || bOwnBody);
			Combat->EquippedWeapon->GetWeaponMesh()->SetCastHiddenShadow(!bUsingBomb);
		}
		if (Combat && Combat->SecondaryWeapon && Combat->SecondaryWeapon->GetWeaponMesh())
		{
			Combat->SecondaryWeapon->SetWeaponOwnerNoSee(true); // Hide secondary in FPS
		}

		// Hide the character mesh (arms, body) from the owner while scoped.
		// Keep shadow casting so the player still casts a local shadow.
		if (GetMesh())
		{
			GetMesh()->SetOwnerNoSee(bHideBody);
			GetMesh()->bCastHiddenShadow = true;

			// When NOT fully hidden via OwnerNoSee, hide head/neck bones explicitly
			// so they never clip through the camera in first person.
			if (!bHideBody)
			{
				SetFirstPersonBodyVisibility(true);
			}
		}

		// Hide every extra skeletal mesh component (face, helmet, hair, etc.)
		// that was added in Blueprint — re-applied each tick so it survives any reset.
		for (USkeletalMeshComponent* SkelComp : ExtraSkelComps)
		{
			if (SkelComp)
			{
				SkelComp->SetOwnerNoSee(true);
			}
		}

		if (MaskMesh)
		{
			MaskMesh->SetVisibility(bFromAbove);
			MaskMesh->SetCastHiddenShadow(true);   // the face is part of it: without this the own shadow had no head
		}
		return; // Don't do the distance-based hiding in first person
	}

	// Leaving FPS branch — make sure mesh owner-visibility is restored for TPS handling below.
	if (GetMesh())
	{
		GetMesh()->SetOwnerNoSee(false);
		SetFirstPersonBodyVisibility(false); // Restore head/neck bones for third person
	}

	// Restore extra skeletal mesh components when switching back to third person
	for (USkeletalMeshComponent* SkelComp : ExtraSkelComps)
	{
		if (SkelComp)
		{
			SkelComp->SetOwnerNoSee(false);
		}
	}

	// Third-person distance-based hiding (skipped while the camera is pulling back out of FPS,
	// otherwise the body would vanish for the first frames of the transition)
	if (bTPClose)
	{
		GetMesh()->SetVisibility(false);
		if (Combat && Combat->EquippedWeapon && Combat->EquippedWeapon->GetWeaponMesh())
		{
			Combat->EquippedWeapon->SetWeaponOwnerNoSee(true);
		}
		if (Combat && Combat->SecondaryWeapon && Combat->SecondaryWeapon->GetWeaponMesh())
		{
			Combat->SecondaryWeapon->SetWeaponOwnerNoSee(true);
		}
		if (MaskMesh)
		{
			MaskMesh->SetVisibility(false);
		}
	}
	else
	{
		GetMesh()->SetVisibility(true);
		if (Combat && Combat->EquippedWeapon && Combat->EquippedWeapon->GetWeaponMesh())
		{
			Combat->EquippedWeapon->SetWeaponOwnerNoSee(false);
		}
		if (MaskMesh)
		{
			MaskMesh->SetVisibility(true);
		}
		if (Combat && Combat->SecondaryWeapon && Combat->SecondaryWeapon->GetWeaponMesh())
		{
			Combat->SecondaryWeapon->SetWeaponOwnerNoSee(false);
		}
	}
}
void AShooterCharacter::OnRep_Health(float LastHealth)
{
	UpdateHudHealth();	
	GetHitTarget();
	if (Health < LastHealth) CryOut(false);

	// Only play hit animation if health DECREASED (taking damage), not if it increased (healing)
	if (Health < LastHealth && !bLastDamageEnvironmental)
	{
		UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
		if (AnimInstance && !AnimInstance->IsAnyMontagePlaying())
		{
			PlayHitReactMontage();
		}
	}
}

void AShooterCharacter::UpdateDesolveMaterial(float DesolveValue)
{
	if (DynamicDesolveMaterialInstance)
	{
		DynamicDesolveMaterialInstance->SetScalarParameterValue(TEXT("Desolve"), DesolveValue);	
	}
}

void AShooterCharacter::StartDesolve()
{
	DisolveTrack.BindDynamic(this, &AShooterCharacter::UpdateDesolveMaterial);
	if(DesolveCurve && DesolveTimeline)
	{	
		DesolveTimeline->AddInterpFloat(DesolveCurve, DisolveTrack);
		DesolveTimeline->Play();	
	}
}

void AShooterCharacter::SetSpawnPoint()
{
	if (HasAuthority() && ShooterPlayerState->GetTeam() != ETeam::ET_NoTeam)
	{
		// The game mode already starts players in their own base; this is for a team that came later
		const AShooterGameMode* Mode = GetWorld()->GetAuthGameMode<AShooterGameMode>();
		const ETeam Base = Mode ? Mode->GetBaseOf(ShooterPlayerState->GetTeam()) : ShooterPlayerState->GetTeam();
		TArray<AActor*> PlayerStarts;
		UGameplayStatics::GetAllActorsOfClass(this, ATeamPlayerStart::StaticClass(), PlayerStarts);
		TArray<ATeamPlayerStart*> TeamPlayersStarts;
		for (auto Start : PlayerStarts)
		{
			ATeamPlayerStart* TeamStart = Cast<ATeamPlayerStart>(Start);
			if (TeamStart && TeamStart->Team == Base)
			{
				if (FVector::DistSquared2D(TeamStart->GetActorLocation(), GetActorLocation()) < 200.f * 200.f) return;
				TeamPlayersStarts.Add(TeamStart);
			}
		}
		if (TeamPlayersStarts.Num() > 0)
		{
			ATeamPlayerStart* ChosenPlayerStart = TeamPlayersStarts[FMath::RandRange(0, TeamPlayersStarts.Num() - 1)];
			SetActorLocationAndRotation(ChosenPlayerStart->GetActorLocation(), ChosenPlayerStart->GetActorRotation());
			// The camera turns with the body: it kept the way it faced at the first start, across the map (at a wall in S&D)
			if (const ASearchGameMode* Search = Cast<ASearchGameMode>(Mode)) Search->FaceIntoTown(this);
			else if (Controller)
			{
				const FRotator Face(0.f, ChosenPlayerStart->GetActorRotation().Yaw, 0.f);
				Controller->SetControlRotation(Face);
				Controller->ClientSetRotation(Face, true);
			}
		}
	}
}

void AShooterCharacter::OnPlayerStateIntialized()
{
	ShooterPlayerState->AddToScore(0.f);
	ShooterPlayerState->AddToDeaths(0);
	SetTeamColor(ShooterPlayerState->GetTeam());
	SetSpawnPoint();

	// Update overhead widget with player name
	if (OverheadWidget)
	{
		UOverheadWidget* OverheadWidgetComponent = Cast<UOverheadWidget>(OverheadWidget->GetUserWidgetObject());
		if (OverheadWidgetComponent)
		{
			OverheadWidgetComponent->ShowPlayerName(this);
		}
	}
}

void AShooterCharacter::SpawnDefaultWeapon()
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	UWorld* World = GetWorld();
	if (GameMode && World && !bElimed && DefaultWeaponClass)
	{
		AWeapon* StartingWeapon = World->SpawnActor<AWeapon>(GetSidePistol());
		if (StartingWeapon == nullptr) return;
		StartingWeapon->bDestroyWeapon = true;
		if (Combat)
		{
			USoundBase* DrawSound = StartingWeapon->EquipeSound;
			if (bOnStage) StartingWeapon->EquipeSound = nullptr;   // the shooting range: it is there without a sound
			Combat->EquipWeapon(StartingWeapon);
			StartingWeapon->EquipeSound = DrawSound;
			if (StartingWeapon->GetPickUpWidget())
			{
				StartingWeapon->GetPickUpWidget()->DestroyComponent();
			}
		}
	}
}

TSubclassOf<AWeapon> AShooterCharacter::GetSidePistol()
{
	return AttackerWeaponClass && GetTeam() != ETeam::ET_GreyTeam ? AttackerWeaponClass : DefaultWeaponClass;
}

void AShooterCharacter::CheckSidePistol()
{
	// The body is there before its player, and the player before their side: the first pistol may be the other side's
	if (!HasAuthority() || !HasActorBegunPlay() || bElimed || Combat == nullptr || DefaultWeaponClass == nullptr) return;
	const TSubclassOf<AWeapon> Wanted = GetSidePistol();
	AWeapon* Old = nullptr;
	for (AWeapon* Each : { Combat->EquippedWeapon, Combat->SecondaryWeapon }) if (IsValid(Each) && Each->bDestroyWeapon) Old = Each;
	if (Old == nullptr || Old->bFromClass || Old->GetClass() == Wanted) return;
	if (AWeapon* New = GetWorld()->SpawnActor<AWeapon>(Wanted, GetActorTransform()))
	{
		New->bDestroyWeapon = true;
		Combat->ReplaceStartPistol(Old, New);
		if (New->GetPickUpWidget()) New->GetPickUpWidget()->DestroyComponent();
	}
}

void AShooterCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	CheckSidePistol();
	UPlayerGuns::Arrived(this);
	// One life a round in Search and Destroy, everybody starting far apart at the same time: nothing to protect from there, only the
	// bomb to be run to. Soldiers on a stage or in the range get none either
	if (bTookControl || bOnStage || ProtectedUntil > 0.f || NewController == nullptr || GetWorld()->GetAuthGameMode<ASearchGameMode>()) return;
	bTookControl = !NewController->IsPlayerController();   // bots are at it at once, a player dives down first
	ProtectedUntil = GetWorld()->GetTimeSeconds() + SpawnProtection + (bTookControl ? 0.f : SpawnDiveMost);
}

bool AShooterCharacter::HasSpentProtection() const
{
	return LastShotTime > SpawnedAtTime || (Combat && Combat->CombatState == ECombatState::ECS_ThrowingGernade);
}

float AShooterCharacter::GetSpawnProtectionLeft() const
{
	const UWorld* World = GetWorld();
	if (World == nullptr || bElimed || ProtectedUntil <= 0.f || HasSpentProtection()) return 0.f;
	float Now = World->GetTimeSeconds();
	if (!HasAuthority())
	{
		if (AShooterPlayerController* Own = Cast<AShooterPlayerController>(World->GetFirstPlayerController())) Now = Own->GetServerTime();
	}
	// Still diving: the whole time is to come
	return FMath::Clamp(ProtectedUntil - Now, 0.f, SpawnProtection);
}

void AShooterCharacter::UpdateSpawnProtection()
{
	if (HasAuthority() && ProtectedUntil > 0.f && HasSpentProtection()) ProtectedUntil = 0.f;   // for good
	if (bTookControl || !IsLocallyControlled() || !IsPlayerControlled()) return;
	const AShooterPlayerController* Own = Cast<AShooterPlayerController>(Controller);
	if (Own == nullptr) return;
	if (IsValid(Own->Intro)) { bCameFromAbove = true; return; }
	// The dive of somebody who joins late begins a moment after the soldier is there
	if (Own->GetViewTarget() != this || (!bCameFromAbove && GetGameTimeSinceCreation() < 1.f)) return;
	if (HasAuthority()) ServerTookControl_Implementation();
	else
	{
		bTookControl = true;
		ServerTookControl();
	}
}

void AShooterCharacter::ServerTookControl_Implementation()
{
	if (bTookControl) return;
	bTookControl = true;
	const float Now = GetWorld()->GetTimeSeconds();
	if (ProtectedUntil > Now) ProtectedUntil = Now + SpawnProtection;
}

void AShooterCharacter::SetOverlappingWeapon(AWeapon* Weapon)
{
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickUpWidget(false);
	}
	// Never the guns already carried
	if (Weapon && Combat && (Weapon == Combat->EquippedWeapon || Weapon == Combat->SecondaryWeapon)) Weapon = nullptr;
	OverlappingWeapon = Weapon;
	// Human-only (bots are locally controlled on the server, T-0018)
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		if (OverlappingWeapon)
		{
			OverlappingWeapon->ShowPickUpWidget(true);
		}
	}
}
void AShooterCharacter::OnRep_OverlappingWeapon(AWeapon* LastWeapon)
{
	if (OverlappingWeapon)
	{
		OverlappingWeapon->ShowPickUpWidget(true);
	}
	if (LastWeapon)
	{
		LastWeapon->ShowPickUpWidget(false);
	}
}
bool AShooterCharacter::IsWeaponEquipped()
{
	if ((Combat && Combat->EquippedWeapon) || (Knife && Knife->IsOut())) return true;   // armed either way
	// Nothing but a knife, and that is away for a throw: still a soldier's walk, not the bare-handed run
	return Knife && Combat && !Combat->bHoldingTheFlag && !bElimed;
}
bool AShooterCharacter::IsAiming()
{
	return (Combat && Combat->bAiming);
}
void AShooterCharacter::PlayGernadeMontage()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && ThrowGrenadeMontage)
	{
		AnimInstance->Montage_Play(ThrowGrenadeMontage);
	}
}
void AShooterCharacter::AccelerateGrenadeMontage(float PlayRate)
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && ThrowGrenadeMontage && AnimInstance->Montage_IsPlaying(ThrowGrenadeMontage))
	{
		AnimInstance->Montage_SetPlayRate(ThrowGrenadeMontage, PlayRate);
	}
}
void AShooterCharacter::PauseGrenadeMontage()
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (AnimInstance && ThrowGrenadeMontage && AnimInstance->Montage_IsPlaying(ThrowGrenadeMontage))
	{
		AnimInstance->Montage_Pause(ThrowGrenadeMontage);
	}
}
bool AShooterCharacter::ResumeGrenadeMontage(float PlayRate)
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (AnimInstance && ThrowGrenadeMontage && AnimInstance->Montage_IsActive(ThrowGrenadeMontage))
	{
		AnimInstance->Montage_Resume(ThrowGrenadeMontage);
		AnimInstance->Montage_SetPlayRate(ThrowGrenadeMontage, PlayRate);
		return true;
	}
	return false;
}
bool AShooterCharacter::StopGrenadeMontage(float BlendOutTime)
{
	UAnimInstance* AnimInstance = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (AnimInstance && ThrowGrenadeMontage && AnimInstance->Montage_IsActive(ThrowGrenadeMontage))
	{
		AnimInstance->Montage_Stop(BlendOutTime, ThrowGrenadeMontage);
		return true;
	}
	return false;
}
AWeapon* AShooterCharacter::GetEqiuppedWeapon()
{
	if (Combat == nullptr) return nullptr;
	return Combat->EquippedWeapon;
}
void AShooterCharacter::PlayFireMontage(bool bAiming)
{
	if (Combat == nullptr || Combat->EquippedWeapon == nullptr) return;


	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance)
	{
			if (FireMontage)
			{
			AnimInstance->Montage_Play(FireMontage);
			FName SectionName;
			SectionName = bAiming ? FName("AimRifle") : FName("RifleHip");
			AnimInstance->Montage_JumpToSection(SectionName);
			}
	}
}
#if !UE_BUILD_SHIPPING
float AShooterCharacter::HeldLoad = -1.f;
float AShooterCharacter::HeldInspect = -1.f;
#endif

/** The reload clip as long as it runs. The engine calls a clip over once it begins to fade, a quarter of a second before its end, and the hand was still on the handle then */
static const FAnimMontageInstance* RunningReload(const UAnimInstance* Anim, const UAnimMontage* Clip, const UCombatComponent& Hands)
{
	if (Anim == nullptr || Clip == nullptr) return nullptr;
	if (const FAnimMontageInstance* Active = Anim->GetActiveInstanceForMontage(Clip)) return Active->IsPlaying() ? Active : nullptr;
	const FAnimMontageInstance* Fading = Anim->GetInstanceForMontage(Clip);
	if (Fading == nullptr || !Fading->IsPlaying() || Hands.WasJustCut() || Hands.IsSwapping()) return nullptr;   // cut short is over at once
	float From = 0.f, To = 0.f;
	Clip->GetSectionStartAndEndTime(Clip->GetSectionIndexFromPosition(Fading->GetPosition()), From, To);
	return To - Fading->GetPosition() < Clip->BlendOut.GetBlendTime() * 1.6f + 0.05f ? Fading : nullptr;   // faster reloads fade earlier in the clip
}

float AShooterCharacter::GetOwnReload() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
#if !UE_BUILD_SHIPPING
	if (HeldLoad >= 0.f && Gun && Gun->HasOwnReload() && IsLocallyControlled() && IsPlayerControlled()) return HeldLoad;
#endif
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Gun == nullptr || !Gun->HasOwnReload() || bElimed) return -1.f;
	const FAnimMontageInstance* Clip = RunningReload(Anim, ReloadMontage, *Combat);
	if (Clip == nullptr) return -1.f;
	const int32 Section = ReloadMontage->GetSectionIndex(Gun->GetReloadSection());
	const float At = Clip->GetPosition();
	if (Section == INDEX_NONE || ReloadMontage->GetSectionIndexFromPosition(At) != Section) return -1.f;
	const float Load = (At - ReloadMontage->GetAnimCompositeSection(Section).GetTime()) / FMath::Max(ReloadMontage->GetSectionLength(Section), 0.1f);
	return Load < 0.995f ? Load : -1.f;
}

float AShooterCharacter::GetReloadTime() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Gun == nullptr || Gun->HasOwnReload() || bElimed) return -1.f;
	const FAnimMontageInstance* Clip = RunningReload(Anim, ReloadMontage, *Combat);
	if (Clip == nullptr) return -1.f;
	const int32 Section = ReloadMontage->GetSectionIndex(ReloadSectionOf(*Gun));
	const float At = Clip->GetPosition();
	return Section != INDEX_NONE && ReloadMontage->GetSectionIndexFromPosition(At) == Section ? At - ReloadMontage->GetAnimCompositeSection(Section).GetTime() : -1.f;
}

float AShooterCharacter::GetRocketLoad() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
#if !UE_BUILD_SHIPPING
	if (HeldLoad >= 0.f && Gun && Gun->FirstPersonShell && Gun->GetWeaponType() == EWeaponType::EWT_RocketLuncher && IsLocallyControlled() && IsPlayerControlled()) return HeldLoad;
#endif
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Gun == nullptr || Gun->FirstPersonShell == nullptr || Gun->GetWeaponType() != EWeaponType::EWT_RocketLuncher || Anim == nullptr || ReloadMontage == nullptr || bElimed
		|| Combat->CombatState != ECombatState::ECS_Reloading || !Anim->Montage_IsPlaying(ReloadMontage)) return -1.f;
	const int32 Section = ReloadMontage->GetSectionIndex(FName("RocketLuncher"));
	const float At = Anim->Montage_GetPosition(ReloadMontage);
	if (Section == INDEX_NONE || ReloadMontage->GetSectionIndexFromPosition(At) != Section) return -1.f;
	const float Start = ReloadMontage->GetAnimCompositeSection(Section).GetTime();
	float End = Start + ReloadMontage->GetSectionLength(Section);
	for (const FAnimNotifyEvent& Event : ReloadMontage->Notifies)
	{
		const float T = Event.GetTriggerTime();
		if (T > Start && T < End && Event.NotifyName.ToString().Contains(TEXT("Finish"))) End = T;
	}
	return (At - Start) / FMath::Max(End - Start, 0.1f);
}

FTransform AShooterCharacter::GetRocketWay(float Load, const FTransform& InHand)
{
	// The tube ends 47 cm ahead of the grip and the rocket is 30 cm long
	const FVector Ahead(0.f, 63.5f, 15.6f), Inside(0.f, 30.f, 15.6f);
	FTransform Way;
	// Over the tip, lined up with the tube, and then straight in
	Way.Blend(InHand, FTransform(FQuat(FVector::ZAxisVector, UE_HALF_PI), Ahead), FMath::SmoothStep(0.27f, 0.47f, Load));
	const float In = FMath::SmoothStep(0.50f, 0.71f, Load);
	if (In > 0.f) Way.SetLocation(FMath::Lerp(Ahead, Inside, In));
	return Way;
}

FTransform AShooterCharacter::GetRocketInFist(const FVector& Fist)
{
	// Held at the thin tail, nose up
	const FQuat Tilt(FVector::XAxisVector, FMath::DegreesToRadians(25.f));
	return FTransform(Tilt * FQuat(FVector::ZAxisVector, UE_HALF_PI), Fist + Tilt.RotateVector(FVector(0.f, 8.f, 0.f)));
}

FVector AShooterCharacter::GetRocketFist(float Load, const FTransform& InHand, float& Share)
{
	const FTransform Round = GetRocketWay(Load, InHand);
	FVector Fist = Round.GetLocation() - Round.GetRotation().RotateVector(FVector(8.f, 0.f, 0.f));
	// Stays in front of the tube and lets the last of the rocket slide through
	if (Load > 0.45f) Fist.Y = FMath::Max(Fist.Y, 50.5);
	Share = FMath::SmoothStep(0.28f, 0.34f, Load) * (1.f - FMath::SmoothStep(0.74f, 0.90f, Load));
	return Fist;
}

bool AShooterCharacter::GetLoadingFist(FVector& Fist, float& Share) const
{
	const float Load = GetRocketLoad();
	if (Load < 0.28f) return false;
	Fist = GetRocketFist(Load, RocketInHand, Share);
	return Share > 0.f;
}

void AShooterCharacter::UpdateReloadRound()
{
	if (GetNetMode() == NM_DedicatedServer || GetMesh() == nullptr) return;
	AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
	if (Gun && Gun->HasOwnReload())
	{
		const float Jolt = Gun->ShowReload(GetOwnReload());
		if (Jolt != 0.f && FirstPersonRig) FirstPersonRig->Jolt(Jolt);
	}
	else if (Gun && Gun->ReloadSounds.Num() > 0)
	{
		// The shared clips: what the hands do is heard from the gun's own list, on every machine
		float Time = GetReloadTime();   // to its real end: the engine calls the clip over a quarter of a second early, and the slide of the pistol was never heard
		// The big pistol and the Dragunov shut their action after the shared clip is over: the hands go on by themselves (UFirstPersonRigComponent::TickWork), and at the same pace so do the slide and its sound
		const bool bGoesOn = Time < 0.f && Gun->bEmptyReload && (Gun->IsHandCannon() || Gun->GetWeaponType() == EWeaponType::EWT_Marksman) && Gun->ReloadHeard > Gun->SlideHome() - 0.75f && Gun->ReloadHeard < Gun->SlideHome() + 0.5f && !bElimed && !Combat->WasJustCut() && !Combat->IsSwapping();
		if (bGoesOn) Time = Gun->ReloadHeard + GetWorld()->GetDeltaSeconds() * Gun->GetWorkPace();
		if (Time < 0.f && Gun->ReloadHeard >= 0.f) UE_LOG(LogTemp, Verbose, TEXT("[Reload] %s heard until %.2f"), *Gun->GetName(), Gun->ReloadHeard);
		if (Time >= 0.f && Gun->ReloadHeard < 0.f) Gun->bEmptyReload = Gun->IsEmpty();
		Gun->ReloadPulls(Time);
		Gun->ShutSlide(Time);
		// Shell by shell the clip jumps back to its first one
		if (Time < Gun->ReloadHeard - 0.2f) Gun->ReloadHeard = Time;
		const UAnimInstance* Anim = GetMesh()->GetAnimInstance();
		const bool bFading = !bGoesOn && !(Anim && Anim->Montage_IsPlaying(ReloadMontage));   // the hands are on their way back: heard, but no more knocks, the calm end is wanted
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		if (Time >= 0.f) for (const FReloadCue& Cue : Gun->ReloadSounds)
		{
			if (Cue.At > Time || Cue.At <= Gun->ReloadHeard || (Cue.bEmptyOnly && !Gun->bEmptyReload)) continue;
			if (Cue.Sound) PlayCharacterSound(Audio ? Audio->Another(Cue.Sound) : Cue.Sound.Get(), Cue.Volume, false, 0.f, 0.f, FMath::FRandRange(0.985f, 1.015f));
			if (Cue.Jolt != 0.f && FirstPersonRig && !bFading) FirstPersonRig->Jolt(Cue.Jolt);
		}
		Gun->ReloadHeard = Time;
	}
	const float Load = GetRocketLoad();
	float ShellIn = 0.f;
	const bool bShell = Gun && Gun->LoadsShells() && Gun->FirstPersonShell && GetOwnReload() >= 0.f && Gun->HasShellInHand(GetOwnReload(), ShellIn);
	const bool bShow = bShell || (Load > 0.22f && Load < 0.97f);
	if (ReloadRound == nullptr)
	{
		if (!bShow) return;
		ReloadRound = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		ReloadRound->SetMobility(EComponentMobility::Movable);
		ReloadRound->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ReloadRound->SetupAttachment(GetMesh());
		ReloadRound->SetUsingAbsoluteLocation(true);
		ReloadRound->SetUsingAbsoluteRotation(true);
		ReloadRound->SetUsingAbsoluteScale(true);
		ReloadRound->RegisterComponent();
	}
	if (ReloadRound->IsVisible() != bShow) ReloadRound->SetVisibility(bShow);
	if (!bShow) return;
	if (ReloadRound->GetStaticMesh() != Gun->FirstPersonShell) ReloadRound->SetStaticMesh(Gun->FirstPersonShell);
	ReloadRound->SetOwnerNoSee(GetMesh()->bOwnerNoSee || IsInFirstPersonView());
	// In the fist, nose up the tube
	const FTransform At = Gun->GetWeaponMesh()->GetComponentTransform();
	const FTransform GunAt(At.GetRotation(), At.GetLocation());
	const FVector Palm = (GetMesh()->GetBoneLocation(TEXT("index_02_l")) + GetMesh()->GetBoneLocation(TEXT("thumb_03_l"))) * 0.5f;
	if (bShell)
	{
		// Lies along the barrel between the fingers and slides up into the tube
		ReloadRound->SetWorldTransform(FTransform(FQuat(FVector::XAxisVector, -UE_HALF_PI), FMath::Lerp(GunAt.InverseTransformPositionNoScale(Palm), Gun->ReloadShellHome, (double)ShellIn), FVector(1.15)) * GunAt);
		return;
	}
	// From here on the hand is led by the rocket
	if (Load < 0.28f) RocketInHand = GetRocketInFist(GunAt.InverseTransformPositionNoScale(Palm));
	const FTransform Round = GetRocketWay(Load, RocketInHand) * GunAt;
	ReloadRound->SetWorldLocationAndRotation(Round.GetLocation(), Round.GetRotation());
}

FName AShooterCharacter::ReloadSectionOf(const AWeapon& Gun)
{
	if (Gun.HasOwnReload()) return Gun.GetReloadSection();
	switch (Gun.GetWeaponType())
	{
	case EWeaponType::EWT_AssualtRifle:
	case EWeaponType::EWT_Marksman:       return FName("Rifle");
	case EWeaponType::EWT_LMG:            return FName("LMG");
	case EWeaponType::EWT_RocketLuncher:  return FName("RocketLuncher");
	case EWeaponType::EWT_Pistol:         return FName("Pistol");
	case EWeaponType::EWT_SMG:            return FName("SMG");
	case EWeaponType::EWT_ShotGun:        return FName("Shotgun");
	case EWeaponType::EWT_SniperRifle:    return FName("Sniper");
	case EWeaponType::EWT_GranadeLuncher: return FName("GranadeLuncher");
	default:                              return NAME_None;
	}
}

void AShooterCharacter::PlayReloadMontage()
{
	if (Combat == nullptr || Combat->EquippedWeapon == nullptr) return;

	// Bot hearing (T-0021): reloading is only audible very close by
	if (HasAuthority())
	{
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 0.2f, this, 0.f, FName("Reload"));
	}

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance)
	{
		if (ReloadMontage)
		{			
			AnimInstance->Montage_Play(ReloadMontage, FMath::Max(Combat->EquippedWeapon->ReloadSpeed, 0.1f));
			const FName SectionName = ReloadSectionOf(*Combat->EquippedWeapon);
			AnimInstance->Montage_JumpToSection(SectionName);
		}
	}
}
void AShooterCharacter::PlayHitReactMontage()
{
if (Combat == nullptr || Combat->EquippedWeapon == nullptr) return;

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && HitReactMontage)
	{
		AnimInstance->Montage_Play(HitReactMontage);
		FName SectionName("FromFront");
		AnimInstance->Montage_JumpToSection(SectionName);
	}
}
void AShooterCharacter::PlayElimMontage()
{

	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && ElimMontage)
	{
		AnimInstance->Montage_Play(ElimMontage);
	}
}
void AShooterCharacter::PlaySwapMontage()
{
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && SwapMontage)
	{
		AnimInstance->Montage_Play(SwapMontage, SwapPlayRate);
		if (Combat) Combat->StartSwapClock(*SwapMontage, SwapPlayRate);
		if (UShooterAudioSubsystem* Audio = Combat ? UShooterAudioSubsystem::Get(this) : nullptr) Audio->PlayGun(this, Combat->EquippedWeapon, TEXT("Stow"), 0.6f, 0.5f);
	}
}
void AShooterCharacter::MulticaseElim_Implementation(bool bPlayerLeftGame, FVector_NetQuantize Push, bool bHead)
{
	bLeftGame = bPlayerLeftGame;	
	bElimed = true;
	const FVector Moving = GetVelocity();
	//Disabling Character Movement
	bDisableGameplay = true;
	GetCharacterMovement()->DisableMovement();
	if (Combat)
	{
		Combat->FireButtonPressed(false);
		Combat->CancelGrenade();
	}
	if (Knife) Knife->Died();
	//Disabling Collision
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const bool bFalls = DeathFall && DeathFall->Begin(Push, Moving, bHead);
	if (!bFalls) PlayElimMontage();
	if (AttachedGernade)
	{
		AttachedGernade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// A bigger splash than a hit on the way down
	if (!bLeftGame) AShotMarks::DeathBlood(this);
	if (!bLeftGame) CryOut(true);
	bool bHideSniperScope = IsLocallyControlled() && IsPlayerControlled() &&
		Combat &&
		Combat->bAiming && (Combat->EquippedWeapon == nullptr ||
		Combat->EquippedWeapon->bThroughScope); // weapon is nulled on the server by DropOrDestroyWeapons
	if (bHideSniperScope)
	{
		SetSniperScopeVisible(false);
	}
	if (MaskMesh)
	{
		MaskMesh->SetCastHiddenShadow(false);
		MaskMesh->SetVisibility(bFalls);   // the helmet stays on and goes with the body
	}
	ElimedAt = GetWorld()->GetTimeSeconds();
	//Ammo when elimed
	if (PlayerController)
	{
		PlayerController->SetHudWeaponAmmo(0);
	}
	GetWorldTimerManager().SetTimer(ElimTimer, this, &AShooterCharacter::ElimTimerFinished, ElimDelay);
	if (!bLeftGame && IsLocallyControlled() && IsPlayerControlled())
	{
		// With one life a round there is nothing to wait for above the town: watch the team instead
		const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
		if (GS && GS->IsSearch()) ASpectateCamera::Begin(Cast<AShooterPlayerController>(Controller));
		else if (!ARangeGameMode::Is(this)) AMatchIntroCamera::BeginRespawn(Cast<AShooterPlayerController>(Controller));   // the range puts one back at once
	}

}

void AShooterCharacter::Elim(bool bPlayerLeftGame)
{
	if (Combat && !bPlayerLeftGame) Combat->DropLiveGrenade();
	DropOrDestroyWeapons();
	MulticaseElim(bPlayerLeftGame, bPlayerLeftGame ? FVector::ZeroVector : LastPush, bLastHitHead);
}
const FTeamLook* AShooterCharacter::GetTeamLook(ETeam Team) const
{
	if (OwnLook.Body) return &OwnLook;
	const TArray<FTeamLook>* OfMap = AMapSoldiers::LooksOf(GetWorld(), Team);   // a map can have clothes of its own
	const TArray<FTeamLook>& Looks = OfMap ? *OfMap : Team == ETeam::ET_GreyTeam ? GreyTeamLooks : GreenTeamLooks;
	if ((Team == ETeam::ET_NoTeam && !OfMap) || Team == ETeam::ET_MAX || Looks.Num() == 0) return nullptr;
	// The id is the same on every machine and stays for the whole match
	const APlayerState* State = GetPlayerState();
	int32 Id = State ? FMath::Abs(State->GetPlayerId()) : StageLook;
	if (OfMap && State && State->IsABot()) Id = FCrc::StrCrc32(*State->GetPlayerName()) & 0xffff;   // bots all have the number 0, but a name that is the same on every machine
	return &Looks[Id % Looks.Num()];
}

const FTeamLook* AShooterCharacter::GetWornLook(ETeam Team, bool* bOutNew) const
{
	if (bOutNew) *bOutNew = false;
	const FTeamLook* Look = GetTeamLook(Team);
	if (Wardrobe == nullptr || Team == ETeam::ET_MAX || !USoldierWardrobe::Wanted()) return Look;
	const AShooterCharacter* Defaults = GetClass()->GetDefaultObject<AShooterCharacter>();
	const FTeamLook* New = Wardrobe->Find(Look && Look->Body ? Look->Body.Get() : Defaults->GetMesh()->GetSkeletalMeshAsset(),
		Look && Look->Headwear ? Look->Headwear.Get() : Defaults->MaskMesh ? Defaults->MaskMesh->GetStaticMesh().Get() : nullptr, Look ? Look->Clothes.Get() : nullptr);
	if (New == nullptr) return Look;
	if (bOutNew) *bOutNew = true;
	return New;
}

USkeletalMesh* AShooterCharacter::GetWholeBody() const
{
	const FTeamLook* Look = LookTeam == ETeam::ET_MAX ? nullptr : GetWornLook(LookTeam);
	return Look && Look->Body ? Look->Body.Get() : GetClass()->GetDefaultObject<AShooterCharacter>()->GetMesh()->GetSkeletalMeshAsset();
}

void AShooterCharacter::WearBody(USkeletalMesh* Bare)
{
	USkeletalMesh* Body = Bare ? Bare : GetWholeBody();
	if (Body == nullptr || GetMesh() == nullptr || GetMesh()->GetSkeletalMeshAsset() == Body) return;
	UPhysicsAsset* HitBoxes = GetMesh()->GetPhysicsAsset();
	GetMesh()->SetSkeletalMesh(Body, false);
	if (HitBoxes && GetMesh()->GetPhysicsAsset() != HitBoxes) GetMesh()->SetPhysicsAsset(HitBoxes);   // as easy to hit as before
}

void AShooterCharacter::SetTeamColor(ETeam Team)
{
	if (GetMesh() == nullptr || Team == ETeam::ET_MAX || bElimed) return;
	DesolveMaterialInstance = TeamDesolveMaterialInstance;
	if (LookTeam == Team) return;
	LookTeam = Team;

	const AShooterCharacter* Defaults = GetClass()->GetDefaultObject<AShooterCharacter>();
	const FTeamLook* Look = GetWornLook(Team);
	USkeletalMesh* Body = Look && Look->Body ? Look->Body.Get() : Defaults->GetMesh()->GetSkeletalMeshAsset();
	UStaticMesh* Headwear = Look && Look->Headwear ? Look->Headwear.Get() : Defaults->MaskMesh ? Defaults->MaskMesh->GetStaticMesh().Get() : nullptr;
	UMaterialInterface* Clothes = Look && Look->Clothes ? Look->Clothes.Get() : Cast<UMaterialInterface>(Team == ETeam::ET_GreyTeam ? GreyMaterial : GreenMaterial);
	// The same skeleton: montages, sockets, weapons and hit boxes carry on
	if (Body && GetMesh()->GetSkeletalMeshAsset() != Body) GetMesh()->SetSkeletalMesh(Body, false);
	if (UPhysicsAsset* HitBoxes = AMapSoldiers::HitBoxesOf(GetWorld())) GetMesh()->SetPhysicsAsset(HitBoxes);   // a map with clothes of its own: everybody is as easy to hit
	if (Clothes) GetMesh()->SetMaterial(0, Clothes);
	if (MaskMesh)
	{
		if (Headwear) MaskMesh->SetStaticMesh(Headwear);
		MaskMesh->SetMaterial(0, Look && Look->Headwear ? Clothes : Defaults->MaskMesh->GetMaterial(0));
	}
	if (Knife) Knife->ShowGloves();
}

const FTeamLook* AShooterCharacter::GetNewSleeves() const
{
	bool bNew = false;
	const FTeamLook* New = GetWornLook(LookTeam, &bNew);
	return bNew && New->Arms ? New : nullptr;
}

USkeletalMesh* AShooterCharacter::GetFirstPersonArms() const
{
	if (const FTeamLook* New = GetNewSleeves()) return New->Arms;
	const FTeamLook* Look = GetTeamLook(LookTeam);
	return Look && Look->Arms ? Look->Arms.Get() : FirstPersonArmsMesh.Get();
}

UMaterialInterface* AShooterCharacter::GetFirstPersonClothes() const
{
	if (ArrivingSleeves) return ArrivingSleeves;
	if (const FTeamLook* New = GetNewSleeves()) return New->Arms->GetMaterials().Num() ? New->Arms->GetMaterials()[0].MaterialInterface.Get() : nullptr;
	bool bNew = false;
	GetWornLook(LookTeam, &bNew);
	if (!bNew) return GetMesh()->GetMaterial(0);
	const FTeamLook* Look = GetTeamLook(LookTeam);
	if (Look && Look->Clothes) return Look->Clothes;
	if (UMaterialInterface* Colour = Cast<UMaterialInterface>(LookTeam == ETeam::ET_GreyTeam ? GreyMaterial : GreenMaterial)) return Colour;
	return GetClass()->GetDefaultObject<AShooterCharacter>()->GetMesh()->GetMaterial(0);
}

UMaterialInterface* AShooterCharacter::GetFirstPersonBodyClothes() const
{
	return GetNewSleeves() ? GetMesh()->GetMaterial(0) : GetFirstPersonClothes();
}

USkeletalMesh* AShooterCharacter::GetFirstPersonBody() const
{
	if (GetNewSleeves()) return GetMesh()->GetSkeletalMeshAsset();
	bool bNew = false;
	GetWornLook(LookTeam, &bNew);
	if (!bNew) return GetMesh()->GetSkeletalMeshAsset();
	const FTeamLook* Look = GetTeamLook(LookTeam);
	return Look && Look->Body ? Look->Body.Get() : GetClass()->GetDefaultObject<AShooterCharacter>()->GetMesh()->GetSkeletalMeshAsset();
}
void AShooterCharacter::Destroyed()
{
	// Gone from the game, but the body stays on the ground for a while
	if (bElimed && !bLeftGame && DeathFall && DeathFall->IsFalling()) AFallenBody::Leave(this);
	Super::Destroyed();
	if (ElimBotComponent)
	{
		ElimBotComponent->DestroyComponent();
	}
	AShooterGameMode* ShooterGameMode = Cast<AShooterGameMode>(UGameplayStatics::GetGameMode(this));
	bool bMatchNotInProgress = ShooterGameMode && ShooterGameMode->GetMatchState() != MatchState::InProgress;
	if (Combat && bMatchNotInProgress)
	{
		// Both: the one on the back or the leg stayed in the air when a bot made room before the match
		for (AWeapon* Each : { Combat->EquippedWeapon, Combat->SecondaryWeapon }) if (IsValid(Each)) Each->Destroy();
	}
	// Somebody who left the match in the middle of it: the guns would hang in the air
	else if (HasAuthority() && GetWorld() && !GetWorld()->bIsTearingDown) DropOrDestroyWeapons();
}
void AShooterCharacter::ElimTimerFinished()
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	if (GameMode && !bLeftGame)
	{
		GameMode->RequestRespawn(this, Controller);
	}
	if (bLeftGame && IsLocallyControlled())
	{
		OnLeftGame.Broadcast();
	}
}
void AShooterCharacter::ServerSelfRespawn_Implementation()
{
	if (bElimed || Health <= 0.f || bDisableGameplay) return;
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	if (GameMode == nullptr || GameMode->GetMatchState() != MatchState::InProgress) return;
	// Not a free teleport: once per 10 s per life
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now - SpawnedAtTime < 10.f) return;
	bLastDamageEnvironmental = true; // no hit react / hurt feedback
	LastPush = FVector::ZeroVector;
	Health = 0.f;
	UpdateHudHealth();
	GameMode->PlayerEliminated(this, Controller, nullptr);
}

void AShooterCharacter::FallQuietly()
{
	if (!HasAuthority() || bElimed) return;
	bLastDamageEnvironmental = true;
	bLastHitHead = false;
	LastPush = FVector::ZeroVector;
	Health = 0.f;
	UpdateHudHealth();
	Elim(false);
}

void AShooterCharacter::ServerLeaveGame_Implementation()
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	ShooterPlayerState = ShooterPlayerState == nullptr ? GetPlayerState<AShooterPlayerState>() : ShooterPlayerState;
	if (GameMode && ShooterPlayerState)
	{
		GameMode->PlayerLeftGame(ShooterPlayerState);
	}
}
void AShooterCharacter::DropOrDestroyWeapon(AWeapon* Weapon)
{
	if (Weapon == nullptr) return;
	if (Weapon->bDestroyWeapon)
	{
		Weapon->Destroy();
	}
	else
	{
		Weapon->Dropped();
	}
}
void AShooterCharacter::DropOrDestroyWeapons()
{
	if (Combat)
	{
		if (Combat->EquippedWeapon)
		{
			DropOrDestroyWeapon(Combat->EquippedWeapon);
			Combat->EquippedWeapon = nullptr;
		}
		if (Combat->SecondaryWeapon)
		{
			DropOrDestroyWeapon(Combat->SecondaryWeapon);
			Combat->SecondaryWeapon = nullptr;
		}
	}
}
void AShooterCharacter::KnifeButtonPressed()
{
	if (Knife == nullptr || bElimed || AreHandsLocked() || AreHandsBusy()) return;
	Knife->Toggle();
}
bool AShooterCharacter::PutKnifeAway(EKnifeThen Then)
{
	if (Knife == nullptr || !IsPlayerControlled()) return false;
	const bool bWas = Knife->IsOut();
	if (!AreHandsLocked() && !AreHandsBusy()) Knife->PutAway(Then);
	return bWas;
}
void AShooterCharacter::SwapToPrimaryWeapon()
{
	if (AreHandsLocked() || AreHandsBusy() || PutKnifeAway(EKnifeThen::Primary))
	{
		return;
	}
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		// Mid-reload as well: the reload is cut short
		if (Combat->ShouldSwapWeapons() && (Combat->CombatState == ECombatState::ECS_Unoccupied || (Combat->CombatState == ECombatState::ECS_Reloading && IsPlayerControlled())))
		{
			if (HasAuthority())
			{
				Combat->SwapWeapon();
			}
			else
			{
				Combat->CancelReload();
				PlaySwapMontage();
				Combat->CombatState = ECombatState::ECS_SwapingWeapons;
				bFinishedSwaping = false;
				Combat->ServerSwapWeapon();
			}
		}
	}
}
void AShooterCharacter::SwapToSecondaryWeapon()
{
	if (AreHandsLocked() || AreHandsBusy() || PutKnifeAway(EKnifeThen::Secondary))
	{
		return;
	}
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		// Mid-reload as well: the reload is cut short
		if (Combat->ShouldSwapWeapons() && (Combat->CombatState == ECombatState::ECS_Unoccupied || (Combat->CombatState == ECombatState::ECS_Reloading && IsPlayerControlled())))
		{
			if (HasAuthority())
			{
				Combat->SwapWeapon();
			}
			else
			{
				Combat->CancelReload();
				PlaySwapMontage();
				Combat->CombatState = ECombatState::ECS_SwapingWeapons;
				bFinishedSwaping = false;
				Combat->ServerSwapWeapon();
			}
		}
	}
}
void AShooterCharacter::AimButtonPressed()
{
	if (Combat && Combat->bHoldingTheFlag)
	{
		return;
	}
	if (bDisableGameplay || AreHandsBusy())
	{
		return;
	}
	if (Knife && Knife->IsOut())
	{
		Knife->Press(true);
		if (Combat) Combat->bAimButtonPressed = Knife->GetMove() == EKnifeMove::Away;   // the gun that comes up is aimed with
		return;
	}
	if (Combat)
	{
		Combat->SetAiming(true);
		// Aiming blocks sprinting (CanSprintState); UpdateSprint owns the transition so the move flag, bIsSprinting
		// and the server stay consistent (BUG-044)
		UpdateSprint();
	}
}
void AShooterCharacter::AimButtonReleased()
{
	// BUG-042: always clear the aim state, even when holding the flag or disabled (skip only the no-op case)
	if (Combat)
	{
		const bool bBlocked = Combat->bHoldingTheFlag || bDisableGameplay;
		if (!bBlocked || Combat->bAiming || Combat->bAimButtonPressed)
		{
			Combat->SetAiming(false);
		}
	}
}
void AShooterCharacter::FireButtonPressed()
{
	if (bIsOnLadder) return; // Can't shoot while climbing
	if (Combat && Combat->bHoldingTheFlag)
	{
		return;
	}
	if (bDisableGameplay)
	{
		return;
	}
	// Both hands are on the bomb: let go of the key first, then fight
	if (AreHandsBusy()) return;
	StopInspect();
	// The knife needs no stop, not even out of a sprint. On its way back the press is for the gun that comes up
	if (Knife && Knife->IsOut() && Knife->GetMove() != EKnifeMove::Away) { Knife->Press(false); return; }
	bFireHeld = true;
	if (IsSprinting())
	{
		// Lower-to-ready: drop the sprint (re-press sprint to run again), fire once the weapon is up
		bSprintButtonHeld = false;
		UpdateSprint();
		GetWorldTimerManager().SetTimer(SprintOutFireTimer, this, &AShooterCharacter::SprintOutFire, SprintOutFireDelay, false);
		return;
	}
	if (Combat)
	{
		Combat->FireButtonPressed(true);
	}
}
void AShooterCharacter::FireButtonReleased()
{
	bFireHeld = false;
	if (Knife) Knife->Release(false);
	// A waiting SprintOutFire goes on: a tap on the run is a shot as well
	// BUG-042: always clear the pressed state, even when holding the flag or disabled
	if (Combat)
	{
		Combat->FireButtonPressed(false);
	}
}
void AShooterCharacter::ReloadButtonPressed()
{
	if (Combat && Combat->bHoldingTheFlag)
	{
		return;
	}
	if (bDisableGameplay || AreHandsBusy())
	{
		return;
	}
	if (Combat)
	{
		Combat->Reload();
	}

}
ECombatState AShooterCharacter::GetCombatState() const
{
	if (Combat == nullptr) return ECombatState::ECS_MAX;
	return Combat->CombatState;
}
void AShooterCharacter::SetHoldingTheFlag(bool bHolding)
{
	if (Combat == nullptr) return;
	if (bHolding && Knife) Knife->StowNow();
	Combat->bHoldingTheFlag = bHolding;
}
bool AShooterCharacter::IsHoldingTheFlag() const
{
	if (Combat == nullptr) return false;
	return Combat->bHoldingTheFlag;
}
bool AShooterCharacter::IsLocallyReloading()
{
	if (Combat == nullptr) return false;
	return Combat->bLocallyReloading;
}
void AShooterCharacter::SetSniperScopeVisible(bool bVisible)
{
	if (bVisible == bSniperScopeShown) return;
	bSniperScopeShown = bVisible;
	ShowSnipeScopeWidget(bVisible);
}

void AShooterCharacter::SetBotSprint(bool bSprint)
{
	if (IsPlayerControlled()) return;
	bSprintButtonHeld = bSprint;
}
void AShooterCharacter::SetBotAiming(bool bAim)
{
	if (IsPlayerControlled() || Combat == nullptr) return;
	Combat->SetAiming(bAim);
}
bool AShooterCharacter::GetBotWeaponStatus(int32& OutMagAmmo, int32& OutMagCapacity, int32& OutCarried, bool& bOutAutomatic, bool& bOutSecondaryUsable) const
{
	if (Combat == nullptr || Combat->EquippedWeapon == nullptr) return false;
	AWeapon* Weapon = Combat->EquippedWeapon;
	OutMagAmmo = Weapon->GetAmmo();
	OutMagCapacity = Weapon->GetMagCapacity();
	OutCarried = Combat->CarriedAmmo;
	bOutAutomatic = Weapon->bAutomatic;
	bOutSecondaryUsable = false;
	if (AWeapon* Secondary = Combat->SecondaryWeapon)
	{
		const int32* Carried = Combat->CarriedAmmoMap.Find(Secondary->GetWeaponType());
		bOutSecondaryUsable = Secondary->GetAmmo() > 0 || (Carried && *Carried > 0);
	}
	return true;
}
void AShooterCharacter::BotSwapWeapon()
{
	if (IsPlayerControlled() || !HasAuthority()) return;
	SwapToPrimaryWeapon();
}
bool AShooterCharacter::BotEquipOverlappingWeapon(const AWeapon* Expected)
{
	if (IsPlayerControlled() || !HasAuthority() || bDisableGameplay || Combat == nullptr) return false;
	if (Combat->bHoldingTheFlag || Combat->CombatState != ECombatState::ECS_Unoccupied) return false;
	// Racks hold several guns close together: OverlappingWeapon is only the last one touched. A bot standing at
	// the gun it walked to takes that gun.
	AWeapon* ToEquip = OverlappingWeapon;
	if (Expected != nullptr)
	{
		const bool bAtExpected = IsOverlappingActor(Expected) || FVector::Dist(GetActorLocation(), Expected->GetActorLocation()) < 220.f;
		if (!bAtExpected || Expected->GetOwner() != nullptr) return false;
		ToEquip = const_cast<AWeapon*>(Expected);
	}
	if (ToEquip == nullptr) return false;
	Combat->EquipWeapon(ToEquip);
	if (OverlappingWeapon == ToEquip) OverlappingWeapon = nullptr;
	return true;
}
bool AShooterCharacter::GetBotLoadout(EWeaponType& OutPrimary, bool& bOutHasSecondary, EWeaponType& OutSecondary, int32& OutSecondaryRounds, int32& OutFrags, int32& OutSmokes) const
{
	if (Combat == nullptr) return false;
	OutFrags = Combat->Gerandes;
	OutSmokes = Combat->SmokeGerandes;
	bOutHasSecondary = false;
	OutSecondaryRounds = 0;
	OutSecondary = EWeaponType::EWT_Pistol;
	if (Combat->EquippedWeapon == nullptr) return false;
	OutPrimary = Combat->EquippedWeapon->GetWeaponType();
	if (AWeapon* Secondary = Combat->SecondaryWeapon)
	{
		bOutHasSecondary = true;
		OutSecondary = Secondary->GetWeaponType();
		const int32* Carried = Combat->CarriedAmmoMap.Find(OutSecondary);
		OutSecondaryRounds = Secondary->GetAmmo() + (Carried ? *Carried : 0);
	}
	return true;
}
ETeam AShooterCharacter::GetTeam()
{
	// Not kept in ShooterPlayerState: PollInit takes that as "team look, name and start point are done", and whoever asked
	// first (minimap, bots) made it skip them
	const AShooterPlayerState* State = ShooterPlayerState ? ShooterPlayerState : GetPlayerState<AShooterPlayerState>();
	return State ? State->GetTeam() : ETeam::ET_NoTeam;
}

void AShooterCharacter::ServerShowDamageIndicator(const AController* By, const AActor* DamageCauser, float Damage)
{
	// Only the victim's owning client needs the indicator (NET-005). Send a location, not the actor: a projectile
	// causer is destroyed on impact and may never resolve on the client.
	if (DamageCauser == nullptr || !IsPlayerControlled() || Damage < 0.5f) return;   // a teammate's bullet that does nothing says nothing
	const AProjectile* Shot = Cast<AProjectile>(DamageCauser);
	const bool bBlast = Shot ? !Shot->IsA<AProjectileBullet>() : By == nullptr;
	// A blast comes from where it went off. A bullet is already in the body: it came from whoever fired it
	const APawn* Shooter = By ? By->GetPawn() : nullptr;
	ClientShowDamageIndicator(!bBlast && Shot && Shooter ? Shooter->GetActorLocation() : DamageCauser->GetActorLocation(), (uint8)FMath::Clamp(FMath::RoundToInt(Damage), 1, 255), bBlast);
}

void AShooterCharacter::ClientShowDamageIndicator_Implementation(FVector_NetQuantize From, uint8 Damage, bool bBlast)
{
	// Human-only (bots are locally controlled on the server, T-0018)
	if (!IsLocallyControlled() || !IsPlayerControlled()) return;
	UE_LOG(LogTemp, Verbose, TEXT("[HitFrom] %d%s from %s"), Damage, bBlast ? TEXT(" blast") : TEXT(""), *From.ToCompactString());
	FHitFrom::Add(HitsFrom, GetActorLocation(), From, Damage, bBlast, GetWorld()->GetTimeSeconds());
}

static FString LadderRoleName(const AActor* A)
{
	switch (A->GetLocalRole())
	{
	case ROLE_Authority: return TEXT("Server");
	case ROLE_AutonomousProxy: return TEXT("OwnerClient");
	case ROLE_SimulatedProxy: return TEXT("SimProxy");
	default: return TEXT("None");
	}
}

void AShooterCharacter::SetIsOnLadder(bool bOnLadder)
{
	{
		const UCharacterMovementComponent* M = GetCharacterMovement();
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s %s SetIsOnLadder(%d) cur=%d player=%d loc=%s mode=%d grav=%.2f vel=%s"),
			*GetName(), *LadderRoleName(this), bOnLadder ? 1 : 0, bIsOnLadder ? 1 : 0, IsPlayerControlled() ? 1 : 0,
			*GetActorLocation().ToCompactString(), M ? (int32)M->MovementMode.GetValue() : -1, M ? M->GravityScale : -1.f,
			M ? *M->Velocity.ToCompactString() : TEXT("-"));
	}
	// Bots climb where their path says so; only brushing against a ladder does nothing
	if (!IsPlayerControlled() && !bLinkClimb && GetLocalRole() != ROLE_SimulatedProxy) bOnLadder = false;
	else if (!bOnLadder && (bLinkClimb || bClimbOver)) return;   // on the way over the top the climb volume is left behind
	if (bOnLadder && !bIsOnLadder && GetWorld() && GetWorld()->GetTimeSeconds() < LadderReentryBlockedUntil)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s re-entry ignored (just left the ladder)"), *GetName());
		return;
	}
	// Overlap events fire on the server and on the owning client; both must apply the same change (NET-007).
	// Simulated proxies follow the replicated movement mode instead.
	if (GetLocalRole() == ROLE_SimulatedProxy) return;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (Movement == nullptr || bIsOnLadder == bOnLadder) return;
	// Climbed out of the volume: it may end well below the height at which the body passes over the edge
	if (!bOnLadder && Movement->MovementMode == MOVE_Flying && Movement->Velocity.Z > 40.f && GetFeetZ() > Ladder.LeaveHeight() - 60.f && StartClimbOver()) return;
	bIsOnLadder = bOnLadder;

	if (bIsOnLadder)
	{
		// Cache the values we override so they can be restored on exit (BUG-048)
		CachedMaxAcceleration = Movement->MaxAcceleration;
		CachedBrakingDecelerationFlying = Movement->BrakingDecelerationFlying;
		CachedMaxFlySpeed = Movement->MaxFlySpeed;
		CachedGravityScale = Movement->GravityScale;
		bLadderValuesCached = true;
		LadderSources.Reset();
		LadderLostTime = 0.f;
		LadderEnterLocation = GetActorLocation();
		// The climb pulls towards the middle of the ladder: sideways is measured from there
		if (FLadder::Find(this, Ladder)) LadderEnterLocation = FVector(Ladder.Stand().X, Ladder.Stand().Y, LadderEnterLocation.Z);
		ClimbAge = 0.f;
		bLadderFromAbove = Ladder.bValid && IsPlayerControlled() && GetFeetZ() > Ladder.Top - 60.f;
		if (IsPlayerControlled())
		{
			Ladder.FindWay(this);
			UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s top %.0f way %d over %.0f reach %.0f floor %.0f"), *GetName(), Ladder.Top, Ladder.bWay ? 1 : 0, Ladder.Over, Ladder.Reach, Ladder.Floor);
			TArray<AActor*> Overlapping;
			GetOverlappingActors(Overlapping);
			for (AActor* A : Overlapping)
			{
				if (A && !A->IsA<APawn>() && A != this) LadderSources.Add(A);
			}
			FString Names;
			for (const TWeakObjectPtr<AActor>& S : LadderSources) { if (S.IsValid()) Names += S->GetName() + TEXT(" "); }
			UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s sources: %s"), *GetName(), Names.IsEmpty() ? TEXT("(none)") : *Names);
		}

		// Enable flying movement for climbing
		Movement->SetMovementMode(MOVE_Flying);
		Movement->MaxFlySpeed = LadderClimbSpeed;

		// Configure movement to stop immediately when input stops (no sliding/drift)
		Movement->BrakingDecelerationFlying = 4000.f;  // High deceleration for instant stop
		Movement->MaxAcceleration = 2048.f;  // Responsive acceleration
		Movement->GravityScale = 0.f;  // No gravity while on ladder
	}
	else
	{
		// Restore first: the mode change below moves the capsule (floor snap), which can start an overlap with a
		// neighbouring ladder and re-enter SetIsOnLadder(true) before this function returns. That re-entry must
		// cache the normal values, not the zero gravity of the climb (the jump-and-float-away bug).
		if (bLadderValuesCached)
		{
			Movement->BrakingDecelerationFlying = CachedBrakingDecelerationFlying;
			Movement->MaxAcceleration = CachedMaxAcceleration;
			Movement->MaxFlySpeed = CachedMaxFlySpeed;
			Movement->GravityScale = CachedGravityScale;
			bLadderValuesCached = false;
		}

		// Return to walking movement, unless something already moved us off the ladder (e.g. a jump -> Falling)
		if (Movement->MovementMode == MOVE_Flying)
		{
			// Climbed past the last rung with no floor to be found there (StartClimbOver has all the others): up and over the edge
			const float Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const bool bOver = IsPlayerControlled() && Ladder.bValid && Feet > Ladder.Top - 60.f && Movement->Velocity.Z > 40.f;
			const FVector Over = Ladder.Out * -260.f + FVector(0.f, 0.f, Ladder.Edge > 60.f ? 620.f : 420.f);
			Movement->SetMovementMode(bOver ? MOVE_Falling : MOVE_Walking);
			if (bOver)
			{
				Movement->Velocity = Over;
				if (GetWorld()) LadderReentryBlockedUntil = GetWorld()->GetTimeSeconds() + 0.6f;
			}
		}
	}
}

float AShooterCharacter::GetFeetZ() const
{
	return GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
}

bool AShooterCharacter::StartClimbOver()
{
	if (bClimbOver) return true;
	if (!bIsOnLadder || !Ladder.bValid || !Ladder.bWay || bLinkClimb || !IsPlayerControlled()) return false;
	bClimbOver = true;
	ClimbOverTime = 0.f;
	// Somebody standing in the way up there must not hold a climber over the drop
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	return true;
}

void AShooterCharacter::EndClimbOver()
{
	if (!bClimbOver) return;
	bClimbOver = false;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void AShooterCharacter::BeforeClimbMove(float Push, float DeltaTime)
{
	ClimbAge += DeltaTime;
	if (bClimbOver) { ClimbOverTime += DeltaTime; return; }
	if (ClimbAge > 0.1f && Push <= 1.f) bLadderFromAbove = false;
	if (Push > 1.f && Ladder.bWay && !IsLadderHeldBack() && GetFeetZ() > Ladder.LeaveHeight()) StartClimbOver();
}

bool AShooterCharacter::JumpOffLadderTop()
{
	if (bClimbOver) return true;
	return Ladder.bWay && GetFeetZ() > Ladder.LeaveHeight() - 120.f && StartClimbOver();
}

bool AShooterCharacter::GetClimbOverVelocity(float DeltaTime, FVector& Wanted) const
{
	if (!bClimbOver || !Ladder.bValid || !Ladder.bWay) return false;
	const FVector Here = GetActorLocation();
	const float Past = Ladder.PastRungs(Here), Height = Ladder.Over - GetFeetZ(), Dt = FMath::Max(DeltaTime, 0.001f);
	// Beside the line from the rungs straight in
	const FVector Aside = (Ladder.Stand() - Ladder.Out * Past - Here) * FVector(1., 1., 0.);
	if (Past < 12.f && (Past < -8.f || FMath::Abs(Height) > 3.f || Aside.SizeSquared() > 25.f))
	{
		// First up, over the middle of the rungs
		Wanted = ((Ladder.Stand() - Here) * FVector(1., 1., 0.) * 9.f).GetClampedToMaxSize(260.f);
		Wanted.Z = FMath::Clamp(Height / Dt, -300.f, 300.f);
		return true;
	}
	Wanted = Ladder.Out * -260.f + (Aside * 9.f).GetClampedToMaxSize(120.f);
	Wanted.Z = FMath::Clamp(Height / Dt, -150.f, 150.f);
	return true;
}

void AShooterCharacter::AfterClimbMove()
{
	if (!bClimbOver) return;
	const bool bThere = Ladder.PastRungs(GetActorLocation()) >= Ladder.Reach - 2.f;
	if (!bThere && ClimbOverTime < 2.5f) return;
	if (!bThere)
	{
		// Something that was not there when the climb began holds the body: put onto the floor rather than dropped off the ladder
		UE_LOG(LogTemp, Log, TEXT("[Ladder] %s held on the way over at %s: put onto the platform"), *GetName(), *GetActorLocation().ToCompactString());
		const FVector Foot = Ladder.Stand() - Ladder.Out * FMath::Max(Ladder.Reach + 20.f, 70.f);
		SetActorLocation(FVector(Foot.X, Foot.Y, Ladder.Floor + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 40.f), false);
	}
	// Let go: the last bit down is a drop. Falling ends the ladder state (OnMovementModeChanged)
	const FVector In = Ladder.Out * -230.f;
	if (GetWorld()) LadderReentryBlockedUntil = GetWorld()->GetTimeSeconds() + 0.6f;
	if (UCharacterMovementComponent* Movement = GetCharacterMovement())
	{
		Movement->Velocity = In;
		Movement->SetMovementMode(MOVE_Falling);
	}
	EndClimbOver();
}

// ================== SPRINT SYSTEM ==================

void AShooterCharacter::SprintButtonPressed()
{
	// Keyboard (Left Shift) — hold to sprint.
	bSprintButtonHeld = true;
}

void AShooterCharacter::SprintButtonReleased()
{
	bSprintButtonHeld = false;
}

void AShooterCharacter::SprintToggleButtonPressed()
{
	// Controller (L3) — toggle: press to start running, press again to stop.
	if (IsAiming()) return;   // the same stick click leans left while aiming
	bSprintButtonHeld = !bSprintButtonHeld;
}

void AShooterCharacter::LeanPressed(int8 Side)
{
	// On a controller the stick clicks lean, only while aiming: click to lean, click again or stop aiming to stand straight
	const APlayerController* PC = Cast<APlayerController>(Controller);
	bool bPad = false;
	for (const ShooterBindings::FBinding& B : ShooterBindings::GetAll())
	{
		if (PC && B.Name == (Side < 0 ? FName("LeanLeft") : FName("LeanRight")))
		{
			const FKey Key = ShooterBindings::GetKey(B, true);
			bPad = Key.IsValid() && PC->IsInputKeyDown(Key);
		}
	}
	if (bPad)
	{
		if (!IsAiming()) return;
		bLeanClicked = LeanWish != Side;
		SetLean(bLeanClicked ? Side : 0);
		return;
	}
	(Side < 0 ? bLeanLeftHeld : bLeanRightHeld) = true;
	SetLean(Side);
}

void AShooterCharacter::LeanReleased(int8 Side)
{
	(Side < 0 ? bLeanLeftHeld : bLeanRightHeld) = false;
	if (!bLeanClicked) SetLean(bLeanLeftHeld ? -1 : bLeanRightHeld ? 1 : 0);
}

bool AShooterCharacter::HasSprintCombatBlock() const
{
	if (Combat == nullptr) return false;
	if (Combat->bAiming) return true;
	if (Combat->CombatState == ECombatState::ECS_Reloading || Combat->CombatState == ECombatState::ECS_ThrowingGernade) return true;
	// The owner predicts its reload before the server's CombatState replicates back
	if (IsLocallyControlled() && Combat->bLocallyReloading) return true;
	return false;
}

bool AShooterCharacter::CanSprintState(bool bCheckCrouch, bool bCheckCombat) const
{
	if (bCheckCombat && HasSprintCombatBlock()) return false;

	// Can't sprint if disabled
	if (bDisableGameplay) return false;

	// Can't sprint while on ladder
	if (bIsOnLadder) return false;

	// Can't sprint while crouching
	if (bCheckCrouch && bIsCrouched) return false;

	// Aiming / reloading / throwing are checked by HasSprintCombatBlock above

	// Can't sprint while holding flag
	if (Combat && Combat->bHoldingTheFlag) return false;

	// Can't sprint while eliminated
	if (bElimed) return false;

	return true;
}

bool AShooterCharacter::CanSprint() const
{
	// Must be moving to sprint, forward or sideways (no backward sprint: the legs can only warp up to 90 degrees)
	if (!CanSprintState() || CalculateSpeed() < 10.f) return false;
	const FVector Vel2D = GetVelocity().GetSafeNormal2D();
	return FVector::DotProduct(Vel2D, GetActorForwardVector().GetSafeNormal2D()) > -0.17f;   // within ~100 degrees of facing
}

void AShooterCharacter::UpdateSprint()
{
	// Only run on locally controlled characters
	if (!IsLocallyControlled()) return;

	// Determine if we should be sprinting
	bool bShouldSprint = bSprintButtonHeld && CanSprint();
	if (bShouldSprint && GetWorld() && GetWorld()->GetTimeSeconds() < SprintRetryBlockedUntil)
	{
		bShouldSprint = false; // server just rejected a sprint; don't spam requests
	}

	// The single place sprint transitions happen (BUG-044). The predicted move flag drives the speed; the server
	// validates it per move (ServerValidateSprintMove) and replicates bIsSprinting to the other clients.
	bIsSprinting = bShouldSprint;
	if (UShooterMovementComponent* ShooterMovement = GetShooterMovement())
	{
		ShooterMovement->bWantsToSprint = bShouldSprint;
	}
}

bool AShooterCharacter::ServerValidateSprintMove(bool bRequested, bool bMoveAiming)
{
	if (!HasAuthority()) return bRequested;

	// Speed is not checked here: the server's velocity lags the client's on the first frames of movement, which would
	// reject honest sprints (NET-003).
	// Hard blocks (disabled, ladder, flag, elim) and the move's own aim flag reject at once. Aim/reload/grenade state
	// learned by RPC arrives out of order with the moves (a held-back sprint move can land after the aim/reload RPC),
	// so those get a grace window of about one round trip before they reject (T-0012 review).
	bool bAllowed = bRequested && !bMoveAiming && CanSprintState(false, false);
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (HasSprintCombatBlock())
	{
		if (SprintCombatBlockStart < 0.f) SprintCombatBlockStart = Now;
		const APlayerState* PS = GetPlayerState();
		const float Grace = FMath::Clamp((PS ? PS->GetPingInMilliseconds() * 0.001f : 0.f) + 0.1f, 0.15f, 0.5f);
		if (Now - SprintCombatBlockStart > Grace) bAllowed = false;
	}
	else
	{
		SprintCombatBlockStart = -1.f;
	}
	if (bIsSprinting != bAllowed)
	{
		bIsSprinting = bAllowed;
	}

	if (bRequested && !bAllowed && GetWorld())
	{
		// Several in-flight moves may carry the rejected flag; notify the client at most a few times per second
		if (Now - LastSprintRejectNotifyTime > 0.25f)
		{
			LastSprintRejectNotifyTime = Now;
			ClientSprintRejected();
		}
	}
	return bAllowed;
}

void AShooterCharacter::ClientSprintRejected_Implementation()
{
	bIsSprinting = false;
	if (UShooterMovementComponent* ShooterMovement = GetShooterMovement())
	{
		ShooterMovement->bWantsToSprint = false;
	}
	SprintRetryBlockedUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + 0.5f : 0.f;
}

bool AShooterCharacter::RunsWithKnife() const
{
	if (GetLocalRole() == ROLE_SimulatedProxy) return Knife && Knife->IsOut();
	const UShooterMovementComponent* Legs = GetShooterMovement();
	return Legs && Legs->bWantsKnife;
}

float AShooterCharacter::GetGroundMoveSpeed(bool bAim, bool bSprint) const
{
	if (Knife && RunsWithKnife()) return (bSprint ? SprintSpeed : WalkSpeed) * Knife->GetPace();   // nothing to aim with
	const float Load = Combat && Combat->EquippedWeapon ? Combat->EquippedWeapon->GetMoveSpeed() : 1.f;
	if (bAim && Combat)
	{
		return Combat->AimWalkSpeed * Load;
	}
	return (bSprint ? SprintSpeed : WalkSpeed) * Load;
}

bool AShooterCharacter::IsAimingConst() const
{
	return Combat && Combat->bAiming;
}

void AShooterCharacter::SetAimMoveFlag(bool bAim)
{
	if (UShooterMovementComponent* ShooterMovement = GetShooterMovement())
	{
		ShooterMovement->bWantsToAim = bAim;
	}
}

UShooterMovementComponent* AShooterCharacter::GetShooterMovement() const
{
	return Cast<UShooterMovementComponent>(GetCharacterMovement());
}

// ==================== AUDIO FUNCTIONS ====================

void AShooterCharacter::PlayCharacterSound(USoundBase* Sound, float VolumeMultiplier, bool bWithMovement, float From, float For, float Pitch)
{
	if (!Sound) return;
	UE_LOG(LogTemp, Verbose, TEXT("[Heard] %s %s %.2f"), *GetName(), *Sound->GetName(), VolumeMultiplier);

	UAudioComponent* Playing = nullptr;
	const bool bWhole = !bWithMovement && For <= 0.f;
	// For the local human player, play 2D sound (no attenuation). Bots are locally controlled on the server and
	// must use 3D sound, or the host would hear every bot's sounds at full volume (T-0018).
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		if (bWhole) UGameplayStatics::PlaySound2D(this, Sound, VolumeMultiplier, Pitch, From);
		else Playing = UGameplayStatics::SpawnSound2D(this, Sound, VolumeMultiplier, Pitch, From);
	}
	// For other characters (server or other clients), play 3D spatial sound
	else
	{
		// Sounds that bring no distance model would be heard at full volume all over the map
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		USoundAttenuation* Carry = Audio && Sound->GetAttenuationSettingsToApply() == nullptr ? Audio->GetBodyAttenuation() : nullptr;
		const float Loud = VolumeMultiplier * UShooterAudioSubsystem::Importance(this);
		if (bWhole) UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator, Loud, Pitch, From, Carry);
		else Playing = UGameplayStatics::SpawnSoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator, Loud, Pitch, From, Carry);
	}
	if (Playing && bWithMovement) MoveSounds.Add(Playing);
	if (Playing && For > 0.f) Playing->StopDelayed(For);
}

void AShooterCharacter::CryOut(bool bDying)
{
	// The killing hit has its own voice; not every hit gets one, and a burst gets one only
	UShooterAudioSubsystem* Audio = GetNetMode() == NM_DedicatedServer ? nullptr : UShooterAudioSubsystem::Get(this);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Audio == nullptr || (!bDying && (Health <= 0.f || Now - CriedAt < 2.2 || FMath::FRand() > 0.6f))) return;
	CriedAt = Now;
	// Everybody keeps one voice for the match, the same on every machine
	static const TCHAR* Voices[2][3] = { { TEXT("Pain_A"), TEXT("Pain_B"), TEXT("Pain_C") }, { TEXT("Death_A"), TEXT("Death_B"), TEXT("Death_C") } };
	const APlayerState* State = GetPlayerState();
	Audio->PlayBody(this, Voices[bDying][State ? FMath::Abs(State->GetPlayerId()) % 3 : 0], bDying ? 0.6f : 0.45f, bDying ? 0.35f : 0.22f, ECarry::Voice);
}

bool AShooterCharacter::IsStandingStill() const
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || !Move->IsMovingOnGround() || IsSliding()) return false;
	// The own player stops within a tenth of a second of letting go: that is the moment that counts
	const bool bLetGo = IsLocallyControlled() && IsPlayerControlled() && Move->GetCurrentAcceleration().IsNearlyZero();
	return bLetGo || GetVelocity().SizeSquared2D() < FMath::Square(60.f);
}

void AShooterCharacter::UpdateGearSounds()
{
	if (MoveSounds.Num() == 0 || !(IsStandingStill() || IsAimingConst())) return;
	for (const TWeakObjectPtr<UAudioComponent>& Sound : MoveSounds) if (Sound.IsValid() && Sound->IsPlaying()) Sound->FadeOut(0.07f, 0.f);
	MoveSounds.Reset();
}

void AShooterCharacter::PlayGear()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	if (Move == nullptr || !Move->IsMovingOnGround() || IsSliding() || Speed < 120.f || GetNetMode() == NM_DedicatedServer) return;
	const bool bRun = IsSprinting();
	const float Pace = FMath::GetMappedRangeValueClamped(FVector2D(200.f, 450.f), FVector2D(0.35f, 1.f), Speed);
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	if (const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr)
	{
		const TArray<TObjectPtr<USoundBase>>& Rattles = bRun ? Gun->RattleRun : Gun->RattleWalk;
		if (Rattles.Num() > 0)
		{
			int32 Next = FMath::RandRange(0, Rattles.Num() - 1);
			if (Next == LastRattle) Next = (Next + 1) % Rattles.Num();
			LastRattle = Next;
			PlayCharacterSound(Rattles[Next], Gun->RattleVolume * Pace * FMath::FRandRange(0.7f, 1.f), true);
		}
	}
	const TArray<TObjectPtr<USoundBase>>& Sounds = bRun ? GearRunSounds : GearWalkSounds;
	if (Sounds.Num() == 0)
	{
		// Straps, pouches and cloth: under the steps, never on top of them
		UAudioComponent* Playing = nullptr;
		if (Audio) Audio->PlayBody(this, bRun ? TEXT("Gear_Run") : TEXT("Gear_Walk"), GearVolume * Pace, GearVolume * Pace * 0.8f, ECarry::Tiny, 1.f, &Playing);
		if (Playing) MoveSounds.Add(Playing);
		return;
	}
	int32 Pick = FMath::RandRange(0, Sounds.Num() - 1);
	if (Pick == LastGearSound) Pick = (Pick + 1) % Sounds.Num();
	LastGearSound = Pick;
	// Aiming and crouching move slowly and carefully, and sound like it
	PlayCharacterSound(Sounds[Pick], GearVolume * Pace * FMath::FRandRange(0.85f, 1.f), true);
}

void AShooterCharacter::PlayFootstep()
{
	// Blended clips can both report the same step, and a clip that blends out still reports steps nobody takes
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStepTime < (IsSprinting() ? 0.2 : 0.24) || bElimed || IsStandingStill()) return;
	// Over the sights everybody sets the feet down without a sound, gear and all
	const bool bSilent = IsAimingConst() && !IsClimbing();
	UE_LOG(LogTemp, Verbose, TEXT("[Step] %s %s %s"), *GetName(), *LadderRoleName(this), bSilent ? TEXT("silent") : TEXT("heard"));
	if (bSilent) return;
	LastStepTime = Now;
	MoveSounds.RemoveAll([](const TWeakObjectPtr<UAudioComponent>& Sound) { return !Sound.IsValid() || !Sound->IsPlaying(); });
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this))
	{
		UAudioComponent* Step = Audio->PlayStep(this, UShooterAudioSubsystem::PaceOf(this));
		if (Step && !IsClimbing()) MoveSounds.Add(Step);
	}
	PlayGear();
}

void AShooterCharacter::UpdateSprintFootsteps(float DeltaTime)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	if (SlideScrapeAudio)
	{
		if (!IsSliding())
		{
			// Safety net: the slide ended without going through the stop path
			SlideScrapeAudio->FadeOut(SlideScrapeFadeOut, 0.f);
			SlideScrapeAudio = nullptr;
		}
		else
		{
			const float SpeedAlpha = FMath::Clamp(GetVelocity().Size2D() / 900.f, 0.f, 1.f);
			SlideScrapeAudio->SetVolumeMultiplier(SlideLevel * SlideScrapeVolume * (0.25f + 0.75f * SpeedAlpha));
		}
	}
	if (!SprintFootstepSound || !Move || !IsSprinting() || !Move->IsMovingOnGround() || IsSliding())
	{
		SprintStepAccum = SprintStepDistance * 0.6f;   // first step lands shortly after a sprint starts
		return;
	}
	SprintStepAccum += GetVelocity().Size2D() * DeltaTime;
	if (SprintStepAccum >= SprintStepDistance)
	{
		SprintStepAccum = FMath::Fmod(SprintStepAccum, SprintStepDistance);
		PlayFootstep();
		// Bot hearing (T-0021): sprint footsteps are audible at short range
		if (HasAuthority())
		{
			UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 0.5f, this, 0.f, FName("Footstep"));
		}
	}
}

bool AShooterCharacter::IsSliding() const
{
	const UShooterMovementComponent* Move = GetShooterMovement();
	return Move && Move->IsSliding();
}

void AShooterCharacter::OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode)
{
	Super::OnMovementModeChanged(PrevMovementMode, PreviousCustomMode);

	// Leaving Flying while on a ladder (jumping off it, landing on the top) must drop the ladder state, or the
	// zero gravity set for climbing stays on and a jump carries the player upward forever.
	if (bIsOnLadder || PrevMovementMode == MOVE_Flying)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s %s movement mode %d -> %d onLadder=%d"), *GetName(), *LadderRoleName(this),
			(int32)PrevMovementMode, GetCharacterMovement() ? (int32)GetCharacterMovement()->MovementMode.GetValue() : -1, bIsOnLadder ? 1 : 0);
	}
	if (bIsOnLadder && GetCharacterMovement() && GetCharacterMovement()->MovementMode != MOVE_Flying)
	{
		UCharacterMovementComponent* Movement = GetCharacterMovement();
		const bool bJumpedOff = Movement->MovementMode == MOVE_Falling && Movement->Velocity.Z > 1.f;
		EndClimbOver();
		SetIsOnLadder(false);
		if (bJumpedOff)
		{
			// Jumping off a ladder pushes the player back, away from the rungs (runs in the predicted move on both sides)
			const FVector Away = -GetActorForwardVector().GetSafeNormal2D();
			Movement->Velocity.X = Away.X * 300.f;
			Movement->Velocity.Y = Away.Y * 300.f;
		}
	}

	const bool bWasSliding = PrevMovementMode == MOVE_Custom && PreviousCustomMode == UShooterMovementComponent::CMOVE_Slide;
	const bool bNowSliding = IsSliding();
	if (bNowSliding && !bWasSliding)
	{
		StartSlideEffects();
	}
	else if (bWasSliding && !bNowSliding)
	{
		StopSlideEffects();
	}
}

void AShooterCharacter::OnRep_SlideFx()
{
	if (bSlideFx) StartSlideEffects(); else StopSlideEffects();
}

void AShooterCharacter::StartSlideEffects()
{
	if (bSlideFxActive) return;
	bSlideFxActive = true;
	UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim && SlideAnimation)
	{
		// The same slot as the hands' clips. Stopping one of those left its owner in the middle of a swap for good: they play on beside it
		if (UAnimMontage* Slide = UAnimMontage::CreateSlotAnimationAsDynamicMontage(SlideAnimation, SlideSlotName, 0.12f, 0.2f, 1.f, 1000))
		{
			const bool bHands = HasHandsClip();
			// The engine stops one clip with root motion for the next, whatever the last argument says
			if (bHands) Slide->bEnableRootMotionTranslation = Slide->bEnableRootMotionRotation = false;
			Anim->Montage_Play(Slide, 1.f, EMontagePlayReturnType::MontageLength, 0.f, !bHands);
		}
	}
	PlayCharacterSound(SlideStartSound, 1.2f);
	if (SlideScrapeAudio) { SlideScrapeAudio->Stop(); SlideScrapeAudio = nullptr; }
	SlideLevel = 1.f;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) SlideScrapeAudio = Audio->PlaySlide(this, SlideLevel);
	if (SlideScrapeAudio == nullptr && SlideScrapeSound)
	{
		SlideScrapeAudio = UGameplayStatics::SpawnSoundAttached(SlideScrapeSound, GetRootComponent(), NAME_None,
			FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, SlideScrapeVolume);
		if (SlideScrapeAudio && IsLocallyControlled() && IsPlayerControlled()) SlideScrapeAudio->bAllowSpatialization = false;   // centred for its own player
	}
}

void AShooterCharacter::StopSlideEffects()
{
	if (!bSlideFxActive) return;
	bSlideFxActive = false;
	if (UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr)
	{
		// Seen from outside, getting up takes a little longer than the own hands do
		Anim->StopSlotAnimation(inFirst && IsLocallyControlled() && IsPlayerControlled() ? 0.2f : 0.3f, SlideSlotName);
	}
	if (SlideScrapeAudio)
	{
		SlideScrapeAudio->FadeOut(SlideScrapeFadeOut, 0.f);
		SlideScrapeAudio = nullptr;
	}
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this); Audio && Audio->HasSet(TEXT("Slide_End")))
	{
		// The boots catch the ground and the gear follows
		Audio->PlayStep(this, EStepPace::Jog);
		Audio->PlayBody(this, TEXT("Slide_End"), 0.8f, 0.45f, ECarry::Close);
	}
	else PlayCharacterSound(SlideEndSound, 0.8f);
}


void AShooterCharacter::UpdateClimb()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	// Nothing but a ladder makes a soldier fly, and that is what other machines get to know
	const bool bOn = !bElimed && Move && Move->MovementMode == MOVE_Flying && (bIsOnLadder || GetLocalRole() == ROLE_SimulatedProxy);
	if (bOn && !Ladder.bValid && FLadder::Find(this, Ladder) && bIsOnLadder && IsPlayerControlled()) Ladder.FindWay(this);
	// Over the edge the rungs are out of reach: the body no longer hangs on them, and the gun comes back
	const bool bNow = bOn && !(Ladder.bValid && Ladder.PastRungs(GetActorLocation()) > 28.f);
	if (!bOn) Ladder.bValid = false;
	if (bNow != bClimbs)
	{
		bClimbs = bNow;
		if (bNow && Knife) Knife->StowNow();
		StowWeapon(bNow);
		if (!bNow)
		{
			if (GetWorld()) HandsFreeAt = GetWorld()->GetTimeSeconds() + 0.35f;
		}
		else if (IsLocallyControlled() && Combat)
		{
			Combat->FireButtonPressed(false);
			Combat->SetAiming(false);
		}
	}
	// A gun that changes while climbing is stowed as well
	else if (bClimbs && Combat && Combat->EquippedWeapon != Stowed.Get()) { StowWeapon(false); StowWeapon(true); }
}

void AShooterCharacter::StowWeapon(bool bStow)
{
	if (Combat == nullptr) return;
	if (bStow)
	{
		AWeapon* Gun = Combat->EquippedWeapon;
		Stowed = Gun;
		if (Gun == nullptr) return;
		if (Gun->GetWeaponType() == EWeaponType::EWT_Flag) return;
		// Back and thigh hold one gun each
		if (AWeapon* Second = Combat->SecondaryWeapon; Second && UCombatComponent::GoesOnThigh(Second) == UCombatComponent::GoesOnThigh(Gun))
		{
			Second->SetActorHiddenInGame(true);
			StowedBack = Second;
		}
		Combat->AttachActorToBackPack(Gun);
		return;
	}
	if (AWeapon* Second = StowedBack.Get()) Second->SetActorHiddenInGame(false);
	if (AWeapon* Gun = Stowed.Get())
	{
		if (Gun == Combat->EquippedWeapon && !bElimed && Gun->GetWeaponType() != EWeaponType::EWT_Flag) Combat->AttachActorToRightHand(Gun);
	}
	StowedBack.Reset();
	Stowed.Reset();
}

void AShooterCharacter::ValidateLadderState(float DeltaTime)
{
	// Bots are moved over ladders by their nav link (which keeps the state on while gliding over the top)
	if (!bIsOnLadder || bClimbOver || !IsPlayerControlled() || GetLocalRole() == ROLE_SimulatedProxy)
	{
		LadderLostTime = 0.f;
		LadderCheckAccum = 0.f;
		LadderLogAccum = 0.f;
		return;
	}
	LadderCheckAccum += DeltaTime;
	LadderLogAccum += DeltaTime;
	if (LadderCheckAccum < 0.05f) return;
	const float Step = LadderCheckAccum;
	LadderCheckAccum = 0.f;

	// Touching the ladder: one of the actors overlapped when the climb started, or (no sources recorded) any non-pawn actor
	bool bTouchingLadder = false;
	if (LadderSources.Num() > 0)
	{
		for (const TWeakObjectPtr<AActor>& Source : LadderSources)
		{
			if (Source.IsValid() && IsOverlappingActor(Source.Get())) { bTouchingLadder = true; break; }
		}
	}
	else
	{
		TArray<AActor*> Overlapping;
		GetOverlappingActors(Overlapping);
		for (AActor* A : Overlapping) { if (A && A != this && !A->IsA<APawn>()) { bTouchingLadder = true; break; } }
	}
	const FString Reason = !bTouchingLadder ? TEXT("not touching") : TEXT("");
	FString Exit = Reason;
	// A ladder is climbed straight up: once the player has moved well away sideways (stepped onto the tower
	// platform, strafed off the side) they are no longer on it, even if the tower actor still overlaps them
	const float Drift = FVector::Dist2D(GetActorLocation(), LadderEnterLocation);
	if (Drift > 130.f) Exit = FString::Printf(TEXT("drifted %.0f sideways"), Drift);
	const float Rise = GetActorLocation().Z - LadderEnterLocation.Z;

	if (LadderLogAccum >= 0.5f)
	{
		LadderLogAccum = 0.f;
		const UCharacterMovementComponent* M = GetCharacterMovement();
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s %s climbing loc=%s drift=%.0f rise=%.0f touching=%d sources=%d mode=%d grav=%.2f vel=%s"),
			*GetName(), *LadderRoleName(this), *GetActorLocation().ToCompactString(), Drift, Rise, bTouchingLadder ? 1 : 0,
			LadderSources.Num(), M ? (int32)M->MovementMode.GetValue() : -1, M ? M->GravityScale : -1.f, M ? *M->Velocity.ToCompactString() : TEXT("-"));
	}

	if (Exit.IsEmpty())
	{
		LadderLostTime = 0.f;
		return;
	}
	LadderLostTime += Step;
	if (LadderLostTime > 0.15f || Exit != Reason)
	{
		UE_LOG(LogTemp, Verbose, TEXT("[Ladder] %s %s forced off the ladder: %s"), *GetName(), *LadderRoleName(this), *Exit);
		LadderLostTime = 0.f;
		if (UWorld* World = GetWorld()) LadderReentryBlockedUntil = World->GetTimeSeconds() + 0.6f;
		SetIsOnLadder(false);
	}
}

bool AShooterCharacter::IsScoped() const
{
	if (Combat == nullptr || !Combat->bAiming || Combat->EquippedWeapon == nullptr || !Combat->EquippedWeapon->bThroughScope) return false;   // a sniper rifle with a small sight is not
	if (!IsPlayerControlled() || !IsLocallyControlled()) return true;
	// Aim still held while the hands reload or throw: the eye leaves the scope and comes back by itself. The scope stayed, and the rifle being loaded was seen in it
	return !AreHandsOffSights();
}

bool AShooterCharacter::AreHandsOffSights() const
{
	if (Combat == nullptr) return false;
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	return Combat->CombatState == ECombatState::ECS_Reloading || Combat->CombatState == ECombatState::ECS_ThrowingGernade || (Anim && ReloadMontage && Anim->Montage_IsActive(ReloadMontage));
}

bool AShooterCharacter::WantsEyeAtSight() const
{
	if (Combat == nullptr || !Combat->bAiming || bElimed || inFirst || Changefov || bIsOnLadder || bUsingBomb || !IsLocallyControlled() || !IsPlayerControlled()) return false;
	const AWeapon* Gun = Combat->EquippedWeapon;
	// The large scopes have their own way (IsScoped). A small sight without magnification stays over the shoulder like on any gun
	if (Gun == nullptr || Gun->bThroughScope || Gun->GetZoomedFov() > 45.f || !Gun->GetClass()->GetDefaultObject<AWeapon>()->bThroughScope) return false;
	return !AreHandsOffSights() && !IsClimbing();
}

bool AShooterCharacter::IsPlayingHandsAction() const
{
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim == nullptr) return false;
	for (const UAnimMontage* Montage : { ReloadMontage, ThrowGrenadeMontage, SwapMontage, ElimMontage })
	{
		// Active, not playing: a held grenade is a paused montage
		// The belt is laid in with the gun held as ever: only the left hand works
		if (Montage && Montage == ReloadMontage && Anim->Montage_GetCurrentSection(Montage) == FName("LMG")) continue;
		if (Montage && Anim->Montage_IsActive(Montage)) return true;
	}
	return false;
}

bool AShooterCharacter::HasHandsClip() const
{
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Anim == nullptr) return false;
	for (const UAnimMontage* Montage : { ReloadMontage, ThrowGrenadeMontage, SwapMontage }) if (Montage && Anim->Montage_IsActive(Montage)) return true;
	return false;
}

bool AShooterCharacter::IsPlayingSwap() const
{
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	return Anim && SwapMontage && Anim->Montage_IsActive(SwapMontage);
}

float AShooterCharacter::EyeRoom = 7.f;

void AShooterCharacter::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
	Super::CalcCamera(DeltaTime, OutResult);
	// Stairs: the body goes up a step's height in one picture and the eyes went with it, step by step.
	// The eyes now follow in a moment. Only sudden steps on the ground count; slopes, jumps, crouching and ladders are left alone
	{
		const double BodyZ = GetActorLocation().Z;
		const double Rise = BodyZ - StepEyeLastZ;
		const UCharacterMovementComponent* Move = GetCharacterMovement();
		const bool bOnGround = Move && Move->IsMovingOnGround() && !bClimbs;
		if (bOnGround && StepEyeLastZ != 0.0 && bIsCrouched == bStepEyeCrouched && FMath::Abs(Rise) > 6.0 && FMath::Abs(Rise) < 70.0) StepEye -= float(Rise);
		StepEyeLastZ = BodyZ;
		bStepEyeCrouched = bIsCrouched;
		StepEye = FMath::Clamp(StepEye, -70.f, 70.f) * FMath::Exp(-StepEyeSpeed * DeltaTime);
		if (!bOnGround && Move && Move->IsFalling()) StepEye = 0.f;
		OutResult.Location.Z += StepEye;
	}
	// On a ladder the eyes are over the shoulders, not a hand's breadth from the rungs: the own arms come into view
	ClimbEye = FMath::FInterpConstantTo(ClimbEye, bClimbs && Ladder.bValid && IsInFirstPersonView() ? 1.f : 0.f, DeltaTime, 5.f);
	if (bClimbs && Ladder.bValid) ClimbOut = Ladder.Out;
	if (ClimbEye > 0.f && CameraBoom)
	{
		// One fixed place: the usual eye turns about the neck and looks into the own chest from here
		const FVector Middle = GetActorLocation();
		// Looking back over the shoulder it goes behind the collar
		const float Away = FVector::DotProduct(FRotator(0.f, OutResult.Rotation.Yaw, 0.f).Vector(), ClimbOut);
		const FVector Eye = FVector(Middle.X, Middle.Y, CameraBoom->GetComponentLocation().Z + 15.f + ClimbEyeUp) + ClimbOut * FMath::Lerp(ClimbEyeBack, 34.f, FMath::SmoothStep(0.1f, 0.85f, Away));
		OutResult.Location = FMath::Lerp(OutResult.Location, Eye, FMath::SmoothStep(0.f, 1.f, ClimbEye));
	}

	// Over the bomb the eyes go where the head really is, in front of the own shoulders
	BombEye = FMath::FInterpConstantTo(BombEye, bUsingBomb && IsInFirstPersonView() && !bElimed ? 1.f : 0.f, DeltaTime, bUsingBomb ? 3.2f : 5.f);
	if (BombEye > 0.f && GetMesh() && !bElimed)
	{
		const FVector Eye = GetMesh()->GetSocketLocation(TEXT("neck_01")) + GetActorForwardVector() * 13.f + FVector(0.f, 0.f, 12.f);
		OutResult.Location = FMath::Lerp(OutResult.Location, Eye, FMath::SmoothStep(0.f, 0.8f, BombEye));
	}

	if (FMath::Abs(LeanAlpha) > 0.001f && !bElimed)
	{
		const bool bEye = IsInFirstPersonView() || IsScoped();
		const FVector Side = FRotationMatrix(FRotator(0.f, OutResult.Rotation.Yaw, 0.f)).GetUnitAxis(EAxis::Y);
		const FVector To = OutResult.Location + Side * LeanAlpha * (bEye ? 32.f : 45.f) - FVector(0.f, 0.f, (bEye ? 5.f : 3.f) * FMath::Abs(LeanAlpha));
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(LeanCamera), false, this);
		const bool bHit = GetWorld()->SweepSingleByChannel(Hit, OutResult.Location, To, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(bEye ? 8.f : 12.f), Params);
		OutResult.Location = bHit ? Hit.Location : To;
		OutResult.Rotation.Roll += (LeanAlpha + LeanSpeed * 0.022f) * (bEye ? 11.f : 4.f);   // the head tips first, the body follows
	}
	if (EyeRoom > 0.f && (IsInFirstPersonView() || IsScoped()) && !bElimed && ClimbEye <= 0.f && BombEye <= 0.f && GetWorld())
	{
		// The eye sits ahead of the body's middle, and crouched up to 40 cm above the top of its capsule (80 cm high, the eye
		// at 110): under a rock that leans out the body fits and the eye was inside the rock and looked through it.
		// From the middle of the body, which is always free, to where it wants to be
		const FVector Middle(GetActorLocation().X, GetActorLocation().Y, FMath::Min(OutResult.Location.Z, GetActorLocation().Z + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - EyeRoom));
		FHitResult Hit;
		FCollisionQueryParams Params(SCENE_QUERY_STAT(EyeRoom), false, this);
		if (Combat && Combat->EquippedWeapon) Params.AddIgnoredActor(Combat->EquippedWeapon);
		if (GetWorld()->SweepSingleByChannel(Hit, Middle, OutResult.Location, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(EyeRoom), Params))
			OutResult.Location = Hit.bStartPenetrating ? Middle : Hit.Location;
	}
	if (FirstPersonRig) FirstPersonRig->ModifyView(OutResult);
	if (bElimed && IsInFirstPersonView())
	{
		// Through the own eyes: the head drops to the ground, tips over and settles
		const float T = FMath::Max(0.f, GetWorld()->GetTimeSeconds() - ElimedAt);
		const float Fall = T < 0.5f ? FMath::Square(T / 0.5f) : 1.f - 0.07f * FMath::Exp(-(T - 0.5f) * 7.f) * FMath::Abs(FMath::Sin((T - 0.5f) * 14.f));
		FHitResult Floor;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(FallCamera), false, this);
		const bool bHit = GetWorld()->SweepSingleByChannel(Floor, OutResult.Location, OutResult.Location - FVector(0.f, 0.f, 260.f), FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Params);
		const float Low = bHit ? Floor.Location.Z + 4.f : OutResult.Location.Z - 130.f;
		OutResult.Location.Z = FMath::Lerp(OutResult.Location.Z, Low, Fall);
		OutResult.Rotation.Roll += 64.f * Fall;
		OutResult.Rotation.Pitch = FMath::Lerp(FRotator::NormalizeAxis(OutResult.Rotation.Pitch), 4.0, (double)Fall);
	}
}

FVector AShooterCharacter::GetShotEye() const
{
	const FVector Eye = GetPawnViewLocation();
	if (FMath::Abs(LeanAlpha) < 0.001f || GetWorld() == nullptr) return Eye;
	const FVector To = Eye + FRotationMatrix(FRotator(0.f, GetBaseAimRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y) * LeanAlpha * 40.f;
	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotEye), false, this);
	return GetWorld()->SweepSingleByChannel(Hit, Eye, To, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(6.f), Params) ? Hit.Location : To;
}

void AShooterCharacter::KeepBackOffWall(float DeltaTime)
{
	USkeletalMeshComponent* Body = GetMesh();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const AShooterCharacter* Usual = GetClass()->GetDefaultObject<AShooterCharacter>();
	if (Body == nullptr || Capsule == nullptr || GetWorld() == nullptr || Usual->GetMesh() == nullptr || bElimed || Body->IsSimulatingPhysics()) return;

	const float Reach = (bIsCrouched ? CrouchedBackDepth : BackDepth) - Usual->GetMesh()->GetRelativeLocation().X;   // from the middle of the capsule to the back
	float Wanted = 0.f;
	if (!bClimbs && Reach > Capsule->GetScaledCapsuleRadius())
	{
		// From above a step to the shoulders, as wide as the back
		const float Half = Capsule->GetScaledCapsuleHalfHeight();
		constexpr float Low = 48.f, Thick = 2.f;
		const float High = FMath::Max(Half * 2.f - 14.f, Low + 20.f);
		const FVector Start = GetActorLocation() + FVector(0.f, 0.f, (Low + High) * 0.5f - Half);
		const FVector Back = -FRotator(0.f, GetActorRotation().Yaw, 0.f).Vector();
		FCollisionResponseParams Solid;
		Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		Solid.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(BackToWall), false, this);
		if (GetWorld()->SweepSingleByChannel(Hit, Start, Start + Back * (Reach - Thick), Back.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector(Thick, 16.f, (High - Low) * 0.5f)), Params, Solid))
			Wanted = Hit.bStartPenetrating ? WallShift : FMath::Max(Reach - Thick - Hit.Distance, 0.f);
	}
	// In at once, faster than anybody runs. Out more slowly: the step away from the wall is felt right away.
	// Whoever turns round to the wall needs the room in front just as fast
	const float Yaw = GetActorRotation().Yaw;
	const float Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(WallShiftYaw, Yaw));
	WallShiftYaw = Yaw;
	const float Now = FMath::FInterpConstantTo(WallShift, Wanted, DeltaTime, Wanted > WallShift ? 900.f : FMath::Max(130.f, 3.f * Turned / FMath::Max(DeltaTime, 0.001f)));
	if (Now == WallShift) return;
	const float Step = Now - WallShift;
	WallShift = Now;
	BaseTranslationOffset.X += Step;   // the smoothing of other players starts from this one
	Body->SetRelativeLocation(Body->GetRelativeLocation() + FVector(Step, 0.f, 0.f));
}

#if UE_BUILD_SHIPPING
constexpr bool bSmoothStairs = true;
#else
static bool bSmoothStairs = true;
static FAutoConsoleVariableRef CVarSmoothStairs(TEXT("shooter.SmoothStairs"), bSmoothStairs, TEXT("The body glides over stairs (0 to compare)"));
#endif

void AShooterCharacter::SmoothStairs(float DeltaTime)
{
	USkeletalMeshComponent* Body = GetMesh();
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const UCharacterMovementComponent* Legs = GetCharacterMovement();
	if (Body == nullptr || Capsule == nullptr || Legs == nullptr || GetWorld() == nullptr || DeltaTime <= 0.f || bElimed || Body->IsSimulatingPhysics()) return;

	// Crouching and getting up put the body back to its plain height
	if (!FMath::IsNearlyEqual(BaseTranslationOffset.Z, StairBase + StairOff, 0.01)) { StairBase = BaseTranslationOffset.Z; const float Was = StairOff; StairOff = 0.f; if (CameraBoom) CameraBoom->TargetOffset.Z += Was; ShiftBody(Was); }

	const bool bGround = Legs->IsMovingOnGround() && !bClimbs;
	const double Feet = GetActorLocation().Z - Capsule->GetScaledCapsuleHalfHeight();
	const double Seen = Body->GetComponentLocation().Z - StairOff;   // for other players the network has a say in it as well
	const FVector Way = GetVelocity();
	float Off = StairOff, Wanted = 0.f;
	StairTime -= DeltaTime;
	if (Way.SizeSquared2D() < 900.f) StairTime = 0.f;   // whoever stands, stands on the step
	if (!bGround || (IsLocallyControlled() && IsInFirstPersonView()) || !bSmoothStairs) StairTime = 0.f;   // through the own eyes the hands stay with the eyes
	else if (bStairGround)
	{
		// A step is what the slope of the ground does not explain
		const FVector Up = Legs->CurrentFloor.HitResult.ImpactNormal;
		const double Rise = Feet - StairFeet, Slope = Up.Z > 0.2 ? -(Way.X * Up.X + Way.Y * Up.Y) / Up.Z * DeltaTime : 0.0;
		if (FMath::Abs(Rise) > 4.0 && FMath::Abs(Rise - Slope) > 3.0 && FMath::Abs(Rise) < 70.0) StairTime = 0.4f;
		if (StairTime > 0.f && FMath::Abs(Seen - StairSeen) < 70.0) { Off -= Seen - StairSeen; StairAim -= Seen - StairSeen; }
	}
	constexpr float Quick = 28.f;
	if (StairTime > 0.f)
	{
		// The middle of the steps around the feet, as far ahead as the smoothing is behind
		constexpr int32 Num = 7;
		constexpr float High = 75.f, Afloat = 2.15f;
		const float Long = 66.f * FMath::Min(1.f, Way.Size2D() / 300.f);
		const FVector Ahead = Way.GetSafeNormal2D();
		const FVector Middle = GetActorLocation() + Ahead * Way.Size2D() * (2.f / Quick);
		FCollisionResponseParams Solid;
		Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		Solid.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(Stairs), false, this);
		double Sum = 0.0;
		int32 Found = 0;
		for (int32 i = 0; i < Num; ++i)
		{
			const FVector At = Middle + Ahead * Long * (float(i) / (Num - 1) - 0.5f);
			FHitResult Hit;
			if (!GetWorld()->LineTraceSingleByChannel(Hit, FVector(At.X, At.Y, Feet + High), FVector(At.X, At.Y, Feet - High), ECC_Pawn, Params, Solid) || Hit.bStartPenetrating) continue;
			Sum += Hit.ImpactPoint.Z;
			++Found;
		}
		if (Found) Wanted = FMath::Clamp(float(Sum / Found + Afloat - Feet), -24.f, 24.f);
	}
	const float Share = 1.f - FMath::Exp(-Quick * DeltaTime);
	StairAim += (Wanted - StairAim) * Share;
	Off = FMath::Clamp(Off + (StairAim - Off) * Share, -45.f, 45.f);
	if (StairTime <= 0.f && FMath::Abs(Off) < 0.05f && FMath::Abs(StairAim) < 0.05f) Off = StairAim = 0.f;
	if (IsLocallyControlled() && IsInFirstPersonView()) Off = StairAim = 0.f;
	ShiftBody(Off);
	StairFeet = Feet;
	StairSeen = Seen;
	bStairGround = bGround;
}

void AShooterCharacter::ShiftBody(float Off)
{
	if (Off == StairOff) return;
	const FVector Step(0.0, 0.0, Off - StairOff);
	StairOff = Off;
	if (CameraBoom) CameraBoom->TargetOffset.Z -= Step.Z;   // the camera hangs on the body, but does not go along with it
	BaseTranslationOffset.Z = StairBase + StairOff;   // the smoothing of other players starts from this one
	GetMesh()->SetRelativeLocation(GetMesh()->GetRelativeLocation() + Step);
}

void AShooterCharacter::SetLean(int8 NewLean)
{
	if (LeanWish == NewLean) return;
	LeanWish = NewLean;
	UE_LOG(LogTemp, Verbose, TEXT("[Lean] %s wants %d at %.3f"), *GetName(), NewLean, GetWorld()->GetTimeSeconds());
	if (!HasAuthority()) ServerSetLean(NewLean);
}

void AShooterCharacter::ServerSetLean_Implementation(int8 NewLean)
{
	LeanWish = FMath::Clamp<int8>(NewLean, -1, 1);
}

void AShooterCharacter::UpdateLean(float DeltaTime)
{
	if (bLeanClicked && !IsAiming())
	{
		bLeanClicked = false;
		SetLean(0);
	}
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const bool bCan = LeanWish != 0 && !bElimed && !bDisableGameplay && !IsSprinting() && !IsSliding() && !bIsOnLadder
		&& Move && Move->IsMovingOnGround() && !(Combat && Combat->bHoldingTheFlag);
	float Target = bCan ? float(LeanWish) : 0.f;
	// The sound goes with a real lean only: not while running, sliding or in the air, where the key does nothing
	const int8 Leaning = bCan ? LeanWish : 0;
	if (Leaning != LeanHeard && IsLocallyControlled() && IsPlayerControlled())
	{
		const TCHAR* Set = Leaning != 0 ? TEXT("Lean_In") : TEXT("Lean_Out");
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		if (Audio && Audio->HasSet(Set)) { if (Leaning != 0 || !IsSprinting()) Audio->PlayBody(this, Set, 0.5f, 0.5f, ECarry::Tiny); }
		else if (Leaning != 0 && LeanSound) UGameplayStatics::PlaySound2D(this, LeanSound, 0.5f, FMath::FRandRange(0.95f, 1.05f));
	}
	LeanHeard = Leaning;
	if (bCan && GetWorld())
	{
		// Only as far as the head has room beside a wall
		const FVector Head = GetActorLocation() + FVector(0.f, 0.f, bIsCrouched ? 30.f : 60.f);
		const FVector Side = FRotationMatrix(FRotator(0.f, GetBaseAimRotation().Yaw, 0.f)).GetUnitAxis(EAxis::Y);
		FHitResult Hit;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(Lean), false, this);
		if (GetWorld()->SweepSingleByChannel(Hit, Head, Head + Side * Target * 40.f, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12.f), Params)) Target *= Hit.Time;
	}
	// A soft spring: eases in, swings through and settles with a hint of overshoot. Stepped finely, so it feels the same at any frame rate
	const AWeapon* Held = Combat ? Combat->EquippedWeapon : nullptr;
	const float Stiffness = 12.5f * (Held ? Held->GetLeanPace() : 1.f), Damping = 0.82f;   // the same gun on every machine, so everybody sees the same lean
	const float Before = FMath::Abs(LeanAlpha);
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 0.004f)
	{
		const float Dt = FMath::Min(Left, 0.004f);
		LeanSpeed += (Stiffness * Stiffness * (Target - LeanAlpha) - 2.f * Damping * Stiffness * LeanSpeed) * Dt;
		LeanAlpha += LeanSpeed * Dt;
	}
	if (Before < 0.9f && FMath::Abs(LeanAlpha) >= 0.9f) UE_LOG(LogTemp, Verbose, TEXT("[Lean] %s of %s over at %.3f"), *GetNameSafe(Held), *GetName(), GetWorld()->GetTimeSeconds());
	if (Target == 0.f && FMath::Abs(LeanAlpha) < 0.001f && FMath::Abs(LeanSpeed) < 0.01f) LeanAlpha = LeanSpeed = 0.f;
}

void AShooterCharacter::UpdateLyraGrip(float DeltaTime)
{
	if (!bUseLyraGrip || Combat == nullptr) return;
	AWeapon* Weapon = Combat->GetHudEquippedWeapon();
	if (Weapon == nullptr || Weapon->GetAttachParentSocketName() != FName("RightHandSocket")) return;

	// Old (pre-Lyra) montages still hold the gun the old way: fade the correction out while they play
	float Target = IsPlayingHandsAction() ? 0.f : 1.f;
	if (IsSliding()) Target = 0.f;   // slide still uses the old (Mixamo) animation
	LyraGripAlpha = FMath::FInterpTo(LyraGripAlpha, Target, DeltaTime, 12.f);

	FTransform Rel;
	Rel.Blend(FTransform::Identity, Weapon->GripOffset * LyraGripCorrection, LyraGripAlpha);
	GripNow = Rel;
	SeatGun();
}

bool AShooterCharacter::GetGunOnHand(const AWeapon* Gun, FTransform& OnHand) const
{
	static const FName Hand(TEXT("RightHandSocket"));
	const USkeletalMeshSocket* Socket = GetMesh() ? GetMesh()->GetSocketByName(Hand) : nullptr;
	if (!bUseLyraGrip || Gun == nullptr || Socket == nullptr || Gun->GetAttachParentSocketName() != Hand || Gun->GetAttachParentActor() != this) return false;
	OnHand = GripNow * Socket->GetSocketLocalTransform();
	return true;
}

void AShooterCharacter::SeatGun()
{
	AWeapon* Gun = Combat ? Combat->GetHudEquippedWeapon() : nullptr;
	FTransform OnHand;
	if (!GetGunOnHand(Gun, OnHand)) return;
	const UShooterAnimInstance* Anim = Cast<UShooterAnimInstance>(GetMesh()->GetAnimInstance());
	if (Anim == nullptr || Anim->GetCarrying().Equals(FTransform::Identity)) Gun->SetActorRelativeTransform(GripNow);
	else Gun->SetActorRelativeTransform((OnHand * Anim->GetCarrying()).GetRelativeTransform(GetMesh()->GetSocketByName(TEXT("RightHandSocket"))->GetSocketLocalTransform()));
	Gun->SetActorRelativeScale3D(FVector(Gun->CarriedSize));   // the grip is a place, not a size
}

void AShooterCharacter::TryStepOverSmallLip(float DeltaTime)
{
	// Walking, pushing forward, but stopped dead by something only a few cm tall (two meshes not quite level):
	// lift the capsule over it. Real walls / cover fail the "clear when raised" test and still block.
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move == nullptr || !Move->IsMovingOnGround() || bIsOnLadder || (!IsLocallyControlled() && !HasAuthority()))
	{
		LipStuckTime = 0.f;
		return;
	}
	FVector Wish = Move->GetCurrentAcceleration();
	Wish.Z = 0.f;
	const float Speed2D = Move->Velocity.Size2D();
	if (Wish.SizeSquared() < 1.f || Speed2D > Move->GetMaxSpeed() * 0.25f)
	{
		LipStuckTime = 0.f;
		return;
	}
	LipStuckTime += DeltaTime;
	if (LipStuckTime < 0.08f) return;
	LipStuckTime = 0.f;

	UWorld* World = GetWorld();
	const UCapsuleComponent* Cap = GetCapsuleComponent();
	if (World == nullptr || Cap == nullptr) return;
	const FVector Dir = Wish.GetSafeNormal();
	const FVector Start = GetActorLocation();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Cap->GetScaledCapsuleRadius(), Cap->GetScaledCapsuleHalfHeight());
	FCollisionQueryParams Params(SCENE_QUERY_STAT(StepOverLip), false, this);
	const ECollisionChannel Channel = Cap->GetCollisionObjectType();
	const float Probe = 12.f;

	// Only act when something really blocks straight ahead
	FHitResult Hit;
	if (!World->SweepSingleByChannel(Hit, Start, Start + Dir * Probe, FQuat::Identity, Channel, Shape, Params)) return;
	if (Hit.ImpactPoint.Z > Start.Z - Cap->GetScaledCapsuleHalfHeight() + 32.f) return;   // hit above shin height: a wall, not a lip

	for (const float Lift : { 8.f, 16.f, 26.f })
	{
		const FVector Up = Start + FVector(0.f, 0.f, Lift);
		if (World->SweepTestByChannel(Start, Up, FQuat::Identity, Channel, Shape, Params)) break;          // no headroom
		if (World->SweepTestByChannel(Up, Up + Dir * Probe, FQuat::Identity, Channel, Shape, Params)) continue;
		SetActorLocation(Up + Dir * 4.f, true);
		return;
	}
}

void AShooterCharacter::CheckMovementSanity(float DeltaTime)
{
	UCharacterMovementComponent* M = GetCharacterMovement();
	if (M == nullptr || bIsOnLadder || GetLocalRole() == ROLE_SimulatedProxy) { RisingTime = 0.f; return; }
	const AShooterCharacter* Defaults = GetClass()->GetDefaultObject<AShooterCharacter>();
	const UCharacterMovementComponent* DM = Defaults ? Defaults->GetCharacterMovement() : nullptr;
	if (DM == nullptr) return;
	if (!FMath::IsNearlyEqual(M->GravityScale, DM->GravityScale) || M->MovementMode == MOVE_Flying)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Ladder] %s off the ladder but grav=%.2f (default %.2f) mode=%d: restoring"),
			*GetName(), M->GravityScale, DM->GravityScale, (int32)M->MovementMode.GetValue());
		M->GravityScale = DM->GravityScale;
		M->MaxFlySpeed = DM->MaxFlySpeed;
		M->BrakingDecelerationFlying = DM->BrakingDecelerationFlying;
		M->MaxAcceleration = DM->MaxAcceleration;
		bLadderValuesCached = false;
		if (M->MovementMode == MOVE_Flying) M->SetMovementMode(MOVE_Falling);
	}
	// Rising for seconds without a ladder is never right: log it once per second
	RisingTime = (M->IsFalling() && M->Velocity.Z > 50.f) ? RisingTime + DeltaTime : 0.f;
	if (RisingTime > 1.5f)
	{
		RisingTime = 0.5f;
		UE_LOG(LogTemp, Warning, TEXT("[Ladder] %s still rising: grav=%.2f gravZ=%.0f vel=%s loc=%s"), *GetName(),
			M->GravityScale, M->GetGravityZ(), *M->Velocity.ToCompactString(), *GetActorLocation().ToCompactString());
	}
}

void AShooterCharacter::WheelSwapWeapon()
{
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	// While aiming the wheel zooms, folds the magnifier and goes over to the second sight
	if (Combat && !bDisableGameplay && !bElimed && (IsScoped() || Combat->CanStepSight()))
	{
		const APlayerController* PC = Cast<APlayerController>(Controller);
		if (Now - LastWheelSwapTime < 0.08f) return;
		LastWheelSwapTime = Now;
		Combat->StepSight(PC && PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : PC && PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? -1 : 0);
		return;
	}
	if (Now - LastWheelSwapTime < 0.25f) return;   // one swap per wheel flick
	LastWheelSwapTime = Now;
	if (!PutKnifeAway(EKnifeThen::InHand)) SwapToPrimaryWeapon();
}

void AShooterCharacter::SprintOutFire()
{
	if (Combat && !bElimed && !bDisableGameplay && !bIsOnLadder && !IsSprinting())
	{
		Combat->FireButtonPressed(true);
		if (!bFireHeld) Combat->FireButtonPressed(false);   // let go of before the gun was up
	}
}

void AShooterCharacter::NoteNearMiss(float Strength, const FVector& Passed)
{
	if (!IsLocallyControlled() || !IsPlayerControlled() || bElimed) return;
	NearMiss = FMath::Max(NearMiss, FMath::Clamp(Strength, 0.f, 1.f));
	// Which side of the view it went by
	if (const APlayerController* PC = Cast<APlayerController>(Controller); PC && PC->PlayerCameraManager)
	{
		const FRotator View = PC->PlayerCameraManager->GetCameraRotation();
		const FVector Off = Passed - PC->PlayerCameraManager->GetCameraLocation();
		const FVector2D Side(FVector::DotProduct(Off, FRotationMatrix(View).GetUnitAxis(EAxis::Y)), -FVector::DotProduct(Off, FRotationMatrix(View).GetUnitAxis(EAxis::Z)));
		NearMissSide = Side.GetSafeNormal();
	}
	if (NearMissLook == nullptr)
	{
		// Edges only: a touch of colour split and grey at the rim, never over the aim point
		NearMissLook = NewObject<UPostProcessComponent>(this, TEXT("NearMissLook"));
		NearMissLook->bUnbound = true;
		NearMissLook->Priority = 50.f;
		NearMissLook->BlendWeight = 0.f;
		FPostProcessSettings& P = NearMissLook->Settings;
		P.bOverride_SceneFringeIntensity = true;
		P.SceneFringeIntensity = 1.6f;
		P.bOverride_VignetteIntensity = true;
		P.VignetteIntensity = 0.58f;
		P.bOverride_ColorSaturation = true;
		P.ColorSaturation = FVector4(0.9f, 0.9f, 0.9f, 1.f);
		NearMissLook->RegisterComponent();
	}
}

void AShooterCharacter::UpdateNearMiss(float DeltaTime)
{
	// Quick to come, gone in under a second
	NearMiss = FMath::Max(0.f, NearMiss - DeltaTime * 1.6f);
	if (bElimed) NearMiss = 0.f;
	if (NearMissLook) NearMissLook->BlendWeight = FMath::SmoothStep(0.f, 1.f, NearMiss) * 0.7f;
}
