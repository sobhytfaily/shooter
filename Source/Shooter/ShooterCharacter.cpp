// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterCharacter.h"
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

AShooterCharacter::AShooterCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UShooterMovementComponent>(ACharacter::CharacterMovementComponentName))
{

	PrimaryActorTick.bCanEverTick = true;

	// Default movement sounds (the Blueprint can override them)
	static ConstructorHelpers::FObjectFinder<USoundBase> FootstepFinder(TEXT("/Game/Sound/Footsteps/SCue_FS_Tile.SCue_FS_Tile"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideStartFinder(TEXT("/Game/Sound/Foley/S_Slide_Whoosh.S_Slide_Whoosh"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideImpactFinder(TEXT("/Game/Sound/Foley/SCue_Foley_Jumpland_Tile.SCue_Foley_Jumpland_Tile"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideScrapeFinder(TEXT("/Game/Sound/Foley/S_Slide_Whoosh.S_Slide_Whoosh"));
	static ConstructorHelpers::FObjectFinder<USoundBase> SlideEndFinder(TEXT("/Game/Sound/Foley/SCue_Foley_Run.SCue_Foley_Run"));
	SprintFootstepSound = FootstepFinder.Object;
	SlideStartSound = nullptr; // the whoosh below is the slide sound
	SlideImpactSound = SlideImpactFinder.Object;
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
	DOREPLIFETIME_CONDITION(AShooterCharacter, bIsSprinting, COND_SkipOwner);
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
	if (ElimBotEffect)
	{
		FVector ElimBotSpawnPoint(GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z + 100.f);
		ElimBotComponent = UGameplayStatics::SpawnEmitterAtLocation(
			GetWorld(),
			ElimBotEffect,
			ElimBotSpawnPoint
		);
	}
	if (ElimBotSoundSpawn)
	{
		UGameplayStatics::SpawnSoundAtLocation(
			this,
			ElimBotSoundSpawn,
			GetActorLocation()
		);
	}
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
	CheckMovementSanity(DeltaTime);
	TryStepOverSmallLip(DeltaTime);
	UpdateLyraGrip(DeltaTime);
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
	HideCameraWhenCharacterClose();

	PollInit();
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
	PlayerInputComponent->BindAction("Crouch", IE_Pressed, this, &AShooterCharacter::CrouchButtonPressed);
	// Hold-to-crouch (C by default): crouch / slide while held, stand on release. "Crouch" (Ctrl) stays a toggle.
	// Players with saved custom keybinds have a user Input.ini that replaces the default list: give them C too.
	if (UInputSettings* InputSettings = UInputSettings::GetInputSettings())
	{
		TArray<FInputActionKeyMapping> Existing;
		InputSettings->GetActionMappingByName(FName("CrouchHold"), Existing);
		if (Existing.Num() == 0)
		{
			InputSettings->AddActionMapping(FInputActionKeyMapping(FName("CrouchHold"), EKeys::C), true);
		}
	}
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
	PlayerInputComponent->BindAction("SwapToPrimary", IE_Pressed, this, &AShooterCharacter::SwapToPrimaryWeapon);
	PlayerInputComponent->BindAction("SwapToSecondary", IE_Pressed, this, &AShooterCharacter::SwapToSecondaryWeapon);
	// Mouse wheel cycles weapons (added at runtime so saved custom keybinds get it too)
	if (UInputSettings* InputSettings = UInputSettings::GetInputSettings())
	{
		TArray<FInputActionKeyMapping> Existing;
		InputSettings->GetActionMappingByName(FName("NextWeapon"), Existing);
		if (Existing.Num() == 0)
		{
			InputSettings->AddActionMapping(FInputActionKeyMapping(FName("NextWeapon"), EKeys::MouseScrollUp), false);
			InputSettings->AddActionMapping(FInputActionKeyMapping(FName("NextWeapon"), EKeys::MouseScrollDown), true);
		}
	}
	PlayerInputComponent->BindAction("NextWeapon", IE_Pressed, this, &AShooterCharacter::WheelSwapWeapon);

	// Smoke Grenade - hold to aim, release to throw
	PlayerInputComponent->BindAction("SmokeGernade", IE_Pressed, this, &AShooterCharacter::SmokeGernadeButtonPressed);
	PlayerInputComponent->BindAction("SmokeGernade", IE_Released, this, &AShooterCharacter::SmokeGernadeButtonReleased);

	PlayerInputComponent->BindAction("Sprint", IE_Pressed, this, &AShooterCharacter::SprintButtonPressed);
	PlayerInputComponent->BindAction("Sprint", IE_Released, this, &AShooterCharacter::SprintButtonReleased);
	PlayerInputComponent->BindAction("SprintToggle", IE_Pressed, this, &AShooterCharacter::SprintToggleButtonPressed);

}
void AShooterCharacter::MoveForward(float Value)
{
	if (bDisableGameplay)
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
	if (bDisableGameplay)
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
void AShooterCharacter::Turn(float Value)
{
	float Sensitivity = CachedMouseSensitivity;
	// Reduce look speed when scoped in with sniper on controller
	if (Combat && Combat->EquippedWeapon &&
		Combat->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle &&
		Combat->bAiming)
	{
		Sensitivity *= 0.35f;
	}
	// Gamepad stick is a rate: scale by DeltaTime (BUG-081). Mouse deltas are already per-frame.
	if (PlayerController == nullptr) PlayerController = Cast<AShooterPlayerController>(Controller);
	if (PlayerController && !FMath::IsNearlyZero(PlayerController->GetInputAnalogKeyState(EKeys::Gamepad_RightX)))
	{
		Value *= GamepadLookRate * (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	}
	AddControllerYawInput(Value * Sensitivity);
}
void AShooterCharacter::RefreshMouseSensitivity()
{
	float Sensitivity = 1.0f;
	if (GConfig)
	{
		GConfig->GetFloat(TEXT("Shooter.Settings"), TEXT("MouseSensitivity"), Sensitivity, GGameUserSettingsIni);
	}
	CachedMouseSensitivity = Sensitivity;
}
void AShooterCharacter::LookUp(float Value)
{
	float Sensitivity = CachedMouseSensitivity;
	// Reduce look speed when scoped in with sniper on controller
	if (Combat && Combat->EquippedWeapon &&
		Combat->EquippedWeapon->GetWeaponType() == EWeaponType::EWT_SniperRifle &&
		Combat->bAiming)
	{
		Sensitivity *= 0.35f;
	}
	// Gamepad stick is a rate: scale by DeltaTime (BUG-081). Mouse deltas are already per-frame.
	if (PlayerController == nullptr) PlayerController = Cast<AShooterPlayerController>(Controller);
	if (PlayerController && !FMath::IsNearlyZero(PlayerController->GetInputAnalogKeyState(EKeys::Gamepad_RightY)))
	{
		Value *= GamepadLookRate * (GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f);
	}
	AddControllerPitchInput(Value * Sensitivity);
}
void AShooterCharacter::EquipButtonPressed()
{
	if (bDisableGameplay)
	{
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
	if (Combat && Combat->EquippedWeapon == nullptr) return;

	// In first-person, always rotate with controller (no turn-in-place delay)
	if (inFirst)
	{
		bUseControllerRotationYaw = true;
		bRotateRootBone = false;
		TurningInPlace = ETurningInPlace::ETIP_NotTurning;
		AO_Yaw = 0.f;
		return;
	}

	float speed = CalculateSpeed();
	bool bIsInAir = GetCharacterMovement()->IsFalling();
	if (speed == 0.f && !bIsInAir)
	{
		   bRotateRootBone = true;
		   FRotator CurrentAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);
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
		StartingAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);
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
			StartingAimRotation = FRotator(0.f, GetBaseAimRotation().Yaw, 0.f);

		}
	}
	CalculateYO_Ptich();
}
void AShooterCharacter::ChangeFOV()
{
	Changefov = true;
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
		GetMesh()->HideBoneByName(FName("thigh_l"), PhysOp);
		GetMesh()->HideBoneByName(FName("thigh_r"), PhysOp);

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
	if (bDisableGameplay || bElimed) return;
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
	if (bDisableGameplay || bElimed) return;
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		Combat->SmokeGrenadeButtonPressed();
	}
}

void AShooterCharacter::SmokeGernadeButtonReleased()
{
	if (Combat)
	{
		Combat->SmokeGrenadeButtonReleased();
	}
}

void AShooterCharacter::RecieveDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatorController, AActor* DamageCauser)
{
	GameMode = GameMode == nullptr ? GetWorld()->GetAuthGameMode<AShooterGameMode>() : GameMode;
	if (bElimed || GameMode == nullptr) return;

	// Debug: Log damage received
	UE_LOG(LogTemp, Verbose, TEXT("RecieveDamage called: Damage=%f, Health Before=%f"), Damage, Health);

	const bool bEnvironmental = DamageCauser == this && InstigatorController == nullptr;   // fall damage
	bLastDamageEnvironmental = bEnvironmental;
	Damage = GameMode->CalculateDamage(InstigatorController, Controller ,Damage);

	// Debug: Log calculated damage
	UE_LOG(LogTemp, Verbose, TEXT("Calculated Damage=%f"), Damage);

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
				if (ShooterCharacter && ShooterCharacter->IsLocallyControlled())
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
	const bool bScopedSniper = IsScoped();
	const bool bTPClose = !bExitingFirstPerson && !inFirst && FollowCamera
		&& (FollowCamera->GetComponentLocation() - GetActorLocation()).Size() < CameraThreshold;
	// 0 = FPS, 1 = FPS scoped sniper, 2 = exiting FPS, 3 = TPS close, 4 = TPS far
	uint8 VisibilityMode = 4;
	if (bExitingFirstPerson) VisibilityMode = 2;
	else if (inFirst) VisibilityMode = bScopedSniper ? 1 : 0;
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
	if (inFirst && !bExitingFirstPerson)
	{
		// The first-person rig draws its own arms and gun; the real ones only cast the shadow then
		const bool bHideBody = bScopedSniper || (FirstPersonRig && FirstPersonRig->IsAvailable());

		if (Combat && Combat->EquippedWeapon && Combat->EquippedWeapon->GetWeaponMesh())
		{
			Combat->EquippedWeapon->SetWeaponOwnerNoSee(bHideBody);
			Combat->EquippedWeapon->GetWeaponMesh()->SetCastHiddenShadow(true);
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
		TArray<AActor*> PlayerStarts;
		UGameplayStatics::GetAllActorsOfClass(this, ATeamPlayerStart::StaticClass(), PlayerStarts);
		TArray<ATeamPlayerStart*> TeamPlayersStarts;
		for (auto Start : PlayerStarts)
		{
			ATeamPlayerStart* TeamStart = Cast<ATeamPlayerStart>(Start);
			if (TeamStart && TeamStart->Team == ShooterPlayerState->GetTeam())
			{
				TeamPlayersStarts.Add(TeamStart);
			}
		}
		if (TeamPlayersStarts.Num() > 0)
		{
			ATeamPlayerStart* ChosenPlayerStart = TeamPlayersStarts[FMath::RandRange(0, TeamPlayersStarts.Num() - 1)];
			SetActorLocationAndRotation(ChosenPlayerStart->GetActorLocation(), ChosenPlayerStart->GetActorRotation());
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
			AnimInstance->Montage_Play(ReloadMontage);
			FName SectionName;
			switch (Combat->EquippedWeapon->GetWeaponType())
			{
			case EWeaponType::EWT_AssualtRifle:
				SectionName = FName("Rifle");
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
	//Start DesolveEffect
	if (DesolveMaterialInstance)
	{
		DynamicDesolveMaterialInstance = UMaterialInstanceDynamic::Create(DesolveMaterialInstance, this);
		GetMesh()->SetMaterial(0, DynamicDesolveMaterialInstance);
		DynamicDesolveMaterialInstance->SetScalarParameterValue(TEXT("Desolve"), 0.55f);
		DynamicDesolveMaterialInstance->SetScalarParameterValue(TEXT("Glow"), 15.f);
	}
	StartDesolve();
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

	// Spawn elim bot
	if (ElimBotEffect)
	{
		FVector ElimBotSpawnPoint(GetActorLocation().X, GetActorLocation().Y, GetActorLocation().Z + 100.f);
		ElimBotComponent = UGameplayStatics::SpawnEmitterAtLocation(
			GetWorld(),
			ElimBotEffect,
			ElimBotSpawnPoint
			
		);
	}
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
	//Ammo when elimed
	if (PlayerController)
	{
		PlayerController->SetHudWeaponAmmo(0);
	}
	GetWorldTimerManager().SetTimer(ElimTimer, this, &AShooterCharacter::ElimTimerFinished, ElimDelay);

}

void AShooterCharacter::Elim(bool bPlayerLeftGame)
{
	DropOrDestroyWeapons();
	MulticaseElim(bPlayerLeftGame);
}
void AShooterCharacter::SetTeamColor(ETeam Team)
{
	if (GetMesh() == nullptr) return;
	switch (Team)
	{
	case ETeam::ET_GreenTeam:
		if (GreenMaterial) GetMesh()->SetMaterial(0, GreenMaterial);
		DesolveMaterialInstance = TeamDesolveMaterialInstance;
		break;
	case ETeam::ET_GreyTeam:
		if (GreyMaterial) GetMesh()->SetMaterial(0, GreyMaterial);
		DesolveMaterialInstance = TeamDesolveMaterialInstance;
		break;
	case ETeam::ET_NoTeam:
		if (GreenMaterial) GetMesh()->SetMaterial(0, GreenMaterial);
		DesolveMaterialInstance = TeamDesolveMaterialInstance;
		break;
	case ETeam::ET_MAX:
		break;
	default:
		break;
	}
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
	if (bDisableGameplay)
	{
		return;
	}
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		if (Combat->ShouldSwapWeapons() && Combat->CombatState == ECombatState::ECS_Unoccupied)
		{
			if (HasAuthority())
			{
				Combat->SwapWeapon();
			}
			else
			{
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
	if (bDisableGameplay)
	{
		return;
	}
	if (Combat)
	{
		if (Combat->bHoldingTheFlag)
		{
			return;
		}
		if (Combat->ShouldSwapWeapons() && Combat->CombatState == ECombatState::ECS_Unoccupied)
		{
			if (HasAuthority())
			{
				Combat->SwapWeapon();
			}
			else
			{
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
	if (bDisableGameplay)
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
	if (bDisableGameplay)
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
	ShooterPlayerState = ShooterPlayerState == nullptr ? GetPlayerState<AShooterPlayerState>() : ShooterPlayerState;
	if (ShooterPlayerState == nullptr) return ETeam::ET_NoTeam;
	return ShooterPlayerState->GetTeam();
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
			Movement->SetMovementMode(MOVE_Walking);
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
	bSprintButtonHeld = !bSprintButtonHeld;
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
	if (bAim && Combat)
	{
		return Combat->AimWalkSpeed;
	}
	return bSprint ? SprintSpeed : WalkSpeed;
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
		UGameplayStatics::PlaySoundAtLocation(
			this,
			Sound,
			GetActorLocation(),
			VolumeMultiplier
		);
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
		PlayCharacterSound(SprintFootstepSound, SprintFootstepVolume);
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
	PlayCharacterSound(SlideImpactSound, 1.f);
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
	if (FirstPersonRig) FirstPersonRig->ModifyView(OutResult);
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
