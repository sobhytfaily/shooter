// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterCharacter.h"
#include "Components/PostProcessComponent.h"
#include "Shooter/Spawn/SpawnDrone.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/Search/SpectateCamera.h"
#include "Shooter/HUD/MatchIntro.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Weapon/HeadshotDamage.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/Weapon/Projectile.h"
#include "Sound/SoundAttenuation.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/SpringArmComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/WidgetComponent.h"
#include "Net/UnrealNetwork.h"
#include "Weapon.h"
#include "ShooterAnimInstance.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/BuffComponent.h"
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
#include "Misc/ScopeExit.h"
#include "Perception/AISense_Hearing.h"
#include "Shooter/Weapon/SmokeCloud.h"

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
			Box.Value->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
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
	DOREPLIFETIME(AShooterCharacter, bLastDamageEnvironmental);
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
	ASpawnDrone::Send(this, true);
	if (ElimBotSoundSpawn)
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
	// Do NOT call ChangeFOV() on respawn — camera state is managed by the engine/blueprint.
	// Calling it here would flip to first-person on every respawn.
	Changefov = false;
	inFirst = false;
	IntializedHud = false;
}
bool AShooterCharacter::IsPlayerControlled() const
{
	return Super::IsPlayerControlled() || (GetPlayerState() == nullptr && Cast<APlayerController>(Controller) != nullptr);
}

bool AShooterCharacter::GetVisibleSpot(const FVector& From, const AActor* Observer, FVector& OutSpot, bool bHeadFirst) const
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
		if (!GetWorld()->LineTraceTestByChannel(From, Spot, ECC_Visibility, Params) && !ASmokeCloud::Hides(GetWorld(), From, Spot))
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
	UpdateGearSounds(DeltaTime);
	ValidateLadderState(DeltaTime);
	UpdateClimb();
	if (Combat) Combat->UpdateHolster();
	CheckMovementSanity(DeltaTime);
	TryStepOverSmallLip(DeltaTime);
	UpdateLyraGrip(DeltaTime);
	UpdateReloadRound();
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
		const bool bScope = IsScoped() && !bElimed;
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
	}
	else bScopePulledIn = false;
	HideCameraWhenCharacterClose();

	PollInit();
	if (IsLocallyControlled() && IsPlayerControlled() && IsFirstPersonOnly()) Changefov = !inFirst && !bElimed;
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
							if (StaticComp != AttachedGernade)
							{
								StaticComp->SetOwnerNoSee(true);
							}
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
					if (StaticComp != AttachedGernade)
					{
						StaticComp->SetOwnerNoSee(false);
					}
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
	if (Combat && Combat->EquippedWeapon)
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
	PlayerInputComponent->BindAction("Equip", IE_Pressed, this, &AShooterCharacter::EquipButtonPressed);
	PlayerInputComponent->BindAction("Equip", IE_Released, this, &AShooterCharacter::EquipButtonReleased);
	PlayerInputComponent->BindAction("Crouch", IE_Pressed, this, &AShooterCharacter::CrouchButtonPressed);
	PlayerInputComponent->BindAction("CrouchHold", IE_Pressed, this, &AShooterCharacter::CrouchHoldPressed);
	PlayerInputComponent->BindAction("CrouchHold", IE_Released, this, &AShooterCharacter::CrouchHoldReleased);
	PlayerInputComponent->BindAction("Aim", IE_Pressed, this, &AShooterCharacter::AimButtonPressed);
	PlayerInputComponent->BindAction("Aim", IE_Released, this, &AShooterCharacter::AimButtonReleased);
	PlayerInputComponent->BindAction("Fire", IE_Pressed, this, &AShooterCharacter::FireButtonPressed);
	PlayerInputComponent->BindAction("Fire", IE_Released, this, &AShooterCharacter::FireButtonReleased);
	PlayerInputComponent->BindAction("Reload", IE_Pressed, this, &AShooterCharacter::ReloadButtonPressed);

	// Grenade - hold to aim, release to throw
	PlayerInputComponent->BindAction("Gernade", IE_Pressed, this, &AShooterCharacter::GernadeButtonPressed);
	PlayerInputComponent->BindAction("Gernade", IE_Released, this, &AShooterCharacter::GernadeButtonReleased);

	PlayerInputComponent->BindAction("ChangeFOV", IE_Pressed, this, &AShooterCharacter::ChangeFOV);
	PlayerInputComponent->BindAction("FireMode", IE_Pressed, this, &AShooterCharacter::FireModeButtonPressed);
	PlayerInputComponent->BindAction("SwapToPrimary", IE_Pressed, this, &AShooterCharacter::SwapToPrimaryWeapon);
	PlayerInputComponent->BindAction("SwapToSecondary", IE_Pressed, this, &AShooterCharacter::SwapToSecondaryWeapon);
	PlayerInputComponent->BindAction("NextWeapon", IE_Pressed, this, &AShooterCharacter::WheelSwapWeapon);

	// Smoke Grenade - hold to aim, release to throw
	PlayerInputComponent->BindAction("SmokeGernade", IE_Pressed, this, &AShooterCharacter::SmokeGernadeButtonPressed);
	PlayerInputComponent->BindAction("SmokeGernade", IE_Released, this, &AShooterCharacter::SmokeGernadeButtonReleased);
	PlayerInputComponent->BindAction("SwapTactical", IE_Pressed, this, &AShooterCharacter::SwapTacticalPressed);

	PlayerInputComponent->BindAction("Sprint", IE_Pressed, this, &AShooterCharacter::SprintButtonPressed);
	PlayerInputComponent->BindAction("Sprint", IE_Released, this, &AShooterCharacter::SprintButtonReleased);
	PlayerInputComponent->BindAction("SprintToggle", IE_Pressed, this, &AShooterCharacter::SprintToggleButtonPressed);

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
	return FMath::Clamp(FMath::Sqrt(Now / Hip), 0.15f, 1.f) * CachedAimSensitivity;
}

