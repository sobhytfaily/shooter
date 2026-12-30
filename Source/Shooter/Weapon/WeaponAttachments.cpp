// What is on a gun: the part of AWeapon that puts attachments on, takes them off, and gives the gun its own values back.
// The server decides (Attached is replicated), every machine builds the parts for itself. docs/systems/attachments.md

#include "Shooter/Weapon.h"
#include "Shooter/Loadout/GunPaint.h"
#include "WeaponAttachment.h"
#include "CharmSwing.h"
#include "LaserBeam.h"
#include "GunLight.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"

namespace WeaponAttachments
{
	/** The body is drawn at this size and everything in its hands with it: from the gun's mesh to cm in the hands */
	constexpr double InHands = 0.954;
	/** The same on each axis: what hangs on the hand is drawn a little flatter than wide, which moves the middle of a sight that stands at a slant */
	const FVector Drawn(1., 0.999, 0.95);
	/** A tube sight's opening takes this share of half the screen's width: the machine gun's own sight */
	constexpr double Window = 0.285;

	/** Where a bone rests, in the space of the mesh */
	FTransform Rest(const USkeletalMesh* Mesh, int32 Bone)
	{
		FTransform Out = FTransform::Identity;
		const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
		for (; Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Out = Out * Bones.GetRefBonePose()[Bone];
		return Out;
	}
	FVector SocketRest(const USkeletalMesh* Mesh, const TCHAR* Name)
	{
		const USkeletalMeshSocket* Socket = Mesh->FindSocket(Name);
		return Socket ? Rest(Mesh, Mesh->GetRefSkeleton().FindBoneIndex(Socket->BoneName)).TransformPosition(Socket->RelativeLocation) : FVector::ZeroVector;
	}
}

#if !UE_BUILD_SHIPPING
// To try things out: gun.Attach DA_Scope_01, gun.Detach. Only for the host, on the gun in hand
static FAutoConsoleCommandWithWorldAndArgs AttachCommand(TEXT("gun.Attach"), TEXT("Puts an attachment on the gun in hand: gun.Attach DA_Scope_01"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	AWeapon* Gun = Me && Me->GetCombat() ? const_cast<AShooterCharacter*>(Me)->GetEqiuppedWeapon() : nullptr;
	if (Gun == nullptr) return;
	for (const FString& Name : Args)
	{
		UWeaponAttachment* What = LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/%s.%s"), *Name, *Name));
		UE_LOG(LogTemp, Display, TEXT("[Attach] %s on %s: %s"), *Name, *Gun->GetName(), Gun->Attach(What) ? TEXT("ok") : TEXT("does not fit"));
	}
}));
static FAutoConsoleCommandWithWorldAndArgs DetachCommand(TEXT("gun.Detach"), TEXT("Takes everything off the gun in hand"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
{
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (AWeapon* Gun = Me ? Me->GetEqiuppedWeapon() : nullptr) for (int32 i = 0; i <= (int32)EAttachSlot::Charm; ++i) Gun->Detach((EAttachSlot)i);
}));
#endif

const FAttachMount* AWeapon::FindMount(const UWeaponAttachment* What, const FAttachFit** OutFit) const
{
	if (What == nullptr) return nullptr;
	for (const FAttachMount& Mount : Mounts)
	{
		if (Mount.Slot != What->Slot) continue;
		for (const FAttachFit& Fit : Mount.Fits)
		{
			if (Fit.What != What) continue;
			if (OutFit) *OutFit = &Fit;
			return &Mount;
		}
	}
	return nullptr;
}

UWeaponAttachment* AWeapon::GetAttached(EAttachSlot Slot) const
{
	for (UWeaponAttachment* On : Attached) if (On && On->Slot == Slot) return On;
	return nullptr;
}

bool AWeapon::Attach(UWeaponAttachment* What)
{
	if (!HasAuthority() || !CanAttach(What) || Attached.Contains(What)) return false;
	Attached.RemoveAll([What](const UWeaponAttachment* On) { return On == nullptr || On->Slot == What->Slot; });
	Attached.Add(What);
	OnRep_Attached();
	ForceNetUpdate();
	return true;
}

bool AWeapon::Detach(EAttachSlot Slot)
{
	if (!HasAuthority()) return false;
	if (Attached.RemoveAll([Slot](const UWeaponAttachment* On) { return On == nullptr || On->Slot == Slot; }) == 0) return false;
	OnRep_Attached();
	ForceNetUpdate();
	return true;
}

