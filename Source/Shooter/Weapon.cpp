// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapon.h"
#include "Animation/AnimSequence.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h" 
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Flag.h"
#include "Net/UnrealNetwork.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Weapon/BulletShell.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Kismet/KismetMathLibrary.h"
#include "Shooter/ShooterComponent/CombatComponent.h"	
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Perception/AISense_Hearing.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"

// Sets default values
AWeapon::AWeapon()
{
	static ConstructorHelpers::FObjectFinder<USoundBase> Click(TEXT("/Game/Sound/GunShots/New/SW_Dry_Click"));
	DryClick = Click.Object;
 	// Set this actor to call Tick() every frame.  You can turn this off to improve performance if you don't need it.
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bNetUseOwnerRelevancy = true;        // a carried gun is seen wherever its player is
	SetNetCullDistanceSquared(FMath::Square(40000.f));
	SetReplicateMovement(true);

	WeaponMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Weapon Mesh"));
	SetRootComponent(WeaponMesh);
	WeaponMesh->SetReceivesDecals(false);   // site letters and bullet holes stay on the ground and walls

	WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	EnableCustomDepth(true);
	WeaponMesh->SetCustomDepthStencilValue(CUSTOM_DEPTH_BLUE);
	WeaponMesh->MarkRenderStateDirty();
	
	AreaSphere = CreateDefaultSubobject<USphereComponent>(TEXT("AreaSphere"));
	AreaSphere->SetupAttachment(RootComponent);
	AreaSphere->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	
	PickupWidget = CreateDefaultSubobject<UWidgetComponent>(TEXT("PickUpWidget"));
	PickupWidget->SetupAttachment(RootComponent);

}

void AWeapon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWeapon, WeaponState);
	DOREPLIFETIME_CONDITION(AWeapon, bUseServerSideRewind, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWeapon, Ammo, COND_OwnerOnly);
}



// Called when the game starts or when spawned
namespace
{
	/**
	 * Shot sounds built into the gun's own animation sit on the gun, a little beside the camera, so the player's own ones
	 * swing from ear to ear while moving. Within arm's reach of the camera they play centred; further away they keep
	 * their direction. Set in memory only: the assets are not ours to edit.
	 */
	void CentreCloseSounds()
	{
		static bool bDone = false;
		if (bDone) return;
		bDone = true;
		for (const TCHAR* Path : {
			TEXT("/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponShot_att.WeaponShot_att"),
			TEXT("/Game/MilitaryWeapSilver/Sound/Attenuation/WeaponHandling_att.WeaponHandling_att") })
		{
			if (USoundAttenuation* Att = LoadObject<USoundAttenuation>(nullptr, Path))
			{
				Att->AddToRoot();   // shared by every map; must not be reloaded without these values
				Att->Attenuation.NonSpatializedRadiusStart = FMath::Max(Att->Attenuation.NonSpatializedRadiusStart, 600.f);
				Att->Attenuation.NonSpatializedRadiusEnd = FMath::Max(Att->Attenuation.NonSpatializedRadiusEnd, 380.f);
			}
		}
	}
}

float AWeapon::ShowReload(float Load)
{
	if (!LoadsBelt() || WeaponMesh == nullptr) return 0.f;
	if (Load < 0.f)
	{
		if (ReloadShown < 0.f) return 0.f;
		ReloadShown = -1.f;
		WeaponMesh->SetPosition(ReloadMotion->GetPlayLength(), false);   // everything back in its place, also when it was broken off
		return 0.f;
	}
	if (ReloadShown < 0.f || WeaponMesh->GetSingleNodeInstance() == nullptr || WeaponMesh->GetSingleNodeInstance()->GetCurrentAsset() != ReloadMotion)
	{
		WeaponMesh->PlayAnimation(ReloadMotion, false);
		WeaponMesh->Stop();
	}
	WeaponMesh->SetPosition(Load * ReloadMotion->GetPlayLength(), false);
	float Jolt = 0.f;
	for (const FReloadCue& Cue : ReloadCues)
	{
		if (Cue.At > Load || Cue.At <= ReloadShown) continue;
		Jolt += Cue.Jolt;
		if (Cue.Sound && GetNetMode() != NM_DedicatedServer) UGameplayStatics::SpawnSoundAttached(Cue.Sound, WeaponMesh, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, Cue.Volume, FMath::FRandRange(0.98f, 1.02f));
	}
	ReloadShown = Load;
	return Jolt;
}

FReloadKey AWeapon::GetReloadHand(float Load) const
{
	int32 Next = 0;
	while (Next < ReloadHand.Num() && ReloadHand[Next].At <= Load) ++Next;
	if (Next == 0) return ReloadHand[0];
	if (Next >= ReloadHand.Num()) return ReloadHand.Last();
	const FReloadKey& A = ReloadHand[Next - 1];
	const FReloadKey& B = ReloadHand[Next];
	const double T = (Load - A.At) / FMath::Max(B.At - A.At, 0.001f);   // the keys lie close together, the easing is in them
	FReloadKey Out;
	Out.At = Load;
	Out.Wrist = FMath::Lerp(A.Wrist, B.Wrist, T);
	Out.Fingers = FMath::Lerp(A.Fingers, B.Fingers, T).GetSafeNormal();
	Out.Thumb = FMath::Lerp(A.Thumb, B.Thumb, T).GetSafeNormal();
	Out.Open = FMath::Lerp(A.Open, B.Open, (float)T);
	return Out;
}