void AShooterCharacter::RefreshMouseSensitivity()
{
	float Sensitivity = 1.0f;
	if (GConfig)
	{
		GConfig->GetFloat(TEXT("Shooter.Settings"), TEXT("MouseSensitivity"), Sensitivity, GGameUserSettingsIni);
	}
	CachedMouseSensitivity = Sensitivity;
	CachedAimSensitivity = 1.f;
	CachedAimSensitivity = ShooterBindings::GetValue(TEXT("AimSensitivity"), 1.f);
	CachedPadSensitivity = ShooterBindings::GetValue(TEXT("PadSensitivity"), 1.f);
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
	if (bUsingBomb && IsPlayerControlled() && GetWorld()) LookAtBombUntil = GetWorld()->GetTimeSeconds() + 0.6f;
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

void AShooterCharacter::EquipButtonReleased()
{
	StopUsingBomb();
}

void AShooterCharacter::EquipButtonPressed()
{
	if (bDisableGameplay)
	{
		return;
	}
	// The bomb comes before a gun that happens to lie there
	if (const ABomb* Bomb = ABomb::Get(this); Bomb && Bomb->WhatCanDo(this) != EBombUse::None && GetCombatState() == ECombatState::ECS_Unoccupied)
	{
		SetUsingBomb(true);
		if (!HasAuthority()) ServerUseBomb(true);
		return;
	}
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		// Only pick up weapon if overlapping one
		if (OverlappingWeapon && Combat->CombatState == ECombatState::ECS_Unoccupied)
		{
			ServerEquipButtonPressed();
		}
	}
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
	if (IsScoped()) { Combat->StepScope(0); return; }   // a sniper has no fire modes
	Combat->NextFireMode();
}
void AShooterCharacter::ChangeFOV()
{
	if (IsFirstPersonOnly())
	{
		// The view cannot change here, so the controller's button for it is free
		if (bLookFromPad) SwapTacticalPressed();
		return;
	}
	Changefov = true;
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
	// No marker for a teammate, hurt or not: it would look like an enemy
	AShooterCharacter* Friend = Cast<AShooterCharacter>(Victim);
	if (Friend && Friend != this && GetTeam() != ETeam::ET_NoTeam && Friend->GetTeam() == GetTeam()) return;
	if (!bHeadShot) { ShowHitMarker(); return; }
	ShowHeadShotHitMarker();
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayInterface(TEXT("SW_Headshot"), 0.9f, FMath::FRandRange(0.98f, 1.03f));
}

