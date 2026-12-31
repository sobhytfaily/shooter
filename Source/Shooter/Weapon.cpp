// Fill out your copyright notice in the Description page of Project Settings.


#include "Weapon.h"
#include "Shooter/Search/SearchShop.h"
#include "Animation/AnimSequence.h"
#include "UObject/ConstructorHelpers.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h" 
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterAnimInstance.h"
#include "Shooter/Flag.h"
#include "Shooter/Loadout/GunPaint.h"
#include "Net/UnrealNetwork.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimationAsset.h"
#include "Weapon/ShotMarks.h"
#include "Weapon/SpentShells.h"
#include "Weapon/BulletShell.h"
#include "Weapon/LaserBeam.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Kismet/KismetMathLibrary.h"
#include "Shooter/ShooterComponent/CombatComponent.h"	
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Perception/AISense_Hearing.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"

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
	DOREPLIFETIME(AWeapon, Attached);
	DOREPLIFETIME(AWeapon, Camo);
	DOREPLIFETIME(AWeapon, CamoOf);
	DOREPLIFETIME(AWeapon, CamoDamage);
	DOREPLIFETIME_CONDITION(AWeapon, AimView, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AWeapon, bUseServerSideRewind, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWeapon, Ammo, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWeapon, WorldSize, COND_InitialOnly);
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
				// Duller from behind a house, never gone
				Att->Attenuation.bEnableOcclusion = true;
				Att->Attenuation.OcclusionTraceChannel = ECC_Visibility;
				Att->Attenuation.OcclusionLowPassFilterFrequency = 3200.f;
				Att->Attenuation.OcclusionVolumeAttenuation = 0.8f;
				Att->Attenuation.OcclusionInterpolationTime = 0.12f;
				Att->Attenuation.ReverbWetLevelMax = FMath::Min(Att->Attenuation.ReverbWetLevelMax, 0.35f);
				Att->Attenuation.ReverbWetLevelMin = FMath::Min(Att->Attenuation.ReverbWetLevelMin, 0.16f);
			}
		}
	}
}

float AWeapon::GetRackDone() const
{
	if (HasOwnReload()) return WeaponType == EWeaponType::EWT_Pistol ? 1.66f : 0.f;   // the Glock fired while the left hand was still on its way back
	switch (WeaponType)   // the "rack" and "part" lines of HandShapes.inl
	{
	case EWeaponType::EWT_AssualtRifle:   return GetClass()->GetName().StartsWith(TEXT("BP_AK")) ? 2.24f : 2.12f;
	case EWeaponType::EWT_SMG:            return 1.62f;
	case EWeaponType::EWT_Pistol:         return IsHandCannon() ? 2.42f : 1.66f;
	case EWeaponType::EWT_SniperRifle:    return 2.50f;
	case EWeaponType::EWT_Marksman:       return 2.68f;
	default:                              return 0.f;
	}
}

float AWeapon::GetHeft() const
{
	switch (WeaponType)
	{
	case EWeaponType::EWT_Pistol:         return IsHandCannon() ? 0.95f : HasOwnReload() ? 0.55f : 0.65f;   // two kilos of steel, polymer, steel
	case EWeaponType::EWT_SMG:            return 0.8f;
	case EWeaponType::EWT_AssualtRifle:   return GetClass()->GetName().StartsWith(TEXT("BP_AK")) ? 1.12f : 1.f;
	case EWeaponType::EWT_ShotGun:        return 1.12f;
	case EWeaponType::EWT_GranadeLuncher: return 1.25f;
	case EWeaponType::EWT_SniperRifle:    return 1.35f;
	case EWeaponType::EWT_Marksman:       return 1.25f;
	case EWeaponType::EWT_RocketLuncher:
	case EWeaponType::EWT_LMG:            return 1.6f;
	default:                              return 1.f;
	}
}

void AWeapon::KeepStrap(float Swing)
{
	const USkeletalMesh* Asset = WeaponType == EWeaponType::EWT_SMG && WeaponMesh ? WeaponMesh->GetSkeletalMeshAsset() : nullptr;
	if (Asset == nullptr || GetWorld() == nullptr) return;
	const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
	const TArray<FTransform>& Pose = WeaponMesh->GetComponentSpaceTransforms();
	static const FName Links[] = { TEXT("b_gun_rem01"), TEXT("b_gun_rem02"), TEXT("b_gun_rem03"), TEXT("b_gun_rem04"), TEXT("b_gun_rem05"), TEXT("b_gun_rem06") };
	double Much = 0.;
	for (const FName& Link : Links)
	{
		const int32 Bone = Bones.FindBoneIndex(Link), Parent = Bone == INDEX_NONE ? INDEX_NONE : Bones.GetParentIndex(Bone);
		if (!Pose.IsValidIndex(Bone) || !Pose.IsValidIndex(Parent)) continue;
		Much = FMath::Max(Much, FVector::Dist(Pose[Bone].GetLocation(), Pose[Parent].GetLocation()) - Bones.GetRefBonePose()[Bone].GetTranslation().Size());
	}
	if (Much < 1.2) return;   // cm longer than it is
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - StrapFreedAt > 3.) StrapFreed = 0;
	StrapFreedAt = Now;
	const bool bAgain = ++StrapFreed <= 3;
	if (bAgain) WeaponMesh->RecreatePhysicsState();
	WeaponMesh->SetAllBodiesPhysicsBlendWeight(bAgain ? Swing : 0.f);   // still not free: it hangs still
	UE_LOG(LogTemp, Log, TEXT("[Strap] %s was %.1f cm too long, put back (%d)"), *GetName(), Much, StrapFreed);
}

void AWeapon::ShutSlide(float Time)
{
	if (LastFireAnimation == nullptr || FireAnimation == nullptr || WeaponMesh == nullptr || HasOwnReload()) return;
	UAnimSingleNodeInstance* Now = WeaponMesh->GetSingleNodeInstance();
	if (Now == nullptr || Now->GetCurrentAsset() != LastFireAnimation) return;
	// After a reload that was broken off it still stands open, unless rounds came in some other way
	if (Time >= 0.f ? Time < SlideHome() : IsEmpty() || !HasAuthority()) return;
	WeaponMesh->PlayAnimation(FireAnimation, false);
	WeaponMesh->Stop();
	WeaponMesh->SetPosition(FireAnimation->GetPlayLength(), false);
}