void AWeapon::PlayDryClick()
{
	const double Now = FPlatformTime::Seconds();
	if (DryClick == nullptr || WeaponType == EWeaponType::EWT_Flag || Now - DryClickedAt < 0.1) return;
	DryClickedAt = Now;
	// The same snap, lower on big guns and higher on small ones
	float Pitch = 1.f;
	switch (WeaponType)
	{
	case EWeaponType::EWT_Pistol:         Pitch = 1.14f; break;
	case EWeaponType::EWT_SMG:            Pitch = 1.07f; break;
	case EWeaponType::EWT_ShotGun:
	case EWeaponType::EWT_SniperRifle:    Pitch = 0.92f; break;
	case EWeaponType::EWT_LMG:            Pitch = 0.84f; break;
	case EWeaponType::EWT_RocketLuncher:
	case EWeaponType::EWT_GranadeLuncher: Pitch = 0.80f; break;
	default: break;
	}
	UGameplayStatics::PlaySound2D(this, DryClick, 0.8f, Pitch * FMath::FRandRange(0.98f, 1.02f));
	UE_LOG(LogTemp, Log, TEXT("[Dry] click %s"), *GetClass()->GetName());
}

void AWeapon::PlayTail()
{
	if (BurstTail && WeaponState == EWeaponState::EWS_Equipped && GetNetMode() != NM_DedicatedServer) PlayShotSound(BurstTail, ShotVolume, FMath::FRandRange(0.97f, 1.03f));
}

void AWeapon::PlayShotSound(USoundBase* Sound, float Volume, float Pitch)
{
	const APawn* Shooter = Cast<APawn>(GetOwner());
	// Bots are locally controlled on the host and must stay in 3D
	if (Shooter && Shooter->IsLocallyControlled() && Shooter->IsPlayerControlled())
	{
		UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch);
	}
	else
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), Volume, Pitch);
	}
}

void AWeapon::BeginPlay()
{
	Super::BeginPlay();
	// Whatever is mounted on the top cover opens with it
	const int32 Lid = LoadsBelt() && WeaponMesh && WeaponMesh->GetSkeletalMeshAsset() ? WeaponMesh->GetBoneIndex(TEXT("Ammo")) : INDEX_NONE;
	if (Lid != INDEX_NONE)
	{
		const FReferenceSkeleton& Bones = WeaponMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		FTransform Rest = FTransform::Identity;
		for (int32 Bone = Lid; Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Rest = Rest * Bones.GetRefBonePose()[Bone];
		TArray<UStaticMeshComponent*> Parts;
		GetComponents(Parts);
		for (UStaticMeshComponent* Part : Parts)
		{
			if (!Part->ComponentHasTag(TEXT("Cover"))) continue;
			const FTransform OnLid = Part->GetRelativeTransform().GetRelativeTransform(Rest);
			Part->AttachToComponent(WeaponMesh, FAttachmentTransformRules::KeepRelativeTransform, TEXT("Ammo"));
			Part->SetRelativeTransform(OnLid);
		}
	}
	if (GetNetMode() != NM_DedicatedServer) CentreCloseSounds();

	// Attachments are part of the gun: ride on the gun mesh (so they drop, hide and highlight with it)
	// and never collide (they must not block shots or push the player)
	TArray<UMeshComponent*> Attachments;
	GetAttachmentMeshes(Attachments);
	for (UMeshComponent* Mesh : Attachments)
	{
		if (WeaponMesh && Mesh->GetAttachParent() != WeaponMesh && !Mesh->IsAttachedTo(WeaponMesh))
		{
			Mesh->AttachToComponent(WeaponMesh, FAttachmentTransformRules::KeepWorldTransform);
		}
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	EnableCustomDepth(WeaponMesh && WeaponMesh->bRenderCustomDepth);

	if(AreaSphere)
	{
		// On clients the state can arrive before this runs: a gun already in somebody's hands must not become a pickup again
		const bool bLying = WeaponState == EWeaponState::EWS_intial || WeaponState == EWeaponState::EWS_Dropped;
		AreaSphere->SetCollisionEnabled(bLying ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		AreaSphere->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Overlap);
		AreaSphere->OnComponentBeginOverlap.AddDynamic(this, &AWeapon::OnSphereOverlap);
		AreaSphere->OnComponentEndOverlap.AddDynamic(this, &AWeapon::OnSphereEndOverlap);
	}

	if (PickupWidget)
	{
		PickupWidget->SetVisibility(false);
	}

	bWantsServerSideRewind = bUseServerSideRewind;

	if (HasAuthority())
	{
		// Remember where map-placed weapons start so they can be respawned there after pickup.
		// Default/starting weapons also begin in EWS_intial but are flagged bDestroyWeapon before equip and are skipped.
		SpawnTransform = GetActorTransform();
		bPlacedInWorld = (WeaponState == EWeaponState::EWS_intial);
	}
}

void AWeapon::ScheduleRespawn()
{
	if (!HasAuthority() || !bRespawnAfterPickup || !bPlacedInWorld || bRespawnScheduled || bDestroyWeapon) return;
	if (WeaponType == EWeaponType::EWT_Flag) return;
	UWorld* World = GetWorld();
	if (World == nullptr) return;
	bRespawnScheduled = true;

	// Timer lives on the world (not this actor) so it still fires if this weapon is later dropped and despawns.
	const TSubclassOf<AWeapon> WeaponClass = GetClass();
	const FTransform RespawnTransform = SpawnTransform;
	FTimerHandle RespawnHandle;
	World->GetTimerManager().SetTimer(
		RespawnHandle,
		FTimerDelegate::CreateWeakLambda(World, [World, WeaponClass, RespawnTransform]()
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			World->SpawnActor<AWeapon>(WeaponClass, RespawnTransform, Params);
		}),
		FMath::Max(RespawnDelay, 0.1f),
		false);
}



void AWeapon::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OtherActor);
	if (ShooterCharacter)
	{
		if (WeaponType == EWeaponType::EWT_Flag && ShooterCharacter->GetTeam() == Team)
		{
			// Owning team touching their own dropped flag returns it to base immediately
			if (HasAuthority())
			{
				AFlag* OwnFlag = Cast<AFlag>(this);
				if (OwnFlag)
				{
					OwnFlag->ReturnToBaseIfDropped();
				}
			}
			return;
		}
		if (ShooterCharacter->IsHoldingTheFlag()) return;
		ShooterCharacter->SetOverlappingWeapon(this);
	}
}