void AShooterCharacter::RecieveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatorController, AActor* DamageCauser)
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	if (bElimed || GameMode == nullptr) return;
	// Fresh from the respawn, most players are still on the way down. Firing ends the protection
	const float Alive = GetWorld()->GetTimeSeconds() - SpawnedAtTime;
	if (Alive < SpawnProtection && LastShotTime < SpawnedAtTime && InstigatorController && InstigatorController != Controller) return;

	// Debug: Log damage received
	UE_LOG(LogTemp, Verbose, TEXT("RecieveDamage called: Damage=%f, Health Before=%f"), Damage, Health);

	const bool bEnvironmental = DamageCauser == this && InstigatorController == nullptr;   // fall damage
	bLastDamageEnvironmental = bEnvironmental;
	bLastHitHead = DamageType && DamageType->IsA<UHeadshotDamage>();
	const AProjectile* Shot = Cast<AProjectile>(DamageCauser);
	const AWeapon* Gun = Shot ? Shot->SourceWeapon.Get() : Cast<AWeapon>(DamageCauser);
	LastDamageCause = Gun ? (uint8)Gun->GetWeaponTypeConst() : Shot ? CauseGrenade : CauseNone;
	Damage = GameMode->CalculateDamage(InstigatorController, Controller ,Damage);

	// Debug: Log calculated damage
	UE_LOG(LogTemp, Verbose, TEXT("Calculated Damage=%f"), Damage);

	// Damage dealt, for the scoreboard: only the health really taken, and only from an enemy
	if (InstigatorController && InstigatorController != Controller && Damage > 0.f)
	{
		AShooterPlayerState* By = InstigatorController->GetPlayerState<AShooterPlayerState>();
		const AShooterPlayerState* Mine = GetPlayerState<AShooterPlayerState>();
		if (By && !(Mine && By->IsMateOf(Mine))) By->AddDamageDealt(FMath::Min(Damage, Health));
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
	UAnimInstance* AnimInstance = GetMesh()->GetAnimInstance();
	if (AnimInstance && !AnimInstance->IsAnyMontagePlaying() && !bEnvironmental)
	{
		PlayHitReactMontage();
	}
	if(Health == 0.f) 
	{
			PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(Controller) : PlayerController;
			// Kill marker is HUD feedback: only for a human attacker. Null for bots and environmental damage.
			AShooterPlayerController* AttackerContoller = Cast<AShooterPlayerController>(InstigatorController);
			if (AttackerContoller)
			{
				AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(AttackerContoller->GetCharacter());
				if (ShooterCharacter && ShooterCharacter->IsLocallyControlled() && (GetTeam() == ETeam::ET_NoTeam || ShooterCharacter == this || ShooterCharacter->GetTeam() != GetTeam()))
				{
					ShooterCharacter->ShowKillMarker();
				}
			}
			// Pass the generic controllers so kills by or on bots (AI controllers) still score
			GameMode->PlayerEliminated(this, Controller, InstigatorController);
	}
	if (!bEnvironmental)
	{
		ServerShowDamageIndicator(DamagedActor, DamageCauser);
	}
}

void AShooterCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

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
	const bool bThroughScope = bScopedSniper && !inFirst;   // over the shoulder, the eye goes to the scope
	const bool bTPClose = !bExitingFirstPerson && !inFirst && FollowCamera
		&& (FollowCamera->GetComponentLocation() - GetActorLocation()).Size() < CameraThreshold;
	// 0 = FPS, 1 = FPS scoped sniper, 2 = exiting FPS, 3 = TPS close, 4 = TPS far
	uint8 VisibilityMode = 4;
	if (bExitingFirstPerson) VisibilityMode = 2;
	else if (inFirst) VisibilityMode = bClimbs || bUsingBomb ? 6 : bScopedSniper ? 1 : 0;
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
		// On a ladder the body itself is seen, without its head: whole arms on the rungs, and the boots when looking down
		const bool bOwnBody = (bClimbs || bUsingBomb) && !bThroughScope;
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
			MaskMesh->SetVisibility(false);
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
		AWeapon* StartingWeapon = World->SpawnActor<AWeapon>(DefaultWeaponClass);
		if (StartingWeapon == nullptr) return;
		StartingWeapon->bDestroyWeapon = true;
		if (Combat)
		{
			Combat->EquipWeapon(StartingWeapon);
			if (StartingWeapon->GetPickUpWidget())
			{
				StartingWeapon->GetPickUpWidget()->DestroyComponent();
			}
		}
	}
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
	return (Combat && Combat->EquippedWeapon);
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
float AShooterCharacter::GetBeltLoad() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	if (Gun == nullptr || !Gun->LoadsBelt() || Anim == nullptr || ReloadMontage == nullptr || bElimed || !Anim->Montage_IsPlaying(ReloadMontage)) return -1.f;
	const int32 Section = ReloadMontage->GetSectionIndex(FName("LMG"));
	const float At = Anim->Montage_GetPosition(ReloadMontage);
	if (Section == INDEX_NONE || ReloadMontage->GetSectionIndexFromPosition(At) != Section) return -1.f;
	const float Load = (At - ReloadMontage->GetAnimCompositeSection(Section).GetTime()) / FMath::Max(ReloadMontage->GetSectionLength(Section), 0.1f);
	return Load < 0.995f ? Load : -1.f;
}

float AShooterCharacter::GetRocketLoad() const
{
	const AWeapon* Gun = Combat ? Combat->EquippedWeapon : nullptr;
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
	Way.Blend(InHand, FTransform(FQuat(FVector::ZAxisVector, UE_HALF_PI), Ahead), FMath::SmoothStep(0.28f, 0.52f, Load));
	const float In = FMath::SmoothStep(0.56f, 0.80f, Load);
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
	if (Load > 0.5f) Fist.Y = FMath::Max(Fist.Y, 50.5);
	Share = FMath::SmoothStep(0.28f, 0.34f, Load) * (1.f - FMath::SmoothStep(0.82f, 0.95f, Load));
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
	if (Gun && Gun->LoadsBelt())
	{
		const float Jolt = Gun->ShowReload(GetBeltLoad());
		if (Jolt != 0.f && FirstPersonRig) FirstPersonRig->Jolt(Jolt);
	}
	const float Load = GetRocketLoad();
	const bool bShow = Load > 0.22f && Load < 0.97f;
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
	// From here on the hand is led by the rocket
	if (Load < 0.28f) RocketInHand = GetRocketInFist(GunAt.InverseTransformPositionNoScale(Palm));
	const FTransform Round = GetRocketWay(Load, RocketInHand) * GunAt;
	ReloadRound->SetWorldLocationAndRotation(Round.GetLocation(), Round.GetRotation());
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
			FName SectionName;
			switch (Combat->EquippedWeapon->GetWeaponType())
			{
			case EWeaponType::EWT_AssualtRifle:
				SectionName = FName("Rifle");
				break;
			case EWeaponType::EWT_LMG:
				SectionName = FName("LMG");
				break;

			case EWeaponType::EWT_RocketLuncher:
				SectionName = FName("RocketLuncher");
				break;
			case EWeaponType::EWT_Pistol:
				SectionName = FName("Pistol");
				break;
			case EWeaponType::EWT_SMG:
				SectionName = FName("SMG");
				break;
			case EWeaponType::EWT_ShotGun:
				SectionName = FName("Shotgun");
				break;
			case EWeaponType::EWT_SniperRifle:
				SectionName = FName("Sniper");
				break;
			case EWeaponType::EWT_GranadeLuncher:
				SectionName = FName("GranadeLuncher");
				break;
			default:
				break;
			}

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
	}
}
void AShooterCharacter::MulticaseElim_Implementation(bool bPlayerLeftGame)
{
	bLeftGame = bPlayerLeftGame;	
	bElimed = true;
	PlayElimMontage();
	//Disabling Character Movement
	bDisableGameplay = true;
	GetCharacterMovement()->DisableMovement();
	if (Combat)
	{
		Combat->FireButtonPressed(false);
		Combat->CancelGrenade();
	}
	//Disabling Collision
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (AttachedGernade)
	{
		AttachedGernade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}

	// A bigger splash than a hit on the way down
	if (!bLeftGame) AShotMarks::DeathBlood(this);
	// Spawn elim bot
	if (!bLeftGame) ASpawnDrone::Send(this, false);
	if (ElimBotSound)
	{
		UGameplayStatics::SpawnSoundAtLocation(
			this,
			ElimBotSound,
			GetActorLocation()
		);
	}
	bool bHideSniperScope = IsLocallyControlled() && IsPlayerControlled() &&
		Combat &&
		Combat->bAiming && (Combat->EquippedWeapon == nullptr ||
		Combat->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle); // weapon is nulled on the server by DropOrDestroyWeapons
	if (bHideSniperScope)
	{
		SetSniperScopeVisible(false);
	}
	if (MaskMesh)
	{
		MaskMesh->SetVisibility(false);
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
		else AMatchIntroCamera::BeginRespawn(Cast<AShooterPlayerController>(Controller));
	}

}