float AWeapon::ShowReload(float Load)
{
	if (!HasOwnReload() || WeaponMesh == nullptr) return 0.f;
	if (Load < 0.f)
	{
		if (ReloadShown < 0.f)
		{
			// Rounds came in and the slide still stands open: it goes home
			UAnimSingleNodeInstance* Open = LastFireAnimation && ReloadMotion && !IsEmpty() ? WeaponMesh->GetSingleNodeInstance() : nullptr;
			if (Open && Open->GetCurrentAsset() == LastFireAnimation)
			{
				WeaponMesh->PlayAnimation(ReloadMotion, false);
				WeaponMesh->Stop();
				WeaponMesh->SetPosition(ReloadMotion->GetPlayLength(), false);
				UE_LOG(LogTemp, Verbose, TEXT("[Slide] %s closed by its rounds"), *GetName());
			}
			return 0.f;
		}
		// Only the owner and the server are told the rounds: for everybody else a finished reload fills it
		const APawn* Holder = Cast<APawn>(GetOwner());
		if (ReloadShown > 0.9f && !HasAuthority() && !(Holder && Holder->IsLocallyControlled())) Ammo = MagCapacity;
		// The clip is over a moment before the rounds are counted: a reload that got this far has closed the slide
		const bool bDone = ReloadShown > 0.9f;
		ReloadShown = -1.f;
		UAnimSequence* Rest = GetReloadMotion();   // everything back in its place, also when it was broken off
		UE_LOG(LogTemp, Verbose, TEXT("[Slide] %s reload over, done %d, empty %d"), *GetName(), bDone, IsEmpty());
		if (LastFireAnimation && IsEmpty() && !bDone)
		{
			Rest = LastFireAnimation;
			WeaponMesh->PlayAnimation(Rest, false);
			WeaponMesh->Stop();
		}
		// A shot fired in the last moments of the reload has its own animation running by now
		UAnimSingleNodeInstance* Playing = WeaponMesh->GetSingleNodeInstance();
		if (Playing && Playing->GetCurrentAsset() == Rest) WeaponMesh->SetPosition(Rest->GetPlayLength(), false);
		return 0.f;
	}
	if (ReloadShown < 0.f) bEmptyReload = IsEmpty();
	UAnimSequence* Motion = GetReloadMotion();
	if (ReloadShown < 0.f || WeaponMesh->GetSingleNodeInstance() == nullptr || WeaponMesh->GetSingleNodeInstance()->GetCurrentAsset() != Motion)
	{
		WeaponMesh->PlayAnimation(Motion, false);
		WeaponMesh->Stop();
	}
	WeaponMesh->SetPosition(Load * Motion->GetPlayLength(), false);
	float Jolt = 0.f;
	for (const FReloadCue& Cue : ReloadCues)
	{
		if (Cue.At > Load || Cue.At <= ReloadShown || (Cue.bEmptyOnly && !bEmptyReload)) continue;
		Jolt += Cue.Jolt;
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		PlayHandling(Audio ? Audio->Another(Cue.Sound) : Cue.Sound.Get(), Cue.Volume, LoadsShells() ? FMath::FRandRange(0.94f, 1.05f) : FMath::FRandRange(0.98f, 1.02f));
	}
	ReloadShown = Load;
	return Jolt;
}

bool AWeapon::HasShellInHand(float Load, float& OutIn) const
{
	for (const FVector2D& Held : ReloadShells)
	{
		if (Load < Held.X || Load >= Held.Y) continue;
		OutIn = FMath::SmoothStep(float(Held.Y) - 0.045f, float(Held.Y), Load);
		return true;
	}
	return false;
}

FReloadKey AWeapon::GetReloadHand(float Load) const
{
	return OnSlide(HandAt(ReloadHand, Load));
}

FReloadKey AWeapon::OnSlide(FReloadKey Key) const
{
	if (Key.Slide > 0.f) Key.Wrist += GetSlideShift() * Key.Slide;
	return Key;
}