void AWeapon::OnSphereEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex)
{
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OtherActor);
	if (ShooterCharacter)
	{
		if (WeaponType == EWeaponType::EWT_Flag && ShooterCharacter->GetTeam() == Team) return;
		if (ShooterCharacter->IsHoldingTheFlag()) return;

		// The character has no getter for its current overlapping weapon (ShooterCharacter.h is locked), so only clear
		// when no other weapon's pickup sphere still overlaps them; otherwise hand the prompt to that weapon.
		AWeapon* StillOverlapping = nullptr;
		TArray<AActor*> OverlappingActors;
		ShooterCharacter->GetOverlappingActors(OverlappingActors, AWeapon::StaticClass());
		for (AActor* Actor : OverlappingActors)
		{
			AWeapon* Other = Cast<AWeapon>(Actor);
			if (Other == nullptr || Other == this) continue;
			if (Other->GetWeaponType() == EWeaponType::EWT_Flag && Other->GetTeam() == ShooterCharacter->GetTeam()) continue;
			USphereComponent* OtherSphere = Other->GetAreaSphere();
			if (OtherSphere && OtherSphere->IsOverlappingActor(ShooterCharacter))
			{
				StillOverlapping = Other;
				break;
			}
		}
		ShooterCharacter->SetOverlappingWeapon(StillOverlapping);
	}
}



void AWeapon::SpendRound()
{
	// Guard clause: prevent spending ammo if magazine is empty
	if (Ammo <= 0)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Cannot spend round - Weapon %s has no ammo!"), *GetName());
		return;
	}

	Ammo = FMath::Clamp(Ammo - 1, 0, MagCapacity);
	SetHudAmmo();

	if (HasAuthority())
	{
		ClientUpdateAmmo(Ammo);
	}
	else
	{
		Sequence++;
	}

	// Log and notify if weapon is now empty after firing
	if (IsEmpty())
	{
		UE_LOG(LogTemp, Verbose, TEXT("Weapon %s magazine is now empty - reload needed!"), *GetName());
		// Note: Reload logic should be handled by CombatComponent based on reserve ammo availability
	}
}

void AWeapon::ClientUpdateAmmo_Implementation(int32 ServerAmmo)
{
	if (HasAuthority()) return;
	Ammo = ServerAmmo;
	Sequence--;
	Ammo -= Sequence;
	SetHudAmmo();
}
void AWeapon::AddAmmo(int32 AmmoToAdd)
{
	// Check if weapon was empty before adding ammo
	bool bWasEmpty = IsEmpty();

	// Clamp the ammo value to valid range
	Ammo = FMath::Clamp(Ammo + AmmoToAdd, 0, MagCapacity);

	SetHudAmmo();
	ClientAddAmmo(AmmoToAdd);

	// Handle empty-to-full transition (weapon went from empty to having ammo)
	if (bWasEmpty && Ammo > 0)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Weapon %s received ammo - now has %d/%d rounds"), *GetName(), Ammo, MagCapacity);

		// Trigger reload logic on server if weapon had no ammo but now has some
		if (HasAuthority())
		{
			// Notify the combat component or character that this weapon can now fire
			// This prevents the reload loop by making the transition explicit
			AActor* OwnerActor = GetOwner();
			if (OwnerActor)
			{
				AShooterCharacter* Character = Cast<AShooterCharacter>(OwnerActor);
				if (Character && Character->getCombatComponent())
				{
					// Signal that weapon has ammo available for firing
					// Actual reload trigger should be handled by CombatComponent
					UE_LOG(LogTemp, Verbose, TEXT("Notifying CombatComponent that %s has ammo available"), *GetName());
				}
			}
		}
	}
	else if (IsFull())
	{
		UE_LOG(LogTemp, Verbose, TEXT("Weapon %s is now full with %d/%d rounds"), *GetName(), Ammo, MagCapacity);
	}
	else if (Ammo > 0 && Ammo < MagCapacity)
	{
		UE_LOG(LogTemp, Verbose, TEXT("Weapon %s has %d/%d rounds"), *GetName(), Ammo, MagCapacity);
	}
}
void AWeapon::ClientAddAmmo_Implementation(int32 AmmoToAdd)
{
	if (HasAuthority()) return;

	// Check if weapon was empty before adding ammo
	bool bWasEmpty = IsEmpty();

	Ammo = FMath::Clamp(Ammo + AmmoToAdd, 0, MagCapacity);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter && PlayerCharacter->getCombatComponent())
	{
		// If weapon was empty and now has ammo, notify combat component
		if (bWasEmpty && Ammo > 0)
		{
			UE_LOG(LogTemp, Verbose, TEXT("Client: Weapon %s now has ammo after being empty"), *GetName());
			// Combat component can trigger reload based on this state change
		}

		// If magazine is now full, trigger end animation (e.g., for shotgun reload)
		if (IsFull())
		{
			PlayerCharacter->getCombatComponent()->JumpToShotgunEnd();
		}
	}

	SetHudAmmo();
}