void AShooterCharacter::Elim(bool bPlayerLeftGame)
{
	DropOrDestroyWeapons();
	MulticaseElim(bPlayerLeftGame);
}
const FTeamLook* AShooterCharacter::GetTeamLook(ETeam Team) const
{
	const TArray<FTeamLook>& Looks = Team == ETeam::ET_GreyTeam ? GreyTeamLooks : GreenTeamLooks;
	if (Team == ETeam::ET_NoTeam || Team == ETeam::ET_MAX || Looks.Num() == 0) return nullptr;
	// The id is the same on every machine and stays for the whole match
	const APlayerState* State = GetPlayerState();
	return &Looks[State ? FMath::Abs(State->GetPlayerId()) % Looks.Num() : 0];
}

void AShooterCharacter::SetTeamColor(ETeam Team)
{
	if (GetMesh() == nullptr || Team == ETeam::ET_MAX || bElimed) return;
	DesolveMaterialInstance = TeamDesolveMaterialInstance;
	if (LookTeam == Team) return;
	LookTeam = Team;

	const AShooterCharacter* Defaults = GetClass()->GetDefaultObject<AShooterCharacter>();
	const FTeamLook* Look = GetTeamLook(Team);
	USkeletalMesh* Body = Look && Look->Body ? Look->Body.Get() : Defaults->GetMesh()->GetSkeletalMeshAsset();
	UStaticMesh* Headwear = Look && Look->Headwear ? Look->Headwear.Get() : Defaults->MaskMesh ? Defaults->MaskMesh->GetStaticMesh().Get() : nullptr;
	UMaterialInterface* Clothes = Look && Look->Clothes ? Look->Clothes.Get() : Cast<UMaterialInterface>(Team == ETeam::ET_GreyTeam ? GreyMaterial : GreenMaterial);
	// The same skeleton: montages, sockets, weapons and hit boxes carry on
	if (Body && GetMesh()->GetSkeletalMeshAsset() != Body) GetMesh()->SetSkeletalMesh(Body, false);
	if (Clothes) GetMesh()->SetMaterial(0, Clothes);
	if (MaskMesh)
	{
		if (Headwear) MaskMesh->SetStaticMesh(Headwear);
		MaskMesh->SetMaterial(0, Look && Look->Headwear ? Clothes : Defaults->MaskMesh->GetMaterial(0));
	}
}