FVector AWeapon::GetSlideShift() const
{
	const int32 Slide = WeaponMesh && WeaponMesh->GetSkeletalMeshAsset() ? WeaponMesh->GetBoneIndex(TEXT("Slide_Bone")) : INDEX_NONE;
	if (Slide == INDEX_NONE) return FVector::ZeroVector;
	const FReferenceSkeleton& Bones = WeaponMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	FTransform Rest = FTransform::Identity;
	for (int32 Bone = Slide; Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Rest = Rest * Bones.GetRefBonePose()[Bone];
	const FTransform& Gun = WeaponMesh->GetComponentTransform();
	return (Gun.InverseTransformPosition(WeaponMesh->GetBoneTransform(Slide).GetLocation()) - Rest.GetLocation()) * Gun.GetScale3D();
}

void AWeapon::ShowInspect(float Time, bool bOver)
{
	if (WeaponMesh == nullptr || (Time < 0.f && InspectShown < 0.f)) return;
	UAnimSequence* Motion = (Time < 0.f ? bInspectShownOver : bOver) ? InspectMotionOver : InspectMotion;
	UAnimSingleNodeInstance* Playing = WeaponMesh->GetSingleNodeInstance();
	const bool bPlaying = Playing && Playing->GetCurrentAsset() == Motion;
	if (Time < 0.f)
	{
		// Everything back in its place, unless a shot or a reload has taken over
		InspectShown = -1.f;
		InspectLast = OnSlide(InspectLast);   // the hand lets go here, it does not fly along with the slide
		InspectLast.Slide = 0.f;
		InspectEndedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
		if (bPlaying) WeaponMesh->SetPosition(0.f, false);
		return;
	}
	if (!bPlaying)
	{
		WeaponMesh->PlayAnimation(Motion, false);
		WeaponMesh->Stop();
	}
	WeaponMesh->SetPosition(FMath::Min(Time, Motion->GetPlayLength()), false);
	InspectShown = Time;
	bInspectShownOver = bOver;
	InspectLast = HandAt(bOver ? InspectHandOver : InspectHand, Time);
}

float AWeapon::GetInspectHand(FReloadKey& Key) const
{
	const TArray<FReloadKey>& Hand = bInspectShownOver ? InspectHandOver : InspectHand;
	if (Hand.Num() < 2 || GetWorld() == nullptr) return 0.f;
	const float Left = InspectShown >= 0.f ? 1.f : 1.f - FMath::SmoothStep(0.f, 0.14f, float(GetWorld()->GetTimeSeconds() - InspectEndedAt));
	if (Left <= 0.f) return 0.f;
	Key = OnSlide(InspectLast);
	return Left * FMath::SmoothStep(0.f, 5.f, (float)FVector::Dist(InspectLast.Wrist, Hand[0].Wrist));
}

FReloadKey AWeapon::HandAt(const TArray<FReloadKey>& Hand, float Load)
{
	int32 Next = 0;
	while (Next < Hand.Num() && Hand[Next].At <= Load) ++Next;
	if (Next == 0) return Hand[0];
	if (Next >= Hand.Num()) return Hand.Last();
	const FReloadKey& A = Hand[Next - 1];
	const FReloadKey& B = Hand[Next];
	const double T = (Load - A.At) / FMath::Max(B.At - A.At, 0.001f);   // the keys lie close together, the easing is in them
	FReloadKey Out;
	Out.At = Load;
	Out.Wrist = FMath::Lerp(A.Wrist, B.Wrist, T);
	Out.Fingers = FMath::Lerp(A.Fingers, B.Fingers, T).GetSafeNormal();
	Out.Thumb = FMath::Lerp(A.Thumb, B.Thumb, T).GetSafeNormal();
	Out.Open = FMath::Lerp(A.Open, B.Open, (float)T);
	Out.Slide = FMath::Lerp(A.Slide, B.Slide, (float)T);
	return Out;
}

void AWeapon::PlayDryClick()
{
	const double Now = FPlatformTime::Seconds();
	if (DryClick == nullptr || WeaponType == EWeaponType::EWT_Flag || Now - DryClickedAt < 0.1) return;
	DryClickedAt = Now;
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	if (Audio && Audio->PlayGun(Cast<AShooterCharacter>(GetOwner()), this, TEXT("Dry"), 0.7f, 0.8f)) return;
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

void AWeapon::PlayAfterShot()
{
	UE_LOG(LogTemp, Verbose, TEXT("[Heard] %s after shot"), *GetName());
	if (WeaponState == EWeaponState::EWS_Equipped) PlayHandling(AfterShotSound);
}

void AWeapon::PlayTail()
{
	if (BurstTail && WeaponState == EWeaponState::EWS_Equipped && GetNetMode() != NM_DedicatedServer) PlayShotSound(BurstTail, ShotVolume, FMath::FRandRange(0.97f, 1.03f));
}

FName AWeapon::GetVoice() const
{
	if (!Voice.IsNone()) return Voice;
	switch (WeaponType)
	{
	case EWeaponType::EWT_AssualtRifle:   return TEXT("AR");
	case EWeaponType::EWT_Marksman:       return TEXT("Dragunov");
	case EWeaponType::EWT_LMG:            return TEXT("LMG");
	case EWeaponType::EWT_SMG:            return TEXT("SMG");
	case EWeaponType::EWT_ShotGun:        return TEXT("Shotgun");
	case EWeaponType::EWT_SniperRifle:    return TEXT("Sniper");
	case EWeaponType::EWT_RocketLuncher:  return TEXT("Rocket");
	case EWeaponType::EWT_GranadeLuncher: return TEXT("Launcher");
	default:                              return TEXT("Pistol");
	}
}

const TCHAR* AWeapon::GetVoiceFamily() const
{
	switch (WeaponType)
	{
	case EWeaponType::EWT_AssualtRifle:
	case EWeaponType::EWT_Marksman:
	case EWeaponType::EWT_LMG:    return TEXT("Rifle");
	case EWeaponType::EWT_SMG:
	case EWeaponType::EWT_Pistol: return TEXT("Small");
	default:                      return TEXT("Big");
	}
}

void AWeapon::PlayHandling(USoundBase* Sound, float Volume, float Pitch)
{
	if (Sound == nullptr || GetNetMode() == NM_DedicatedServer) return;
	const APawn* Holder = Cast<APawn>(GetOwner());
	// The own hands are as near in third person as they are in first person. Bots are locally controlled on the host and stay in 3D
	if (Holder && Holder->IsLocallyControlled() && Holder->IsPlayerControlled()) UGameplayStatics::PlaySound2D(this, Sound, Volume, Pitch);
	else UGameplayStatics::SpawnSoundAttached(Sound, WeaponMesh, NAME_None, FVector::ZeroVector, EAttachLocation::KeepRelativeOffset, true, Volume, Pitch);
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
	AShotMarks::Prepare(GetWorld());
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
	if (bHasLaser) LaserOn = ALaserBeam::Attach(this);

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
	ApplyAttachments();   // told by the server before this ran
	OnRep_Camo();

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
		WorldSize = GetActorScale3D();
	}
	else if (GetAttachParentActor() == nullptr && (WeaponState == EWeaponState::EWS_intial || WeaponState == EWeaponState::EWS_Dropped))
	{
		if (WorldSize.IsNearlyZero()) WorldSize = GetActorScale3D();   // one of the map's own: the server has not said a word about it yet
		TakeWorldSize();
	}
}

void AWeapon::TakeWorldSize()
{
	if (WeaponMesh == nullptr || WeaponType == EWeaponType::EWT_Flag || WorldSize.IsNearlyZero()) return;
	if (!WeaponMesh->GetComponentScale().Equals(WorldSize, 0.001)) WeaponMesh->SetWorldScale3D(WorldSize);
}

void AWeapon::ScheduleRespawn()
{
	if (!HasAuthority() || !bRespawnAfterPickup || !bPlacedInWorld || bRespawnScheduled || bDestroyWeapon) return;
	if (WeaponType == EWeaponType::EWT_Flag) return;
	UWorld* World = GetWorld();
	if (World == nullptr) return;
	bRespawnScheduled = true;

	// Timer lives on the world (not this actor) so it still fires if this weapon is later dropped and despawns.
	// Held strongly: with the last gun of its kind gone the class itself was cleaned up before the time was over, and the host crashed
	const TStrongObjectPtr<UClass> WeaponClass(GetClass());
	const FTransform RespawnTransform = SpawnTransform;
	FTimerHandle RespawnHandle;
	World->GetTimerManager().SetTimer(
		RespawnHandle,
		FTimerDelegate::CreateWeakLambda(World, [World, WeaponClass, RespawnTransform]()
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			// The transform has the gun's whole size in it already. Left alone, the engine takes that times the blueprint's own: a rifle of 0.9 came back at 0.81, then 0.73, ...
			Params.TransformScaleMethod = ESpawnActorScaleMethod::OverrideRootScale;
			if (WeaponClass) World->SpawnActor<AWeapon>(WeaponClass.Get(), RespawnTransform, Params);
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
		PredictedAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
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
	Sequence = FMath::Max(Sequence - 1, 0);
	SetAmmoFromServer(ServerAmmo);
}
void AWeapon::SetAmmoFromServer(int32 ServerAmmo)
{
	// A shot that was never answered (the guns were being swapped just then) must not be missing in the magazine for good
	if (GetWorld() && GetWorld()->GetTimeSeconds() - PredictedAt > 1.5) Sequence = 0;
	Ammo = FMath::Clamp(ServerAmmo - Sequence, 0, MagCapacity);
	SetHudAmmo();
}
void AWeapon::PredictAmmo(int32 Rounds)
{
	if (HasAuthority() || Rounds <= 0) return;
	Ammo = FMath::Clamp(Ammo + Rounds, 0, MagCapacity);
	SetHudAmmo();
}
void AWeapon::AddAmmo(int32 AmmoToAdd)
{
	// Check if weapon was empty before adding ammo
	bool bWasEmpty = IsEmpty();

	// Clamp the ammo value to valid range
	Ammo = FMath::Clamp(Ammo + AmmoToAdd, 0, MagCapacity);

	SetHudAmmo();
	ClientAddAmmo(Ammo);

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
void AWeapon::ClientAddAmmo_Implementation(int32 ServerAmmo)
{
	if (HasAuthority()) return;

	// Check if weapon was empty before adding ammo
	bool bWasEmpty = IsEmpty();

	// The whole count, not what was added: the owner has put its magazine in already
	SetAmmoFromServer(ServerAmmo);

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

		// If magazine is now full, trigger end animation (shotgun only: a rifle's clip, all but over, jumped to the shotgun's part)
		if (IsFull() && WeaponType == EWeaponType::EWT_ShotGun)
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

	Distance /= Sum.Reach;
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
	// From hand to hand between two updates a client never sees it lie on the ground: the last holder must not get the hit marks of the next
	PlayerCharacter = nullptr;
	PlayerController = nullptr;
	Sequence = 0;
	if (Owner) SetHudAmmo();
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
		if (HasAuthority() && bFromClass) SetLifeSpan(0.f);
		OnWeaponEquipped();
		break;
	case EWeaponState::EWS_Dropped:
		SetAimView(0);   // whoever takes it next starts with the main sight, on every machine
		OnWeaponDropped();
		break;
	case EWeaponState::EWS_EquippedSecondary:
		if (HasAuthority() && bFromClass) SetLifeSpan(0.f);
		OnEquippedSecondary();
		break;
	}

	// Update ammo display whenever weapon state changes
	SetHudAmmo();
}

void AWeapon::OnPingTooHigh(bool bPingTooHigh)
{
	// The warning comes at 120 ms, rewinding works far beyond that. Without it the shooter's hits are judged a whole trip late and most of them miss
	const APawn* Holder = Cast<APawn>(GetOwner());
	const APlayerState* State = Holder ? Holder->GetPlayerState() : nullptr;
	bUseServerSideRewind = bWantsServerSideRewind && !(bPingTooHigh && State && State->GetPingInMilliseconds() > MaxRewindPing);
}



void AWeapon::OnRep_WeaponState()
{
	OnWeaponStateSet();
}

void AWeapon::OnRep_Ammo()
{
	// The number that came knows nothing of the shots still on their way: taken as it is, rounds came back for a moment in every burst
	SetAmmoFromServer(Ammo);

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

	// No physics while it is carried, not even for the strap of the submachine gun: a piece of it stayed behind and was drawn out across the map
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
	HeldSince = GetWorld()->GetTimeSeconds();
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

	// No physics while it is carried, not even for the strap of the submachine gun: a piece of it stayed behind and was drawn out across the map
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
	if (HasAuthority() && bFromClass) SetLifeSpan(45.f);   // nobody made room for it: every life brings a new one
	TakeWorldSize();
	if (HasAuthority())
	{
		AreaSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		bUseServerSideRewind = bWantsServerSideRewind;   // the ping was the last holder's
	}
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	if (WeaponMesh->Bodies.Num() > 1) WeaponMesh->RecreatePhysicsState();   // a strap starts from where the gun is now, not from where it was last let go
	WeaponMesh->SetSimulatePhysics(true);
	// One solid thing: the pieces of a strap got caught on the way down and were drawn out
	if (WeaponMesh->Bodies.Num() > 1)
	{
		TArray<FName> Loose;
		int32 Root = MAX_int32;
		FName RootBone;
		for (const FBodyInstance* Each : WeaponMesh->Bodies)
		{
			if (Each == nullptr || Each->BodySetup == nullptr) continue;
			Loose.Add(Each->BodySetup->BoneName);
			if (Each->InstanceBoneIndex < Root) { Root = Each->InstanceBoneIndex; RootBone = Loose.Last(); }
		}
		for (const FName& Bone : Loose) if (Bone != RootBone) WeaponMesh->TermBodiesBelow(Bone);
	}
	WeaponMesh->SetEnableGravity(true);
	WeaponMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	WeaponMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	SetGrip(false);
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
	if (!SearchShop::IsHere(GetWorld())) GetWorldTimerManager().SetTimer(DestroyWeaponTimer,   // there it lies until the round is over
		this,
		&AWeapon::DestroyWeapon,
		DestroyWeaponTime);
}

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarGunGrip(TEXT("gun.Grip"), 1, TEXT("Test: 0 lets dropped guns slide and tumble as before"));
#endif

void AWeapon::SetGrip(bool bLanded)
{
	bHasLanded = bLanded;
#if !UE_BUILD_SHIPPING
	if (CVarGunGrip.GetValueOnGameThread() == 0) return;
#endif
	if (!bLanded)
	{
		if (Grip == nullptr)
		{
			Grip = NewObject<UPhysicalMaterial>(this);
			Grip->Friction = Grip->StaticFriction = 2.f;
			Grip->Restitution = 0.f;
			Grip->bOverrideFrictionCombineMode = Grip->bOverrideRestitutionCombineMode = true;
			Grip->FrictionCombineMode = EFrictionCombineMode::Max;
			Grip->RestitutionCombineMode = EFrictionCombineMode::Min;
		}
		WeaponMesh->SetPhysMaterialOverride(Grip);
	}
	for (FBodyInstance* Each : WeaponMesh->Bodies)
	{
		if (Each == nullptr) continue;
		Each->LinearDamping = bLanded ? 3.f : 0.01f;
		Each->AngularDamping = bLanded ? 9.f : 0.f;
		Each->UpdateDampingProperties();
	}
	RestAt = FVector(UE_BIG_NUMBER);
	if (bLanded)
	{
		FTimerManagerTimerParameters Soon;
		Soon.bLoop = Soon.bMaxOncePerFrame = true;   // twice in one picture it has not moved in between
		Soon.FirstDelay = 0.3f;
		GetWorldTimerManager().SetTimer(RestTimer, this, &AWeapon::ComeToRest, 0.25f, Soon);
	}
	else
	{
		FallAt = 0.;
		FTimerManagerTimerParameters Often;
		Often.bLoop = Often.bMaxOncePerFrame = true;
		GetWorldTimerManager().SetTimer(RestTimer, this, &AWeapon::WatchFall, 1.f / 60.f, Often);
	}
}

bool AWeapon::TouchesSomething() const
{
	const FBoxSphereBounds& Room = WeaponMesh->Bounds;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunRests), false, this);
	return GetWorld()->OverlapBlockingTestByChannel(Room.Origin - FVector(0., 0., 4.), FQuat::Identity, WeaponMesh->GetCollisionObjectType(), FCollisionShape::MakeBox(Room.BoxExtent + FVector(4.)), Params, FCollisionResponseParams(WeaponMesh->GetCollisionResponseToChannels()));
}
void AWeapon::ComeToRest()
{
	if (WeaponState != EWeaponState::EWS_Dropped || !WeaponMesh->IsSimulatingPhysics()) { GetWorldTimerManager().ClearTimer(RestTimer); return; }
	// Over the edge of a crate: free again until the next touch
	if (WeaponMesh->GetPhysicsLinearVelocity().Z < -170.) { SetGrip(false); return; }
	const FVector At = WeaponMesh->GetCenterOfMass();
	if (FVector::DistSquared(At, RestAt) < FMath::Square(2.5))
	{
		// Never asleep in the air. Lying, it is looked at again now and then: what is under it can break
		if (!TouchesSomething())
		{
			SetGrip(false);
			WeaponMesh->WakeAllRigidBodies();
			return;
		}
		WeaponMesh->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
		WeaponMesh->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
		WeaponMesh->PutAllRigidBodiesToSleep();
		FTimerManagerTimerParameters Seldom;
		Seldom.bLoop = Seldom.bMaxOncePerFrame = true;
		GetWorldTimerManager().SetTimer(RestTimer, this, &AWeapon::ComeToRest, 1.f, Seldom);
	}
	RestAt = At;
}

void AWeapon::WatchFall()
{
	if (WeaponState != EWeaponState::EWS_Dropped || !WeaponMesh->IsSimulatingPhysics()) { GetWorldTimerManager().ClearTimer(RestTimer); return; }
	// In the air it only ever gets faster downwards. Something that takes that away is ground; a wall does not
	const FVector Speed = WeaponMesh->GetPhysicsLinearVelocity();
	// A picture that took longer than the physics step at most: the gun fell for less time than has gone by, which looked like ground under it
	const UPhysicsSettings* Rules = UPhysicsSettings::Get();
	const double Most = Rules->bSubstepping ? Rules->MaxSubstepDeltaTime * Rules->MaxSubsteps : Rules->MaxPhysicsDeltaTime;
	const double Now = GetWorld()->GetTimeSeconds(), Pull = -GetWorld()->GetGravityZ() * FMath::Min(Now - FallAt, Most), Pushed = Speed.Z - FallSpeed + Pull;
	const bool bFirst = FallAt <= 0.;
	FallAt = Now;
	FallSpeed = Speed.Z;
	if (bFirst || Pushed < FMath::Max(Pull * 0.7, 8.) || !TouchesSomething()) return;
	if (UShooterAudioSubsystem* Audio = Pushed > 60. && GetNetMode() != NM_DedicatedServer ? UShooterAudioSubsystem::Get(this) : nullptr)
	{
		Audio->PlayFall(this, FMath::GetMappedRangeValueClamped(FVector2D(60., 600.), FVector2D(0.35, 1.), Pushed));
	}
	SetGrip(true);
	WeaponMesh->SetAllPhysicsLinearVelocity(FVector(Speed.X * 0.2, Speed.Y * 0.2, FMath::Min(Speed.Z, 0.)));
	WeaponMesh->SetAllPhysicsAngularVelocityInDegrees(WeaponMesh->GetPhysicsAngularVelocityInDegrees() * 0.2);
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
	PlayHandling(BoltSound, BoltVolume, FMath::FRandRange(0.97f, 1.03f));
	GetWorldTimerManager().SetTimer(ShellTimer, this, &AWeapon::EjectShell, 0.1f, false);
}

void AWeapon::EjectShell()
{
	if (BulletShellClass == nullptr || WeaponMesh == nullptr || GetWorld() == nullptr || WeaponState != EWeaponState::EWS_Equipped) return;
	ASpentShells::Throw(this);
}

void AWeapon::KeepSpent()
{
	// The shot itself is over, the bolt in the same clip has not begun to move (docs/props/make_bolt.py)
	if (WeaponMesh && bSpentInside) WeaponMesh->Stop();
}

void AWeapon::ReloadPulls(float Time)
{
	constexpr float Back = 2.0f;   // the "part" line of HandShapes.inl
	if (!HasBolt() || Time < Back || ReloadHeard >= Back) return;
	if (bSpentInside)
	{
		bSpentInside = false;
		EjectShell();
		UE_LOG(LogTemp, Verbose, TEXT("[Bolt] %s spent case out with the reload"), *GetName());
	}
	// Only the owner and the server are told the rounds. For everybody else the magazine is full now, or each shot after this one would look like the last
	const APawn* Holder = Cast<APawn>(GetOwner());
	if (!HasAuthority() && !(Holder && Holder->IsLocallyControlled())) Ammo = MagCapacity;
}

float AWeapon::GetBoltAge() const
{
	const float Age = HasBolt() && !bSpentInside && GetWorld() ? GetWorld()->GetTimeSeconds() - FiredAt : -1.f;
	return Age < 1.4f ? Age : -1.f;
}

FVector AWeapon::GetBoltKnob() const
{
	const FVector Knob = GetBoltKnobAtRest();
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
	if (GetNetMode() != NM_DedicatedServer && (FlashShare < 1.f || !MuzzleShift.IsZero())) TidyFlash(GetWorld()->GetTimeSeconds() + 0.15f);
	if (SilentShots.Shots.Num() > 0)
	{
		int32 Pick = FMath::RandHelper(SilentShots.Shots.Num());
		if (Pick == LastShotSound) Pick = (Pick + 1) % SilentShots.Shots.Num();
		LastShotSound = Pick;
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayShot(this, SilentShots.Shots[Pick], SilentShots.Volume * FMath::FRandRange(0.93f, 1.f), FMath::FRandRange(0.97f, 1.03f));
	}
	else if (ShotSounds.Num() > 0)
	{
		int32 Pick = FMath::RandHelper(ShotSounds.Num());
		if (Pick == LastShotSound) Pick = (Pick + 1) % ShotSounds.Num();
		LastShotSound = Pick;
		const float Loud = ShotVolume * FMath::FRandRange(0.93f, 1.f), Tone = ShotPitch * FMath::FRandRange(0.97f, 1.03f);
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayShot(this, ShotSounds[Pick], Loud, Tone);
		else PlayShotSound(ShotSounds[Pick], Loud, Tone);
	}
	FiredAt = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	if (Paint) Paint->Shot();
	if (IsHandCannon()) AShotMarks::GunBlast(this, IsSilenced() ? 0.55f : 1.f);
	if (BurstTail && !IsSilenced()) GetWorldTimerManager().SetTimer(TailTimer, this, &AWeapon::PlayTail, FireDelay * 1.5f, false);
	// With a bolt the empty case comes out when it is pulled back
	if (HasBolt()) GetWorldTimerManager().SetTimer(ShellTimer, this, &AWeapon::PullBolt, 0.56f, false);
	else EjectShell();
	if (const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner()))
	{
		if (Holder->FirstPersonRig) Holder->FirstPersonRig->AddRecoil(FirstPersonRecoil);
		if (Holder->FirstPersonRig && IsHandCannon()) Holder->FirstPersonRig->Slam(1.f);
		if (Holder->FirstPersonRig) Holder->FirstPersonRig->FlashOf(FireAnimation);
		if (Holder->IsLocallyControlled() && Holder->IsPlayerControlled())
		{
			float Return = 1.f;
			const FVector2D Kick = TakeRecoil(GetWorld()->GetTimeSeconds(), Return);
			const_cast<AShooterCharacter*>(Holder)->KickView(Kick, Return, FireDelay);
		}
	}
	SpendRound();
	bSpentInside = HasBolt() && IsEmpty();
	if (bSpentInside) GetWorldTimerManager().SetTimer(ShellTimer, this, &AWeapon::KeepSpent, 0.4f, false);
	// The last rounds of a magazine ring hollow: the shooter hears it running out
	if (AShooterCharacter* Mine = Cast<AShooterCharacter>(GetOwner()); Mine && Mine->IsLocallyControlled() && Mine->IsPlayerControlled() && MagCapacity >= 6)
	{
		const float Left = (float)Ammo / MagCapacity;
		constexpr float From = 0.24f;
		if (UShooterAudioSubsystem* Audio = Left < From ? UShooterAudioSubsystem::Get(this) : nullptr) Audio->PlayGun(Mine, this, TEXT("Low"), 0.f, FMath::Lerp(0.85f, 0.25f, Left / From), FMath::Lerp(1.05f, 0.97f, Left / From));
	}
	bool bStaysOpen = !LastFireAnimation && IsEmpty();
	if (LastFireAnimation && IsEmpty())
	{
		WeaponMesh->PlayAnimation(LastFireAnimation, false);   // the slide stays open
		bStaysOpen = true;
	}
	if (IsEmpty()) UE_LOG(LogTemp, Verbose, TEXT("[Heard] %s last round"), *GetName());
	if (bStaysOpen && SlideOpenSound)
	{
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		USoundBase* Open = Audio ? Audio->Hand(TEXT("Open"), this) : nullptr;
		PlayHandling(Open ? Open : SlideOpenSound.Get(), 1.f, FMath::FRandRange(0.98f, 1.02f));
	}
	if (AfterShotSound && GetNetMode() != NM_DedicatedServer) GetWorldTimerManager().SetTimer(AfterShotTimer, this, &AWeapon::PlayAfterShot, AfterShotDelay, false);
	// Bot hearing (T-0021): gunshots are loud and carry far. Server only; AI runs on the server.
	if (HasAuthority())
	{
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 2.f * HeardShare, GetOwner(), 0.f, FName("Gunshot"));
	}
}