void AWeapon::SetHudAmmo()
{
	// Only the equipped weapon drives the HUD ammo (not the secondary / dropped / initial weapons)
	if (WeaponState != EWeaponState::EWS_Equipped) return;

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter)
	{
		PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(PlayerCharacter->Controller) : PlayerController;
		if (PlayerController)
		{
			PlayerController->SetHudWeaponAmmo(Ammo);
		}
	}
}

FVector AWeapon::TraceEndWithScatter(const FVector& HitTarget, bool bIsAiming)
{
	const USkeletalMeshSocket* MuzzleFlashSocket = GetWeaponMesh()->GetSocketByName("MuzzleFlash");
	if (MuzzleFlashSocket == nullptr) return FVector();

	const FTransform SocketTransform = MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh());
	const FVector TraceStart = SocketTransform.GetLocation();
	const FVector ToTargetNormalized = (HitTarget - TraceStart).GetSafeNormal();

	// Determine scatter parameters based on aiming state
	float CurrentDistanceToSphere;
	float CurrentSphereRadius;

	if (bIsAiming)
	{
		if (!bAimingScatter) return HitTarget;
		CurrentDistanceToSphere = AimingDistanceToSphere;
		CurrentSphereRadius = AimingSphereRadius;
	}
	else
	{
		if (!bHipFireScatter) return HitTarget;
		CurrentDistanceToSphere = HipFireDistanceToSphere;
		CurrentSphereRadius = HipFireSphereRadius;
	}

	const FVector SphereCenter = TraceStart + ToTargetNormalized * CurrentDistanceToSphere;
	const FVector RandVec = UKismetMathLibrary::RandomUnitVector() * FMath::FRandRange(0.f, CurrentSphereRadius);
	const FVector EndLoc = SphereCenter + RandVec;
	FVector ToEndLoc = EndLoc - TraceStart;

	return FVector(TraceStart + ToEndLoc * TRACE_LENGHT / ToEndLoc.Size());
}

float AWeapon::CalculateDamageWithFalloff(float Distance, float BaseDamage) const
{
	if (!bUseDamageFalloff)
	{
		return BaseDamage;
	}

	// No falloff if within min distance
	if (Distance <= MinDamageDistance)
	{
		return BaseDamage;
	}

	// Apply min damage multiplier if beyond max distance
	if (Distance >= MaxDamageDistance)
	{
		return BaseDamage * MinDamageMultiplier;
	}

	// Linear interpolation between min and max distance
	float Alpha = (Distance - MinDamageDistance) / (MaxDamageDistance - MinDamageDistance);
	float DamageMultiplier = FMath::Lerp(1.0f, MinDamageMultiplier, Alpha);

	return BaseDamage * DamageMultiplier;
}



void AWeapon::OnRep_Owner()
{
	Super::OnRep_Owner();
	if (Owner == nullptr)
	{
		PlayerCharacter = nullptr;
		PlayerController = nullptr;
	}
	else
	{
		SetHudAmmo();
	}
}


void AWeapon::EnableCustomDepth(bool bEnable)
{
	if (WeaponMesh)
	{
		WeaponMesh->SetRenderCustomDepth(bEnable);
		// Highlight the attachments with the gun
		TArray<UMeshComponent*> Attachments;
		GetAttachmentMeshes(Attachments);
		for (UMeshComponent* Mesh : Attachments)
		{
			Mesh->SetCustomDepthStencilValue(WeaponMesh->CustomDepthStencilValue);
			Mesh->SetRenderCustomDepth(bEnable);
		}
	}
}

void AWeapon::GetAttachmentMeshes(TArray<UMeshComponent*>& Out) const
{
	Out.Reset();
	TInlineComponentArray<UMeshComponent*> Meshes(this);
	for (UMeshComponent* Mesh : Meshes)
	{
		if (Mesh && Mesh != WeaponMesh) Out.Add(Mesh);
	}
}

void AWeapon::SetWeaponOwnerNoSee(bool bNoSee)
{
	if (WeaponMesh) WeaponMesh->SetOwnerNoSee(bNoSee);
	TArray<UMeshComponent*> Attachments;
	GetAttachmentMeshes(Attachments);
	for (UMeshComponent* Mesh : Attachments)
	{
		Mesh->SetOwnerNoSee(bNoSee);
	}
}