USkeletalMesh* AShooterCharacter::GetFirstPersonArms() const
{
	const FTeamLook* Look = GetTeamLook(LookTeam);
	return Look && Look->Arms ? Look->Arms.Get() : FirstPersonArmsMesh.Get();
}
void AShooterCharacter::Destroyed()
{
	Super::Destroyed();
	if (ElimBotComponent)
	{
		ElimBotComponent->DestroyComponent();
	}
	AShooterGameMode* ShooterGameMode = Cast<AShooterGameMode>(UGameplayStatics::GetGameMode(this));
	bool bMatchNotInProgress = ShooterGameMode && ShooterGameMode->GetMatchState() != MatchState::InProgress;
	if (Combat && Combat->EquippedWeapon && bMatchNotInProgress)
	{
		Combat->EquippedWeapon->Destroy();
	}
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
	Health = 0.f;
	UpdateHudHealth();
	GameMode->PlayerEliminated(this, Controller, nullptr);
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
void AShooterCharacter::SwapToPrimaryWeapon()
{
	if (bDisableGameplay || AreHandsBusy())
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
	if (bDisableGameplay || AreHandsBusy())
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
	GetWorldTimerManager().ClearTimer(SprintOutFireTimer);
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

void AShooterCharacter::ServerShowDamageIndicator(AActor* DamagedActor, AActor* DamageCauser)
{
	// Only the victim's owning client needs the indicator (NET-005). Send a location, not the actor: a projectile
	// causer is destroyed on impact and may never resolve on the client.
	if (DamageCauser)
	{
		ClientShowDamageIndicator(DamageCauser->GetActorLocation());
	}
}

void AShooterCharacter::ClientShowDamageIndicator_Implementation(FVector_NetQuantize CauserLocation)
{
	// Human-only (bots are locally controlled on the server, T-0018)
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		FRotator Direction = UKismetMathLibrary::FindLookAtRotation(GetActorLocation(), CauserLocation);
		FRotator PlayerRot = GetControlRotation();
		Angle = Direction.Yaw - PlayerRot.Yaw;
		ShowHitIndicator();
	}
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
	else if (!bOnLadder && bLinkClimb) return;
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
		if (IsPlayerControlled())
		{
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
			// Climbed past the last rung: up and over the edge, instead of bumping into it and sliding back onto the ladder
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

float AShooterCharacter::GetGroundMoveSpeed(bool bAim, bool bSprint) const
{
	const float Load = Combat && Combat->EquippedWeapon ? Combat->EquippedWeapon->CarrySpeed : 1.f;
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

void AShooterCharacter::PlayCharacterSound(USoundBase* Sound, float VolumeMultiplier)
{
	if (!Sound) return;

	// For the local human player, play 2D sound (no attenuation). Bots are locally controlled on the server and
	// must use 3D sound, or the host would hear every bot's sounds at full volume (T-0018).
	if (IsLocallyControlled() && IsPlayerControlled())
	{
		UGameplayStatics::PlaySound2D(this, Sound, VolumeMultiplier);
	}
	// For other characters (server or other clients), play 3D spatial sound
	else
	{
		// Sounds that bring no distance model would be heard at full volume all over the map
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		USoundAttenuation* Carry = Audio && Sound->GetAttenuationSettingsToApply() == nullptr ? Audio->GetBodyAttenuation() : nullptr;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator,
			VolumeMultiplier * UShooterAudioSubsystem::Importance(this), 1.f, 0.f, Carry);
	}
}

void AShooterCharacter::UpdateGearSounds(float DeltaTime)
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed = GetVelocity().Size2D();
	const bool bRun = IsSprinting();
	const TArray<TObjectPtr<USoundBase>>& Sounds = bRun ? GearRunSounds : GearWalkSounds;
	if (Sounds.Num() == 0 || !Move || !Move->IsMovingOnGround() || IsSliding() || Speed < 120.f)
	{
		GearStepAccum = 0.5f;   // the first hit comes with the first step
		return;
	}
	GearStepAccum += Speed * DeltaTime / (bRun ? SprintStepDistance : 210.f);
	if (GearStepAccum < 1.f) return;
	GearStepAccum = FMath::Fmod(GearStepAccum, 1.f);
	int32 Pick = FMath::RandRange(0, Sounds.Num() - 1);
	if (Pick == LastGearSound) Pick = (Pick + 1) % Sounds.Num();
	LastGearSound = Pick;
	// Aiming and crouching move slowly and carefully, and sound like it
	PlayCharacterSound(Sounds[Pick], GearVolume * FMath::GetMappedRangeValueClamped(FVector2D(200.f, 450.f), FVector2D(0.35f, 1.f), Speed) * FMath::FRandRange(0.85f, 1.f));
}

void AShooterCharacter::PlayFootstep()
{
	// Blended clips can both report the same step
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - LastStepTime < (IsSprinting() ? 0.2 : 0.24) || bElimed) return;
	LastStepTime = Now;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayStep(this, UShooterAudioSubsystem::PaceOf(this));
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
			SlideScrapeAudio->SetVolumeMultiplier(SlideScrapeVolume * (0.25f + 0.75f * SpeedAlpha));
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
		Anim->PlaySlotAnimationAsDynamicMontage(SlideAnimation, SlideSlotName, 0.12f, 0.2f, 1.f, 1000);
	}
	PlayCharacterSound(SlideStartSound, 1.2f);
	if (SlideScrapeAudio) { SlideScrapeAudio->Stop(); SlideScrapeAudio = nullptr; }
	if (SlideScrapeSound)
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
		Anim->StopSlotAnimation(0.2f, SlideSlotName);
	}
	if (SlideScrapeAudio)
	{
		SlideScrapeAudio->FadeOut(SlideScrapeFadeOut, 0.f);
		SlideScrapeAudio = nullptr;
	}
	PlayCharacterSound(SlideEndSound, 0.8f);
}