void AWeapon::Dropped()
{
	SetWeaponState(EWeaponState::EWS_Dropped);
	CamoDamage = 0;
	FDetachmentTransformRules DetachRules(EDetachmentRule::KeepWorld, true);
	WeaponMesh->DetachFromComponent(DetachRules);
	SetOwner(nullptr);
	PlayerCharacter = nullptr;
	PlayerController = nullptr;
}


void AWeapon::Throw(const FVector& From, const FVector& Velocity, const FVector& Spin)
{
	if (WeaponMesh == nullptr || WeaponState != EWeaponState::EWS_Dropped) return;
	WeaponMesh->SetAllUseCCD(true);   // thin walls
	SetActorLocation(From, false, nullptr, ETeleportType::TeleportPhysics);
	WeaponMesh->SetAllPhysicsLinearVelocity(Velocity);
	WeaponMesh->SetAllPhysicsAngularVelocityInDegrees(Spin);
	ForceNetUpdate();
}

// ============================================================ Recoil

FVector AWeapon::GetRecoilTuning() const
{
	// Per type: up, sideways (degrees from the hip), share that comes back. What is fired in a row climbs and stays
	// up there: pulling it down is the player's work. Only the big single kicks settle a part of the way.
	float Up = 0.f, Side = 0.f, OutReturn = 1.f;
	switch (WeaponType)
	{
	case EWeaponType::EWT_AssualtRifle:     Up = 0.62f; Side = 0.24f; OutReturn = 0.f; break;
	case EWeaponType::EWT_LMG:              Up = 0.55f; Side = 0.36f; OutReturn = 0.f; break;
	case EWeaponType::EWT_SMG:              Up = 0.45f; Side = 0.34f; OutReturn = 0.f; break;
	case EWeaponType::EWT_Pistol:           Up = 1.5f;  Side = 0.45f; OutReturn = 0.f; break;
	case EWeaponType::EWT_Marksman:         Up = 2.4f;  Side = 0.6f;  OutReturn = 0.45f; break;
	case EWeaponType::EWT_ShotGun:          Up = 5.f;   Side = 1.1f;  OutReturn = 0.5f; break;
	case EWeaponType::EWT_SniperRifle:      Up = 6.f;   Side = 1.2f;  OutReturn = 0.9f; break;
	case EWeaponType::EWT_RocketLuncher:    Up = 3.5f;  Side = 1.f;   OutReturn = 0.5f; break;
	case EWeaponType::EWT_GranadeLuncher:   Up = 3.f;   Side = 0.8f;  OutReturn = 0.5f; break;
	default: return FVector::ZeroVector;
	}
	if (RecoilUpDeg >= 0.f) Up = RecoilUpDeg;
	if (RecoilSideDeg >= 0.f) Side = RecoilSideDeg;
	if (RecoilReturn >= 0.f) OutReturn = RecoilReturn;
	return FVector(Up, Side, OutReturn);
}