void AWeapon::SetWeaponState(EWeaponState State)
{
	// Validate state transitions
	if (HasAuthority())
	{
		// Log state change information
		const FString OldState = StaticEnum<EWeaponState>()->GetValueAsString(WeaponState);
		const FString NewState = StaticEnum<EWeaponState>()->GetValueAsString(State);
		UE_LOG(LogTemp, Verbose, TEXT("Weapon %s state changing from %s to %s (Ammo: %d/%d)"), 
			*GetName(), *OldState, *NewState, Ammo, MagCapacity);
	}

	WeaponState = State;
	OnWeaponStateSet();
}

void AWeapon::OnWeaponStateSet()
{
	switch (WeaponState)
	{
	case EWeaponState::EWS_Equipped:
		OnWeaponEquipped();
		break;
	case EWeaponState::EWS_Dropped:
		OnWeaponDropped();
		break;
	case EWeaponState::EWS_EquippedSecondary:
		OnEquippedSecondary();
		break;
	}

	// Update ammo display whenever weapon state changes
	SetHudAmmo();
}

void AWeapon::OnPingTooHigh(bool bPingTooHigh)
{
	bUseServerSideRewind = bWantsServerSideRewind && !bPingTooHigh;
}



void AWeapon::OnRep_WeaponState()
{
	OnWeaponStateSet();
}

void AWeapon::OnRep_Ammo()
{
	// Update HUD when ammo is replicated from server
	SetHudAmmo();

	// Handle ammo state changes
	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter)
	{
		PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(PlayerCharacter->Controller) : PlayerController;
		if (PlayerController)
		{
			// Notify if weapon became empty
			if (IsEmpty())
			{
				// Could add additional logic here for empty state (e.g., disable firing, play sound)
				UE_LOG(LogTemp, Verbose, TEXT("Weapon %s is now empty"), *GetName());
			}
			// Notify if weapon is full
			else if (IsFull())
			{
				UE_LOG(LogTemp, Verbose, TEXT("Weapon %s is now full"), *GetName());
			}
		}
	}
}


void AWeapon::OnEquippedSecondary()
{
	GetWorldTimerManager().ClearTimer(DestroyWeaponTimer);
	ScheduleRespawn();
	ShowPickUpWidget(false);
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetSimulatePhysics(false);
	WeaponMesh->SetEnableGravity(false);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Explicitly hide pickup widget
	if (PickupWidget)
	{
		PickupWidget->SetVisibility(false);
	}

	if (WeaponType == EWeaponType::EWT_SMG)
	{
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	}
	EnableCustomDepth(false);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter)
	{
		if (bWantsServerSideRewind)
		{
			PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(PlayerCharacter->Controller) : PlayerController;
			if (PlayerController && HasAuthority())
			{
				PlayerController->HighPingDelegate.AddUniqueDynamic(this, &AWeapon::OnPingTooHigh);
			}
		}
	}
}

void AWeapon::OnWeaponEquipped()
{
	GetWorldTimerManager().ClearTimer(DestroyWeaponTimer);
	ScheduleRespawn();
	ShowPickUpWidget(false);
	AreaSphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetSimulatePhysics(false);
	WeaponMesh->SetEnableGravity(false);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Ensure weapon mesh is visible when equipped
	WeaponMesh->SetVisibility(true, true);
	SetWeaponOwnerNoSee(false);

	// Explicitly hide pickup widget after mesh visibility changes
	if (PickupWidget)
	{
		PickupWidget->SetVisibility(false);
	}

	if (WeaponType == EWeaponType::EWT_SMG)
	{
		WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		WeaponMesh->SetEnableGravity(true);
		WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	}
	EnableCustomDepth(false);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter)
	{
		// Update HUD with current ammo state
		SetHudAmmo();

		// Check if the weapon has ammo before attempting any reload logic
		if (Ammo > 0)
		{
			// Weapon has ammo - can proceed with normal firing
			UE_LOG(LogTemp, Verbose, TEXT("Equipped weapon %s with ammo (%d/%d)"), *GetName(), Ammo, MagCapacity);
		}
		else
		{
			// Weapon has no ammo - inform player and potentially trigger reload
			UE_LOG(LogTemp, Verbose, TEXT("Equipped weapon %s but it has no ammo - please reload"), *GetName());
			// Note: Actual reload logic should be handled by CombatComponent based on available reserve ammo
		}

		// Log additional state for full magazine
		if (IsFull())
		{
			UE_LOG(LogTemp, Verbose, TEXT("Equipped weapon %s with full magazine"), *GetName());
		}

		if (bWantsServerSideRewind)
		{
			PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(PlayerCharacter->Controller) : PlayerController;
			if (PlayerController && HasAuthority())
			{
				PlayerController->HighPingDelegate.AddUniqueDynamic(this, &AWeapon::OnPingTooHigh);
			}
		}
	}
}