void AShooterCharacter::UpdateClimb()
{
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	// Nothing but a ladder makes a soldier fly, and that is what other machines get to know
	const bool bNow = !bElimed && Move && Move->MovementMode == MOVE_Flying && (bIsOnLadder || GetLocalRole() == ROLE_SimulatedProxy);
	if (bNow && !Ladder.bValid) FLadder::Find(this, Ladder);
	if (bNow != bClimbs)
	{
		bClimbs = bNow;
		StowWeapon(bNow);
		if (!bNow)
		{
			Ladder.bValid = false;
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
	if (!bIsOnLadder || !IsPlayerControlled() || GetLocalRole() == ROLE_SimulatedProxy)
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
	return Combat && Combat->bAiming && Combat->EquippedWeapon && Combat->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle;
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

bool AShooterCharacter::IsPlayingSwap() const
{
	const UAnimInstance* Anim = GetMesh() ? GetMesh()->GetAnimInstance() : nullptr;
	return Anim && SwapMontage && Anim->Montage_IsActive(SwapMontage);
}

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

void AShooterCharacter::SetLean(int8 NewLean)
{
	if (LeanWish == NewLean) return;
	LeanWish = NewLean;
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
	if (Leaning != 0 && Leaning != LeanHeard && LeanSound && IsLocallyControlled())
		UGameplayStatics::PlaySound2D(this, LeanSound, 0.5f, FMath::FRandRange(0.95f, 1.05f));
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
	const float Stiffness = 12.5f, Damping = 0.82f;
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 0.004f)
	{
		const float Dt = FMath::Min(Left, 0.004f);
		LeanSpeed += (Stiffness * Stiffness * (Target - LeanAlpha) - 2.f * Damping * Stiffness * LeanSpeed) * Dt;
		LeanAlpha += LeanSpeed * Dt;
	}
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
	Weapon->SetActorRelativeTransform(Rel);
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
	// Through the scope the wheel zooms
	if (IsScoped() && Combat && !bDisableGameplay && !bElimed)
	{
		const APlayerController* PC = Cast<APlayerController>(Controller);
		if (Now - LastWheelSwapTime < 0.08f) return;
		LastWheelSwapTime = Now;
		Combat->StepScope(PC && PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? 1 : PC && PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? -1 : 0);
		return;
	}
	if (Now - LastWheelSwapTime < 0.25f) return;   // one swap per wheel flick
	LastWheelSwapTime = Now;
	SwapToPrimaryWeapon();
}

void AShooterCharacter::SprintOutFire()
{
	if (bFireHeld && Combat && !bDisableGameplay && !bIsOnLadder && !IsSprinting())
	{
		Combat->FireButtonPressed(true);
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