void AWeapon::Dress(const TArray<UWeaponAttachment*>& Things)
{
	if (!HasAuthority()) return;
	Attached.Reset();
	for (UWeaponAttachment* What : Things) if (CanAttach(What) && GetAttached(What->Slot) == nullptr) Attached.Add(What);
	if (HasActorBegunPlay()) ApplyAttachments();
	ForceNetUpdate();
}

void AWeapon::GetBoxes(const UWeaponAttachment* What, TArray<FBox>& Out) const
{
	const FAttachFit* Fit = nullptr;
	const FAttachMount* Mount = FindMount(What, &Fit);
	if (Mount == nullptr) return;
	const FTransform Place = Fit->Nudge * Mount->At;
	for (const FAttachPiece& Piece : What->Pieces) if (Piece.Mesh) Out.Add(Piece.Mesh->GetBoundingBox().TransformBy(Piece.At * Place));
}

bool AWeapon::IsAttachedPart(const UPrimitiveComponent* Part) const
{
	return AttachedParts.ContainsByPredicate([Part](const UStaticMeshComponent* Each) { return Each == Part; });
}

void AWeapon::OnRep_Attached()
{
	if (!HasActorBegunPlay()) return;   // BeginPlay puts them on
	const TArray<TWeakObjectPtr<UWeaponAttachment>> Before = AttachedShown;
	ApplyAttachments();
	// Only the hands of whoever holds it are heard, once for each change
	if (WeaponState != EWeaponState::EWS_Equipped || GetWorld()->GetTimeSeconds() - HeldSince < 1.) return;   // just taken: it came like this
	for (UWeaponAttachment* On : Attached) if (On && !Before.Contains(On)) { PlayHandling(On->OnSound, 0.8f); return; }
	for (const TWeakObjectPtr<UWeaponAttachment>& Off : Before) if (Off.IsValid() && !Attached.Contains(Off.Get())) { PlayHandling(Off->OffSound, 0.8f); return; }
}

void AWeapon::SetCamo(FName New, const FString& Of)
{
	if (!HasAuthority() || Camo == New && CamoOf == Of) return;
	Camo = New;
	CamoOf = Of;
	if (HasActorBegunPlay()) OnRep_Camo();
	ForceNetUpdate();
}

void AWeapon::CamoAnswered()
{
	if (Camo.IsNone() || CamoOf.IsEmpty() || UGunPaint::MayShow(this) == (Paint && Paint->IsOn())) return;
	OnRep_Camo();
}

void AWeapon::OnRep_Camo()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;   // BeginPlay paints it
	UGunPaint::Refresh(this);
	if (const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner()); Holder && Holder->FirstPersonRig) Holder->FirstPersonRig->GunChanged(this);
}

void AWeapon::HideSlots(const TArray<FName>& Slots)
{
	const TArray<FName> Names = WeaponMesh->GetMaterialSlotNames();
	for (int32 Lod = 0; Lod < WeaponMesh->GetNumLODs(); ++Lod) for (int32 i = 0; i < Names.Num(); ++i)
		if (const bool bShow = !Slots.Contains(Names[i]); bShow != WeaponMesh->IsMaterialSectionShown(i, Lod)) WeaponMesh->ShowMaterialSection(i, INDEX_NONE, bShow, Lod);
}