FVector2D AWeapon::TakeRecoil(float Now, float& OutReturn)
{
	const FVector Kick = GetRecoilTuning();
	OutReturn = Kick.Z;
	if (Kick.X == 0. && Kick.Y == 0.) return FVector2D::ZeroVector;
	// A bipod only holds it when it stands on something
	const ACharacter* Holder = Cast<ACharacter>(GetOwner());
	const float Rest = Holder && Holder->bIsCrouched && Sum.CrouchRecoil != 1.f && Holder->GetVelocity().SizeSquared2D() < 900. ? Sum.CrouchRecoil : 1.f;
	const float Up = Kick.X * Sum.Recoil * Rest, Side = Kick.Y * Sum.SideRecoil * Rest;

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
	case EWeaponType::EWT_Marksman:     T = { 1.60f, 4.5f, 7.f, 0.20f }; break;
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

FVector AWeapon::RandomDirInCone(const FVector& Dir, float HalfAngleDeg, float Even)
{
	if (HalfAngleDeg <= KINDA_SMALL_NUMBER) return Dir;
	// Linear radius = more hits near the center than at the edge (same feel as the old sphere scatter)
	const float Angle = FMath::DegreesToRadians(HalfAngleDeg) * FMath::Pow(FMath::FRand(), 1.f - 0.5f * Even);   // Even 1: as many at the edge as in the middle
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
	if (ReloadShown >= 0.f && HasOwnReload())
	{
		// LeftHandRotation is the hold of the first key: turned by as much as the hand has turned since
		const FReloadKey Now = GetReloadHand(ReloadShown), Start = GetReloadHand(0.f);
		const FQuat Turn = FRotationMatrix::MakeFromXY(Now.Fingers, Now.Thumb).ToQuat() * FRotationMatrix::MakeFromXY(Start.Fingers, Start.Thumb).ToQuat().Inverse();
		const FVector Wrist = FTransform(Gun, WeaponMesh->GetComponentLocation()).TransformPositionNoScale(Now.Wrist);
		if (LoadsBelt()) return FTransform(Gun * Turn * LeftHandRotation.Quaternion(), Wrist);
		// The keys start and end at the first-person hold; the hold everybody else sees is a little different
		const FVector Held = WeaponMesh->GetSocketLocation(FName("LeftHandSocket")) + Gun.RotateVector(LeftHandOffset) * OffsetAlpha;
		const float Off = FMath::SmoothStep(0.f, 0.08f, ReloadShown) * (1.f - FMath::SmoothStep(0.88f, 0.97f, ReloadShown));
		return FTransform(Gun * Turn * LeftHandRotation.Quaternion(), FMath::Lerp(Held, Wrist, (double)Off));
	}
	FReloadKey Now;
	if (const float Off = GetInspectHand(Now); Off > 0.f)
	{
		const FReloadKey& Start = (bInspectShownOver ? InspectHandOver : InspectHand)[0];
		const FQuat Turn = FRotationMatrix::MakeFromXY(Now.Fingers, Now.Thumb).ToQuat() * FRotationMatrix::MakeFromXY(Start.Fingers, Start.Thumb).ToQuat().Inverse();
		const FVector Wrist = FTransform(Gun, WeaponMesh->GetComponentLocation()).TransformPositionNoScale(Now.Wrist);
		const FVector Held = WeaponMesh->GetSocketLocation(FName("LeftHandSocket")) + Gun.RotateVector(LeftHandOffset) * OffsetAlpha;
		return FTransform(Gun * FQuat::Slerp(FQuat::Identity, Turn, Off) * LeftHandRotation.Quaternion(), FMath::Lerp(Held, Wrist, (double)Off));
	}
	return FTransform(Gun * LeftHandRotation.Quaternion(), WeaponMesh->GetSocketLocation(FName("LeftHandSocket")) + Gun.RotateVector(LeftHandOffset) * OffsetAlpha);
}

FVector AWeapon::GetMuzzleLocation() const
{
	const USkeletalMeshSocket* MuzzleFlashSocket = GetWeaponMesh() ? GetWeaponMesh()->GetSocketByName("MuzzleFlash") : nullptr;
	const FVector Tip = MuzzleFlashSocket ? MuzzleFlashSocket->GetSocketTransform(GetWeaponMesh()).GetLocation() : GetActorLocation();
	// In front of a wall the barrel is taken aside (see UpdateGunRoom). Shots still come from where it points
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
	const UShooterAnimInstance* Anim = Holder && Holder->GetMesh() ? Cast<UShooterAnimInstance>(Holder->GetMesh()->GetAnimInstance()) : nullptr;
	return Anim ? Anim->WithoutWall(Tip) : Tip;
}

FVector AWeapon::KeepOnOwnSide(const FVector& Point) const
{
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
	if (Holder == nullptr || GetWorld() == nullptr) return Point;
	const FVector Eye = Holder->GetShotEye();
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotSide), true, this);
	Params.AddIgnoredActor(Holder);
	FCollisionResponseParams Solid;
	Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	Solid.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
	FHitResult Wall;
	if (!GetWorld()->LineTraceSingleByChannel(Wall, Eye, Point, ECC_Visibility, Params, Solid) || Wall.bStartPenetrating) return KeepBeforeBodies(Point);
	return KeepBeforeBodies(Wall.ImpactPoint + (Eye - Wall.ImpactPoint).GetClampedToMaxSize(6.));
}