void AWeapon::OnWeaponDropped()
{
	if (HasAuthority())
	{
		AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	WeaponMesh->SetSimulatePhysics(true);
	WeaponMesh->SetEnableGravity(true);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCustomDepthStencilValue(CUSTOM_DEPTH_BLUE);
	WeaponMesh->MarkRenderStateDirty();
	EnableCustomDepth(true);

	AActor* OwnerActor = GetOwner();
	if (!OwnerActor) return;

	PlayerCharacter = PlayerCharacter == nullptr ? Cast<AShooterCharacter>(OwnerActor) : PlayerCharacter;
	if (PlayerCharacter)
	{
		PlayerController = PlayerController == nullptr ? Cast<AShooterPlayerController>(PlayerCharacter->Controller) : PlayerController;
		if (PlayerController && HasAuthority())
		{
			PlayerController->HighPingDelegate.RemoveDynamic(this, &AWeapon::OnPingTooHigh);
		}
	}
	GetWorldTimerManager().SetTimer(DestroyWeaponTimer,
		this,
		&AWeapon::DestroyWeapon,
		DestroyWeaponTime);
}

void AWeapon::DestroyWeapon()
{
	if (HasAuthority() && WeaponState == EWeaponState::EWS_Dropped)
	{
		Destroy();
	}
}

void AWeapon::ShowPickUpWidget(bool bShowWidget)
{
	if (PickupWidget)
	{
		// Replaced by the pickup card in UMatchHudWidget; the old floating text stays off
		PickupWidget->SetVisibility(false);
	}
}

void AWeapon::PullBolt()
{
	if (WeaponMesh == nullptr || WeaponState != EWeaponState::EWS_Equipped) return;   // put away in the meantime
	if (BoltSound && GetNetMode() != NM_DedicatedServer) UGameplayStatics::SpawnSoundAttached(BoltSound, WeaponMesh, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, BoltVolume, FMath::FRandRange(0.97f, 1.03f));
	GetWorldTimerManager().SetTimer(ShellTimer, this, &AWeapon::EjectShell, 0.1f, false);
}

void AWeapon::EjectShell()
{
	if (BulletShellClass == nullptr || WeaponMesh == nullptr || GetWorld() == nullptr || WeaponState != EWeaponState::EWS_Equipped) return;
	if (const USkeletalMeshSocket* AmmoEject = WeaponMesh->GetSocketByName(FName("AmmoEject")))
	{
		const FTransform At = GetEffectTransform(AmmoEject->GetSocketTransform(WeaponMesh));
		GetWorld()->SpawnActor<ABulletShell>(BulletShellClass, At.GetLocation(), At.GetRotation().Rotator());
	}
}

float AWeapon::GetBoltAge() const
{
	const float Age = HasBolt() && GetWorld() ? GetWorld()->GetTimeSeconds() - FiredAt : -1.f;
	return Age < 1.4f ? Age : -1.f;
}

FVector AWeapon::GetBoltKnob() const
{
	const FVector Knob = LoadsBelt() ? FVector(-6., 12.5, 12.4) : FVector(-5.05, 3.35, 11.05);   // at rest, mesh space
	const int32 Bolt = WeaponMesh ? WeaponMesh->GetBoneIndex(LoadsBelt() ? TEXT("Slide_Bone") : TEXT("Ammo")) : INDEX_NONE;
	if (Bolt == INDEX_NONE || WeaponMesh->GetSkeletalMeshAsset() == nullptr) return GetActorLocation();
	const FReferenceSkeleton& Bones = WeaponMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	FTransform Rest = FTransform::Identity;
	for (int32 Bone = Bolt; Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Rest = Rest * Bones.GetRefBonePose()[Bone];
	return WeaponMesh->GetBoneTransform(Bolt).TransformPosition(Rest.InverseTransformPosition(Knob));
}

void AWeapon::Fire(const FVector& HitTarget)
{
	if (FireAnimation)
	{
		WeaponMesh->PlayAnimation(FireAnimation, false);
	}
	if (ShotSounds.Num() > 0)
	{
		int32 Pick = FMath::RandHelper(ShotSounds.Num());
		if (Pick == LastShotSound) Pick = (Pick + 1) % ShotSounds.Num();
		LastShotSound = Pick;
		PlayShotSound(ShotSounds[Pick], ShotVolume * FMath::FRandRange(0.93f, 1.f), ShotPitch * FMath::FRandRange(0.97f, 1.03f));
	}
	FiredAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (BurstTail) GetWorldTimerManager().SetTimer(TailTimer, this, &AWeapon::PlayTail, FireDelay * 1.5f, false);
	// With a bolt the empty case comes out when it is pulled back
	if (HasBolt()) GetWorldTimerManager().SetTimer(ShellTimer, this, &AWeapon::PullBolt, 0.56f, false);
	else EjectShell();
	if (const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner()))
	{
		if (Holder->FirstPersonRig) Holder->FirstPersonRig->AddRecoil(FirstPersonRecoil);
		if (Holder->FirstPersonRig) Holder->FirstPersonRig->FlashOf(FireAnimation);
		if (Holder->IsLocallyControlled() && Holder->IsPlayerControlled())
		{
			float Return = 1.f;
			const FVector2D Kick = TakeRecoil(GetWorld()->GetTimeSeconds(), Return);
			const_cast<AShooterCharacter*>(Holder)->KickView(Kick, Return, FireDelay);
		}
	}
	SpendRound();
	// Bot hearing (T-0021): gunshots are loud and carry far. Server only; AI runs on the server.
	if (HasAuthority())
	{
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 2.f, GetOwner(), 0.f, FName("Gunshot"));
	}
}