void AWeapon::ApplyAttachments()
{
	using namespace WeaponAttachments;
	const USkeletalMesh* Mesh = WeaponMesh ? WeaponMesh->GetSkeletalMeshAsset() : nullptr;
	if (Mesh == nullptr || (Attached.Num() == 0 && AttachedParts.Num() == 0 && !bAttachmentsChangedIt && Bare.Num() == 0)) return;

	// Back to the bare gun first. Its own values are the blueprint's
	for (UStaticMeshComponent* Part : AttachedParts) if (Part) Part->DestroyComponent();
	AttachedParts.Reset();
	AttachedShown.Reset();
	for (UWeaponAttachment* On : Attached) AttachedShown.Add(On);
	for (const TWeakObjectPtr<UPrimitiveComponent>& Own : PartsAway) if (Own.IsValid()) Own->SetHiddenInGame(false);
	PartsAway.Reset();
	const AWeapon* Plain = GetClass()->GetDefaultObject<AWeapon>();
#define OWN_VALUE(Name) Name = Plain->Name
	OWN_VALUE(FirstPersonSight); OWN_VALUE(FirstPersonAimDistance); OWN_VALUE(FirstPersonAimFov); OWN_VALUE(FirstPersonAimRotation); OWN_VALUE(ZoomedFov); OWN_VALUE(ShoulderZoomFov);
	OWN_VALUE(OpticOpening); OWN_VALUE(OpticBack); OWN_VALUE(OpticLabel); OWN_VALUE(bOpticReticle); OWN_VALUE(Reticle); OWN_VALUE(ReticleTone); OWN_VALUE(bThroughScope); OWN_VALUE(ScopeInSound); OWN_VALUE(ScopeOutSound);
	OWN_VALUE(bHasLaser); OWN_VALUE(LaserTone); OWN_VALUE(ReloadSpeed);
	OWN_VALUE(bFirstPersonHandguardGrip); OWN_VALUE(bFirstPersonTwoHandGrip); OWN_VALUE(FirstPersonGripWrist); OWN_VALUE(FirstPersonGripFingers); OWN_VALUE(FirstPersonGripThumbSide); OWN_VALUE(FirstPersonFingerFit);
	OWN_VALUE(LeftHandOffset); OWN_VALUE(LeftHandRotation); OWN_VALUE(LeftFingerCurl); OWN_VALUE(LeftThumb);
#undef OWN_VALUE
	ScopeTimes = Plain->ScopeTimes;
	ReticleSize = 1.f;
	SilentShots = FAttachShots();
	MuzzleShift = FVector::ZeroVector;
	FlashShare = HeardShare = 1.f;
	Sum = FAttachSum();
	bHasLight = false;
	LensPart = nullptr;
	HoldKind = NAME_None;
	bAttachmentsChangedIt = Attached.Num() > 0;

	TArray<UWeaponAttachment*> InOrder(Attached);
	InOrder.RemoveAll([](const UWeaponAttachment* On) { return On == nullptr; });
	for (UWeaponAttachment* Own : Bare) if (Own && GetAttached(Own->Slot) == nullptr) InOrder.Add(Own);

	const FVector OwnMuzzle = SocketRest(Mesh, TEXT("MuzzleFlash"));
	FVector DotAt = FVector::ZeroVector;   // the red dot a magnifier looks through, on the gun
	const FAttachFit* OpticFit = nullptr;
	UWeaponAttachment* const* OpticOn = InOrder.FindByPredicate([](const UWeaponAttachment* On) { return On->Slot == EAttachSlot::Optic; });
	const UWeaponAttachment* Optic = OpticOn ? *OpticOn : nullptr;
	if (const FAttachMount* Mount = FindMount(Optic, &OpticFit); Mount && Optic->Sight.bSight) DotAt = (OpticFit->Nudge * Mount->At).TransformPosition(Optic->Sight.Middle);
	else DotAt = FirstPersonSight / (InHands * CarriedSize);

	// In the order of their places, whatever went on first: what is seen through a magnifier has the last word on the dot behind it
	InOrder.StableSort([](const UWeaponAttachment& A, const UWeaponAttachment& B) { return A.Slot < B.Slot; });
	TArray<FName> SlotsAway;
	Folding.Reset();
	TOptional<FAimView> Behind;   // the dot, for when the magnifier is out of the way
	TArray<FAimView> Second;
	for (const UWeaponAttachment* What : InOrder)
	{
		const FAttachFit* Fit = nullptr;
		const FAttachMount* Mount = FindMount(What, &Fit);
		if (Mount == nullptr) continue;
		FTransform Place = Fit->Nudge * Mount->At;
		// A magnifier stands as high as the dot in front of it
		if (What->Slot == EAttachSlot::Magnifier) Place.AddToTranslation(FVector(DotAt.X - Place.TransformPosition(What->Sight.Middle).X, 0., DotAt.Z - Place.TransformPosition(What->Sight.Middle).Z));

		if (!Mount->ReplacesSlot.IsNone()) SlotsAway.Add(Mount->ReplacesSlot);
		for (const FName& Own : Mount->Replaces)
		{
			for (UActorComponent* Part : GetComponents())
			{
				UPrimitiveComponent* Seen = Cast<UPrimitiveComponent>(Part);
				if (Seen == nullptr || Seen->GetFName() != Own) continue;
				Seen->SetHiddenInGame(true);
				PartsAway.Add(Seen);
			}
		}
		const int32 Bone = Mount->Bone.IsNone() ? INDEX_NONE : Mesh->GetRefSkeleton().FindBoneIndex(Mount->Bone);
		const FTransform BoneRest = Rest(Mesh, Bone);
		if (GetNetMode() != NM_DedicatedServer)
		{
			auto Put = [&](const FAttachPiece& Piece, const FTransform& OnMesh, bool bHangs = false)
			{
				if (Piece.Mesh == nullptr) return;
				UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
				New->SetMobility(EComponentMobility::Movable);
				New->SetStaticMesh(Piece.Mesh);
				New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				New->SetGenerateOverlapEvents(false);
				New->SetCanEverAffectNavigation(false);
				New->SetReceivesDecals(false);
				New->SetCastShadow(!Piece.bGlass);
				if (Piece.bGlass) New->ComponentTags.Add(TEXT("Glass"));
				New->ComponentTags.Add(*FString::Printf(TEXT("Slot%d"), (int32)What->Slot));   // the weapons page moves them
				New->SetupAttachment(WeaponMesh, Bone == INDEX_NONE || Piece.bStays ? NAME_None : Mount->Bone);
				New->SetRelativeTransform(Piece.bStays ? OnMesh : OnMesh.GetRelativeTransform(BoneRest));
				if (AttachSkin && !Piece.bGlass) New->SetMaterial(0, AttachSkin);
				// Like the gun it is on: hidden from its owner, outlined on the floor, out of sight on a back
				New->SetOwnerNoSee(WeaponMesh->bOwnerNoSee);
				New->SetVisibility(WeaponMesh->GetVisibleFlag());
				New->SetHiddenInGame(WeaponMesh->bHiddenInGame);
				New->SetCustomDepthStencilValue(WeaponMesh->CustomDepthStencilValue);
				New->SetRenderCustomDepth(WeaponMesh->bRenderCustomDepth && !Piece.bGlass);
				New->RegisterComponent();
				AttachedParts.Add(New);
				if (Piece.bFolds) Folding.Add({ New, Piece.At, Place, BoneRest });
				if (bHangs)
				{
					New->ComponentTags.Add(UCharmSwing::Tag);
					if (Charm == nullptr) { Charm = NewObject<UCharmSwing>(this, NAME_None, RF_Transient); Charm->RegisterComponent(); }
					Charm->Hang(New);
				}
				if ((What->bLaser || What->bLight) && LensPart == nullptr) { LensPart = New; LensAt = Piece.At.InverseTransformPosition(What->Lens); }
			};
			for (const FAttachPiece& Piece : What->Pieces) Put(Piece, Piece.At * Place, What->Slot == EAttachSlot::Charm);
			for (const FAttachPiece& Piece : Fit->Base) Put(Piece, Piece.At);
		}
		bHasLaser |= What->bLaser;
		if (What->bLaser) LaserTone = What->LaserTone;
		bHasLight |= What->bLight;
		if (Attached.Contains(What)) Sum.Add(*What);

		const double Size = InHands * CarriedSize;
		if (What->Sight.bSight && (What->Slot == EAttachSlot::Optic || What->Slot == EAttachSlot::Magnifier))
		{
			if (What->Slot == EAttachSlot::Magnifier) Behind = GetView(EAttachSlot::Optic);
			const FAttachSight& Sight = What->Sight;
			const FVector Middle = Place.TransformPosition(Sight.Middle);
			bThroughScope = Sight.ScopeTimes.Num() > 0;
			bOpticReticle = Sight.bDot && !bThroughScope;
			if (What->Slot == EAttachSlot::Optic) { Reticle = Sight.Reticle; ReticleTone = Sight.ReticleTone; }   // a magnifier shows that of the sight in front of it
			OpticLabel = Sight.Label;
			OpticOpening = Sight.Opening * Place.GetScale3D().X * Size;
			OpticBack = Middle.Y * Size;
			ScopeInSound = Sight.InSound;
			ScopeOutSound = Sight.OutSound;
			ScopeTimes = Sight.ScopeTimes;
			FirstPersonSight = FVector(Middle.X * Size, Plain->FirstPersonSight.Y, Middle.Z * Size);
			FirstPersonAimRotation = FRotator::ZeroRotator;
			// The own values belong to the own sight: a rifle's scope is not the pistol's red dot
			const bool bOwnScope = Plain->bThroughScope && !bThroughScope && Plain->WeaponType == EWeaponType::EWT_Marksman;   // its scope is off: a rifle like the others
			const float NoZoom = bOwnScope ? 58.f : Plain->ShoulderZoomFov > 0.f ? Plain->ShoulderZoomFov : Plain->ZoomedFov;
			if (bOwnScope) { FirstPersonAimDistance = Sight.bDot ? 24.f : -1.f; FirstPersonAimFov = 65.f; FirstPersonSight.Y = 0.f; }
			ZoomedFov = Sight.Fov > 0.f ? Sight.Fov : NoZoom;
			ShoulderZoomFov = Sight.Fov > 0.f || bThroughScope ? NoZoom : 0.f;
			if (bThroughScope) { FirstPersonAimDistance = 12.f; FirstPersonAimFov = 38.4f; }
			else if (OpticOpening > 0.f)
			{
				// Its glass as big on the screen as the machine gun's, whatever the tube
				const double Glass = FirstPersonAimDistance + OpticBack - FirstPersonSight.Y + UFirstPersonRigComponent::GetAimingAway();
				FirstPersonAimFov = 2. * FMath::RadiansToDegrees(FMath::Atan(OpticOpening / (Window * FMath::Max(Glass, 10.))));
			}
			else if (Plain->OpticOpening > 0.f) FirstPersonAimFov = 65.f;   // the machine gun's own is made for its tube
		}
		if (What->Sight.bSight && What->Slot == EAttachSlot::Canted)
		{
			// Rolled over to it, both eyes open: no magnification, whatever is on top
			const FAttachSight& Sight = What->Sight;
			const FAttachPiece* Leaning = What->Pieces.FindByPredicate([](const FAttachPiece& Each) { return Each.bGlass; });
			const FTransform At = (Leaning ? Leaning->At : FTransform::Identity) * Place;
			const FVector InIt = (Leaning ? Leaning->At : FTransform::Identity).InverseTransformPosition(Sight.Middle);
			const FVector Middle = (At.GetTranslation() * Drawn + At.TransformVectorNoScale(InIt * At.GetScale3D() * Drawn)) * CarriedSize;
			FAimView& New = Second.AddDefaulted_GetRef();
			New.Of = EAttachSlot::Canted;
			New.Sight = FVector(Middle.X, Plain->bThroughScope ? 0. : Plain->FirstPersonSight.Y, Middle.Z);
			New.Turn = FRotator(0.f, 0.f, -Sight.Lean);
			New.Distance = (Plain->bThroughScope ? FAimView().Distance : Plain->FirstPersonAimDistance) - 5.f;   // it stands further ahead than the sight on top: the gun comes in for it
			New.Small = 0.62f;
			New.OwnFov = Plain->bThroughScope || Plain->OpticOpening > 0.f ? 65.f : Plain->FirstPersonAimFov;
			New.ZoomedFov = Plain->ShoulderZoomFov > 0.f ? Plain->ShoulderZoomFov : FMath::Max(Plain->ZoomedFov, 58.f);   // the sniper's own is that of its scope
			New.bDot = Sight.bDot;
			New.Reticle = Sight.Reticle;
			New.Tone = Sight.ReticleTone;
			New.In = Sight.InSound;
			New.Out = Sight.OutSound;
		}
		if (What->Slot == EAttachSlot::Muzzle)
		{
			MuzzleShift = Place.TransformPosition(FVector(0., What->MuzzleEnd, 0.)) - OwnMuzzle;
			FlashShare = What->Flash;
			HeardShare = What->Heard;
			if (const FAttachShots* Shots = What->SilentShots.Find(GetVoice())) SilentShots = *Shots;
			else if (const FAttachShots* Family = What->SilentShots.Find(GetVoiceFamily())) SilentShots = *Family;
		}
		if (What->Hold.bHold)
		{
			const FAttachHold& Hold = What->Hold;
			const FVector Foot = Place.GetLocation() * Size;
			bFirstPersonHandguardGrip = true;
			bFirstPersonTwoHandGrip = false;
			FirstPersonGripWrist = Foot + Hold.Wrist;
			FirstPersonGripFingers = Hold.Fingers;
			FirstPersonGripThumbSide = Hold.ThumbSide;
			FirstPersonFingerFit = Hold.FingerFit;
			LeftHandOffset = Foot + Hold.OuterWrist - SocketRest(Mesh, TEXT("LeftHandSocket")) * Size;
			LeftHandRotation = Hold.OuterTurn;
			LeftFingerCurl = Hold.OuterCurl;
			LeftThumb = Hold.OuterThumb;
			HoldKind = What->GetFName();
		}
		else if (!What->Hold.Shift.IsZero())
		{
			FirstPersonGripWrist += What->Hold.Shift;
			LeftHandOffset += What->Hold.Shift;
			HoldKind = What->GetFName();
		}
	}
	HideSlots(SlotsAway);
	AimViews.Reset();
	AimViews.Add(GetView(Behind ? EAttachSlot::Magnifier : EAttachSlot::Optic));
	if (Behind) AimViews.Add(*Behind);
	AimViews.Append(Second);
	// The one that was in use, if it is still there
	if (!AimViews.IsValidIndex(AimView)) AimView = 0;
	UseView(AimViews[AimView]);
	FoldOn(0.f);
	Sum.Close();
	ReloadSpeed *= Sum.Reload;
	const int32 Before = MagCapacity;
	MagCapacity = Sum.Magazine(Plain->MagCapacity);
	if (HasAuthority() && MagCapacity != Before) Ammo = Ammo >= Before ? MagCapacity : FMath::Min(Ammo, MagCapacity);   // full stays full
	if (bHasLaser && !LaserOn.IsValid()) LaserOn = ALaserBeam::Attach(this);
	if (bHasLight && !LightOn.IsValid()) LightOn = AGunLight::Attach(this);
	UGunPaint::Refresh(this);
	if (const AShooterCharacter* Holder = Cast<AShooterCharacter>(GetOwner()); Holder && Holder->FirstPersonRig) Holder->FirstPersonRig->GunChanged(this);
	UE_LOG(LogTemp, Verbose, TEXT("[Attach] %s: %d on, %d parts, sight %s, aim fov %.1f, zoom %.1f, muzzle +%.1f"), *GetName(), Attached.Num(), AttachedParts.Num(), *FirstPersonSight.ToCompactString(), FirstPersonAimFov, ZoomedFov, MuzzleShift.Y);
}