FVector AWeapon::KeepBeforeBodies(const FVector& Point, const FVector* From) const
{
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner());
	if (Holder == nullptr || GetWorld() == nullptr) return Point;
	const FVector Eye = From ? *From : Holder->GetShotEye();
	const double Length = FVector::Dist(Eye, Point);
	if (Length < 1.) return Point;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		if (*It == Holder || It->IsElimed() || FVector::DistSquared(It->GetActorLocation(), Eye) > FMath::Square(Length + 200.)) continue;
		FHitResult Hit;
		// The hull stops a bullet, an arm or a pack may reach out of it. From the eye, not from just in front of them: that close the point aimed at is beside the start
		if (It->GetCapsuleComponent()->SweepComponent(Hit, Eye, Point, FQuat::Identity, FCollisionShape::MakeSphere(5.f), false)
			|| (It->GetMesh() && It->GetMesh()->LineTraceComponent(Hit, Eye, Point, FCollisionQueryParams(SCENE_QUERY_STAT(ShotBody), false)))) return Eye;
	}
	return Point;
}

FVector AWeapon::GetShotOrigin() const
{
	const FVector Muzzle = GetMuzzleLocation();
	const APawn* OwnerPawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = OwnerPawn ? Cast<APlayerController>(OwnerPawn->GetController()) : nullptr;
	if (PC == nullptr || !PC->IsLocalController() || MaxShotOriginShift <= 0.f || GetWorld() == nullptr) return KeepOnOwnSide(Muzzle);
	// Without server-side rewind the server traces from its own muzzle; a shifted client start would show hits
	// the server then drops at cover edges. Only the host's own shots are traced where they're fired.
	if (!bUseServerSideRewind && !OwnerPawn->HasAuthority()) return KeepOnOwnSide(Muzzle);

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector OnAimLine = FMath::ClosestPointOnInfiniteLine(CamLoc, CamLoc + CamRot.Vector(), Muzzle);
	const FVector Shift = (OnAimLine - Muzzle).GetClampedToMaxSize(MaxShotOriginShift);
	if (Shift.SizeSquared() < 1.f) return KeepOnOwnSide(Muzzle);
	const FVector Candidate = Muzzle + Shift;

	// Never start a shot through a wall: the gun and the player's eyes (what the server checks) must reach it
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShotOrigin), true, this);
	Params.AddIgnoredActor(OwnerPawn);
	FHitResult Hit;
	// In first person the gun on screen is not where the real one is: only the eye's line counts, or a clear view would hit a corner
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(OwnerPawn);
	const bool bFirstPerson = Holder && Holder->IsInFirstPersonView();
	// Somebody at the barrel: from the camera itself, so the shot hits what the crosshair is on. The body's eye is a hand's width beside it
	if (bFirstPerson && KeepBeforeBodies(Candidate, &CamLoc) == CamLoc) return CamLoc;
	if (!bFirstPerson && GetWorld()->LineTraceSingleByChannel(Hit, Muzzle, Candidate, ECC_Visibility, Params)) return KeepOnOwnSide(Muzzle);
	// With the muzzle itself on the far side of a wall, a shot from there went right through it
	if (GetWorld()->LineTraceSingleByChannel(Hit, OwnerPawn->GetPawnViewLocation(), Candidate, ECC_Visibility, Params)) return KeepOnOwnSide(Muzzle);
	return KeepBeforeBodies(Candidate);
}

FVector AWeapon::TraceEndWithSpread(const FVector& HitTarget, float HalfAngleDeg, float Even) const
{
	const FVector TraceStart = GetShotOrigin();
	const FVector Dir = (HitTarget - TraceStart).GetSafeNormal();
	if (HalfAngleDeg <= KINDA_SMALL_NUMBER || Dir.IsNearlyZero()) return HitTarget;
	return TraceStart + RandomDirInCone(Dir, HalfAngleDeg, Even) * TRACE_LENGHT;
}