void AWeapon::Dropped()
{
	SetWeaponState(EWeaponState::EWS_Dropped);
	FDetachmentTransformRules DetachRules(EDetachmentRule::KeepWorld, true);
	WeaponMesh->DetachFromComponent(DetachRules);
	SetOwner(nullptr);
	PlayerCharacter = nullptr;
	PlayerController = nullptr;
}


// ============================================================ Recoil

FVector2D AWeapon::TakeRecoil(float Now, float& OutReturn)
{
	// Per type: up, sideways (degrees from the hip), share that comes back
	float Up = 0.f, Side = 0.f;
	OutReturn = 1.f;
	switch (WeaponType)
	{
	case EWeaponType::EWT_AssualtRifle:     Up = 0.62f; Side = 0.24f; OutReturn = 0.65f; break;
	case EWeaponType::EWT_LMG:              Up = 0.55f; Side = 0.36f; OutReturn = 0.6f; break;
	case EWeaponType::EWT_SMG:              Up = 0.45f; Side = 0.34f; OutReturn = 0.7f; break;
	case EWeaponType::EWT_Pistol:           Up = 1.5f;  Side = 0.45f; OutReturn = 0.9f; break;
	case EWeaponType::EWT_ShotGun:          Up = 5.f;   Side = 1.1f;  OutReturn = 0.9f; break;
	case EWeaponType::EWT_SniperRifle:      Up = 6.f;   Side = 1.2f;  OutReturn = 0.9f; break;
	case EWeaponType::EWT_RocketLuncher:    Up = 3.5f;  Side = 1.f;   OutReturn = 0.95f; break;
	case EWeaponType::EWT_GranadeLuncher:   Up = 3.f;   Side = 0.8f;  OutReturn = 0.95f; break;
	default: return FVector2D::ZeroVector;
	}
	if (RecoilUpDeg >= 0.f) Up = RecoilUpDeg;
	if (RecoilSideDeg >= 0.f) Side = RecoilSideDeg;
	if (RecoilReturn >= 0.f) OutReturn = RecoilReturn;

	if (Now - LastRecoilShot > FireDelay + 0.22f)
	{
		ShotsInRow = 0;
		RecoilPhase = FMath::FRandRange(-0.35f, 0.35f);   // nearly the same pattern every time, so it can be learned
	}
	LastRecoilShot = Now;
	const int32 Shot = ShotsInRow++;
	if (!bAutomatic) return FVector2D(Side * FMath::FRandRange(-1.f, 1.f), Up * FMath::FRandRange(0.92f, 1.08f));
	// The second and third shot kick hardest, then a steady climb, then the arms hold it and it swings from side to side
	const float Over = FMath::Clamp((Shot - RecoilClimbShots) / 5.f, 0.f, 1.f);
	const float Lift = Up * (Shot == 0 ? 0.85f : Shot < 4 ? 1.25f : 1.f) * FMath::Lerp(1.f, 0.3f, Over) * FMath::FRandRange(0.9f, 1.1f);
	const float Swing = FMath::Sin(Shot * 0.52f + RecoilPhase) * FMath::Lerp(0.75f, 1.9f, Over) + FMath::FRandRange(-0.35f, 0.35f);
	return FVector2D(Side * Swing, Lift);
}

// ============================================================ Spray bloom

AWeapon::FBloomTuning AWeapon::GetBloomTuning() const
{
	// Per type defaults: degrees added per shot, cap, recovery speed (deg/s), pause before recovery (s)
	FBloomTuning T{ 0.f, 0.f, 10.f, 0.1f };
	switch (WeaponType)
	{
	case EWeaponType::EWT_AssualtRifle: T = { 0.35f, 4.f, 14.f, 0.12f }; break;
	case EWeaponType::EWT_LMG:          T = { 0.22f, 5.5f, 9.f, 0.18f }; break;   // little per round, but a belt adds up
	case EWeaponType::EWT_SMG:          T = { 0.30f, 5.f, 18.f, 0.10f }; break;
	case EWeaponType::EWT_Pistol:       T = { 0.90f, 3.5f, 9.f, 0.15f }; break;
	case EWeaponType::EWT_ShotGun:      T = { 1.50f, 3.f, 5.f, 0.25f }; break;
	case EWeaponType::EWT_SniperRifle:  T = { 4.00f, 8.f, 6.f, 0.30f }; break;
	default: break; // launchers / flag: no bloom
	}
	if (BloomPerShotDeg >= 0.f) T.PerShot = BloomPerShotDeg;
	if (BloomMaxDeg >= 0.f) T.Max = BloomMaxDeg;
	if (BloomRecoveryDegPerSec >= 0.f) T.Recovery = BloomRecoveryDegPerSec;
	if (BloomRecoveryDelay >= 0.f) T.Delay = BloomRecoveryDelay;
	return T;
}

float AWeapon::GetBaseSpreadDeg(bool bIsAiming) const
{
	// Shotgun pellets always spread; other weapons respect the hip / aim scatter switches
	const bool bEnabled = WeaponType == EWeaponType::EWT_ShotGun || (bIsAiming ? bAimingScatter : bHipFireScatter);
	if (!bEnabled) return 0.f;
	const float Dist = FMath::Max(bIsAiming ? AimingDistanceToSphere : HipFireDistanceToSphere, 1.f);
	const float Radius = bIsAiming ? AimingSphereRadius : HipFireSphereRadius;
	return FMath::RadiansToDegrees(FMath::Atan(Radius / Dist));
}