FTransform AWeapon::GetMuzzleTip() const
{
	if (WeaponMesh == nullptr) return GetActorTransform();
	FTransform Tip = WeaponMesh->GetSocketTransform(TEXT("MuzzleFlash"));
	if (!MuzzleShift.IsZero()) Tip.AddToTranslation(WeaponMesh->GetComponentQuat().RotateVector(MuzzleShift * WeaponMesh->GetComponentScale()));
	return Tip;
}

FVector AWeapon::GetLens() const
{
	if (const UStaticMeshComponent* Part = LensPart.Get()) return Part->GetComponentTransform().TransformPosition(LensAt);
	return WeaponMesh ? WeaponMesh->GetSocketLocation(TEXT("Laser")) : GetActorLocation();
}

void AWeapon::TidyFlash(float Until)
{
	// The flash in the fire animation knows nothing of what is on the barrel: out with it behind a silencer, forward to the end of a brake
	if (WeaponMesh == nullptr || GetWorld() == nullptr || GetWorld()->GetTimeSeconds() > Until) return;
	const TArray<TObjectPtr<USceneComponent>> OnGun = WeaponMesh->GetAttachChildren();
	for (USceneComponent* Child : OnGun)
	{
		UParticleSystemComponent* Fire = Cast<UParticleSystemComponent>(Child);
		if (Fire == nullptr || !Fire->IsActive() || Fire->Template == nullptr || !Fire->Template->GetName().Contains(TEXT("MuzzleFlash"))) continue;
		if (FlashShare <= 0.f) { Fire->SetVisibility(false); Fire->DeactivateImmediate(); }
		else Fire->SetWorldLocation(GetMuzzleTip().GetLocation());
	}
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this, Until] { TidyFlash(Until); }));
}