float AWeapon::GetBloomDeg(float Now) const
{
	const FBloomTuning T = GetBloomTuning();
	const float Recovering = FMath::Max(0.f, Now - LastBloomShotTime - T.Delay);
	return FMath::Max(0.f, Bloom - T.Recovery * Recovering);
}

void AWeapon::AddShotBloom(float Now)
{
	const FBloomTuning T = GetBloomTuning();
	Bloom = FMath::Min(GetBloomDeg(Now) + T.PerShot, T.Max);
	LastBloomShotTime = Now;
}

FVector AWeapon::RandomDirInCone(const FVector& Dir, float HalfAngleDeg)
{
	if (HalfAngleDeg <= KINDA_SMALL_NUMBER) return Dir;
	// Linear radius = more hits near the center than at the edge (same feel as the old sphere scatter)
	const float Angle = FMath::DegreesToRadians(HalfAngleDeg) * FMath::FRand();
	const float Roll = FMath::FRand() * 2.f * PI;
	FVector Y, Z;
	Dir.FindBestAxisVectors(Y, Z);
	const FVector Offset = (Y * FMath::Cos(Roll) + Z * FMath::Sin(Roll)) * FMath::Tan(Angle);
	return (Dir + Offset).GetSafeNormal();
}

FTransform AWeapon::GetEffectTransform(const FTransform& GunPoint) const
{
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
	return Holder && Holder->FirstPersonRig ? Holder->FirstPersonRig->ToScreenGun(GunPoint) : GunPoint;
}

FTransform AWeapon::GetLeftHandGrip(float OffsetAlpha) const
{
	if (WeaponMesh == nullptr) return GetActorTransform();
	const FQuat Gun = WeaponMesh->GetComponentQuat();
	if (ReloadShown >= 0.f && LoadsBelt())
	{
		// LeftHandRotation is the hold of the first key: turned by as much as the hand has turned since
		const FReloadKey Now = GetReloadHand(ReloadShown), Start = GetReloadHand(0.f);
		const FQuat Turn = FRotationMatrix::MakeFromXY(Now.Fingers, Now.Thumb).ToQuat() * FRotationMatrix::MakeFromXY(Start.Fingers, Start.Thumb).ToQuat().Inverse();
		return FTransform(Gun * Turn * LeftHandRotation.Quaternion(), FTransform(Gun, WeaponMesh->GetComponentLocation()).TransformPositionNoScale(Now.Wrist));
	}
	return FTransform(Gun * LeftHandRotation.Quaternion(), WeaponMesh->GetSocketLocation(FName("LeftHandSocket")) + Gun.RotateVector(LeftHandOffset) * OffsetAlpha);
}

FVector AWeapon::GetMuzzleLocation() const
{
	const USkeletalMeshSocket* MuzzleFlashSocket = GetWeaponMesh() ? GetWeaponMesh()->GetSocketByName("MuzzleFlash") : nullptr;
	return MuzzleFlashSocket ? MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh()).GetLocation() : GetActorLocation();
}

FVector AWeapon::GetShotOrigin() const
{
	const FVector Muzzle = GetMuzzleLocation();
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
	if (PC == nullptr || !PC->IsLocalController() || MaxShotOriginShift <= 0.f || GetWorld() == nullptr) return Muzzle;
	// Without server-side rewind the server traces from its own muzzle; a shifted client start would show hits
	// the server then drops at cover edges. Only the host's own shots are traced where they're fired.
	if (!bUseServerSideRewind && !OwnerPawn->HasAuthority()) return Muzzle;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector OnAimLine = FMath::ClosestPointOnInfiniteLine(CamLoc, CamLoc + CamRot.Vector(), Muzzle);
	const FVector Shift = (OnAimLine - Muzzle).GetClampedToMaxSize(MaxShotOriginShift);
	if (Shift.SizeSquared() < 1.f) return Muzzle;
	const FVector Candidate = Muzzle + Shift;

	// Never start a shot through a wall: the gun and the player's eyes (what the server checks) must reach it
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotOrigin), true, this);
	Params.AddIgnoredActor(OwnerPawn);
	FHitResult Hit;
	// In first person the gun on screen is not where the real one is: only the eye's line counts, or a clear view would hit a corner
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(OwnerPawn);
	const bool bFirstPerson = Holder && Holder->IsInFirstPersonView();
	if (!bFirstPerson && GetWorld()->LineTraceSingleByChannel(Hit, Muzzle, Candidate, ECC_Visibility, Params)) return Muzzle;
	if (GetWorld()->LineTraceSingleByChannel(Hit, OwnerPawn->GetPawnViewLocation(), Candidate, ECC_Visibility, Params)) return Muzzle;
	return Candidate;
}

FVector AWeapon::TraceEndWithSpread(const FVector& HitTarget, float HalfAngleDeg) const
{
	const FVector TraceStart = GetShotOrigin();
	const FVector Dir = (HitTarget - TraceStart).GetSafeNormal();
	if (HalfAngleDeg <= KINDA_SMALL_NUMBER || Dir.IsNearlyZero()) return HitTarget;
	return TraceStart + RandomDirInCone(Dir, HalfAngleDeg) * TRACE_LENGHT;
}
