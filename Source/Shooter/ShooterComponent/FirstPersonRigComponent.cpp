#include "FirstPersonRigComponent.h"
#include "Gloves.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Knife/KnifeHands.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/ShooterComponent/HandShapes.h"
#include "Shooter/ShooterComponent/InspectMoves.h"
#include "Shooter/ShooterComponent/OwnShadow.h"
#include "Camera/PlayerCameraManager.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "InputCoreTypes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "SkeletalRenderPublic.h"
#include "StaticMeshResources.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimNotifies/AnimNotify_PlayParticleEffect.h"
#include "UObject/ConstructorHelpers.h"

namespace FirstPersonRig
{
	// The set is drawn at this size right in front of the eye, so a 70 cm gun needs only about 15 cm of free space
	constexpr float Shrink = 0.2f;
	constexpr float NearPlane = 1.f;
	constexpr float BeltDrift = 1.f;   // how unsteady the gun is in one hand
	constexpr float HipFov = 66.f;
	constexpr float AimFov = 72.f;
	constexpr float MostWrist = 24.f;    // degrees a wrist may be bent
	constexpr float MostFreeFold = 30.f; // degrees the elbow of a free left hand may be bent
	constexpr float BoltRoll = 52.f;     // degrees the hand turns over to take the bolt

	FTransform Rigid(const FTransform& T) { return FTransform(T.GetRotation().GetNormalized(), T.GetLocation()); }
	// Moves a (possibly scaled) component rigidly; the scale stays innermost, so nothing is skewed
	FTransform Move(const FTransform& T, const FTransform& RigidShift)
	{
		return FTransform(RigidShift.GetRotation() * T.GetRotation(), RigidShift.TransformPositionNoScale(T.GetLocation()), T.GetScale3D());
	}
}

TMap<TPair<TWeakObjectPtr<UClass>, FName>, TMap<int32, FTransform>>& UFirstPersonRigComponent::TypeHolds()
{
	static TMap<TPair<TWeakObjectPtr<UClass>, FName>, TMap<int32, FTransform>> Holds;   // for the whole game: the next life starts knowing them
	return Holds;
}

void UFirstPersonRigComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GunFor.IsValid() && HeldHands.Num() > 0) TypeHolds().Add({ GunFor->GetClass(), HoldFor }, HeldHands);
	if (OwnShadow) OwnShadow->Off();   // the gun may live on without its player
	Super::EndPlay(Reason);
}

UFirstPersonRigComponent::UFirstPersonRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the animation and after the player camera has moved, so the gun never trails the view
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
	RifleFlash = ConstructorHelpers::FObjectFinder<UParticleSystem>(TEXT("/Game/BluePrints/Weapon/Marks/P_Rifle_MuzzleFlash_Own")).Object;
}

AShooterCharacter* UFirstPersonRigComponent::GetCharacter() const
{
	return Cast<AShooterCharacter>(GetOwner());
}

bool UFirstPersonRigComponent::IsAvailable() const
{
	const AShooterCharacter* Character = GetCharacter();
	return Character && Character->FirstPersonArmsMesh != nullptr;
}

void UFirstPersonRigComponent::AddRecoil(float Strength)
{
	if (!bShowing) return;
	RecoilTarget = FMath::Min(RecoilTarget + Strength, 2.f);
	RecoilTwist = FVector2D(FMath::FRandRange(-1.f, 1.f), FMath::FRandRange(-1.f, 1.f));
}

void UFirstPersonRigComponent::Slam(float Size)
{
	if (!bShowing) return;
	// A second shot before it is down again goes on from there, but the arms only give so far
	const float Room = FMath::Clamp(1.f - Thrown.X / 60.f, 0.45f, 1.f);
	ThrownSpeed = FVector(980.f * Room, 210.f, FMath::FRandRange(90.f, 210.f) * (FMath::FRand() < 0.72f ? 1.f : -1.f)) * Size;
}

float UFirstPersonRigComponent::GetSightAlpha() const
{
	return bShowing ? FMath::SmoothStep(0.8f, 1.f, ViewBlend) * FMath::SmoothStep(0.85f, 0.99f, AimAlpha) * FMath::SmoothStep(0.8f, 1.f, HoldAlpha) * (1.f - FMath::SmoothStep(0.f, 0.2f, SwapLower)) : 0.f;
}

void UFirstPersonRigComponent::Jolt(float Strength)
{
	// Below 0: a knock from underneath, as a magazine is driven in
	DipSpeed -= Strength * 0.6f;
	BeltSpeed += FVector(0.15, FMath::FRandRange(-0.25, 0.25), -1.) * Strength * 1.6;
	BeltTurnSpeed += FVector(-3.2, FMath::FRandRange(-1.2, 1.2), FMath::FRandRange(-2.5, 2.5)) * Strength;
}

bool UFirstPersonRigComponent::GetOpticView(FVector2f& Middle, float& Half, float& Roll) const
{
	const AWeapon* Gun = GunFor.Get();
	if (!bShowing || Gun == nullptr || Gun->OpticOpening <= 0.f) return false;
	const FVector Glass = GunViewNow.TransformPositionNoScale(FVector(Gun->FirstPersonSight.X, Gun->OpticBack, Gun->FirstPersonSight.Z)) + FVector(GetFurtherAway(), 0.f, 0.f);
	if (Glass.X < 1.) return false;
	const double Lens = Glass.X * FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(FirstPersonRig::HipFov, SightNow.OwnFov, AimAlpha) * 0.5f));
	Middle = FVector2f(FVector2D(Glass.Y, -Glass.Z) / Lens);
	Half = Gun->OpticOpening / Lens;
	const FVector Up = GunViewNow.GetRotation().RotateVector(FVector::UpVector);
	Roll = FMath::Atan2(Up.Y, Up.Z);
	return true;
}

float UFirstPersonRigComponent::GetFurtherAway() const
{
	return FMath::Lerp(FMath::Lerp(FurtherAway, FurtherAwayScoped, SightNow.Scope), FMath::Lerp(FurtherAwayAiming, 0.f, SightNow.Scope), FMath::SmoothStep(0.f, 1.f, AimAlpha));
}

UMeshComponent* UFirstPersonRigComponent::MakeCopy(UMeshComponent* Source)
{
	AActor* Owner = GetOwner();
	UMeshComponent* Copy = nullptr;
	if (USkeletalMeshComponent* Skel = Cast<USkeletalMeshComponent>(Source))
	{
		USkeletalMeshComponent* New = NewObject<USkeletalMeshComponent>(Owner, NAME_None, RF_Transient);
		New->SetSkeletalMeshAsset(Skel->GetSkeletalMeshAsset());
		New->SetLeaderPoseComponent(Skel);
		// The original is hidden from its owner, but its pose is what the copy shows
		Skel->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Copy = New;
	}
	else if (UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Source))
	{
		UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(Owner, NAME_None, RF_Transient);
		New->SetMobility(EComponentMobility::Movable);
		New->SetStaticMesh(Static->GetStaticMesh());
		Copy = New;
	}
	if (Copy) FinishCopy(Copy, Source);
	return Copy;
}

void UFirstPersonRigComponent::FinishCopy(UMeshComponent* Copy, const UMeshComponent* Source)
{
	for (int32 i = 0; i < Source->GetNumMaterials(); ++i) Copy->SetMaterial(i, Source->GetMaterial(i));
	Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Copy->SetGenerateOverlapEvents(false);
	Copy->SetCanEverAffectNavigation(false);
	Copy->SetCastShadow(false);   // the hidden body and gun cast the real shadow
	Copy->SetOnlyOwnerSee(true);
	Copy->SetReceivesDecals(false);
	Copy->SetBoundsScale(4.f);
	Copy->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	// Outside the editor the engine takes the size of the rest pose, not of the real one: with the knife that lay 135 cm above the eyes, and under a low ceiling the hands were not drawn
	if (USkinnedMeshComponent* Skinned = Cast<USkinnedMeshComponent>(Copy)) Skinned->bIncludeComponentLocationIntoBounds = true;
	Copy->SetVisibility(false);
	Copy->RegisterComponent();
	// What the gun hides of itself, its own stock under another one
	USkinnedMeshComponent* From = const_cast<USkinnedMeshComponent*>(Cast<USkinnedMeshComponent>(Source));   // asking is not const in the engine
	if (USkinnedMeshComponent* To = Cast<USkinnedMeshComponent>(Copy); From && To && From != To)
		for (int32 Lod = 0; Lod < From->GetNumLODs(); ++Lod) for (int32 i = 0; i < From->GetNumMaterials(); ++i)
			if (!From->IsMaterialSectionShown(i, Lod)) To->ShowMaterialSection(i, INDEX_NONE, false, Lod);
	Owned.Add(Copy);
}

bool UFirstPersonRigComponent::HasRealHands() const
{
	const UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	return Copy && Copy->GetMaterialIndex(TEXT("Hand")) != INDEX_NONE;
}

void UFirstPersonRigComponent::OwnFingers(TArray<FTransform>& Pose) const
{
	const UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	const USkeletalMesh* Asset = Copy ? Cast<USkeletalMesh>(Copy->GetSkinnedAsset()) : nullptr;
	if (Asset == nullptr || Asset->GetRefSkeleton().GetNum() != Pose.Num()) return;
	const FReferenceSkeleton& Own = Asset->GetRefSkeleton();
	const int32 Hands[2] = { Own.FindBoneIndex(TEXT("hand_l")), Own.FindBoneIndex(TEXT("hand_r")) };
	const TArray<FTransform> Old = Pose;
	for (int32 Bone = 1; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Own.GetParentIndex(Bone);
		if (!Own.BoneIsChildOf(Bone, Hands[0]) && !Own.BoneIsChildOf(Bone, Hands[1])) continue;
		FTransform Local = Old[Bone].GetRelativeTransform(Old[Parent]);
		Local.SetLocation(Own.GetRefBonePose()[Bone].GetLocation());
		Pose[Bone] = Local * Pose[Parent];
	}
}

// How thick the fingers are on a gun, against how the glove was made. The knives have hands of their own (KnifeHands) and keep the full size
static TAutoConsoleVariable<float> CVarThumbTip(TEXT("rig.ThumbTip"), 0.45f, TEXT("How much of the bend in the last thumb joint is taken out on guns, 0 = as held"));
static TAutoConsoleVariable<float> CVarFingerSize(TEXT("rig.FingerSize"), 0.88f, TEXT("Thickness of the first person fingers on guns, 1 = as made"));

void UFirstPersonRigComponent::PoseArms(const FTransform& Camera)
{
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	if (Body == nullptr || Copy == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Pose = Body->GetComponentSpaceTransforms();
	if (Pose.Num() != Skeleton.GetNum() || Copy->BoneSpaceTransforms.Num() != Pose.Num()) return;
	const bool bRealHands = HasRealHands();
	if (bRealHands) OwnFingers(Pose);
	const FReferenceSkeleton* OwnBones = OwnSkeleton();
	const bool bShapes = bRealHands && OwnBones && Shapes.IsValid();
	bWorkPosed = false;

	// Camera space -> the body mesh's own space, before the set is shifted to the screen
	const FTransform& BodyWorld = Body->GetComponentTransform();
	auto ToBody = [&](const FVector& InCamera) { return BodyWorld.InverseTransformPosition(Shift.InverseTransformPositionNoScale(Camera.TransformPositionNoScale(InCamera))); };

	// The real arm can fall short of the handguard in some stances; these arms have no such limit
	const float GripAlpha = FMath::SmoothStep(0.f, 1.f, HoldAlpha);
	// The clip counts as over once it begins to fade, a quarter of a second before its end: the hand was still on the slide and jumped to the grip. It goes the rest of its way all the same
	const float RealLoad = GetCharacter()->GetOwnReload(), Passed = GetWorld()->GetDeltaSeconds();
	if (RealLoad >= 0.f)
	{
		if (LedLoad >= 0.f && RealLoad > LedLoad && Passed > 0.f) LedRate = FMath::Clamp((RealLoad - LedLoad) / Passed, 0.1f, 2.f);
		LedLoad = RealLoad;
	}
	else if (LedLoad > 0.75f && bOwnLeft && GunFor.IsValid() && GunFor->HasOwnReload() && !GetCharacter()->IsPlayingSwap() && GetCharacter()->GetCombatState() != ECombatState::ECS_ThrowingGernade)
	{
		LedLoad += LedRate * Passed;
		if (LedLoad >= 0.995f) LedLoad = -1.f;
	}
	else LedLoad = -1.f;
	const bool bRifleLoads = (RealLoad >= 0.f || LedLoad >= 0.f) && GunFor.IsValid() && (GunFor->GetWeaponType() == EWeaponType::EWT_AssualtRifle || GunFor->GetWeaponType() == EWeaponType::EWT_Marksman);
	RifleSleeve = FMath::FInterpConstantTo(RifleSleeve, bRifleLoads ? 1.f : 0.f, Passed, bRifleLoads ? 4.f : 1.6f);
	const float OwnLoad = RealLoad >= 0.f ? RealLoad : LedLoad;
	// Looking the pistol over, the left hand goes to the slide and back: how far it has left the grip
	FReloadKey SlideKey;
	const float Away = GunFor.IsValid() && OwnLoad < 0.f ? GunFor->GetInspectHand(SlideKey) : 0.f;
	const float Closed = GripAlpha * (1.f - Away);
	const int32 LeftHand = Skeleton.FindBoneIndex(TEXT("hand_l"));
	if (GunFor.IsValid() && GripAlpha > 0.f && LeftHand != INDEX_NONE)
	{
		const FTransform Grip = GetLeftGrip(Pose, Skeleton);
		const FTransform Old = Pose[LeftHand];
		FTransform New = Old;
		New.SetLocation(FMath::Lerp(Old.GetLocation(), BodyWorld.InverseTransformPosition(Grip.GetLocation()), (double)GripAlpha));
		New.SetRotation(FQuat::Slerp(Old.GetRotation(), BodyWorld.InverseTransformRotation(Grip.GetRotation()), GripAlpha));
		const FTransform MoveHand = FirstPersonRig::Rigid(Old).Inverse() * FirstPersonRig::Rigid(New);
		for (int32 Bone = LeftHand; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveHand);
		}
		// The animations leave these fingers half open: close them round the gun, along the way they already bend
		static const FName Fingers[4][3] = {
			{ TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l") }, { TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l") },
			{ TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l") }, { TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l") } };
		for (const FName (&Finger)[3] : Fingers)
		{
			const int32 A = Skeleton.FindBoneIndex(Finger[0]), B = Skeleton.FindBoneIndex(Finger[1]), C = Skeleton.FindBoneIndex(Finger[2]);
			if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE) continue;
			const FVector Axis = FVector::CrossProduct((Pose[B].GetLocation() - Pose[A].GetLocation()).GetSafeNormal(), (Pose[C].GetLocation() - Pose[B].GetLocation()).GetSafeNormal());
			if (Axis.Size() < 0.05) continue;
			const FVector4& Fit = GunFor->FirstPersonFingerFit;
			for (const int32 Joint : { A, B, C })
			{
				const double More = Joint == A ? Fit.X + (&Finger == &Fingers[0] ? Fit.W : 0.) : Joint == B ? Fit.Y : Fit.Z;
				const FQuat Curl(Axis.GetSafeNormal(), FMath::DegreesToRadians((GunFor->FirstPersonFingerCurl + More) * Closed));
				const FVector Pivot = Pose[Joint].GetLocation();
				const FTransform Bend(Curl, Pivot - Curl.RotateVector(Pivot));
				for (int32 Bone = Joint; Bone < Pose.Num(); ++Bone)
				{
					if (Bone == Joint || Skeleton.BoneIsChildOf(Bone, Joint)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
				}
			}
		}
	}

	// The thumb lies along the barrel; the animations leave it standing up, right behind the sights
	const int32 Thumb = Skeleton.FindBoneIndex(TEXT("thumb_01_l")), ThumbTip = Skeleton.FindBoneIndex(TEXT("thumb_03_l"));
	if (GunFor.IsValid() && GunFor->GetWeaponMesh() && GripAlpha > 0.f && Thumb != INDEX_NONE && ThumbTip != INDEX_NONE)
	{
		const FVector Along = BodyWorld.InverseTransformVectorNoScale(GunFor->GetWeaponMesh()->GetComponentQuat().RotateVector(GunFor->FirstPersonThumbDirection)).GetSafeNormal();
		const FVector Pivot = Pose[Thumb].GetLocation();
		const FQuat Lay = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Pose[ThumbTip].GetLocation() - Pivot, Along), Closed);
		const FTransform Bend(Lay, Pivot - Lay.RotateVector(Pivot));
		for (int32 Bone = Thumb; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == Thumb || Skeleton.BoneIsChildOf(Bone, Thumb)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
		}
	}

	// Same arms through every movement clip, shoulder to fingertip: the side-step clips have no forearm twist, and the sleeve and glove turned away from the hand
	const int32 RightHand = Skeleton.FindBoneIndex(TEXT("hand_r"));
	const int32 LeftArm = Skeleton.FindBoneIndex(TEXT("upperarm_l")), RightArm = Skeleton.FindBoneIndex(TEXT("upperarm_r"));
	const AShooterCharacter* Character = GetCharacter();
	// A reload that led the hand has just ended with it back on the grip: it stays there while the gun comes home. Left to the clip for that moment, the arm swung through the picture
	const bool bLedHome = bOwnLeft && bKeepGrip && GripAlpha < 1.f && GunFor.IsValid() && (GunFor->HasOwnReload() || (WorkTime < 0.f && Shapes && Shapes->FindWork(GunName))) && OwnLoad < 0.f && Character->GetRocketLoad() < 0.f && Character->GetCombatState() != ECombatState::ECS_ThrowingGernade && !Character->IsPlayingSwap();
	if (GunFor.IsValid() && GunFor->GetWeaponMesh() && LeftArm != INDEX_NONE && RightArm != INDEX_NONE)
	{
		const FTransform GunWorld = GunFor->GetWeaponMesh()->GetComponentTransform();
		const FTransform GunInBody(BodyWorld.InverseTransformRotation(GunWorld.GetRotation()), BodyWorld.InverseTransformPosition(GunWorld.GetLocation()));
		const UCharacterMovementComponent* Legs = Character->GetCharacterMovement();
		// Walking against a wall plays the walk as well, without any speed. Crouched, the trigger hand slips off the grip
		const bool bOtherClip = (Legs && (Legs->IsFalling() || !Legs->GetCurrentAcceleration().IsNearlyZero())) || Character->IsSliding() || Character->IsSprinting() || Character->bIsCrouched || Character->GetVelocity().SizeSquared2D() > 400.f;
		const bool bNormal = OwnLoad < 0.f && Away <= 0.f && !bOtherClip && HoldAlpha >= 1.f && Character->GetLyraGripAlpha() > 0.98f;
		HeldAlpha = Character->IsPlayingSwap() ? 1.f : FMath::FInterpConstantTo(HeldAlpha, bNormal ? 0.f : 1.f, GetWorld()->GetDeltaSeconds(), bNormal ? 3.f : 10.f);
		// The reload clip holds the grip another way, the trigger finger right through the guard and out on the other side
		if (GunFor->HasOwnReload() && !GunFor->LoadsBelt() && OwnLoad >= 0.f) bKeepGrip = true;
		// A hand fitted to its grip stays on it through every reload; the gun hangs on that hand in all of them
		else if (bOwnLeft && (OwnLoad >= 0.f || Character->GetCombatState() == ECombatState::ECS_Reloading) && GunFor->GetAttachParentSocketName() == TEXT("RightHandSocket")) bKeepGrip = true;
		else if (GripAlpha >= 1.f || Character->GetCombatState() == ECombatState::ECS_ThrowingGernade || Character->IsPlayingSwap()) bKeepGrip = false;
		// The trigger hand is the same in every clip: the one measured for this gun. In the clips the trigger finger lies stretched out beside the gun and the thumb goes through it (docs/weapons/trigger_hand.json)
		const bool bGrip = bOwnHold && HeldHands.Contains(RightHand);
		const float RightHeld = bGrip ? 1.f : HeldAlpha;
		// Reloads whose left hand is led from the hold it left and comes back to
		const bool bHandLeads = bLedHome || (bOwnLeft && Character->GetCombatState() != ECombatState::ECS_ThrowingGernade && !Character->IsPlayingSwap() && (WorkTime >= 0.f || (OwnLoad >= 0.f && Away <= 0.f)));
		const bool bGuessFirst = LeftHand != INDEX_NONE && !HeldHands.Contains(LeftHand) && !Character->IsPlayingSwap();
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			if (Bone != LeftArm && Bone != RightArm && !Skeleton.BoneIsChildOf(Bone, LeftArm) && !Skeleton.BoneIsChildOf(Bone, RightArm)) continue;
			const bool bRight = Bone == RightArm || Skeleton.BoneIsChildOf(Bone, RightArm);
			// Standing still gives the real grip; until there is one, any steady hold will do, so a throw right after spawning still has the gun in hand
			if (!(bRight ? bGrip : bOwnLeft) && ((bNormal && HeldAlpha <= 0.f) || (bGuessFirst && HoldAlpha >= 1.f && Character->GetLyraGripAlpha() > 0.98f))) HeldHands.Add(Bone, Pose[Bone].GetRelativeTransform(GunInBody));
			else if (const FTransform* Held = HeldHands.Find(Bone))
			{
				const FTransform Now = Pose[Bone];
				Pose[Bone].Blend(Now, *Held * GunInBody, !bRight ? (bHandLeads ? 1.f : (bOwnLeft ? 1.f : HeldAlpha) * Closed) : bKeepGrip ? FMath::Lerp(1.f, RightHeld, GripAlpha) : RightHeld * GripAlpha);
			}
		}
	}

	// Hands a little lower or further back than the third-person hold, so they don't cover the gun's moving parts
	const FVector HandsOffset = GunFor.IsValid() && !bOwnLeft ? GunFor->FirstPersonHandsOffset : FVector::ZeroVector;
	if (!HandsOffset.IsZero() && GunFor->GetWeaponMesh())
	{
		const FVector Whole = BodyWorld.InverseTransformVectorNoScale(GunFor->GetWeaponMesh()->GetComponentQuat().RotateVector(HandsOffset)), Step = Whole * GripAlpha;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) Pose[Bone].AddToTranslation(Step);
			else if (Bone == RightHand || Skeleton.BoneIsChildOf(Bone, RightHand)) Pose[Bone].AddToTranslation(bKeepGrip ? Whole : Step);
		}
	}

	// The other hand is off the grip: what it covered lies snug on the gun, the fingertips back round the grip
	if (const float Load = OwnLoad; GunFor.IsValid() && !bOwnLeft && GunFor->GetWeaponMesh() && (GunFor->LoadsShells() || (bKeepGrip && Load >= 0.f) || Away > 0.f))
	{
		// The shotgun's grip is thinner than the hold was made for: the fingers close round it all the time
		const bool bThin = GunFor->LoadsShells();
		const float Snug = bThin ? (Character->IsPlayingSwap() ? 0.f : 1.f) : Load < 0.f ? Away : FMath::SmoothStep(0.02f, 0.09f, Load) * (1.f - FMath::SmoothStep(0.80f, 0.92f, Load));
		const FQuat GunTurn = BodyWorld.GetRotation().Inverse() * GunFor->GetWeaponMesh()->GetComponentQuat();
		struct FLay { const TCHAR* Joint; const TCHAR* Next; FVector Way; };   // gun axes: X left, Y barrel, Z up
		static const FLay Lays[] = {
			{ TEXT("middle_02_r"), TEXT("middle_03_r"), FVector(0.70, -0.71, 0.) }, { TEXT("middle_03_r"), nullptr, FVector(-0.2, -0.98, 0.) },
			{ TEXT("ring_02_r"), TEXT("ring_03_r"), FVector(0.70, -0.71, 0.) }, { TEXT("ring_03_r"), nullptr, FVector(-0.2, -0.98, 0.) },
			{ TEXT("pinky_02_r"), TEXT("pinky_03_r"), FVector(0.70, -0.71, 0.) }, { TEXT("pinky_03_r"), nullptr, FVector(-0.2, -0.98, 0.) } };
		for (const FLay& Lay : Lays)
		{
			const int32 Joint = Skeleton.FindBoneIndex(Lay.Joint), Next = Lay.Next ? Skeleton.FindBoneIndex(Lay.Next) : INDEX_NONE;
			if (Joint == INDEX_NONE) continue;
			const FVector Way = !bThin ? Lay.Way : Lay.Next ? FVector(0.38, -0.92, 0.) : FVector(-0.62, -0.78, 0.);
			const FVector Pivot = Pose[Joint].GetLocation();
			// The last joint has nothing after it: along its own bone, away from the one before
			const FVector Own = Pose[Joint].GetUnitAxis(EAxis::X);
			const FVector Now = Next != INDEX_NONE ? Pose[Next].GetLocation() - Pivot : Own * ((Own | (Pivot - Pose[Skeleton.GetParentIndex(Joint)].GetLocation())) < 0. ? -1. : 1.);
			const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Now, GunTurn.RotateVector(Way)), Snug);
			const FTransform Bend(Turn, Pivot - Turn.RotateVector(Pivot));
			for (int32 Bone = Joint; Bone < Pose.Num(); ++Bone) if (Bone == Joint || Skeleton.BoneIsChildOf(Bone, Joint)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
		}
	}

	// Out with the magazine and in with a new one
	if (WorkTime >= 0.f && bShapes && LeftHand != INDEX_NONE && GunFor.IsValid() && GunFor->GetWeaponMesh() && MagBone != INDEX_NONE)
	{
		const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
		const FTransform Old = Pose[LeftHand];
		const FTransform Grip(Gun.InverseTransformRotation(BodyWorld.TransformRotation(Old.GetRotation())), Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Old.GetLocation())));
		WorkSeat = Gun.InverseTransformPositionNoScale(GunFor->GetWeaponMesh()->GetBoneTransform(MagBone).GetLocation());
		FHandShapes::FNow Now;
		if (Shapes->WorkAt(GunName, *OwnBones, BodySize(), WorkSeat, Grip, WorkTime, bWorkEmpty, Now))
		{
			WorkHand = Now.Hand;
			bWorkPosed = true;
			FTransform New(BodyWorld.InverseTransformRotation(Gun.TransformRotation(Now.Hand.GetRotation())), BodyWorld.InverseTransformPosition(Gun.TransformPositionNoScale(Now.Hand.GetLocation())), Old.GetScale3D());
			if (Now.Free > 0.f)
			{
				// Nothing to hold on to: it trails behind side steps and footfalls and is never quite still
				const float Time = GetWorld()->GetTimeSeconds();
				const FVector Shake(FMath::PerlinNoise1D(Time * 3.1f + 5.f), FMath::PerlinNoise1D(Time * 2.7f + 31.f), FMath::PerlinNoise1D(Time * 3.4f + 67.f));
				const FVector Trail(-MoveLag.X * 1.2f, -MoveLag.Y * 2.6f + FMath::Sin(BobPhase) * BobAmount * 0.8f, -FMath::Pow(FMath::Abs(FMath::Cos(BobPhase)), 1.6f) * BobAmount * 0.9f);
				New.AddToTranslation(BodyWorld.InverseTransformVector(Shift.Inverse().TransformVectorNoScale(Camera.TransformVectorNoScale((Shake * 0.4f + Trail) * Now.Free))));
			}
			const FTransform MoveHand = FirstPersonRig::Rigid(Old).Inverse() * FirstPersonRig::Rigid(New);
			for (int32 Bone = LeftHand; Bone < Pose.Num(); ++Bone) if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveHand);
			Shapes->Lay(Pose, *OwnBones, 1, Now.From, Now.To, Now.Share, 1.f);
		}
	}

	// Laying in a belt: the left hand goes from part to part, open or closed
	if (const float Belt = OwnLoad; (Belt >= 0.f || Away > 0.f) && GunFor.IsValid() && GunFor->GetWeaponMesh() && LeftHand != INDEX_NONE)
	{
		FReloadKey Key = Belt >= 0.f ? GunFor->GetReloadHand(Belt) : SlideKey;
		const float Share = Belt >= 0.f ? 1.f : Away;
		if (bShapes && Belt >= 0.f) Shapes->TurnHand(GunName, Belt, Key, GunFor->GetSlideShift());
		// Looked over with a pull of the slide: the same hold as in the reload, taken as the fingers close
		const float OnSlide = bShapes && Belt < 0.f ? FMath::Clamp(-Key.Open, 0.f, 1.f) : 0.f;
		if (OnSlide > 0.f)
		{
			FReloadKey Held = Key;
			Shapes->TurnHand(GunName, 0.7f, Held, GunFor->GetSlideShift());
			Key.Wrist = FMath::Lerp(Key.Wrist, Held.Wrist, (double)OnSlide);
			const FQuat Turned = FQuat::Slerp(FRotationMatrix::MakeFromXY(Key.Fingers, Key.Thumb).ToQuat(), FRotationMatrix::MakeFromXY(Held.Fingers, Held.Thumb).ToQuat(), OnSlide);
			Key.Fingers = Turned.GetAxisX();
			Key.Thumb = Turned.GetAxisY();
		}
		Key.Open *= Share;
		const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
		FTransform Ref = FTransform::Identity;
		for (int32 Bone = LeftHand; Bone != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone)) Ref = Ref * Skeleton.GetRefBonePose()[Bone];
		const FQuat Aim = FRotationMatrix::MakeFromXY(Key.Fingers, Key.Thumb).ToQuat();
		const FTransform Old = Pose[LeftHand];
		FTransform New = Old;
		New.SetLocation(BodyWorld.InverseTransformPosition(Gun.TransformPositionNoScale(Key.Wrist)));
		// Never quite still, and on its way between two parts it trails behind side steps and footfalls
		const float Time = GetWorld()->GetTimeSeconds(), Free = FMath::Clamp(Key.Open / 22.f, 0.f, 1.f);
		// With a hold of the slide it is one piece with it
		const FVector Shake = FVector(FMath::PerlinNoise1D(Time * 3.1f + 5.f), FMath::PerlinNoise1D(Time * 2.7f + 31.f), FMath::PerlinNoise1D(Time * 3.4f + 67.f)) * (1.f - Key.Slide);
		const FVector Trail(-MoveLag.X * 1.2f, -MoveLag.Y * 2.6f + FMath::Sin(BobPhase) * BobAmount * 0.8f, -FMath::Pow(FMath::Abs(FMath::Cos(BobPhase)), 1.6f) * BobAmount * 0.9f);
		// Taking the next shell it goes all the way out of the picture: at the lower edge the end of the sleeve could be seen
		float AtBelt = 0.f;
		if (Belt >= 0.f) for (const FVector2D& Held : GunFor->ReloadShells) AtBelt = FMath::Max(AtBelt, FMath::SmoothStep(float(Held.X) - 0.075f, float(Held.X) - 0.01f, Belt) * (1.f - FMath::SmoothStep(float(Held.X) + 0.02f, float(Held.X) + 0.085f, Belt)));
		const FVector InView = Shake * (0.18f + 0.35f * Free) + Trail * Free + FVector(-5., -2., -10.) * AtBelt;
		New.AddToTranslation(BodyWorld.InverseTransformVector(Shift.Inverse().TransformVectorNoScale(Camera.TransformVectorNoScale(InView))));
		const FQuat Wrist = FRotator(Shake.X * (1.5f + 3.f * Free), Shake.Y * (1.5f + 3.f * Free), Shake.Z * (2.f + 4.f * Free) + MoveLag.Y * 8.f * Free).Quaternion();
		New.SetRotation(BodyWorld.InverseTransformRotation(Gun.GetRotation() * Wrist * Aim * Ref.GetRotation()));
		// From its own grip and back to it: the keys begin and end at the hold the gun was first given
		float Left = Share;
		if (Belt >= 0.f && bOwnLeft) Left *= FMath::Max(FMath::SmoothStep(0.f, 5.f, (float)FVector::Dist(Key.Wrist, GunFor->GetReloadHand(0.f).Wrist)), FMath::SmoothStep(0.02f, 0.06f, Belt) * (1.f - FMath::SmoothStep(0.92f, 0.97f, Belt)));
		if (Left < 1.f)
		{
			New.SetLocation(FMath::Lerp(Old.GetLocation(), New.GetLocation(), (double)Left));
			New.SetRotation(FQuat::Slerp(Old.GetRotation(), New.GetRotation(), Left));
		}
		const FTransform MoveHand = FirstPersonRig::Rigid(Old).Inverse() * FirstPersonRig::Rigid(New);
		for (int32 Bone = LeftHand; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveHand);
		}
		if (const FHandShapes::FTrack* Track = bShapes && Belt >= 0.f ? Shapes->FindTrack(GunName) : nullptr)
		{
			FName From, To;
			float Part = 0.f;
			FHandShapes::At(*Track, Belt, From, To, Part);
			Shapes->Lay(Pose, *OwnBones, 1, From, To, Part, 1.f);
		}
		else if (bShapes && Belt < 0.f) Shapes->Lay(Pose, *OwnBones, 1, TEXT("loose"), TEXT("pistolslide"), OnSlide, Away);
		else if (Key.Open < 0.f)
		{
			// Closed on the slide: every joint lies on the steel, across the top, down the far side and a little in under the edge, the thumb along the near side
			const float Fold = FMath::Min(1.f, -Key.Open);
			const FVector Across = FVector(Key.Fingers.X, Key.Fingers.Y, 0.).GetSafeNormal();
			struct FLay { const TCHAR* Joint; const TCHAR* Next; FVector Way; };   // gun axes: X left, Y barrel, Z up
			const FVector Over = Across - FVector::UpVector * 0.16, Down = Across * 0.12 - FVector::UpVector, Under = Across * -0.34 - FVector::UpVector * 0.94;
			const FLay Lays[] = {
				{ TEXT("index_01_l"), TEXT("index_02_l"), Over }, { TEXT("index_02_l"), TEXT("index_03_l"), Down }, { TEXT("index_03_l"), nullptr, Under },
				{ TEXT("middle_01_l"), TEXT("middle_02_l"), Over }, { TEXT("middle_02_l"), TEXT("middle_03_l"), Down }, { TEXT("middle_03_l"), nullptr, Under },
				{ TEXT("ring_01_l"), TEXT("ring_02_l"), Over }, { TEXT("ring_02_l"), TEXT("ring_03_l"), Down }, { TEXT("ring_03_l"), nullptr, Under },
				{ TEXT("pinky_01_l"), TEXT("pinky_02_l"), Over }, { TEXT("pinky_02_l"), TEXT("pinky_03_l"), Down }, { TEXT("pinky_03_l"), nullptr, Under },
				{ TEXT("thumb_01_l"), TEXT("thumb_02_l"), FVector(-0.86, -0.38, -0.34) }, { TEXT("thumb_02_l"), TEXT("thumb_03_l"), FVector(-0.78, -0.56, -0.28) }, { TEXT("thumb_03_l"), nullptr, FVector(-0.22, -0.97, -0.08) } };
			const FQuat GunTurn = BodyWorld.GetRotation().Inverse() * Gun.GetRotation();
			for (const FLay& Lay : Lays)
			{
				const int32 Joint = Skeleton.FindBoneIndex(Lay.Joint), Next = Lay.Next ? Skeleton.FindBoneIndex(Lay.Next) : INDEX_NONE;
				if (Joint == INDEX_NONE) continue;
				const FVector Pivot = Pose[Joint].GetLocation();
				const FVector Own = Pose[Joint].GetUnitAxis(EAxis::X);   // the last joint has nothing after it: along its own bone
				const FVector Now = Next != INDEX_NONE ? Pose[Next].GetLocation() - Pivot : Own * ((Own | (Pivot - Pose[Skeleton.GetParentIndex(Joint)].GetLocation())) < 0. ? -1. : 1.);
				const FQuat Turn = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Now, GunTurn.RotateVector(Lay.Way)), Fold);
				const FTransform Bend(Turn, Pivot - Turn.RotateVector(Pivot));
				for (int32 Bone = Joint; Bone < Pose.Num(); ++Bone) if (Bone == Joint || Skeleton.BoneIsChildOf(Bone, Joint)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
			}
		}
		else if (Key.Open > 0.f)
		{
			static const FName Roots[4][3] = { { TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l") }, { TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l") },
				{ TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l") }, { TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l") } };
			for (const FName (&Joints)[3] : Roots)
			{
				const int32 A = Skeleton.FindBoneIndex(Joints[0]), B = Skeleton.FindBoneIndex(Joints[1]), C = Skeleton.FindBoneIndex(Joints[2]);
				if (A == INDEX_NONE || B == INDEX_NONE || C == INDEX_NONE) continue;
				const FVector Axis = FVector::CrossProduct((Pose[B].GetLocation() - Pose[A].GetLocation()).GetSafeNormal(), (Pose[C].GetLocation() - Pose[B].GetLocation()).GetSafeNormal());
				if (Axis.Size() < 0.05) continue;
				const FQuat Uncurl(Axis.GetSafeNormal(), FMath::DegreesToRadians(-Key.Open));
				for (const int32 Joint : { A, B, C })
				{
					const FVector Pivot = Pose[Joint].GetLocation();
					const FTransform Bend(Uncurl, Pivot - Uncurl.RotateVector(Pivot));
					for (int32 Bone = Joint; Bone < Pose.Num(); ++Bone) if (Bone == Joint || Skeleton.BoneIsChildOf(Bone, Joint)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
				}
			}
		}
	}

	// Looking the gun over: what the left hand does meanwhile, and the finger off the trigger
	if (const FInspectLook* Look = Character->GetInspectLook(); bShapes && GunFor.IsValid() && GunFor->GetWeaponMesh() && (Look || LookHands.IsValid()))
	{
		if (!LookHands.IsValid()) LookHands = MakeShared<FInspectHands>();
		const FVector Trail(-MoveLag.X * 0.8f, -MoveLag.Y * 1.6f + FMath::Sin(BobPhase) * BobAmount * 0.4f, -FMath::Pow(FMath::Abs(FMath::Cos(BobPhase)), 1.6f) * BobAmount * 0.5f);
		LookHands->PoseHands(Pose, *OwnBones, *Shapes, Look, Character->GetInspectTime(), GunViewNow, BodyWorld * Shift * Camera.Inverse(), GetFurtherAway(), GunFor->GetWeaponMesh()->GetComponentScale().X, Trail, GetWorld()->GetDeltaSeconds());
	}

	// The machine gun's handle: held between finger and thumb, pulled, and let go. It flies home by itself while the hand is already on its way back
	const FInspectLook* HandleKeys = bShapes && OwnLoad >= 0.f && GunFor.IsValid() && GunFor->LoadsBelt() && GunFor->GetWeaponMesh() ? FInspectMoves::FindRack(*GunFor) : nullptr;
	if (HandleKeys || RackHands.IsValid())
	{
		if (!RackHands.IsValid()) RackHands = MakeShared<FInspectHands>();
		RackHands->PoseHands(Pose, *OwnBones, *Shapes, HandleKeys, HandleKeys ? OwnLoad * GunFor->GetReloadMotion()->GetPlayLength() : 0., GunViewNow, BodyWorld * Shift * Camera.Inverse(), GetFurtherAway(), GunFor.IsValid() ? GunFor->GetWeaponMesh()->GetComponentScale().X : 1., FVector::ZeroVector, Passed);
	}

	// Throwing: the left hand stays on the gun as it was, wherever the gun goes
	bLeftHoldKnown = LeftHand != INDEX_NONE && HeldHands.Contains(LeftHand);
	double LeftAlpha = GripAlpha;
	const bool bLeftHasGun = ThrowGun > 0.f && GunFor.IsValid() && LeftHand != INDEX_NONE;
	if (bLeftHasGun)
	{
		const float Weight = Character->GetCombatState() == ECombatState::ECS_Reloading ? ThrowGun : 1.f;
		LeftAlpha = FMath::Max(LeftAlpha, (double)Weight);
		const FTransform Real = GunOnScreen * Shift.Inverse();
		const FTransform Gun(BodyWorld.InverseTransformRotation(Real.GetRotation()), BodyWorld.InverseTransformPosition(Real.GetLocation() + Real.GetRotation().RotateVector(HandsOffset)));
		for (int32 Bone = LeftHand; Bone < Pose.Num(); ++Bone)
		{
			if (Bone != LeftHand && !Skeleton.BoneIsChildOf(Bone, LeftHand)) continue;
			if (const FTransform* Held = HeldHands.Find(Bone))
			{
				const FTransform Now = Pose[Bone];
				Pose[Bone].Blend(Now, *Held * Gun, Weight);
			}
		}
	}

	const int32 Finger = Skeleton.FindBoneIndex(TEXT("index_02_r")), BigThumb = Skeleton.FindBoneIndex(TEXT("thumb_03_r"));
	auto MoveRightHand = [&](const FTransform& Way)
	{
		for (int32 Bone = RightHand; Bone < Pose.Num(); ++Bone) if (Bone == RightHand || Skeleton.BoneIsChildOf(Bone, RightHand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Way);
	};
	FVector RackKnob;
	double RackRoll = FirstPersonRig::BoltRoll;
	const float Rack = GetRack(RackKnob, RackRoll);
	if (Rack > 0.f) BoltHand = Rack;
	if (BoltHand > 0.f && bShapes && GunFor.IsValid() && RightHand != INDEX_NONE)
	{
		// The knob in the crook of the finger, the thumb behind it, the palm rolled towards it
		const FTransform AtGrip = Pose[RightHand];
		const FHandShapes::FPush* Push = Shapes->FindPush(GunName);
		const float Open = Push == nullptr ? 0.f : Rack > 0.f ? FMath::SmoothStep(Push->Time.X, Push->Time.Y, WorkTime) : FMath::SmoothStep(Push->Time.Z, Push->Time.W, GunFor->GetBoltAge());
		Shapes->Lay(Pose, *OwnBones, 0, TEXT("bolt"), Open > 0.f ? Push->Shape : FName(TEXT("bolt")), Open, BoltHand);
		const FVector Pinch = Pose[RightHand].TransformPositionNoScale(Shapes->Held(*OwnBones, 0, TEXT("bolt")).GetLocation());
		const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
		const FQuat GunTurn = BodyWorld.GetRotation().Inverse() * Gun.GetRotation();
		const FQuat Roll = GunTurn * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(RackRoll * BoltHand)) * GunTurn.Inverse();   // about the barrel
		const FVector To = FMath::Lerp(Pinch, BodyWorld.InverseTransformPosition(Rack > 0.f ? Gun.TransformPositionNoScale(RackKnob) : GunFor->GetBoltKnob()), (double)BoltHand);
		MoveRightHand(FTransform(Roll, To - Roll.RotateVector(Pinch)));
		if (Open > 0.f)
		{
			// Pulled between finger and thumb, sent home with the open palm behind the knob: the hand opens, goes round the end of the handle and lies down behind it
			const double Size = BodySize();
			const FVector Axis(0., 0., 11.8), Rest = Rack > 0.f ? FVector(Shapes->FindWork(GunName)->Rack) : GunFor->GetBoltKnobAtRest();
			const FVector Is = (Rack > 0.f ? RackKnob : Gun.InverseTransformPositionNoScale(GunFor->GetBoltKnob())) / Size;
			const double Round = FMath::FindDeltaAngleRadians(FMath::Atan2(Is.Z - Axis.Z, Is.X), FMath::Atan2(Rest.Z - Axis.Z, Rest.X));
			const FQuat With(FVector::YAxisVector, Round * Push->Share);
			const FVector Knob = Axis + FQuat(FVector::YAxisVector, Round).RotateVector(Push->Knob - Axis) + FVector(0., Is.Y - Rest.Y, 0.);
			const FVector Palm = Push->Palm + Push->Shut * (1. - FMath::Clamp(FMath::Abs(Round) / 0.9, 0., 1.));
			FTransform Flat = Shapes->AtPalm(*OwnBones, 0, BodyWorld.InverseTransformPosition(Gun.TransformPositionNoScale((Knob + With.RotateVector(Palm - Push->Knob)) * Size)), GunTurn.RotateVector(With.RotateVector(Push->Fingers)), GunTurn.RotateVector(With.RotateVector(Push->Thumb)));
			Flat = FTransform(FQuat::Slerp(AtGrip.GetRotation(), Flat.GetRotation(), double(BoltHand)), FMath::Lerp(AtGrip.GetLocation(), Flat.GetLocation(), double(BoltHand)));
			const FTransform Now = FirstPersonRig::Rigid(Pose[RightHand]);
			const FTransform Then(FQuat::Slerp(Now.GetRotation(), Flat.GetRotation(), double(Open)), FMath::Lerp(Now.GetLocation(), Flat.GetLocation(), double(Open)) - GunTurn.GetAxisX() * (9.6 * Open * (1. - Open)));
			MoveRightHand(Now.Inverse() * Then);
		}
	}
	else if (BoltHand > 0.f && GunFor.IsValid() && RightHand != INDEX_NONE && Finger != INDEX_NONE && BigThumb != INDEX_NONE)
	{
		// Off the trigger, the knob between thumb and finger, palm turned towards it
		auto BendFinger = [&](int32 Joint, const FVector& Axis, double Degrees)
		{
			const FQuat Curl(Axis, FMath::DegreesToRadians(Degrees * BoltHand));
			const FVector Pivot = Pose[Joint].GetLocation();
			const FTransform Bend(Curl, Pivot - Curl.RotateVector(Pivot));
			for (int32 Bone = Joint; Bone < Pose.Num(); ++Bone) if (Bone == Joint || Skeleton.BoneIsChildOf(Bone, Joint)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Bend);
		};
		// Closed round the knob: the trigger finger was straight and the thumb stood off
		const FVector Across = (Pose[Skeleton.FindBoneIndex(TEXT("pinky_01_r"))].GetLocation() - Pose[Skeleton.FindBoneIndex(TEXT("index_01_r"))].GetLocation()).GetSafeNormal();
		for (const TCHAR* Joint : { TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r") }) BendFinger(Skeleton.FindBoneIndex(Joint), Across, 30.);
		const int32 ThumbRoot = Skeleton.FindBoneIndex(TEXT("thumb_01_r"));
		{
			const FVector ToTip = Pose[BigThumb].GetLocation() - Pose[ThumbRoot].GetLocation(), ToFinger = Pose[Finger].GetLocation() - Pose[ThumbRoot].GetLocation();
			const FVector Axis = FVector::CrossProduct(ToTip, ToFinger).GetSafeNormal();
			if (!Axis.IsNearlyZero()) BendFinger(ThumbRoot, Axis, 25.);
		}
		const FVector Pinch = (Pose[Finger].GetLocation() + Pose[BigThumb].GetLocation()) * 0.5;
		const FQuat GunTurn = BodyWorld.GetRotation().Inverse() * GunFor->GetWeaponMesh()->GetComponentQuat();
		const FQuat Wanted(FVector::YAxisVector, FMath::DegreesToRadians(FirstPersonRig::BoltRoll * BoltHand));   // about the barrel
		const FQuat Roll = GunTurn * Wanted * GunTurn.Inverse();
		const FVector To = FMath::Lerp(Pinch, BodyWorld.InverseTransformPosition(GunFor->GetBoltKnob()), (double)BoltHand);
		MoveRightHand(FTransform(Roll, To - Roll.RotateVector(Pinch)));
	}

	// The fingers round the grenade, and it in their middle
	bGrenadeHeld = false;
	if (const UStaticMeshComponent* Frag = Cast<UStaticMeshComponent>(Grenade.Source.Get()); bShapes && Frag && Frag->IsVisible() && Frag->GetStaticMesh() && RightHand != INDEX_NONE)
	{
		// Held up in front of the chest, palm to the middle, the forearm coming up from the lower right; the throw itself is the animation's
		const int32 Middle = Skeleton.FindBoneIndex(TEXT("middle_01_r")), Index = Skeleton.FindBoneIndex(TEXT("index_01_r")), Little = Skeleton.FindBoneIndex(TEXT("pinky_01_r"));
		if (ThrowView > 0.f && Middle != INDEX_NONE && Index != INDEX_NONE && Little != INDEX_NONE)
		{
			auto FromView = [&](const FVector& Way) { return BodyWorld.GetRotation().UnrotateVector(Shift.GetRotation().UnrotateVector(Camera.GetRotation().RotateVector(Way))); };
			const FQuat Was = FRotationMatrix::MakeFromXY(Pose[Middle].GetLocation() - Pose[RightHand].GetLocation(), Pose[Index].GetLocation() - Pose[Little].GetLocation()).ToQuat();
			const FQuat Is = FRotationMatrix::MakeFromXY(FromView(FVector(0.70, -0.34, 0.62)), FromView(FVector(-0.50, -0.42, 0.75))).ToQuat();
			const FQuat Turned = FQuat::Slerp(FQuat::Identity, Is * Was.Inverse(), double(ThrowView));
			const FVector At = Pose[RightHand].GetLocation();
			MoveRightHand(FTransform(Turned, At - Turned.RotateVector(At)));
		}
		Shapes->Lay(Pose, *OwnBones, 0, TEXT("grenade"), 1.f);
		GrenadeAt = BodyWorld.TransformPosition(Pose[RightHand].TransformPositionNoScale(Shapes->Held(*OwnBones, 0, TEXT("grenade")).GetLocation()));
		bGrenadeHeld = true;
	}

	// The left arm comes in from the side when it holds a gun, in line with the hand across the handguard
	// With both hands on one grip it comes from behind instead
	const double FromSide = GunFor.IsValid() && GunFor->bFirstPersonTwoHandGrip ? 0. : LeftAlpha;
	const FVector FromBehind = GunFor.IsValid() && GunFor->bFirstPersonTwoHandGrip ? FMath::Lerp(FVector(-2.f, -19.f, -32.f), FVector(-16.f, -14.f, -36.f), LeftAlpha) : FVector(-2.f, -19.f, -32.f);
	const FVector LeftShoulder = FMath::Lerp(FromBehind, GunFor.IsValid() ? GunFor->FirstPersonLeftShoulder : FVector(-2.f, -36.f, -29.f), FromSide);
	const FVector LeftPole = FMath::Lerp(FVector(-10.f, -60.f, -110.f), GunFor.IsValid() ? GunFor->FirstPersonLeftElbow : FVector(-10.f, -110.f, -80.f), FromSide);

	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Out = Side == 0 ? -1.f : 1.f;   // left, right
		const int32 Upper = Skeleton.FindBoneIndex(Side == 0 ? TEXT("upperarm_l") : TEXT("upperarm_r"));
		const int32 Lower = Skeleton.FindBoneIndex(Side == 0 ? TEXT("lowerarm_l") : TEXT("lowerarm_r"));
		const int32 Hand = Skeleton.FindBoneIndex(Side == 0 ? TEXT("hand_l") : TEXT("hand_r"));
		if (Upper == INDEX_NONE || Lower == INDEX_NONE || Hand == INDEX_NONE) continue;

		const FVector OldShoulder = Pose[Upper].GetLocation(), OldElbow = Pose[Lower].GetLocation(), OldWrist = Pose[Hand].GetLocation();
		FVector Wrist = OldWrist;
		// The skeleton's own lengths: the hand was already moved onto the gun, so measuring here gave a different arm, and elbow, every time
		double UpperLen = Skeleton.GetRefBonePose()[Lower].GetLocation().Size(), LowerLen = Skeleton.GetRefBonePose()[Hand].GetLocation().Size();
		// The shoulders stay with the body, or the ends of the sleeves would come into view
		FVector Shoulder = ToBody((Side == 0 ? LeftShoulder : FVector(-2.f, 19.f, -32.f)) - FVector(GetFurtherAway(), 0.f, 0.f));
		const FVector Pole = ToBody(Side == 0 ? LeftPole : FVector(-10.f, 60.f, -110.f));

		// During a reload the free hand works at arm's length and below the eyes: closer, the arm filled the screen
		// (Not for a pistol with keys of its own: they lead the hand up onto the slide)
		if (Side == 0 && GripAlpha < 1.f && !bLeftHasGun && !bWorkPosed && !bLedHome && GunFor.IsValid() && GunFor->GetAttachParentSocketName() == TEXT("RightHandSocket") && (OwnLoad < 0.f || GunFor->LoadsBelt() || GunFor->LoadsShells()))
		{
			const FVector At = Camera.InverseTransformPositionNoScale(Shift.TransformPositionNoScale(BodyWorld.TransformPosition(OldWrist)));
			const FVector Limited(FMath::Max(At.X, 31.), At.Y, FMath::Min(At.Z, -9.));
			FVector Step = (ToBody(Limited) - ToBody(At)) * (1.f - GripAlpha);
			Step += ReachForMag(Pose, Skeleton, Step) * (1.f - GripAlpha);
			if (const float Load = Character->GetRocketLoad(); Load >= 0.f && bShapes)
			{
				// The whole hand round the thin tail, turned with the rocket
				const float Hold = FMath::SmoothStep(0.06f, 0.2f, Load) * (1.f - FMath::SmoothStep(0.76f, 0.92f, Load));
				const FQuat Round = Load < 0.28f ? AShooterCharacter::GetRocketInFist(FVector::ZeroVector).GetRotation() : AShooterCharacter::GetRocketWay(Load, RocketHeld).GetRotation();
				const FQuat Wanted = BodyWorld.InverseTransformRotation(FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform()).TransformRotation(Round * FQuat(FVector::ZAxisVector, -UE_HALF_PI) * Shapes->Turn(*OwnBones, 1, FVector(-0.6, 0., -0.8), FVector(0., 1., 0.))));
				const FTransform Was = FirstPersonRig::Rigid(Pose[Hand]), Is(FQuat::Slerp(Was.GetRotation(), Wanted, Hold), Was.GetLocation());
				for (int32 Bone = Hand; Bone < Pose.Num(); ++Bone) if (Bone == Hand || Skeleton.BoneIsChildOf(Bone, Hand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Was.Inverse() * Is);
				Shapes->Lay(Pose, *OwnBones, 1, TEXT("loose"), TEXT("rocket"), Hold, 1.f - GripAlpha);
			}
			if (Character->GetRocketLoad() >= 0.f) Step = ReachWithRocket(Pose, Skeleton, Step) * (1.f - GripAlpha);
			Wrist += Step;
			for (int32 Bone = Hand; Bone < Pose.Num(); ++Bone)
			{
				if (Bone == Hand || Skeleton.BoneIsChildOf(Bone, Hand)) Pose[Bone].AddToTranslation(Step);
			}
		}

		// Two-bone solve; a far hand pulls the shoulder along instead of stretching the arm.
		// Except the free hand during a reload: pulled that far the cut end of the sleeve came into view, so the hand reaches less far instead
		FVector ToWrist = Wrist - Shoulder;
		double Reach = ToWrist.Size();
		if (Reach < 1.) continue;
		ToWrist /= Reach;
		// Laying in a belt the hand goes far out over the gun. The shoulder stays behind the eyes and the arm grows to reach:
		// pulled along with the hand, the cut end of the sleeve hung in the picture
		double Stretch = 1.;
		// Comes and goes with the grip: gone from one frame to the next as the reload ended, the forearm jumped shorter at the wrist
		const double AtMag = bWorkPosed || bLedHome ? 1. - FMath::SmoothStep(0.f, 1.f, GripAlpha) : 0.;
		if (const float Belt = Side == 0 ? OwnLoad : -1.f; Belt >= 0.f)
		{
			const double Held = FMath::SmoothStep(0.f, 0.05f, Belt) * (1.f - FMath::SmoothStep(0.90f, 0.99f, Belt));
			Stretch = FMath::Lerp(1., FMath::Max(1., Reach / ((UpperLen + LowerLen) * 0.96)), Held);
			UpperLen *= Stretch;
			LowerLen *= Stretch;
		}
		else if (Side == 0 && AtMag > 0.)
		{
			Stretch = FMath::Lerp(1., FMath::Max(1., Reach / ((UpperLen + LowerLen) * 0.96)), AtMag);
			UpperLen *= Stretch;
			LowerLen *= Stretch;
		}
		if (InspectHeld > 0.f && Stretch <= 1.)
		{
			// Held up like this the end of the left sleeve showed in the corner: the shoulder goes further back along the arm's own line, so its direction stays
			if (Side == 0)
			{
				Shoulder -= ToWrist * (14. * InspectHeld);
				Reach += 14. * InspectHeld;
			}
			Stretch = FMath::Lerp(1., FMath::Max(1., Reach / ((UpperLen + LowerLen) * 0.96)), (double)InspectHeld);
			UpperLen *= Stretch;
			LowerLen *= Stretch;
		}
		// The sniper rifle is held so high and far out that the end of the sleeve showed in the corner all the time
		// So do the others since they are aimed from further away: there the elbow came into the corner
		if (Side == 0 && GunFor.IsValid())
		{
			const double Aimed = GunFor->bThroughScope && (GunFor->HasBolt() || GunFor->GetWeaponType() == EWeaponType::EWT_Marksman) ? 1. : FMath::SmoothStep(0.f, 1.f, AimAlpha);
			// A rifle's arm goes further back along its own line by just as much as it gets longer, so neither its direction nor the elbow changes
			const double Sleeve = AtMag > 0. && GunFor->GetWeaponType() == EWeaponType::EWT_SniperRifle ? 0. : 10. * FMath::SmoothStep(0.f, 1.f, RifleSleeve);
			Shoulder -= ToWrist * Sleeve;
			Reach += Sleeve;
			// Tipped over for its magazine, the same corner (a rifle: until well after, so that nobody sees the arm get shorter again); and a shell is carried all the way up to the gun
			const double Working = AtMag > 0. && GunFor->GetWeaponType() == EWeaponType::EWT_SniperRifle ? 9. * AtMag : GunFor->LoadsShells() && OwnLoad >= 0.f ? 13. * FMath::SmoothStep(0.03f, 0.17f, OwnLoad) * (1.f - FMath::SmoothStep(0.80f, 0.97f, OwnLoad)) : Sleeve;
			const double Longer = 1. + FMath::Max(14. * Aimed * FromSide * (1. - InspectHeld), Working) / (UpperLen + LowerLen);
			Stretch *= Longer;
			UpperLen *= Longer;
			LowerLen *= Longer;
		}
		const double MaxReach = (UpperLen + LowerLen) * 0.96;
		if (Reach > MaxReach)
		{
			if (Side == 0 && GripAlpha < 1.f && !bLeftHasGun && !bLedHome && !bWorkPosed)
			{
				const FVector Back = ToWrist * ((MaxReach - Reach) * (1.f - GripAlpha));
				Wrist += Back;
				for (int32 Bone = Hand; Bone < Pose.Num(); ++Bone)
				{
					if (Bone == Hand || Skeleton.BoneIsChildOf(Bone, Hand)) Pose[Bone].AddToTranslation(Back);
				}
			}
			Shoulder = Wrist - ToWrist * MaxReach;
			Reach = MaxReach;
		}
		// The arm on the handguard keeps one shape: at the edge of its reach a few centimetres, from running or crouching, swung the elbow right under the hand
		if (Side == 0 && FromSide > 0. && Reach < MaxReach)
		{
			Reach = FMath::Lerp(Reach, MaxReach, FromSide);
			Shoulder = Wrist - ToWrist * Reach;
		}
		// An arm behind a grip comes nearly straight from the shoulder: with the elbow hanging down, the hand was broken off at the wrist
		else if (const double Straight = GunFor.IsValid() ? (1. - InspectHeld) * (Side == 1 ? 1. : GunFor->bFirstPersonTwoHandGrip ? LeftAlpha : 0.) : 0.; Straight > 0. && Reach < MaxReach)
		{
			Reach = FMath::Lerp(Reach, MaxReach * 0.985, Straight);
			Shoulder = Wrist - ToWrist * Reach;
		}
		Reach = FMath::Max(Reach, FMath::Abs(UpperLen - LowerLen) + 1.);
		const FVector Bend = FVector::VectorPlaneProject(Pole - Shoulder, ToWrist).GetSafeNormal();
		const double Along = (UpperLen * UpperLen - LowerLen * LowerLen + Reach * Reach) / (2. * Reach);
		const double Off = FMath::Sqrt(FMath::Max(0., UpperLen * UpperLen - Along * Along));
		FVector Elbow = Shoulder + ToWrist * Along + Bend * Off;
		// No hard angle at the wrist: the forearm comes from behind the hand, whatever it does. The elbow gives way, the shoulder follows it out of the picture
		if (const int32 Knuckle = Skeleton.FindBoneIndex(Side == 0 ? TEXT("middle_01_l") : TEXT("middle_01_r")); bRealHands && Knuckle != INDEX_NONE)
		{
			const FVector HandWay = (Pose[Knuckle].GetLocation() - Pose[Hand].GetLocation()).GetSafeNormal(), Forearm = (Wrist - Elbow).GetSafeNormal();
			const double Angle = FMath::Acos(FMath::Clamp(Forearm | HandWay, -1., 1.)), Most = FMath::DegreesToRadians(FirstPersonRig::MostWrist);
			if (Angle > Most)
			{
				const FVector Way = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Forearm, HandWay), (Angle - Most) / Angle).RotateVector(Forearm).GetSafeNormal();
				Elbow = Wrist - Way * LowerLen;
				Shoulder = Elbow + (Shoulder - Elbow).GetSafeNormal() * UpperLen;
			}
			WristBend[Side] = FMath::RadiansToDegrees(FMath::Min(Angle, Most));
			WristWas[Side] = FMath::RadiansToDegrees(Angle);
		}
		// A free hand that lies across the picture brings its elbow into view: folded tightly there, the sleeve tore into spikes.
		// Nearly straight, the arm leads out of the picture. The forearm stays as it is. A rifle: until well after its reload, the gun is still coming down then
		if (Side == 0 && !bLeftHasGun && bRealHands)
		{
			const bool bAtWork = bWorkPosed || OwnLoad >= 0.f || Character->GetCombatState() == ECombatState::ECS_Reloading;
			const FVector Way = (Wrist - Elbow).GetSafeNormal(), UpperWay = (Elbow - Shoulder).GetSafeNormal();
			const double Free = bAtWork ? 1. : FMath::Max(1. - GripAlpha, (double)FMath::SmoothStep(0.f, 0.6f, RifleSleeve)), Fold = FMath::Acos(FMath::Clamp(UpperWay | Way, -1., 1.)), MostFold = FMath::DegreesToRadians(FirstPersonRig::MostFreeFold);
			if (Free > 0. && Fold > MostFold)
			{
				Shoulder = Elbow - FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(UpperWay, Way), (Fold - MostFold) / Fold * Free).RotateVector(UpperWay).GetSafeNormal() * UpperLen;
			}
		}

		auto Turn = [](const FVector& FromA, const FVector& FromB, const FVector& ToA, const FVector& ToB)
		{
			const FQuat Q = FQuat::FindBetweenVectors(FromB - FromA, ToB - ToA);
			return FTransform(Q, ToA - Q.RotateVector(FromA));
		};
		const FTransform MoveUpper = Turn(OldShoulder, OldElbow, Shoulder, Elbow);
		// Along the forearm bone itself, not to the hand that was already moved off its end
		const FTransform MoveLower = Turn(OldElbow, Pose[Lower].TransformPosition(Skeleton.GetRefBonePose()[Hand].GetLocation()), Elbow, Wrist);
		for (int32 Bone = Upper; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == Hand || Skeleton.BoneIsChildOf(Bone, Hand)) continue;
			if (Bone == Lower || Skeleton.BoneIsChildOf(Bone, Lower)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveLower);
			else if (Bone == Upper || Skeleton.BoneIsChildOf(Bone, Upper)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveUpper);
		}
		if (Stretch > 1.)
		{
			// Longer along each half of the arm, no thicker
			const FVector UpperWay = (Elbow - Shoulder).GetSafeNormal(), LowerWay = (Wrist - Elbow).GetSafeNormal();
			for (int32 Bone = Upper; Bone < Pose.Num(); ++Bone)
			{
				if (Bone == Hand || Skeleton.BoneIsChildOf(Bone, Hand) || (Bone != Upper && !Skeleton.BoneIsChildOf(Bone, Upper))) continue;
				const bool bLower = Bone == Lower || Skeleton.BoneIsChildOf(Bone, Lower);
				const FVector& From = bLower ? Elbow : Shoulder;
				const FVector& Way = bLower ? LowerWay : UpperWay;
				Pose[Bone].AddToTranslation(Way * (((Pose[Bone].GetLocation() - From) | Way) * (Stretch - 1.)));
				Pose[Bone].SetScale3D(Pose[Bone].GetScale3D() * FVector(Stretch, 1., 1.));   // the arm bones lie along X
			}
		}
	}
	// The forearm turns with the hand, as a real one does: left to itself the sleeve kept its own roll and the glove was wrung at the wrist
	const int32 LeftLower = Skeleton.FindBoneIndex(TEXT("lowerarm_l"));
	if (bWorkPosed || bLedHome || (bShapes && OwnLoad >= 0.f)) LeftAlpha = 1.;
	if (LeftAlpha > 0. && LeftLower != INDEX_NONE && LeftHand != INDEX_NONE && Skeleton.GetParentIndex(LeftHand) == LeftLower)
	{
		const FVector Elbow = Pose[LeftLower].GetLocation();
		const FVector Axis = (Pose[LeftHand].GetLocation() - Elbow).GetSafeNormal();
		const FQuat Wanted = Pose[LeftHand].GetRotation() * Skeleton.GetRefBonePose()[LeftHand].GetRotation().Inverse();
		FQuat Swing, Twist;
		(Wanted * Pose[LeftLower].GetRotation().Inverse()).ToSwingTwist(Axis, Swing, Twist);
		Twist = FQuat::Slerp(FQuat::Identity, Twist, LeftAlpha);
		const FTransform Roll(Twist, Elbow - Twist.RotateVector(Elbow));
		for (int32 Bone = LeftLower; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) continue;
			if (Bone == LeftLower || Skeleton.BoneIsChildOf(Bone, LeftLower)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Roll);
		}
		// With a free hand the elbow can be in view: the upper arm takes most of the roll along, or the sleeve was wrung into spikes there
		const int32 LeftUpper = Skeleton.GetParentIndex(LeftLower);
		if (const double Free = bRealHands && !bLeftHasGun ? (bWorkPosed || OwnLoad >= 0.f || Character->GetCombatState() == ECombatState::ECS_Reloading ? 1. : 1. - GripAlpha) : 0.; Free > 0. && LeftUpper != INDEX_NONE)
		{
			FVector About; double By; Twist.ToAxisAndAngle(About, By);
			if (By > UE_DOUBLE_PI) By -= UE_DOUBLE_TWO_PI;
			const FQuat Along((Elbow - Pose[LeftUpper].GetLocation()).GetSafeNormal(), By * (About | Axis) * 0.85 * Free);
			const FTransform UpperRoll(Along, Elbow - Along.RotateVector(Elbow));
			for (int32 Bone = LeftUpper; Bone < Pose.Num(); ++Bone)
			{
				if (Bone == LeftLower || Skeleton.BoneIsChildOf(Bone, LeftLower)) continue;
				if (Bone == LeftUpper || Skeleton.BoneIsChildOf(Bone, LeftUpper)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], UpperRoll);
			}
		}
	}
	// The glove's thumbs are as thick as the wrist, and this close to the camera they hide the gun: slimmer ones here
	for (const TCHAR* Root : { TEXT("thumb_01_l"), TEXT("thumb_01_r") })
	{
		if (bRealHands) break;
		float ThumbSize = GunFor.IsValid() ? GunFor->FirstPersonThumbSize : 0.75f;
		if (GunFor.IsValid() && GunFor->bFirstPersonHandguardGrip && FCString::Strstr(Root, TEXT("_l"))) ThumbSize = FMath::Lerp(ThumbSize, GunFor->FirstPersonLeftThumbSize, (float)LeftAlpha);
		const int32 First = Skeleton.FindBoneIndex(Root);
		if (First == INDEX_NONE) continue;
		const FVector Pivot = Pose[First].GetLocation();
		// A slimmer thumb sinks into the gun's side, so it moves out to the left by what it lost
		const float Out = GunFor.IsValid() ? GunFor->FirstPersonThumbOut : 1.f;
		const FVector Side = FCString::Strstr(Root, TEXT("_r")) && GunFor.IsValid() && GunFor->GetWeaponMesh()
			? BodyWorld.InverseTransformVectorNoScale(GunFor->GetWeaponMesh()->GetComponentQuat().RotateVector(FVector(Out * GripAlpha, 0.f, 0.f))) : FVector::ZeroVector;
		for (int32 Bone = First; Bone < Pose.Num(); ++Bone)
		{
			if (Bone != First && !Skeleton.BoneIsChildOf(Bone, First)) continue;
			Pose[Bone].SetLocation(Pivot + Side + (Pose[Bone].GetLocation() - Pivot) * ThumbSize);
			Pose[Bone].SetScale3D(Pose[Bone].GetScale3D() * ThumbSize);
		}
	}
	if (bRealHands) OwnFingers(Pose);   // blending between two holds shortens them
	// The tip of the thumb was bent over like a hook: its last joint goes part of the way back into line with the one before
	if (bRealHands && GunFor.IsValid())
	{
		for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
		{
			const int32 Middle = Skeleton.FindBoneIndex(*FString::Printf(TEXT("thumb_02_%s"), Side)), Tip = Skeleton.FindBoneIndex(*FString::Printf(TEXT("thumb_03_%s"), Side));
			if (Middle == INDEX_NONE || Tip == INDEX_NONE) continue;
			const FVector Line = (Pose[Tip].GetLocation() - Pose[Middle].GetLocation()).GetSafeNormal();
			const FVector Along = Pose[Tip].GetRotation().RotateVector(Pose[Middle].InverseTransformVectorNoScale(Line));   // the bones all lie along the same axis of their own
			const FQuat Back = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Along, Line), CVarThumbTip.GetValueOnGameThread());
			const FVector At = Pose[Tip].GetLocation();
			for (int32 Bone = Tip; Bone < Pose.Num(); ++Bone)
			{
				if (Bone == Tip || Skeleton.BoneIsChildOf(Bone, Tip)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], FTransform(Back, At - Back.RotateVector(At)));
			}
		}
	}
	if (bRealHands)
	{
		static const TArray<FName> SlimBones = []
		{
			TArray<FName> All;
			for (const TCHAR* Name : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") })
				for (int32 Joint = 1; Joint <= 3; ++Joint) { All.Add(*FString::Printf(TEXT("%s_0%d_l"), Name, Joint)); All.Add(*FString::Printf(TEXT("%s_0%d_r"), Name, Joint)); }
			return All;
		}();
		const float Size = CVarFingerSize.GetValueOnGameThread();
		for (const FName& SlimBone : SlimBones)
			if (const int32 Bone = Skeleton.FindBoneIndex(SlimBone); Bone != INDEX_NONE) Pose[Bone].SetScale3D(Pose[Bone].GetScale3D() * FVector(1., Size, Size));   // finger bones lie along X
	}
	PoseMag(Pose, Skeleton);
	PoseShell(Pose, Skeleton);
	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Skeleton.GetParentIndex(Bone);
		Copy->BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
	}
	Copy->RefreshBoneTransforms();
}

FTransform UFirstPersonRigComponent::GetLeftGrip(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton) const
{
	const FTransform Grip = GunFor->GetLeftHandGrip();
	const int32 Hand = Skeleton.FindBoneIndex(TEXT("hand_l")), Knuckle = Skeleton.FindBoneIndex(TEXT("middle_01_l"));
	if (GunFor->GetWeaponMesh() == nullptr || Hand == INDEX_NONE || Knuckle == INDEX_NONE) return Grip;
	const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
	if (GunFor->bFirstPersonTwoHandGrip || GunFor->bFirstPersonHandguardGrip)
	{
		// In the reference pose the left hand points along X, thumb side along Y, palm down
		FTransform Ref = FTransform::Identity;
		for (int32 Bone = Hand; Bone != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone)) Ref = Ref * Skeleton.GetRefBonePose()[Bone];
		const FQuat Aim = FRotationMatrix::MakeFromXY(GunFor->FirstPersonGripFingers, GunFor->FirstPersonGripThumbSide).ToQuat();
		FVector Wrist = GunFor->FirstPersonGripWrist;
		const USkeletalMeshSocket* Place = GunFor->bFirstPersonHandguardGrip ? GunFor->GetWeaponMesh()->GetSocketByName(TEXT("LeftHandSocket")) : nullptr;
		if (Place && GunFor->GetWeaponMesh()->GetSkeletalMeshAsset())
		{
			// The shotgun's handguard is its pump: the hand goes along when it slides
			const FReferenceSkeleton& Bones = GunFor->GetWeaponMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
			FTransform Rest(Place->RelativeLocation);
			for (int32 Bone = Bones.FindBoneIndex(Place->BoneName); Bone != INDEX_NONE; Bone = Bones.GetParentIndex(Bone)) Rest = Rest * Bones.GetRefBonePose()[Bone];
			const FVector Slid = Gun.InverseTransformPositionNoScale(GunFor->GetWeaponMesh()->GetSocketLocation(TEXT("LeftHandSocket"))) - Rest.GetLocation() * GunFor->GetWeaponMesh()->GetComponentScale();
			Wrist.Y += FMath::Clamp(Slid.Y, -20., 20.);
		}
		return FTransform(Gun.GetRotation() * Aim * Ref.GetRotation(), Gun.TransformPositionNoScale(Wrist));
	}
	// Round the middle of the closed hand, so it keeps its hold
	const FTransform GripInGun = FirstPersonRig::Rigid(Grip).GetRelativeTransform(Gun);
	const FVector Centre = GripInGun.TransformPositionNoScale(FirstPersonRig::Rigid(Pose[Hand]).InverseTransformPositionNoScale(Pose[Knuckle].GetLocation())) + FVector(-2.f, 0.f, 2.5f);
	const FQuat Turn(FVector::YAxisVector, FMath::DegreesToRadians(GunFor->FirstPersonLeftHandRoll));
	return GripInGun * FTransform(Turn, Centre - Turn.RotateVector(Centre) + GunFor->FirstPersonLeftHandOffset) * Gun;
}

FVector UFirstPersonRigComponent::ReachForMag(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton, const FVector& Moved)
{
	// The third-person clip stops about 12 cm beside the magazine: bring the hand onto it, the closer the more
	const int32 Knuckle = Skeleton.FindBoneIndex(TEXT("middle_01_l"));
	const USkeletalMeshComponent* Mesh = GunFor.IsValid() ? GunFor->GetWeaponMesh() : nullptr;
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	MagDistance = 0.f;
	if (Mesh == nullptr || Body == nullptr || MagBone == INDEX_NONE || Knuckle == INDEX_NONE) return FVector::ZeroVector;
	const FTransform Gun = FirstPersonRig::Rigid(Mesh->GetComponentTransform());
	const FTransform& BodyWorld = Body->GetComponentTransform();
	const FVector Seat = Gun.InverseTransformPositionNoScale(Mesh->GetBoneTransform(MagBone).GetLocation());
	const FVector Raw = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Pose[Knuckle].GetLocation())) - Seat;
	// How far away it is was measured with the old hands, whose knuckles are further from the wrist
	const int32 Wrist = Skeleton.FindBoneIndex(TEXT("hand_l"));
	const UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	const USkinnedAsset* Own = Copy ? Copy->GetSkinnedAsset() : nullptr;
	FVector Old = Raw;
	if (Own && Wrist != INDEX_NONE && Own->GetRefSkeleton().GetNum() == Skeleton.GetNum())
	{
		const FVector Palm = Pose[Knuckle].GetLocation() - Pose[Wrist].GetLocation();
		const double Longer = Skeleton.GetRefBonePose()[Knuckle].GetLocation().Size() / FMath::Max(Own->GetRefSkeleton().GetRefBonePose()[Knuckle].GetLocation().Size(), 1.) - 1.;
		Old += Gun.InverseTransformVectorNoScale(BodyWorld.TransformVector(Palm * Longer));
	}
	MagDistance = Old.Size();
	MagDrop = Old.Z;
#if !UE_BUILD_SHIPPING
	UE_LOG(LogTemp, Verbose, TEXT("[Mag] step %d drop %.1f far %.1f in hand %.2f"), (int32)MagStep, MagDrop, MagDistance, MagInHand);
#endif
	// Stays on it until the magazine is seated, then lets go gently
	const bool bBusy = MagStep != EMagStep::None && (MagStep != EMagStep::Done || MagInHand > 0.f);
	MagReach = FMath::FInterpConstantTo(MagReach, bBusy ? 1.f : 0.f, GetWorld()->GetDeltaSeconds(), bBusy ? 8.f : 3.f);
	const FVector Hand = Raw + Gun.InverseTransformVectorNoScale(BodyWorld.TransformVector(Moved));
	const float Close = (1.f - FMath::SmoothStep(18.f, 50.f, MagDistance)) * FMath::SmoothStep(0.f, 1.f, MagReach);
	return BodyWorld.InverseTransformVector(Gun.TransformVectorNoScale(FVector(4.f - Hand.X, 1.f - Hand.Y, 0.f) * Close));
}

void UFirstPersonRigComponent::PoseMag(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton)
{
	const AShooterCharacter* Character = GetCharacter();
	UPoseableMeshComponent* Copy = MagGun.Get();
	const USkeletalMeshComponent* Mesh = GunFor.IsValid() ? GunFor->GetWeaponMesh() : nullptr;
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	if (bWorkPosed) { PoseWorkParts(); return; }
	MagWay = FTransform::Identity;
	const bool bInHand = Copy && Mesh && Body && Mesh->GetAttachSocketName() == TEXT("RightHandSocket");
	// Some reloads count as done while the new magazine is still on its way in: it finishes with the hand, it does not jump in
	const bool bReloading = bInHand && (Character->GetCombatState() == ECombatState::ECS_Reloading || (MagInHand > 0.f && (MagStep == EMagStep::Fetched || MagStep == EMagStep::Done)));
	if (!bReloading || HoldAlpha >= 1.f)
	{
		if (!bReloading) MagStep = EMagStep::None;
		else if (MagStep == EMagStep::None) MagStep = EMagStep::Waiting;
		MagInHand = MagReach = MagDoneFor = 0.f;
		return;
	}
	// Out with the hand as it drops away from the gun, off to the pouch, and back in as it returns
	if (MagStep == EMagStep::None) MagStep = EMagStep::Waiting;
	if (MagStep == EMagStep::Waiting && MagDrop < -24.f) MagStep = EMagStep::Out;
	if (MagStep == EMagStep::Out && MagDistance > 55.f) MagStep = EMagStep::Fetched;
	if (MagStep == EMagStep::Fetched && MagDrop > -22.f) MagStep = EMagStep::Done;
	const float DeltaTime = GetWorld()->GetDeltaSeconds();
	const int32 Finger = Skeleton.FindBoneIndex(TEXT("middle_02_l")), Thumb = Skeleton.FindBoneIndex(TEXT("thumb_02_l"));
	const FReferenceSkeleton& Bones = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Gun = Mesh->GetComponentSpaceTransforms();
	if (Finger == INDEX_NONE || Thumb == INDEX_NONE || Gun.Num() != Bones.GetNum() || Copy->BoneSpaceTransforms.Num() != Gun.Num()) { MagInHand = 0.f; return; }
	const FVector Fist = Mesh->GetComponentTransform().InverseTransformPosition(Body->GetComponentTransform().TransformPosition((Pose[Finger].GetLocation() + Pose[Thumb].GetLocation()) * 0.5));
	if (MagStep == EMagStep::Out) MagInHand = FMath::FInterpConstantTo(MagInHand, 1.f, DeltaTime, 9.f);
	else if (MagStep == EMagStep::Fetched || MagStep == EMagStep::Done)
	{
		// The new one goes in as the hand closes on the gun: all in the hand 24 cm off, all in the gun at 8 (as near as some clips come).
		// A timer let it go while the hand still hung short of the gun, and it jumped the rest of the way alone
		MagDoneFor = MagStep == EMagStep::Done ? MagDoneFor + DeltaTime : 0.f;
		const float Gap = (Fist + FVector(0.f, 0.f, 6.f) - Gun[MagBone].GetLocation()).Size();
		const float Near = FMath::SmoothStep(8.f, 24.f, Gap);
		// Away at the pouch it is all in the hand; on the way back it only goes towards the gun
		if (MagStep == EMagStep::Fetched && Gap > 24.f) MagInHand = FMath::FInterpConstantTo(MagInHand, 1.f, DeltaTime, 9.f);
		else MagInHand = FMath::Min(MagInHand, Near);
		MagClosest = MagStep == EMagStep::Done ? FMath::Min(MagClosest, Gap) : 100.f;
		// The hand is done and moving off, or never gets there: the last bit goes in by itself, quickly
		if (Gap > MagClosest + 2.f || MagDoneFor > 0.5f) MagInHand = FMath::FInterpConstantTo(MagInHand, 0.f, DeltaTime, 8.f);
	}
	else MagInHand = FMath::FInterpConstantTo(MagInHand, 0.f, DeltaTime, 7.f);
	if (MagInHand <= 0.f) return;
	// The bone is at the top of the magazine, the hand holds it lower down
	const FVector Step = (Fist + FVector(0.f, 0.f, 6.f) - Gun[MagBone].GetLocation()) * FMath::SmoothStep(0.f, 1.f, MagInHand);
	MagMoved = Step;
	MagWay = FTransform(Mesh->GetComponentTransform().TransformVector(Step));
	for (int32 Bone = MagBone; Bone < Gun.Num(); ++Bone)
	{
		if (Bone == MagBone || Bones.BoneIsChildOf(Bone, MagBone)) Gun[Bone].AddToTranslation(Step);
	}
	for (int32 Bone = 0; Bone < Gun.Num(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone);
		Copy->BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Gun[Bone] : Gun[Bone].GetRelativeTransform(Gun[Parent]);
	}
	Copy->RefreshBoneTransforms();
}

const FReferenceSkeleton* UFirstPersonRigComponent::OwnSkeleton() const
{
	const UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	const USkinnedAsset* Asset = Copy ? Copy->GetSkinnedAsset() : nullptr;
	return Asset ? &Asset->GetRefSkeleton() : nullptr;
}

float UFirstPersonRigComponent::BodySize() const
{
	const UMeshComponent* Body = Arms.Source.Get();
	return Body ? Body->GetComponentScale().X : 1.f;
}

void UFirstPersonRigComponent::TickWork(float DeltaTime)
{
	const AShooterCharacter* Character = GetCharacter();
	const AWeapon* Weapon = GunFor.Get();
	const FReferenceSkeleton* Own = OwnSkeleton();
	if (!Shapes) Shapes = MakeShared<FHandShapes>();
	if (Own) Shapes->Held(*Own, 1, NAME_None);   // read
	const FHandShapes::FWork* Work = Weapon && Own && HasRealHands() && bOwnLeft && MagBone != INDEX_NONE && !Weapon->HasOwnReload() ? Shapes->FindWork(GunName) : nullptr;
	if (Work == nullptr || Character->IsPlayingSwap() || Character->GetCombatState() == ECombatState::ECS_ThrowingGernade || Weapon->GetAttachParentSocketName() != TEXT("RightHandSocket")) { WorkTime = -1.f; return; }
	float Clip = Character->GetReloadTime();
#if !UE_BUILD_SHIPPING
	if (HeldWork >= 0.f) { WorkTime = HeldWork; bWorkEmpty = bHeldEmpty; return; }
#endif
	// The clip ends as soon as the gun may fire again; the hand is still on its way back then
	if (Clip >= 0.f)
	{
		if (WorkTime < 0.f || Clip < WorkTime - 0.3f) bWorkEmpty = Weapon->bEmptyReload;
		if (Clip < 0.1f) bWorkEmpty = Weapon->bEmptyReload;   // known from the first picture of the clip on
		WorkTime = FMath::Min(Clip, Work->End());   // back early: it waits on the grip, the clip's own arm is somewhere else until its end
	}
	else if (WorkTime >= 0.f) WorkTime = WorkTime < Work->In ? -1.f : WorkTime + DeltaTime * Weapon->GetWorkPace();
	if (WorkTime > Work->End() + (Weapon->GetWeaponType() == EWeaponType::EWT_SniperRifle ? 0.55f : 0.25f)) WorkTime = -1.f;
}

float UFirstPersonRigComponent::GetRack(FVector& Knob, double& Roll) const
{
	const FHandShapes::FWork* Work = WorkTime >= 0.f && Shapes ? Shapes->FindWork(GunName) : nullptr;
	if (Work == nullptr || Work->RackTime.X < 0.f || (Work->bRackEmpty && !bWorkEmpty) || Work->Parts.Num() == 0) return 0.f;
	const float On = FMath::SmoothStep(Work->RackTime.X - 0.17f, Work->RackTime.X, WorkTime) * (1.f - FMath::SmoothStep(Work->RackTime.Y, Work->RackTime.Y + 0.2f, WorkTime));
	const FVector2D Gone = FHandShapes::PartAt(Work->Parts[0], WorkTime);
	const float Size = BodySize();
	const FVector Axis(0., 0., 11.8 * Size);   // the bolt turns round its own middle
	Knob = Axis + FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Gone.Y)).RotateVector(FVector(Work->Rack.X, Work->Rack.Y, Work->Rack.Z) * Size - Axis) + FVector(0., Gone.X * Size, 0.);
	Roll = Work->Rack.W;
	return On;
}

/** True while the gun is shown with its slide pulled: by a copy that can bend, made with the first look that needs it */
bool UFirstPersonRigComponent::PoseLookGun()
{
	const USkeletalMeshComponent* Gun = GunFor.IsValid() ? GunFor->GetWeaponMesh() : nullptr;
	if (!LookHands.IsValid() || LookHands->Part.IsNone() || Gun == nullptr || Gun->GetSkeletalMeshAsset() == nullptr) return false;
	if (!LookGun.IsValid())
	{
		UPoseableMeshComponent* Copy = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Copy->SetSkinnedAssetAndUpdate(Gun->GetSkeletalMeshAsset());
		FinishCopy(Copy, Gun);
		LookGun = Copy;
	}
	return LookHands->PosePart(*Gun, *LookGun);
}

void UFirstPersonRigComponent::PoseWorkParts()
{
	UPoseableMeshComponent* Copy = MagGun.Get();
	const USkeletalMeshComponent* Mesh = GunFor.IsValid() ? GunFor->GetWeaponMesh() : nullptr;
	const FHandShapes::FWork* Work = Shapes ? Shapes->FindWork(GunName) : nullptr;
	const FReferenceSkeleton* Own = OwnSkeleton();
	MagInHand = 0.f;
	MagWay = FTransform::Identity;
	if (Copy == nullptr || Mesh == nullptr || Work == nullptr || Own == nullptr) return;
	const FReferenceSkeleton& Bones = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Gun = Mesh->GetComponentSpaceTransforms();
	if (Gun.Num() != Bones.GetNum() || Copy->BoneSpaceTransforms.Num() != Gun.Num()) return;
	const float Take = Work->Take > 0.f ? Work->Take : Work->Out;
	if (WorkTime >= Take && WorkTime < Work->In) MagWay = Shapes->OnMag(GunName, *Own, BodySize(), WorkSeat).Inverse() * WorkHand;   // one piece with the hand
	else if (WorkTime >= Work->Out && WorkTime < Work->In)
	{
		// Let go: out of its well under its own weight, then straight down
		const float Age = WorkTime - Work->Out;
		const double Fallen = 60. * Age + 490. * Age * Age, Inside = FMath::Min(Fallen, 12.);
		const FVector Down = GunFor->GetWeaponMesh()->GetComponentQuat().UnrotateVector(Shift.GetRotation().UnrotateVector(-FVector::UpVector));
		const FQuat Tumble(FVector::XAxisVector, FMath::DegreesToRadians(FMath::Max(0., Fallen - 12.) * -0.9));
		MagWay = FTransform(Tumble, WorkSeat - Tumble.RotateVector(WorkSeat) + FVector(0., 0., -Inside) + Down * (Fallen - Inside));
	}
	MagInHand = 1.f;   // the copy is shown for the whole of it
	const FTransform Real = Mesh->GetComponentTransform(), World = FirstPersonRig::Rigid(Real);
	auto Shifted = [&](int32 Root, const FTransform& Way)   // Way in the gun's axes, cm
	{
		for (int32 Bone = Root; Bone < Gun.Num(); ++Bone)
		{
			if (Bone != Root && !Bones.BoneIsChildOf(Bone, Root)) continue;
			const FTransform At = Gun[Bone] * Real;
			const FTransform InGun(World.InverseTransformRotation(At.GetRotation()), World.InverseTransformPositionNoScale(At.GetLocation()), Gun[Bone].GetScale3D());
			const FTransform New = FirstPersonRig::Move(InGun, Way);
			Gun[Bone] = FTransform(New.GetRotation(), Real.InverseTransformPosition(World.TransformPositionNoScale(New.GetLocation())), Gun[Bone].GetScale3D());
		}
	};
	if (!MagWay.Equals(FTransform::Identity)) Shifted(MagBone, MagWay);
	for (const FHandShapes::FPart& Part : Work->Parts)
	{
		if (Part.Only != 0 && (Part.Only > 0) != bWorkEmpty) continue;
		const int32 Bone = Bones.FindBoneIndex(Part.Bone);
		if (Bone == INDEX_NONE) continue;
		const FVector2D Gone = FHandShapes::PartAt(Part, WorkTime);
		// Left standing open by the last shot: counted from where it stands when shut
		if (const int32 Parent = Bones.GetParentIndex(Bone); GunFor->LastFireAnimation && Parent != INDEX_NONE)
		{
			const FTransform Was = Gun[Bone];
			for (int32 Each = Bone; Each < Gun.Num(); ++Each)
				if (Each == Bone) Gun[Each] = Bones.GetRefBonePose()[Bone] * Gun[Parent];
				else if (Bones.BoneIsChildOf(Each, Bone)) Gun[Each] = Gun[Each].GetRelativeTransform(Was) * Gun[Bone];
		}
		if (Gone.IsNearlyZero()) continue;
		const FVector Axis(0., 0., 11.8 * BodySize());
		const FQuat Turn(FVector::YAxisVector, FMath::DegreesToRadians(Gone.Y));
		Shifted(Bone, FTransform(Turn, Axis - Turn.RotateVector(Axis) + FVector(0., Gone.X * BodySize(), 0.)));
	}
	for (int32 Bone = 0; Bone < Gun.Num(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone);
		Copy->BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Gun[Bone] : Gun[Bone].GetRelativeTransform(Gun[Parent]);
	}
	Copy->RefreshBoneTransforms();
}

#if !UE_BUILD_SHIPPING
float UFirstPersonRigComponent::HeldWork = -1.f;
bool UFirstPersonRigComponent::bHeldEmpty = false;
#endif

bool UFirstPersonRigComponent::IsRocket() const
{
	return GunFor.IsValid() && GunFor->GetWeaponType() == EWeaponType::EWT_RocketLuncher;
}

FTransform UFirstPersonRigComponent::GetRocketWork() const
{
	const FQuat Turn = FRotationMatrix::MakeFromYZ(FVector(0.25f, -0.55f, 0.72f).GetSafeNormal(), FVector(-1.f, 0.f, 0.3f)).ToQuat();
	// With its weight on it, as everything else in the hands
	const FQuat Lean = FRotator(BeltTurn.X, BeltTurn.Y, BeltTurn.Z).Quaternion();
	const FVector Tip(41.f, 3.f, -7.5f), Grip = Tip - Turn.RotateVector(FVector(0.f, 47.f, 15.6f));
	return FTransform(Lean * Turn, Grip + BeltAt);
}

FVector UFirstPersonRigComponent::ReachWithRocket(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton, const FVector& Moved)
{
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	const int32 Finger = Skeleton.FindBoneIndex(TEXT("index_02_l")), Thumb = Skeleton.FindBoneIndex(TEXT("thumb_03_l"));
	if (Body == nullptr || Finger == INDEX_NONE || Thumb == INDEX_NONE) return Moved;
	const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
	const FTransform& BodyWorld = Body->GetComponentTransform();
	const float Load = GetCharacter()->GetRocketLoad();
	FVector Pinch = (Pose[Finger].GetLocation() + Pose[Thumb].GetLocation()) * 0.5;
	if (const FReferenceSkeleton* Own = OwnSkeleton(); Own && HasRealHands() && Shapes) Pinch = Pose[Skeleton.FindBoneIndex(TEXT("hand_l"))].TransformPositionNoScale(Shapes->Held(*Own, 1, TEXT("rocket")).GetLocation());
	const FVector Fist = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Pinch));
	const FVector Step = Gun.InverseTransformVectorNoScale(BodyWorld.TransformVector(Moved));
	// Comes up from the pouch with it, below the picture
	if (Load < 0.28f) RocketHeld = AShooterCharacter::GetRocketInFist(Fist + Step);
	float Hold = 0.f;
	const FVector Wanted = AShooterCharacter::GetRocketFist(Load, RocketHeld, Hold);
	return BodyWorld.InverseTransformVector(Gun.TransformVectorNoScale(FMath::Lerp(Step, Wanted - Fist, (double)Hold)));
}

void UFirstPersonRigComponent::PoseShell(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton)
{
	if (!Shell.IsValid() || !GunFor.IsValid()) return;
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	const int32 Finger = Skeleton.FindBoneIndex(TEXT("index_02_l")), Thumb = Skeleton.FindBoneIndex(TEXT("thumb_03_l")), Knuckle = Skeleton.FindBoneIndex(TEXT("middle_01_l"));
	if (Body == nullptr || Finger == INDEX_NONE || Thumb == INDEX_NONE || Knuckle == INDEX_NONE || (GetCharacter()->GetCombatState() != ECombatState::ECS_Reloading && GetCharacter()->GetRocketLoad() < 0.f && GetCharacter()->GetOwnReload() < 0.f) || HoldAlpha > 0.5f)
	{
		bShellInHand = false;
		ShellIn = 0.f;
		return;
	}
	const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
	const FTransform& BodyWorld = Body->GetComponentTransform();
	const FVector Hand = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Pose[Knuckle].GetLocation()));
	if (IsRocket())
	{
		const float Load = GetCharacter()->GetRocketLoad();
		ShellIn = Load > 0.16f && Load < 0.97f ? 1.f : 0.f;
		if (Load >= 0.f)
		{
			ShellAt = AShooterCharacter::GetRocketWay(Load, RocketHeld) * Gun;
			// The tube behind the mouth is narrower than the rocket: once it is in there it must not show through
			const double Slim = FMath::Lerp(1., 0.62, FMath::SmoothStep(0.70, 0.80, double(Load)));
			ShellAt.SetScale3D(FVector(1., Slim, Slim));
		}
		return;
	}
	if (GunFor->LoadsShells())
	{
		float In = 0.f;
		const float Load = GetCharacter()->GetOwnReload();
		ShellIn = Load >= 0.f && GunFor->HasShellInHand(Load, In) ? 1.f : 0.f;
		FVector Tips = FMath::Lerp(Pose[Finger].GetLocation(), Pose[Thumb].GetLocation(), 0.35);
		if (const FReferenceSkeleton* Own = OwnSkeleton(); Own && HasRealHands() && Shapes) Tips = Pose[Skeleton.FindBoneIndex(TEXT("hand_l"))].TransformPositionNoScale(Shapes->Held(*Own, 1, TEXT("shell")).GetLocation());
		const FVector Pinch = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Tips));
		// It lies across two fingers, the thumb behind its base, and turns with them; nose first into the port, level in the tube. The hand goes all the way in with it (the "at" turns of
		// HandShapes.inl), so nothing is left for it to fly
		FVector Nose(0., 0.94, 0.342);
		if (const FReferenceSkeleton* Own = OwnSkeleton(); Own && HasRealHands() && Shapes)
		{
			const FQuat Lies = Pose[Skeleton.FindBoneIndex(TEXT("hand_l"))].GetRotation() * Shapes->Held(*Own, 1, TEXT("shell")).GetRotation();
			Nose = Gun.InverseTransformVectorNoScale(BodyWorld.TransformVectorNoScale(Lies.RotateVector(FVector(0.78, 0.626, 0.))));
		}
		Nose = FMath::Lerp(Nose.GetSafeNormal(), FVector::YAxisVector, (double)In).GetSafeNormal();
		ShellAt = FTransform(Gun.GetRotation() * FQuat::FindBetweenNormals(FVector::ZAxisVector, Nose), Gun.TransformPositionNoScale(FMath::Lerp(Pinch, GunFor->ReloadShellHome, (double)In)), FVector(1.15));
		return;
	}
	// A new one from the pouch, gone into the gun when the hand pushes up against it
	if (Hand.X > 30.f) bShellInHand = true;
	else if (Hand.X < 5.f && Hand.Z > -4.f) bShellInHand = false;
	ShellIn = bShellInHand ? 1.f : FMath::FInterpConstantTo(ShellIn, 0.f, GetWorld()->GetDeltaSeconds(), 8.f);
	const FVector Tip = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Pose[Finger].GetLocation())), ThumbTip = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition(Pose[Thumb].GetLocation()));
	const double In = FMath::SmoothStep(0.f, 1.f, ShellIn);
	ShellAt = FTransform(Gun.GetRotation() * FQuat(FVector::XAxisVector, UE_HALF_PI), Gun.TransformPositionNoScale(FMath::Lerp(FVector(0.f, 24.f, 5.f), FMath::Lerp(Tip, ThumbTip, 0.3), In)), FVector(1.25));
}

void UFirstPersonRigComponent::SetStrapSwing(AWeapon* Weapon, float Amount)
{
	// The SMG's sling hangs on physics of the real gun. Copied this close to the camera, its full swing crossed the whole screen
	if (Weapon == nullptr || Weapon->GetWeaponType() != EWeaponType::EWT_SMG || Weapon->GetWeaponMesh() == nullptr) return;
	Weapon->KeepStrap(Amount);
	if (StrapFor.Get() == Weapon && StrapSwing == Amount) return;
	StrapFor = Weapon;
	StrapSwing = Amount;
	Weapon->GetWeaponMesh()->SetAllBodiesPhysicsBlendWeight(Amount);
}

void UFirstPersonRigComponent::RebuildGun(AWeapon* Weapon)
{
	for (const FCopy& Part : GunParts)
	{
		if (UMeshComponent* Copy = Part.Copy.Get())
		{
			Owned.Remove(Copy);
			Copy->DestroyComponent();
		}
	}
	GunParts.Reset();
	CharmOnScreen.Reset();
	if (UPoseableMeshComponent* Old = MagGun.Get())
	{
		Owned.Remove(Old);
		Old->DestroyComponent();
	}
	MagGun = nullptr;
	if (UPoseableMeshComponent* Old = LookGun.Get())
	{
		Owned.Remove(Old);
		Old->DestroyComponent();
	}
	LookGun = nullptr;
	if (LookHands.IsValid()) LookHands->Reset();
	if (RackHands.IsValid()) RackHands->Reset();
	if (UStaticMeshComponent* Old = Shell.Get())
	{
		Owned.Remove(Old);
		Old->DestroyComponent();
	}
	Shell = nullptr;
	bShellInHand = false;
	ShellIn = 0.f;
	MagBone = INDEX_NONE;
	MagInHand = 0.f;
	MagStep = EMagStep::None;
	SetStrapSwing(GunFor.Get(), 1.f);
	if (GunFor.IsValid() && HeldHands.Num() > 0) { KnownHolds.Add({ GunFor, HoldFor }, HeldHands); TypeHolds().Add({ GunFor->GetClass(), HoldFor }, HeldHands); }
	for (auto It = KnownHolds.CreateIterator(); It; ++It) if (!It.Key().Key.IsValid()) It.RemoveCurrent();
	GunFor = Weapon;
	GunName = Weapon ? Weapon->GetClass()->GetName() : FString();
	GunName.RemoveFromEnd(TEXT("_C"));
	WorkTime = -1.f;
	LedLoad = -1.f;
	HoldFor = Weapon ? Weapon->HoldKind : NAME_None;
	// A laser or a light on the side rail sits where the thumb lies: some guns have a hold of their own for that
	if (Weapon && HoldFor.IsNone() && Weapon->GetAttached(EAttachSlot::Side) && HasHold(Weapon, TEXT("Side"))) HoldFor = TEXT("Side");
	HeldAlpha = 1.f;
	bOwnHold = HasHold(Weapon);
	if (Weapon == nullptr) return;
	bOwnLeft = LoadHold(Weapon, HoldFor.IsNone() ? FString() : HoldFor.ToString());
	if (bOwnLeft) {}   // both hands fitted to this gun, finger by finger
	else if (const TMap<int32, FTransform>* Known = KnownHolds.Find({ Weapon, HoldFor })) HeldHands = *Known;
	else if (const TMap<int32, FTransform>* Type = TypeHolds().Find({ Weapon->GetClass(), HoldFor })) HeldHands = *Type;   // held in an earlier life
	else { LoadHold(Weapon, FString()); GuessHold(Weapon); }   // a grip that was put on: the usual fingers, moved there

	TInlineComponentArray<UMeshComponent*> Meshes(Weapon);
	for (UMeshComponent* Mesh : Meshes)
	{
		if (Mesh->ComponentHasTag(TEXT("Glass"))) continue;   // the own eye looks through a clear window
		if (UMeshComponent* Copy = MakeCopy(Mesh)) GunParts.Add({ Mesh, Copy });
	}

	if (Weapon->FirstPersonShell)
	{
		UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		New->SetMobility(EComponentMobility::Movable);
		New->SetStaticMesh(Weapon->FirstPersonShell);
		FinishCopy(New, New);
		Shell = New;
	}

	// A second copy whose magazine can leave the gun, shown only while it is out. The shotgun loads shells one by one
	USkeletalMeshComponent* GunMesh = Weapon->GetWeaponMesh();
	if (GunMesh && GunMesh->GetSkeletalMeshAsset() && Weapon->GetWeaponType() != EWeaponType::EWT_ShotGun && !Weapon->HasOwnReload())
	{
		const FReferenceSkeleton& Bones = GunMesh->GetSkeletalMeshAsset()->GetRefSkeleton();
		MagBone = Bones.FindBoneIndex(TEXT("Clip_Bone"));
		if (MagBone == INDEX_NONE) MagBone = Bones.FindBoneIndex(TEXT("b_gun_mag"));
		if (MagBone != INDEX_NONE)
		{
			UPoseableMeshComponent* Copy = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			Copy->SetSkinnedAssetAndUpdate(GunMesh->GetSkeletalMeshAsset());
			FinishCopy(Copy, GunMesh);
			MagGun = Copy;
		}
	}
}

namespace FirstPersonHolds
{
	struct FJoint { const TCHAR* Bone; float Turn[4]; float Place[3]; };
	struct FGun { const TCHAR* Class; const TCHAR* Kind; TArray<FJoint> Joints; };   // Kind: the grip attachment the left hand is on, if any
#pragma warning(push)
#pragma warning(disable: 4883)   // one long table, read once: it need not be fast
#include "Shooter/ShooterComponent/FirstPersonHolds.inl"
#pragma warning(pop)
}

bool UFirstPersonRigComponent::HasHold(const AWeapon* Weapon, const TCHAR* Kind)
{
	return Weapon && FirstPersonHolds::All().ContainsByPredicate([Name = Weapon->GetClass()->GetName(), Kind](const FirstPersonHolds::FGun& Gun) { return Name == Gun.Class && (Kind == nullptr || FCString::Strcmp(Kind, Gun.Kind) == 0); });
}

bool UFirstPersonRigComponent::LoadHold(const AWeapon* Weapon, const FString& Kind)
{
	const USkeletalMeshComponent* Body = GetCharacter()->GetMesh();
	if (Body == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return false;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	for (const FirstPersonHolds::FGun& Gun : FirstPersonHolds::All())
	{
		if (Weapon->GetClass()->GetName() != Gun.Class || Kind != Gun.Kind) continue;
		TMap<int32, FTransform> Hands;
		for (const FirstPersonHolds::FJoint& Joint : Gun.Joints)
		{
			const int32 Bone = Skeleton.FindBoneIndex(Joint.Bone);
			if (Bone != INDEX_NONE) Hands.Add(Bone, FTransform(FQuat(Joint.Turn[0], Joint.Turn[1], Joint.Turn[2], Joint.Turn[3]).GetNormalized(), FVector(Joint.Place[0], Joint.Place[1], Joint.Place[2])));
		}
		if (!Hands.Contains(Skeleton.FindBoneIndex(TEXT("hand_l")))) return false;
		HeldHands = MoveTemp(Hands);
		return true;
	}
	return false;
}

#if !UE_BUILD_SHIPPING
bool UFirstPersonRigComponent::WriteGrip(const FString& File) const
{
	const UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	const USkeletalMesh* Asset = Copy ? Cast<USkeletalMesh>(Copy->GetSkinnedAsset()) : nullptr;
	if (!GunFor.IsValid() || Asset == nullptr) return false;
	const UMeshComponent* Gun = nullptr;
	for (const FCopy& Part : GunParts) if (Part.Source.Get() == GunFor->GetWeaponMesh()) Gun = Part.Copy.Get();
	if (Gun == nullptr) return false;
	// The gun's place and turn, the measure of the arms
	const FTransform Frame(Gun->GetComponentQuat(), Gun->GetComponentLocation(), Copy->GetComponentScale());
	FString Text = FString::Printf(TEXT("G %s %s\n"), *GunFor->GetClass()->GetName(), *GunFor->HoldKind.ToString());
	if (const APlayerController* PC = Cast<APlayerController>(GetCharacter()->GetController()); PC && PC->PlayerCameraManager)
	{
		const FTransform Eye = FTransform(PC->PlayerCameraManager->GetCameraRotation(), PC->PlayerCameraManager->GetCameraLocation()).GetRelativeTransform(Frame);
		const FVector X = Eye.GetUnitAxis(EAxis::X), Z = Eye.GetUnitAxis(EAxis::Z);
		Text += FString::Printf(TEXT("C %.5f %.5f %.5f %.6f %.6f %.6f %.6f %.6f %.6f %.3f\n"), Eye.GetLocation().X, Eye.GetLocation().Y, Eye.GetLocation().Z, X.X, X.Y, X.Z, Z.X, Z.Y, Z.Z, PC->PlayerCameraManager->GetFOVAngle());
	}
	const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
	TArray<FTransform> Rest = Bones.GetRefBonePose();
	for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
	{
		if (Bones.GetParentIndex(Bone) != INDEX_NONE) Rest[Bone] *= Rest[Bones.GetParentIndex(Bone)];
		const FVector P = Rest[Bone].GetLocation();
		const FQuat R = Rest[Bone].GetRotation();
		Text += FString::Printf(TEXT("R %s %.5f %.5f %.5f %.6f %.6f %.6f %.6f\n"), *Bones.GetBoneName(Bone).ToString(), P.X, P.Y, P.Z, R.X, R.Y, R.Z, R.W);
	}
	for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
	{
		const FTransform At = FTransform(Copy->GetBoneTransform(Bone)).GetRelativeTransform(Frame);
		const FQuat Q = At.GetRotation();
		const int32 Up = Bones.GetParentIndex(Bone);
		Text += FString::Printf(TEXT("B %s %s %.5f %.5f %.5f %.6f %.6f %.6f %.6f\n"), *Bones.GetBoneName(Bone).ToString(), Up == INDEX_NONE ? TEXT("-") : *Bones.GetBoneName(Up).ToString(), At.GetLocation().X, At.GetLocation().Y, At.GetLocation().Z, Q.X, Q.Y, Q.Z, Q.W);
	}
	for (const FCopy& Part : GunParts)
	{
		const UMeshComponent* Mesh = Part.Copy.Get();
		if (Mesh == nullptr || !Mesh->IsVisible()) continue;
		TArray<FVector3f> Points;
		TArray<uint32> Corners;
		if (const UStaticMeshComponent* Still = Cast<UStaticMeshComponent>(Mesh); Still && Still->GetStaticMesh() && Still->GetStaticMesh()->GetRenderData())
		{
			const FStaticMeshLODResources& Lod = Still->GetStaticMesh()->GetRenderData()->LODResources[0];
			for (uint32 i = 0; i < Lod.VertexBuffers.PositionVertexBuffer.GetNumVertices(); ++i) Points.Add(Lod.VertexBuffers.PositionVertexBuffer.VertexPosition(i));
			Lod.IndexBuffer.GetCopy(Corners);
		}
		else if (USkinnedMeshComponent* Skinned = const_cast<USkinnedMeshComponent*>(Cast<USkinnedMeshComponent>(Mesh)); Skinned && Skinned->GetSkinnedAsset() && Skinned->GetSkinnedAsset()->GetResourceForRendering())
		{
			FSkeletalMeshLODRenderData& Lod = Skinned->GetSkinnedAsset()->GetResourceForRendering()->LODRenderData[0];
			TArray<FMatrix44f> Matrices;
			Skinned->CacheRefToLocalMatrices(Matrices);
			USkinnedMeshComponent::ComputeSkinnedPositions(Skinned, Points, Matrices, Lod, *Lod.GetSkinWeightVertexBuffer());
			Lod.MultiSizeIndexContainer.GetIndexBuffer(Corners);
		}
		Text += FString::Printf(TEXT("M %s %d\n"), *Part.Source->GetName(), Corners.Num() / 3);
		for (int32 i = 0; i + 2 < Corners.Num(); i += 3)
		{
			Text += TEXT("T");
			for (int32 k = 0; k < 3; ++k) { const FVector P = Frame.InverseTransformPosition(Mesh->GetComponentTransform().TransformPosition(FVector(Points[Corners[i + k]]))); Text += FString::Printf(TEXT(" %.4f %.4f %.4f"), P.X, P.Y, P.Z); }
			Text += TEXT("\n");
		}
	}
	return FFileHelper::SaveStringToFile(Text, *File);
}
#endif

void UFirstPersonRigComponent::LogHold() const
{
	const USkeletalMeshComponent* Body = GetCharacter() ? GetCharacter()->GetMesh() : nullptr;
	if (!GunFor.IsValid() || Body == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<int32> Bones;
	HeldHands.GetKeys(Bones);
	Bones.Sort();
	UE_LOG(LogTemp, Display, TEXT("[Hold] gun %s on %s, still %.2f"), *GunFor->GetClass()->GetName(), *Body->GetSkeletalMeshAsset()->GetName(), 1.f - HeldAlpha);
	for (const int32 Bone : Bones)
	{
		const FTransform& At = HeldHands[Bone];
		const FQuat Q = At.GetRotation();
		UE_LOG(LogTemp, Display, TEXT("[Hold] %s %.5f %.5f %.5f %.5f %.3f %.3f %.3f size %.3f"), *Skeleton.GetBoneName(Bone).ToString(), Q.X, Q.Y, Q.Z, Q.W, At.GetLocation().X, At.GetLocation().Y, At.GetLocation().Z, At.GetScale3D().X);
	}
}

void UFirstPersonRigComponent::GuessHold(const AWeapon* Weapon)
{
	const AShooterCharacter* Character = GetCharacter();
	const USkeletalMeshComponent* Body = Character->GetMesh();
	const USkeletalMeshSocket* Socket = Body ? Body->GetSocketByName(TEXT("RightHandSocket")) : nullptr;
	if (HeldHands.Num() == 0 || Socket == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	const int32 LeftHand = Skeleton.FindBoneIndex(TEXT("hand_l")), RightHand = Skeleton.FindBoneIndex(TEXT("hand_r"));
	if (!HeldHands.Contains(LeftHand) || !HeldHands.Contains(RightHand)) return;

	using FirstPersonRig::Rigid;
	const FTransform GunWorld = Rigid(Weapon->GetWeaponMesh()->GetComponentTransform());
	const FTransform GunInHand = GunWorld.GetRelativeTransform(Rigid(Weapon->GetActorTransform())) * Rigid(Weapon->GripOffset * Character->LyraGripCorrection) * FTransform(Socket->RelativeRotation, Socket->RelativeLocation);
	const FTransform NewRight = Rigid(GunInHand).Inverse();
	const FTransform NewLeft = Rigid(GetLeftGrip(Character->GetMesh()->GetComponentSpaceTransforms(), Skeleton)).GetRelativeTransform(GunWorld);
	const int32 LeftArm = Skeleton.FindBoneIndex(TEXT("upperarm_l"));
	const FTransform OldRight = HeldHands[RightHand], OldLeft = HeldHands[LeftHand];
	for (TPair<int32, FTransform>& Bone : HeldHands)
	{
		const bool bLeft = Bone.Key == LeftArm || (LeftArm != INDEX_NONE && Skeleton.BoneIsChildOf(Bone.Key, LeftArm));
		Bone.Value = Bone.Value.GetRelativeTransform(bLeft ? OldLeft : OldRight) * (bLeft ? NewLeft : NewRight);
	}
}

void UFirstPersonRigComponent::SetShowing(bool bShow)
{
	if (bShowing == bShow) return;
	bShowing = bShow;
	if (!bShow)
	{
		SetStrapSwing(GunFor.Get(), 1.f);
		for (const TObjectPtr<UMeshComponent>& Copy : Owned)
		{
			if (Copy) Copy->SetVisibility(false);
		}
		return;
	}
	HoldAlpha = 1.f;
	AimAlpha = SprintAlpha = AirAlpha = Recoil = RecoilTarget = BobAmount = 0.f;
	Sway = FVector2D::ZeroVector;
	ThrowGun = SwapLower = Dip = DipSpeed = FallSpeed = LowAlpha = 0.f;
	MoveLag = FVector2D::ZeroVector;
	Thrown = ThrownSpeed = FVector::ZeroVector;
	bHasChestView = false;
	if (LookHands.IsValid()) LookHands->Reset();
	if (RackHands.IsValid()) RackHands->Reset();
}

void UFirstPersonRigComponent::FollowSight(const AWeapon& Weapon, float DeltaTime)
{
	FSightPose To;
	To.Turn = Weapon.FirstPersonAimRotation.Quaternion();
	To.Sight = Weapon.FirstPersonSight;
	To.Distance = Weapon.FirstPersonAimDistance;
	To.OwnFov = Weapon.FirstPersonAimFov;
	To.Scope = Weapon.bThroughScope ? 1.f : 0.f;
	// Another gun, or not aiming yet: there at once. While aiming the hands take the gun from one sight to the other
	const bool bNew = SightOf.Get() != &Weapon;
	SightOf = &Weapon;
	if (Weapon.AimViewAt != SightAt)
	{
		SightAt = Weapon.AimViewAt;
		if (!bNew && AimAlpha > 0.3f) { SightFrom = SightNow; ViewBlend = 0.f; }
	}
	ViewBlend = bNew ? 1.f : FMath::Min(1.f, ViewBlend + DeltaTime * 4.f * Weapon.GetAimSpeed());
	const float A = FMath::InterpEaseInOut(0.f, 1.f, ViewBlend, 2.2f);
	if (A >= 1.f) { SightNow = To; return; }
	SightNow.Turn = FQuat::Slerp(SightFrom.Turn, To.Turn, A);
	SightNow.Sight = FMath::Lerp(SightFrom.Sight, To.Sight, A);
	SightNow.Distance = FMath::Lerp(SightFrom.Distance, To.Distance, A);
	SightNow.OwnFov = FMath::Lerp(SightFrom.OwnFov, To.OwnFov, A);
	SightNow.Scope = FMath::Lerp(SightFrom.Scope, To.Scope, A);
}

FTransform UFirstPersonRigComponent::ComputeGunView(const AWeapon* Weapon, float DeltaTime)
{
	AShooterCharacter* Character = GetCharacter();
	const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	const float Speed = Character->GetVelocity().Size2D();
	const bool bAir = Move && Move->IsFalling();
	const bool bAim = Character->IsAiming();

	AimAlpha = FMath::FInterpTo(AimAlpha, bAim && Character->GetOwnReload() < 0.f && !Character->AreHandsOffSights() && (!Weapon->bThroughScope || Character->IsScoped()) ? 1.f : 0.f, DeltaTime, 16.f * (GunFor.IsValid() ? GunFor->GetAimSpeed() : 1.f));
	FollowSight(*Weapon, DeltaTime);
	SprintAlpha = FMath::FInterpTo(SprintAlpha, Character->IsSprinting() && !bAim && !bAir && Speed > 100.f ? 1.f : 0.f, DeltaTime, 9.f);
	AirAlpha = FMath::FInterpTo(AirAlpha, bAir ? 1.f : 0.f, DeltaTime, 8.f);

	// Steps: about two per 290 cm travelled, like the legs
	BobAmount = FMath::FInterpTo(BobAmount, bAir ? 0.f : FMath::Clamp(Speed / 600.f, 0.f, 1.3f), DeltaTime, 8.f);
	BobPhase = FMath::Fmod(BobPhase + Speed * DeltaTime / 290.f * UE_TWO_PI, UE_TWO_PI);

	// The gun trails quick turns slightly
	const FRotator View = Character->GetControlRotation();
	const FRotator Turn = (View - LastView).GetNormalized();
	LastView = View;
	const FVector2D TurnRate = DeltaTime > UE_SMALL_NUMBER ? FVector2D(Turn.Yaw, Turn.Pitch) / DeltaTime : FVector2D::ZeroVector;
	const FVector2D SwayTarget(FMath::Clamp(TurnRate.X * 0.012f, -3.f, 3.f), FMath::Clamp(TurnRate.Y * 0.012f, -3.f, 3.f));
	Sway = FMath::Vector2DInterpTo(Sway, SwayTarget, DeltaTime, 10.f);

	// Starts, stops and strafes
	const FVector Local = FRotator(0.f, View.Yaw, 0.f).UnrotateVector(Character->GetVelocity()) / 450.f;
	MoveLag = FMath::Vector2DInterpTo(MoveLag, FVector2D(FMath::Clamp(Local.X, -1.4, 1.4), FMath::Clamp(Local.Y, -1.4, 1.4)), DeltaTime, 7.f);
	LowAlpha = FMath::FInterpTo(LowAlpha, Character->IsSliding() ? 1.6f : Character->bIsCrouched ? 1.f : 0.f, DeltaTime, 8.f);
	// Landing: the arms give, then push the gun back up. Stepped finely, so a slow frame cannot make the spring blow up
	if (bAir) FallSpeed = FMath::Max(0.f, -Character->GetVelocity().Z);
	else if (FallSpeed > 0.f)
	{
		if (FallSpeed > 150.f) DipSpeed -= FMath::Min(FallSpeed, 1000.f) * 0.16f;
		FallSpeed = 0.f;
	}
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 0.005f)
	{
		const float Dt = FMath::Min(Left, 0.005f);
		DipSpeed += (-190.f * Dip - 19.f * DipSpeed) * Dt;
		Dip += DipSpeed * Dt;
	}

	// Recoil: fast kick, slower return
	Recoil = FMath::FInterpTo(Recoil, RecoilTarget, DeltaTime, 35.f);
	RecoilTarget = FMath::FInterpTo(RecoilTarget, 0.f, DeltaTime, 11.f);
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 0.004f)
	{
		const float Dt = FMath::Min(Left, 0.004f);
		ThrownSpeed += (Thrown * -215.f - ThrownSpeed * 19.f) * Dt;   // up in a blink, down like something heavy, a little past the middle
		Thrown += ThrownSpeed * Dt;
	}

	// Gun axes are X left, Y barrel, Z up; the camera's are X forward, Y right, Z up
	const FQuat GunToView = FRotator(0.f, -90.f, 0.f).Quaternion();
	// From the hip the barrel points at the crosshair, not parallel to the view: the gun visibly aims where the shot goes
	const USkeletalMeshComponent* GunMesh = Weapon->GetWeaponMesh();
	const FVector MuzzleInGun = GunMesh ? GunMesh->GetSocketTransform(TEXT("MuzzleFlash"), RTS_Component).GetLocation() : FVector::ZeroVector;
	const FVector BarrelStart = Weapon->FirstPersonHipOffset + FVector(0.f, 0.f, MuzzleInGun.Z);
	const FQuat Converge = (FVector(220.f, 0.f, 0.f) - BarrelStart).Rotation().Quaternion();
	const FTransform Hip(Converge * Weapon->FirstPersonHipRotation.Quaternion() * GunToView, Weapon->FirstPersonHipOffset);
	const FQuat AimRotation = SightNow.Turn * GunToView;
	const FTransform Aim(AimRotation, FVector(SightNow.Distance, 0.f, 0.f) - AimRotation.RotateVector(SightNow.Sight));
	FTransform Gun;
	Gun.Blend(Hip, Aim, FMath::SmoothStep(0.f, 1.f, AimAlpha));

	const float Loose = FMath::Lerp(1.f, 0.03f, AimAlpha);   // aimed: the sights stay on the point the shot goes to
	FVector Offset = FVector::ZeroVector;
	FRotator Turned = FRotator::ZeroRotator;
	// On the way from one sight to the other the gun comes down a little and up again
	Offset.Z -= FMath::Sin(ViewBlend * UE_PI) * 0.7f * AimAlpha;
	// Breathing, steps
	const float Time = GetWorld()->GetTimeSeconds();
	Offset.Z += FMath::Sin(Time * 1.7f) * 0.12f * Loose;
	// Each footfall drives the gun down hard and it springs back; the shoulders swing it side to side
	const float Step = FMath::Sin(BobPhase);
	const float Fall = FMath::Pow(FMath::Abs(FMath::Cos(BobPhase)), 1.6f);
	const float Drive = BobAmount * Loose;
	Offset.Y += Step * FMath::Lerp(1.1f, 2.4f, SprintAlpha) * Drive;
	Offset.Z -= Fall * FMath::Lerp(1.0f, 1.9f, SprintAlpha) * Drive;
	Offset.X -= Fall * FMath::Lerp(0.5f, 1.4f, SprintAlpha) * Drive;
	Turned.Roll += Step * FMath::Lerp(1.6f, 4.5f, SprintAlpha) * Drive;
	Turned.Yaw += Step * FMath::Lerp(0.8f, 3.5f, SprintAlpha) * Drive;
	Turned.Pitch -= Fall * FMath::Lerp(0.8f, 2.5f, SprintAlpha) * Drive;
	// Turning, jumping
	Turned.Yaw -= Sway.X * Loose;
	Turned.Pitch -= Sway.Y * Loose;
	Offset.Z -= AirAlpha * 1.2f * Loose;
	Offset.Z += Dip * FMath::Lerp(1.f, 0.12f, AimAlpha);
	Turned.Pitch += Dip * 1.3f * Loose;
	// Leaning into a strafe, trailing a start, low and canted while crouched
	const float Upright = Loose * (1.f - SprintAlpha);
	Offset.Y -= MoveLag.Y * 0.9f * Upright;
	Offset.X -= MoveLag.X * 0.7f * Upright;
	Turned.Roll += MoveLag.Y * 3.5f * Upright;
	Offset += FVector(-1.f, -1.6f, 0.8f) * LowAlpha * Upright;
	Turned.Roll -= 5.f * LowAlpha * Upright;
	// Sprint: muzzle down and across the body
	Offset += FVector(0.f, -4.f, -2.5f) * SprintAlpha;
	Turned += FRotator(-14.f, -30.f, 20.f) * SprintAlpha;
	// Swap: down past the bottom edge, then up with a little follow-through
	const float Down = FMath::InterpEaseInOut(0.f, 1.f, SwapLower, 2.f);
	Offset += FVector(-3.f, 2.f, -30.f) * Down;
	Turned += FRotator(-34.f, -10.f, 14.f) * Down;
	// Recoil
	const float Kick = Recoil * FMath::Lerp(1.f, 0.55f, AimAlpha);
	Offset.X -= Kick * 3.f;
	Offset.Z += Kick * 0.25f * (1.f - AimAlpha);
	Turned.Pitch += Kick * 2.2f * FMath::Lerp(1.f, 0.1f, AimAlpha);
	Turned.Roll += Kick * RecoilTwist.X * FMath::Lerp(2.2f, 0.5f, AimAlpha);
	Turned.Yaw += Kick * RecoilTwist.Y * FMath::Lerp(0.7f, 0.f, AimAlpha);
	const float Gives = FMath::Lerp(1.f, 0.62f, AimAlpha);
	Turned.Pitch += Thrown.X * Gives;
	Offset.X -= Thrown.Y * Gives;
	Offset.Z += Thrown.X * 0.07f * Gives;
	Turned.Roll += Thrown.Z * Gives;

	// The bolt: rolled over to the hand, pulled back with it, pushed home again
	const float Bolt = Weapon->GetBoltAge();
	BoltHand = Bolt < 0.f || HoldAlpha < 1.f || SwapLower > 0.f ? 0.f : FMath::SmoothStep(0.24f, 0.45f, Bolt) * (1.f - FMath::SmoothStep(1.09f, 1.34f, Bolt));
	// The machine gun's handle is racked with the same hand, last thing in its reload
	const float Belt = Character->GetOwnReload() >= 0.f ? Character->GetOwnReload() : LedLoad;
	const bool bBeltRack = Belt >= 0.f && Weapon->LoadsBelt();
	if (bBeltRack) BoltHand = FMath::SmoothStep(0.84f, 0.88f, Belt) * (1.f - FMath::SmoothStep(0.945f, 0.99f, Belt));
	if (BoltHand > 0.f)
	{
		const float Pulled = FMath::SmoothStep(0.57f, 0.73f, Bolt) * (1.f - FMath::SmoothStep(0.81f, 0.96f, Bolt));
		Offset += FVector(3.5f - 1.6f * Pulled, -1.2f, 0.6f - 0.8f * Pulled) * BoltHand * Loose;
		Turned += FRotator(3.f + 2.5f * Pulled, -4.f, -13.f + 3.f * Pulled) * BoltHand * Loose;
	}
	if (bBeltRack && HasRealHands() && FInspectMoves::FindRack(*Weapon)) BoltHand = 0.f;   // its hand has keys of its own (InspectMoves.inl)

	// Laying in a belt: the left hand's work goes through the gun. It is held in one hand, so it follows on springs and swings past a little
	struct FBeat { float At; FVector Move; FVector Turn; };   // share of the reload; cm forward, right, up; pitch, yaw, roll
	static const FBeat Beats[] = {
		{ 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) },
		{ 0.045f, FVector(2.5, -1.8, -1.6), FVector(2., -2., 7.) },       // a short dip before it comes up
		{ 0.10f, FVector(8.5, -5.5, 0.8), FVector(8., -8., 17.) },        // open side to the eyes
		{ 0.18f, FVector(8., -5., 2.8), FVector(13., -7., 13.) },         // lifted along with the cover
		{ 0.25f, FVector(9., -6., 1.), FVector(7., -9., 22.) },
		{ 0.30f, FVector(9., -6.8, -1.2), FVector(3., -10., 27.) },       // the box tears at it
		{ 0.355f, FVector(8.5, -4.8, 2.4), FVector(11., -6.5, 18.) },     // lighter now: springs up
		{ 0.45f, FVector(10., -6., 1.2), FVector(7., -10., 23.) },        // a look inside
		{ 0.565f, FVector(9., -6.2, 0.4), FVector(5., -9., 25.) },        // meets the new box
		{ 0.60f, FVector(8.6, -5., 3.), FVector(11., -7., 17.) },
		{ 0.632f, FVector(8.8, -5.4, 2.6), FVector(10., -8., 19.) },
		{ 0.69f, FVector(10.5, -6.6, 1.4), FVector(6., -11., 26.) },      // held still for the belt
		{ 0.765f, FVector(10., -6.2, 1.), FVector(8., -10., 23.) },
		{ 0.80f, FVector(9., -5.6, 2.2), FVector(10., -8., 18.) },
		{ 0.83f, FVector(9.5, -5.4, -1.4), FVector(1., -7., 20.) },       // under the slam
		{ 0.872f, FVector(6.5, -3.2, 1.), FVector(8., -4., 3.) },         // rolled over to the other hand
		{ 0.917f, FVector(2.8, -1.2, 0.6), FVector(10., -1., -9.) },      // back with the handle
		{ 0.943f, FVector(6.2, -1.8, 0.), FVector(2., -2., -3.) },        // and forward as it snaps home
		{ 1.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	// The pistol comes up in front of the eyes, open side in; quicker hands, so shorter swings
	static const FBeat PistolBeats[] = {
		{ 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) },
		{ 0.05f, FVector(-1., -1., -1.), FVector(3., 0., 8.) },
		{ 0.15f, FVector(1., -4.5, 5.), FVector(17., -6., 24.) },         // up, the magazine falls out
		{ 0.23f, FVector(1.6, -5.3, 4.7), FVector(11., -9., 31.) },       // lighter, sinks and shows the empty well
		{ 0.32f, FVector(1.4, -4.8, 5.7), FVector(15.5, -7., 26.) },
		{ 0.43f, FVector(1.5, -5., 4.6), FVector(15., -8., 25.) },        // meets the new one
		{ 0.485f, FVector(0.8, -4.4, 7.4), FVector(22., -5., 17.) },      // slapped home
		{ 0.57f, FVector(5., -4., 3.4), FVector(4., -16., -24.) },
		{ 0.655f, FVector(10., -2.6, 3.), FVector(-2., -28., -62.) },     // rolled right over to the other hand, the port up to the eyes
		{ 0.745f, FVector(13.5, -1.6, 3.4), FVector(-4., -27., -66.) },   // pushed forward out of the slide
		{ 0.79f, FVector(8.5, -2.2, 1.6), FVector(-9., -20., -46.) },     // it slams shut
		{ 0.90f, FVector(-0.4, -0.6, -0.6), FVector(2., -1., 0.) },
		{ 1.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	// Shells: belly up to the eyes and pressed down by every push. From .389 to .722 it goes round again, so it is the same at both ends
	static const FBeat ShellBeats[] = {
		{ 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) },
		{ 0.05f, FVector(-0.6, 0.2, -1.2), FVector(-2., 0., 4.) },
		{ 0.17f, FVector(3.8, -3.6, 4.), FVector(12., -9., 46.) },
		{ 0.30f, FVector(4.2, -4., 3.4), FVector(11., -10., 52.) },      // meets the shell
		{ 0.34f, FVector(3.8, -3.9, 2.9), FVector(9.5, -10., 53.) },     // leans against the push
		{ 0.389f, FVector(5.4, -3.8, 5.), FVector(15., -9., 49.) },      // pushed in: up and forward with the thumb
		{ 0.47f, FVector(3.8, -3.7, 3.4), FVector(11., -9., 48.) },
		{ 0.56f, FVector(3.9, -3.9, 3.8), FVector(12., -10., 50.) },
		{ 0.633f, FVector(4.2, -4., 3.4), FVector(11., -10., 52.) },
		{ 0.673f, FVector(3.8, -3.9, 2.9), FVector(9.5, -10., 53.) },
		{ 0.722f, FVector(5.4, -3.8, 5.), FVector(15., -9., 49.) },
		{ 0.80f, FVector(2., -1.8, 2.4), FVector(8., -5., 11.) },
		{ 0.885f, FVector(-0.4, 0., -1.), FVector(-2.5, 0.5, -4.) },      // the hand is back on it and pulls it in
		{ 1.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	const bool bBelt = Weapon->LoadsBelt(), bShells = Weapon->LoadsShells();
	const FBeat* Beat = bBelt ? Beats : bShells ? ShellBeats : PistolBeats;
	const int32 BeatNum = bBelt ? UE_ARRAY_COUNT(Beats) : bShells ? UE_ARRAY_COUNT(ShellBeats) : UE_ARRAY_COUNT(PistolBeats);
	FVector WantAt = FVector::ZeroVector, WantTurn = FVector::ZeroVector;
	if (Belt >= 0.f)
	{
		int32 Next = 1;
		while (Next + 1 < BeatNum && Beat[Next].At <= Belt) ++Next;
		const FBeat& From = Beat[Next - 1];
		const FBeat& To = Beat[Next];
		const double T = FMath::SmoothStep(0., 1., double((Belt - From.At) / FMath::Max(To.At - From.At, 0.001f)));
		WantAt = FMath::Lerp(From.Move, To.Move, T);
		WantTurn = FMath::Lerp(From.Turn, To.Turn, T);
	}
	if (const FHandShapes::FWork* Work = WorkTime >= 0.f && Shapes ? Shapes->FindWork(GunName) : nullptr) {
		FHandShapes::BeatAt(*Work, WorkTime, bWorkEmpty, WantAt, WantTurn);
		// On its way back into the hold: what the last beat still holds goes at the same pace, so the gun turns one way only
		if (WorkTime >= Work->End() && Weapon->GetWeaponType() == EWeaponType::EWT_SniperRifle) WantTurn *= 1. - FMath::SmoothStep(0.f, 1.f, HoldAlpha);
	}
	else if (const FHandShapes::FWork* More = Belt >= 0.f && Shapes ? Shapes->FindWork(GunName) : nullptr)
	{
		// On top of the ones above, in shares of the reload
		FVector MoreAt = FVector::ZeroVector, MoreTurn = FVector::ZeroVector;
		FHandShapes::BeatAt(*More, Belt, false, MoreAt, MoreTurn);
		WantAt += MoreAt;
		WantTurn += MoreTurn;
	}
	const float Tube = Character->GetRocketLoad();
	if (Tube >= 0.f)
	{
		// The rocket: a dip before the tube comes up, heavier with the rocket on its lip, pushed back into the shoulder as it goes in
		static const FBeat TubeBeats[] = {
			{ 0.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) },
			{ 0.09f, FVector(-0.6, 0., -1.6), FVector(-3., 0., 3.) },
			{ 0.24f, FVector(0., 0., 0.8), FVector(1.5, 0., -1.) },
			{ 0.38f, FVector(0., 0., 0.), FVector(0., 0., 0.) },
			{ 0.50f, FVector(-0.4, 0.2, -1.), FVector(-2., 0.6, 1.) },
			{ 0.66f, FVector(-1.6, 0.4, -1.4), FVector(-1., 1.2, 1.5) },
			{ 0.72f, FVector(-2.4, 0.3, -0.6), FVector(2.5, 0.8, 0.) },
			{ 0.82f, FVector(0.3, 0., 0.4), FVector(1., 0., -1.) },
			{ 1.00f, FVector(-0.8, 0., -1.2), FVector(-2., 0., 1.) } };
		int32 Next = 1;
		while (Next + 1 < (int32)UE_ARRAY_COUNT(TubeBeats) && TubeBeats[Next].At <= Tube) ++Next;
		const FBeat& From = TubeBeats[Next - 1];
		const FBeat& To = TubeBeats[Next];
		const double T = FMath::SmoothStep(0., 1., double((Tube - From.At) / (To.At - From.At)));
		WantAt = FMath::Lerp(From.Move, To.Move, T);
		WantTurn = FMath::Lerp(From.Turn, To.Turn, T);
	}
	// Looking it over: the same springs, softer
	const bool bLook = Belt < 0.f && Character->GetInspect(WantAt, WantTurn);
	InspectHeld = FMath::FInterpConstantTo(InspectHeld, bLook ? 1.f : 0.f, DeltaTime, bLook ? 6.f : 2.5f);
	const FHandShapes::FWork* Hand = WorkTime >= 0.f && Shapes ? Shapes->FindWork(GunName) : nullptr;
	BeltSway = FMath::FInterpConstantTo(BeltSway, Belt >= 0.f && Belt < 0.93f ? 1.f : Hand && WorkTime > 0.2f && WorkTime < Hand->End() - 0.3f ? 0.8f : 0.f, DeltaTime, 3.5f);
	// Its weight. On one hand it sinks, muzzle first, and a little less while the magazine is out
	const double Heft = Weapon->GetHeft();
	{
		double OneHand = 0.;
		if (Hand) OneHand = FMath::SmoothStep(0.06f, 0.24f, WorkTime) * (1.f - FMath::SmoothStep(Hand->End() - 0.3f, Hand->End() - 0.05f, WorkTime)) * (WorkTime > Hand->Out && WorkTime < Hand->In ? 0.7 : 1.);
		else if (Belt >= 0.f) OneHand = FMath::SmoothStep(0.03f, 0.10f, Belt) * (1.f - FMath::SmoothStep(0.86f, 0.96f, Belt));
		else if (bLook) OneHand = 0.6;
		WantAt.Z -= 0.75 * Heft * OneHand;
		WantTurn.X -= 1.9 * Heft * OneHand;
		WantTurn.Z += 0.9 * Heft * OneHand;
	}
	const double Slow = FMath::Pow(Heft, bBelt ? -0.12 : -0.3), Behind = 0.62 * Heft;
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 1.f / 240.f)
	{
		const float Dt = FMath::Min(Left, 1.f / 240.f);
		const double Quick = (bBelt || bLook ? 1. : bShells ? 1.25 : 1.55) * Slow;
		const FVector Push = 260. * Quick * Quick * (WantAt - BeltAt) - 20. * Quick * BeltSpeed;
		BeltSpeed += Push * Dt;
		BeltAt += BeltSpeed * Dt;
		// Most of it lies ahead of the hand: lifted, the muzzle stays behind, and stopped it goes on for a moment
		const FVector Drag = FVector(-Push.Z, -Push.Y, 0.3 * Push.Y).BoundToCube(1400.) * Behind;
		BeltTurnSpeed += (230. * Quick * Quick * (WantTurn - BeltTurn) - 17. * Quick * BeltTurnSpeed + Drag) * Dt;
		BeltTurn += BeltTurnSpeed * Dt;
	}
	const double Shown = Belt >= 0.f ? 1. : 1. - AimAlpha;   // aimed in the middle of a look: the sights are on at once
	Offset += BeltAt * Shown;
	Turned += FRotator(BeltTurn.X, BeltTurn.Y, BeltTurn.Z) * Shown;
	if (BeltSway > 0.f)
	{
		// One hand cannot hold it still: small drift, and it swings behind every side step and dips with every footfall
		auto Drift = [Time](float Speed, float Seed) { return FMath::PerlinNoise1D(Time * Speed + Seed) * FirstPersonRig::BeltDrift; };
		Offset += FVector(Drift(0.9f, 3.f) * 0.5f, Drift(1.3f, 17.f) * 0.8f, Drift(1.6f, 41.f) * 0.7f) * BeltSway;
		Turned += FRotator(Drift(1.4f, 59.f) * 2.f, Drift(1.1f, 73.f) * 1.8f, Drift(1.2f, 97.f) * 2.8f) * BeltSway;
		Offset += FVector(-MoveLag.X * 1.8f, -MoveLag.Y * 3.2f, -FMath::Abs(MoveLag.Y) * 0.8f) * BeltSway;
		Turned += FRotator(-MoveLag.X * 3.f, -MoveLag.Y * 4.5f, MoveLag.Y * 9.f) * BeltSway;
		Offset += FVector(0.f, Step * 0.9f, -Fall * 0.7f) * BobAmount * BeltSway;
		Turned += FRotator(-Fall * 1.4f, 0.f, Step * 2.6f) * BobAmount * BeltSway;
	}

	// The work goes through the shoulders into the head: it nods with every push, less than a degree. The gun hangs on the eyes, so only the world moves
	{
		HeadFrame = GFrameCounter;
		HeadOn = FMath::FInterpConstantTo(HeadOn, (Belt >= 0.f || Hand || bLook) && AimAlpha <= 0.f ? 1.f : 0.f, DeltaTime, AimAlpha > 0.f ? 12.f : 4.f);
		const FVector Nod(BeltTurn.X * 0.022 + BeltSpeed.Z * 0.011, BeltTurn.Y * 0.014 + BeltSpeed.Y * 0.005, BeltTurn.Z * 0.012 + BeltTurnSpeed.Z * 0.0012);
		Head += (Nod.BoundToCube(0.7) - Head) * (1. - FMath::Exp(-11. * DeltaTime));
	}

	// Turn about the grip in camera axes
	FTransform Out(Turned.Quaternion() * Gun.GetRotation(), Gun.GetLocation() + Offset);
	// Leaning: the gun trails the head's roll and catches up. Round the line of sight, so aimed sights stay on the point
	const FQuat Trail = FRotator(0.f, 0.f, -Character->GetLeanSpeed() * FMath::Lerp(1.5f, 0.8f, AimAlpha)).Quaternion();
	Out.SetRotation(Trail * Out.GetRotation());
	Out.SetLocation(Trail.RotateVector(Out.GetLocation()) - FVector(0.f, Character->GetLeanSpeed() * 0.12f * Loose, 0.f));
	return Out;
}

void UFirstPersonRigComponent::CheckArms(AShooterCharacter* Character)
{
	USkeletalMeshComponent* Body = Character->GetMesh();
	if (Arms.Copy.IsValid() && ArmsLook.Get() != Character->GetFirstPersonArms())
	{
		// Another team's skin
		Arms.Copy->DestroyComponent();
		Arms = {};
		if (Trunk.IsValid()) Trunk->DestroyComponent();
		Trunk = nullptr;
	}
	if (!Arms.Copy.IsValid())
	{
		ArmsLook = Character->GetFirstPersonArms();
		UPoseableMeshComponent* New = NewObject<UPoseableMeshComponent>(Character, NAME_None, RF_Transient);
		New->SetSkinnedAssetAndUpdate(Character->GetFirstPersonArms());
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		FinishCopy(New, Body);
		Arms = { Body, New };
	}
}

void UFirstPersonRigComponent::TickGloves(const AShooterCharacter* Character)
{
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	const FName Want = Copy && Character->IsPlayerControlled() ? FGloves::Worn(Character) : NAME_None;
	if (Gloves && (Want != GlovesFor || Copy == nullptr || Gloves->BoneSpaceTransforms.Num() != Copy->BoneSpaceTransforms.Num()))
	{
		Gloves->DestroyComponent();
		Gloves = nullptr;
	}
	if (Copy == nullptr) return;
	if (Gloves == nullptr && !Want.IsNone() && Want != GlovesFor)
	{
		UMaterialInterface* Look = nullptr;
		if (USkeletalMesh* Shape = FGloves::Load(Want, Look))
		{
			UPoseableMeshComponent* New = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			New->SetSkinnedAssetAndUpdate(Shape);
			FinishCopy(New, Character->GetMesh());
			Owned.Remove(New);   // it goes with the arms, never by itself
			for (int32 i = 0; i < New->GetNumMaterials(); ++i) New->SetMaterial(i, Look);
			Look->SetForceMipLevelsToBeResident(true, false, 20.f);   // right in front of the eyes: sharp at once
			Gloves = New;
		}
	}
	GlovesFor = Want;
	// The soldier's own gloves make room
	if (const int32 Hand = Copy->GetMaterialIndex(TEXT("Hand")); Hand != INDEX_NONE && Copy->IsMaterialSectionShown(Hand, 0) != (Gloves == nullptr)) Copy->ShowMaterialSection(Hand, INDEX_NONE, Gloves == nullptr, 0);
	if (Gloves == nullptr) return;
	const bool bSeen = Copy->IsVisible();
	if (Gloves->IsVisible() != bSeen) Gloves->SetVisibility(bSeen);
	if (!bSeen) return;
	if (Gloves->bOwnerNoSee != Copy->bOwnerNoSee) Gloves->SetOwnerNoSee(Copy->bOwnerNoSee);
	if (Gloves->FirstPersonPrimitiveType != Copy->FirstPersonPrimitiveType) Gloves->SetFirstPersonPrimitiveType(Copy->FirstPersonPrimitiveType);
	if (Gloves->BoundsScale != Copy->BoundsScale) Gloves->SetBoundsScale(Copy->BoundsScale);
	Gloves->SetWorldTransform(Copy->GetComponentTransform());
	Gloves->BoneSpaceTransforms = Copy->BoneSpaceTransforms;
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> CVarLate(TEXT("gun.GloveLate"), 0, TEXT("1: as it once was, a picture behind the arms, for comparing. 2: right, and measured too"));
	if (const int32 Late = CVarLate.GetValueOnGameThread(); Late > 0)
	{
		if (Late == 1) Gloves->MarkRefreshTransformDirty(); else Gloves->RefreshBoneTransforms();
		double Off = 0.;
		const TArray<FTransform>& Mine = Gloves->GetComponentSpaceTransforms();
		const TArray<FTransform>& Theirs = Copy->GetComponentSpaceTransforms();
		for (int32 Bone = 0; Bone < FMath::Min(Mine.Num(), Theirs.Num()); ++Bone) Off = FMath::Max(Off, FVector::Dist(Mine[Bone].GetLocation(), Theirs[Bone].GetLocation()));
		UE_LOG(LogTemp, Display, TEXT("[Glove] behind %.3f cm"), Off);
		return;
	}
#endif
	Gloves->RefreshBoneTransforms();   // at once, as the arms do. Only marked for later it was a picture behind them, and the hands shook in every reload
}

void UFirstPersonRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	using namespace FirstPersonRig;

	AShooterCharacter* Character = GetCharacter();
	if (Character == nullptr) return;
	if (HeadFrame + 1 < GFrameCounter) Head *= FMath::Exp(-11. * DeltaTime);   // no gun in the hands
	ON_SCOPE_EXIT { TickOwnBody(Character); TickOwnShadow(Character); TickGloves(Character); };
	const APlayerController* PC = Cast<APlayerController>(Character->GetController());
	if (PC == nullptr || !PC->IsLocalController() || PC->PlayerCameraManager == nullptr || !IsAvailable())
	{
		SetShowing(false);
		return;
	}

	if (TickKnife(Character, PC, DeltaTime)) return;

	AWeapon* Weapon = Character->GetCombat() ? Character->GetCombat()->GetHudEquippedWeapon() : nullptr;
	// The swap makes the new gun the equipped one at once, while it is still on the back: show what is really in the hand
	const bool bSwapping = Character->IsPlayingSwap();
	const FName HandSocket(TEXT("RightHandSocket"));
	if (bSwapping && Weapon && Weapon->GetAttachParentSocketName() != HandSocket)
	{
		AWeapon* Old = Character->GetCombat()->GetHudSecondaryWeapon();
		if (Old && Old->GetAttachParentSocketName() == HandSocket) Weapon = Old;
	}
	const bool bGoingAway = bSwapping && Weapon != Character->GetCombat()->GetHudEquippedWeapon();
	const bool bInHand = Weapon && Weapon->GetWeaponMesh() && Weapon->GetWeaponMesh()->IsVisible() && Weapon->GetAttachParentActor() == Character;
	// Over the shoulder the scope is looked through as well. The gun was at the shoulder there: it does not come up from below once more
	const bool bWasShowing = bShowing;
	SetShowing((Character->IsInFirstPersonView() || Character->IsScoped()) && !Character->IsElimed() && !Character->IsOnLadderState() && !Character->IsClimbing() && !Character->IsUsingBomb() && bInHand);
	// Hands were busy without the gun: it comes back up from below
	const bool bAtOnce = bShowing && !bWasShowing && Character->IsOverShoulder();
	if (bAtOnce) { bComesUp = false; AimAlpha = 0.5f; }
	const bool bBusy = Character->IsUsingBomb() || Character->IsOnLadderState() || Character->IsClimbing();
	if (bBusy) bComesUp = true;
	else if (bShowing && bComesUp) { SwapLower = 1.f; bComesUp = false; return; }   // the camera is not set up for it before the next picture
	if (!bShowing) return;

	USkeletalMeshComponent* Body = Character->GetMesh();
	CheckArms(Character);
	if (!Grenade.Copy.IsValid() && Character->GetAttachedGernade()) Grenade = { Character->GetAttachedGernade(), MakeCopy(Character->GetAttachedGernade()) };
	// Frag, smoke or flash
	if (UStaticMeshComponent* Shown = Cast<UStaticMeshComponent>(Grenade.Copy.Get()); Shown && Character->GetAttachedGernade() && Shown->GetStaticMesh() != Character->GetAttachedGernade()->GetStaticMesh())
	{
		Shown->SetStaticMesh(Character->GetAttachedGernade()->GetStaticMesh());
		Shown->SetMaterial(0, Character->GetAttachedGernade()->GetMaterial(0));
	}
	if (GunFor.Get() != Weapon)
	{
		RebuildGun(Weapon);
		SwapLower = bAtOnce ? 0.f : 1.f;
	}
	const bool bDown = bGoingAway;
	const float LowerWas = SwapLower;
	SwapLower = FMath::FInterpConstantTo(SwapLower, bDown ? 1.f : 0.f, DeltaTime, bDown ? 3.2f : 3.0f);
	if (LowerWas >= 0.3f && SwapLower < 0.3f)
	{
		// Brought up it has way on it: a little too high, then it settles in the hands
		BeltSpeed.Z += 15. * Weapon->GetHeft();
		BeltTurnSpeed += FVector(24., 0., -10.) * Weapon->GetHeft();
	}
	// Hands at work jerk the gun about: the sling flew up in front of the eyes
	SetStrapSwing(Weapon, bSwapping || SwapLower > 0.f || Character->IsPlayingHandsAction() ? 0.f : 1.f);

	const FMinimalViewInfo POV = FOwnShadow::EyeOf(*PC, *Character);
	// All of it is placed for an eye a little further ahead
	const FTransform Camera(POV.Rotation, POV.Location + POV.Rotation.Vector() * GetFurtherAway());
	const FTransform RealGun = Rigid(Weapon->GetWeaponMesh()->GetComponentTransform());
	const FTransform Chest = Rigid(Body->GetSocketTransform(TEXT("spine_03")));

	// Normal hold: the gun decides where everything goes. Reload, swap, throw: the chest does, so the hands' work is visible.
	TickWork(DeltaTime);
	const FTransform Hold = ComputeGunView(Weapon, DeltaTime);
	bool bAction = Character->IsPlayingHandsAction() && !bSwapping;
#if !UE_BUILD_SHIPPING
	if ((HeldWork >= 0.f && WorkTime >= 0.f) || (AShooterCharacter::HeldLoad >= 0.f && !Weapon->LoadsBelt() && (Weapon->HasOwnReload() || IsRocket()))) bAction = true;
#endif
	// The sniper rifle is long and heavy: after its reload it comes down slowly, unless it is wanted at once
	const bool bHeavy = Weapon->GetWeaponType() == EWeaponType::EWT_SniperRifle && WorkTime >= 0.f && AimAlpha <= 0.f && SprintAlpha <= 0.f && Weapon->GetBoltAge() < 0.f;
	HoldAlpha = bHasChestView ? FMath::FInterpConstantTo(HoldAlpha, bAction ? 0.f : 1.f, DeltaTime, bAction ? 8.f : bHeavy ? 2.6f : 5.f) : 1.f;
	FTransform GunView = Hold;
	// Throwing: the left hand keeps its grip and lowers the gun, the right one has the grenade
	const bool bReloading = Character->GetCombatState() == ECombatState::ECS_Reloading;
	// Not known yet (just spawned, or this gun never held still): the gun stays in the left hand as the animation has it, instead of floating
	ThrowGun = FMath::FInterpConstantTo(ThrowGun, bAction && !bReloading && bLeftHoldKnown && Weapon->GetAttachParentSocketName() != HandSocket ? 1.f : 0.f, DeltaTime, 5.f);
	if (HoldAlpha < 1.f)
	{
		const FTransform ActionShift = Chest.Inverse() * ChestView * Camera;
		FTransform Action = (RealGun * ActionShift).GetRelativeTransform(Camera);
		// The third-person reload and swap drop the gun below the view: muzzle up and rolled over, so the magazine well and the working hand are in view
		if (Weapon->GetAttachParentSocketName() == HandSocket && (ThrowGun <= 0.f || bReloading))
		{
			FTransform Work = Hold;
			// The last shell is in: level again by the time the hand is back on the wood. Left to the way back into the hold, it lay on its other side for a moment and sank out of the picture
			const float Shells = Weapon->LoadsShells() ? Character->GetOwnReload() : 0.f;
			const float Tipped = Shells < 0.f ? 0.f : 1.f - FMath::SmoothStep(0.735f, 0.87f, Shells);
			Work.AddToTranslation(FVector(11.f, -1.f, 0.f) * Tipped);
			Work.SetRotation((FRotator(16.f, 8.f, 34.f) * Tipped).Quaternion() * Hold.GetRotation());
			const FTransform Raw = Action;
			// The sniper rifle without that rest of the third-person clip: rolled over for its bolt it came past half a turn away from it, and the blend went round the other side from one frame to the next
			Action.Blend(Raw, Work, Weapon->GetWeaponType() == EWeaponType::EWT_SniperRifle ? 1.f : FMath::Lerp(1.f, 0.85f, Tipped));
			const float Load = Character->GetRocketLoad();
			// A tube this heavy doesn't jump: it takes its time up to the eyes and back onto the shoulder, and from where the reload lets go of it the rest of the way
			if (Load >= 0.f)
			{
				Action.Blend(Hold, GetRocketWork(), FMath::SmoothStep(0.f, 0.26f, Load) * (1.f - FMath::SmoothStep(0.74f, 1.f, Load)));
				RocketLeft = Action.GetRelativeTransform(Hold);
				bRocketLeft = true;
			}
			else if (bRocketLeft && IsRocket()) Action = RocketLeft * Hold;
		}
		else
		{
			// Grenade: the wind-up is behind the head, so a held grenade is brought into view; on release the arm swings through for real
			const bool bHeld = Character->GetCombat()->IsHoldingGrenade();
			ThrowView = FMath::FInterpTo(ThrowView, bHeld ? 1.f : 0.f, DeltaTime, bHeld ? 10.f : 14.f);
			const FVector Hand = Camera.InverseTransformPositionNoScale(ActionShift.TransformPositionNoScale(Body->GetSocketLocation(TEXT("hand_r"))));
			Action.AddToTranslation((FVector(40.f, 15.f, -9.f) - Hand) * ThrowView);
		}
		GunView.Blend(Action, Hold, FMath::SmoothStep(0.f, 1.f, HoldAlpha));
	}
	else
	{
		ThrowView = 0.f;
		bRocketLeft = false;
	}
	Shift = RealGun.Inverse() * GunView * Camera;
	GunViewNow = GunView;
	FTransform GunShift = Shift;
	if (ThrowGun > 0.f)
	{
		FTransform Lowered = Hold;
		// Short guns tip up beside the view. A long barrel tipped up lay right across the throw line: it goes down and away to the left instead
		const EWeaponType Kind = Weapon->GetWeaponType();
		const bool bShort = Kind == EWeaponType::EWT_Pistol || Kind == EWeaponType::EWT_SMG;
		Lowered.AddToTranslation(bShort ? FVector(-3.f, -15.f, -14.f) : FVector(-3.f, -18.f, -21.f));
		Lowered.SetRotation((bShort ? FRotator(20.f, 14.f, -18.f) : FRotator(-10.f, -16.f, -20.f)).Quaternion() * Hold.GetRotation());
		FTransform Now;
		Now.Blend(bReloading ? GunView : Hold, Lowered, FMath::SmoothStep(0.f, 1.f, ThrowGun));
		GunOnScreen = Now * Camera;
		GunShift = RealGun.Inverse() * GunOnScreen;
	}
	if (!bAction && HoldAlpha >= 1.f && AimAlpha < 0.05f && SprintAlpha < 0.05f)
	{
		ChestView = (Chest * Shift).GetRelativeTransform(Camera);
		bHasChestView = true;
	}

	auto Place = [this](const FCopy& Part, bool bVisible)
	{
		UMeshComponent* Source = Part.Source.Get();
		UMeshComponent* Copy = Part.Copy.Get();
		if (Copy == nullptr) return;
		bVisible = bVisible && Source != nullptr;
		if (Copy->IsVisible() != bVisible) Copy->SetVisibility(bVisible);
		// Camera switching hides every extra mesh on the character from its owner; these are exactly the ones to show
		if (Copy->bOwnerNoSee) Copy->SetOwnerNoSee(false);
		if (bVisible) Copy->SetWorldTransform(Move(Source->GetComponentTransform(), Shift));
	};
	// Eye at the scope: the HUD draws what is seen in it, gun and hands are out of the way (gone while its picture is still dark)
	const bool bAtScope = Weapon->bThroughScope && GetSightAlpha() > 0.3f;
	TakeFlash(Weapon);
	Place(Arms, !bAtScope);
	PoseArms(Camera);
	if (UMeshComponent* Copy = Arms.Copy.Get())
	{
		if (UMaterialInterface* Sleeves = Character->GetFirstPersonClothes(); Copy->GetMaterial(0) != Sleeves) Copy->SetMaterial(0, Sleeves); // team colours
	}
	Place(Grenade, Grenade.Source.IsValid() && Grenade.Source->IsVisible());
	if (UStaticMeshComponent* Frag = Cast<UStaticMeshComponent>(Grenade.Copy.Get()); Frag && Frag->IsVisible() && bGrenadeHeld)
		Frag->AddWorldOffset(Shift.TransformPositionNoScale(GrenadeAt) - Frag->GetComponentTransform().TransformPosition(Frag->GetStaticMesh()->GetBounds().Origin));
	const bool bMagOut = MagGun.IsValid() && MagInHand > 0.f;
	const bool bPulled = PoseLookGun() && !bMagOut;
	const FName MagBoneName = bMagOut ? Weapon->GetWeaponMesh()->GetBoneName(MagBone) : NAME_None;
	for (const FCopy& Part : GunParts)
	{
		Place(Part, !bAtScope && Part.Source.IsValid() && Part.Source->IsVisible() && !Part.Source->bHiddenInGame && !((bMagOut || bPulled) && Part.Source.Get() == Weapon->GetWeaponMesh()));
		if (ThrowGun > 0.f && Part.Copy.IsValid() && Part.Copy->IsVisible()) Part.Copy->SetWorldTransform(Move(Part.Source->GetComponentTransform(), GunShift));
		if (bMagOut && Part.Copy.IsValid() && Part.Copy->IsVisible() && !MagBoneName.IsNone() && Part.Source->GetAttachSocketName() == MagBoneName)
		{
			FTransform At = Part.Source->GetComponentTransform();
			if (bWorkPosed)
			{
				const FTransform Gun = FirstPersonRig::Rigid(Weapon->GetWeaponMesh()->GetComponentTransform());
				At = FirstPersonRig::Move(At, Gun.Inverse() * MagWay * Gun);
			}
			else At.AddToTranslation(Weapon->GetWeaponMesh()->GetComponentTransform().TransformVector(MagMoved));
			Part.Copy->SetWorldTransform(Move(FTransform(At), Shift));
		}
		// What sits on the slide goes back with it
		if (bPulled && Part.Copy.IsValid() && Part.Copy->IsVisible() && Part.Source->GetAttachSocketName() == LookHands->Part)
		{
			FTransform At = Part.Source->GetComponentTransform();
			At.AddToTranslation(Weapon->GetWeaponMesh()->GetComponentTransform().TransformVector(FVector(0., -LookHands->Back, 0.)));
			Part.Copy->SetWorldTransform(FirstPersonRig::Move(At, Shift));
		}
		if (UStaticMeshComponent* Charm = Part.Source.IsValid() && Part.Source->ComponentHasTag(UCharmSwing::Tag) ? Cast<UStaticMeshComponent>(Part.Copy.Get()) : nullptr)
		{
			// It hangs from the gun as it is on the screen: that one is turned by the view, kicked and swayed
			if (!Charm->IsVisible()) { CharmOnScreen.Reset(); continue; }
			const FTransform Rest = Move(UCharmSwing::RestOf(*CastChecked<UStaticMeshComponent>(Part.Source.Get())), ThrowGun > 0.f ? GunShift : Shift);
			Charm->SetWorldRotation(CharmOnScreen.Step(Rest, *Charm, DeltaTime));
		}
	}
	if (MagGun.IsValid()) Place(FCopy{ Weapon->GetWeaponMesh(), MagGun.Get() }, bMagOut && !bAtScope);   // the hand is still on its way back from the reload when the eye is at the scope again
	if (LookGun.IsValid()) Place(FCopy{ Weapon->GetWeaponMesh(), LookGun.Get() }, bPulled && !bAtScope);
	if (UStaticMeshComponent* Round = Shell.Get())
	{
		if (const bool bShown = ShellIn > 0.f && !bAtScope; Round->IsVisible() != bShown) Round->SetVisibility(bShown);
		if (Round->bOwnerNoSee) Round->SetOwnerNoSee(false);
		if (ShellIn > 0.f) Round->SetWorldTransform(FirstPersonRig::Move(ShellAt, Shift));
	}
#if !UE_BUILD_SHIPPING
	// -ScopeTrace: every picture round a reload with the sniper, and all that the player's own eye could see of soldier and gun
	static const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("ScopeTrace"));
	if (bAtScope || (bTrace && Weapon->bThroughScope && Character->IsAiming()))
	{
		FString Seen;
		TArray<AActor*> Those = { Character };
		Character->GetAttachedActors(Those, false, true);
		for (const AActor* One : Those) One->ForEachComponent<UMeshComponent>(false, [&](const UMeshComponent* Part)
		{
			if (Part->IsVisible() && !Part->bHiddenInGame && !One->IsHidden() && !Part->bOwnerNoSee && Part != Grenade.Copy.Get()) Seen += TEXT(" ") + One->GetName() + TEXT(".") + Part->GetName();
		});
		static double Told = 0.;
		if (bTrace || (!Seen.IsEmpty() && FPlatformTime::Seconds() > Told))
		{
			Told = FPlatformTime::Seconds() + 0.2;
			UE_LOG(LogTemp, Warning, TEXT("[Rig] %s sight %.2f aim %.2f hold %.2f swap %.2f work %.2f own %.2f state %d scoped %d mag %d:%s"), bAtScope ? TEXT("SCOPE") : TEXT("gun"), GetSightAlpha(), AimAlpha, HoldAlpha, SwapLower, WorkTime, Character->GetOwnReload(), (int32)Character->GetCombatState(), Character->IsScoped(), bMagOut, *Seen);
		}
	}
#endif
}

void UFirstPersonRigComponent::KnifeMet(bool bBody, bool bStab) { if (KnifeHands && bKnife) KnifeHands->Met(bBody, bStab); }
float UFirstPersonRigComponent::GetKnifeWrist() const { return KnifeHands && bKnife ? KnifeHands->WristWas : 0.f; }

void UFirstPersonRigComponent::TickOwnBody(AShooterCharacter* Character)
{
	const bool bOn = IsAvailable() && Character->IsLocallyControlled() && Character->IsPlayerControlled() && Character->IsInFirstPersonView() && !Character->IsScoped() && !Character->IsElimed()
		&& (Character->IsOnLadderState() || Character->IsClimbing() || Character->IsUsingBomb());
	if (!bOn)
	{
		if (!bOwnBody) return;
		bOwnBody = false;
		if (Trunk.IsValid()) Trunk->SetVisibility(false);
		if (Arms.Copy.IsValid()) { Arms.Copy->SetVisibility(false); Arms.Copy->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson); Arms.Copy->SetBoundsScale(4.f); }
		return;
	}
	bOwnBody = true;
	CheckArms(Character);
	USkeletalMeshComponent* Body = Character->GetMesh();
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	if (Copy == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return;
	if (!Trunk.IsValid() || Trunk->GetSkinnedAsset() != Character->GetFirstPersonBody())
	{
		if (Trunk.IsValid()) Trunk->DestroyComponent();
		UPoseableMeshComponent* New = NewObject<UPoseableMeshComponent>(Character, NAME_None, RF_Transient);
		New->SetSkinnedAssetAndUpdate(Character->GetFirstPersonBody());
		FinishCopy(New, Body);
		Trunk = New;
	}
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Pose = Body->GetComponentSpaceTransforms();
	if (Pose.Num() != Skeleton.GetNum()) return;
	auto Set = [&](UPoseableMeshComponent& To)
	{
		if (To.BoneSpaceTransforms.Num() != Pose.Num()) return;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			To.BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
		}
		// No head round the eyes, and one pair of forearms: the first person ones end at the elbow, the upper arms are the body's
		if (&To == Trunk.Get()) for (const TCHAR* Gone : { TEXT("neck_01"), TEXT("lowerarm_l"), TEXT("lowerarm_r") })
			if (const int32 Bone = Skeleton.FindBoneIndex(Gone); Bone != INDEX_NONE) To.BoneSpaceTransforms[Bone].SetScale3D(FVector(UE_KINDA_SMALL_NUMBER));
		To.RefreshBoneTransforms();
		To.SetWorldTransform(Body->GetComponentTransform());
		if (To.BoundsScale < 12.f) To.SetBoundsScale(12.f);   // it knows its place only from the rest pose: bent over the bomb the arms counted as behind the eyes and were not drawn
		To.SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::None);   // out in the world like the rungs and the bomb
		if (UMaterialInterface* Clothes = &To == Trunk.Get() ? Character->GetFirstPersonBodyClothes() : Character->GetFirstPersonClothes(); To.GetMaterial(0) != Clothes) To.SetMaterial(0, Clothes);   // team colours
		if (To.bOwnerNoSee) To.SetOwnerNoSee(false);
		if (!To.IsVisible()) To.SetVisibility(true);
	};
	const TArray<FTransform> Real = Pose;
	if (Character->IsClimbing() || Character->IsOnLadderState())
	{
		// Climbing swings the chest up in front of the eyes: a little further back it stays under them, the arms are where they were
		const FVector Back = Body->GetComponentTransform().InverseTransformVector(Character->GetActorForwardVector() * -16.f - FVector(0.f, 0.f, 6.f));
		const int32 UpperL = Skeleton.FindBoneIndex(TEXT("upperarm_l")), UpperR = Skeleton.FindBoneIndex(TEXT("upperarm_r"));
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
			if (Bone != UpperL && Bone != UpperR && !Skeleton.BoneIsChildOf(Bone, UpperL) && !Skeleton.BoneIsChildOf(Bone, UpperR)) Pose[Bone].AddToTranslation(Back);
	}
	Set(*Trunk);
	Pose = Real;
	if (HasRealHands())
	{
		// The sleeve turns with the glove, or it gapes at the wrist
		for (const TPair<const TCHAR*, const TCHAR*>& Arm : { TPair<const TCHAR*, const TCHAR*>(TEXT("lowerarm_l"), TEXT("hand_l")), TPair<const TCHAR*, const TCHAR*>(TEXT("lowerarm_r"), TEXT("hand_r")) })
		{
			const int32 Lower = Skeleton.FindBoneIndex(Arm.Key), Hand = Skeleton.FindBoneIndex(Arm.Value);
			if (Lower == INDEX_NONE || Hand == INDEX_NONE || Skeleton.GetParentIndex(Hand) != Lower) continue;
			const FVector Elbow = Pose[Lower].GetLocation();
			FQuat Swing, Twist;
			(Pose[Hand].GetRotation() * Skeleton.GetRefBonePose()[Hand].GetRotation().Inverse() * Pose[Lower].GetRotation().Inverse()).ToSwingTwist((Pose[Hand].GetLocation() - Elbow).GetSafeNormal(), Swing, Twist);
			const FTransform Roll(Twist, Elbow - Twist.RotateVector(Elbow));
			for (int32 Bone = Lower; Bone < Pose.Num(); ++Bone)
				if (Bone != Hand && !Skeleton.BoneIsChildOf(Bone, Hand) && (Bone == Lower || Skeleton.BoneIsChildOf(Bone, Lower))) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], Roll);
		}
		OwnFingers(Pose);
		if (!Shapes) Shapes = MakeShared<FHandShapes>();
		if (const FReferenceSkeleton* Own = OwnSkeleton())
		{
			const bool bBomb = Character->IsUsingBomb();   // one hand steadies the case, the other one types with a finger
			Shapes->Lay(Pose, *Own, 1, bBomb ? TEXT("steady") : TEXT("rung"), 1.f);
			Shapes->Lay(Pose, *Own, 0, bBomb ? TEXT("type") : TEXT("rung"), 1.f);
		}
	}
	Set(*Copy);
}

void UFirstPersonRigComponent::TickOwnShadow(AShooterCharacter* Character)
{
	USkeletalMeshComponent* Body = Character->GetMesh();
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	// Seen from outside, on a ladder and over the bomb the body is what moves in front of the eyes as well
	const APlayerController* PC = Cast<APlayerController>(Character->GetController());
	const bool bOn = FOwnShadow::Wanted() && PC && FOwnShadow::IsOwnEye(*PC, *Character) && Copy && Body && Body->bOwnerNoSee && Character->IsLocallyControlled() && Character->IsPlayerControlled() && Character->IsInFirstPersonView()
		&& !Character->IsElimed() && !bOwnBody && (bKnife || bShowing);
	if (!bOn)
	{
		if (OwnShadow) OwnShadow->Off();
		return;
	}
	TArray<UMeshComponent*> Parts;
	TArray<UPrimitiveComponent*> Real = { Body };
	if (UStaticMeshComponent* Frag = Character->GetAttachedGernade()) Real.Add(Frag);
	if (bKnife)
	{
		TArray<const UStaticMesh*> Knives;
		if (KnifeHands) for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : KnifeHands->Parts.Pieces) if (Piece.IsValid()) { Parts.Add(Piece.Get()); Knives.Add(Piece->GetStaticMesh()); }
		// The knife in the hand of the body
		Character->ForEachComponent<UStaticMeshComponent>(false, [&](UStaticMeshComponent* Each)
		{
			if (Each->bOwnerNoSee && !Each->bHiddenInGame && Knives.Contains(Each->GetStaticMesh())) Real.Add(Each);
		});
	}
	else
	{
		for (const TObjectPtr<UMeshComponent>& Each : Owned) if (Each && Each != Arms.Copy.Get() && Each != Trunk.Get()) Parts.Add(Each);
		if (AWeapon* Gun = GunFor.Get()) Gun->ForEachComponent<UMeshComponent>(false, [&](UMeshComponent* Each) { Real.Add(Each); });
	}
	if (!OwnShadow) OwnShadow = MakeShared<FOwnShadow>();
	OwnShadow->Tick(*Character, *Copy, Parts, Real, Character->IsScoped(), FOwnShadow::EyeOf(*PC, *Character).Location, bKnife ? 0.f : AimAlpha);
}

bool UFirstPersonRigComponent::TickKnife(AShooterCharacter* Character, const APlayerController* PC, float DeltaTime)
{
	const UKnifeComponent* Knife = Character->GetKnife();
	const bool bOut = Knife && Knife->IsOut();
	const bool bSeen = bOut && Character->IsInFirstPersonView() && !Character->IsElimed() && !Character->IsOnLadderState() && !Character->IsClimbing() && !Character->IsUsingBomb();
	if (!bSeen)
	{
		if (bKnife && KnifeHands) KnifeHands->Hide();
		if (bKnife && !bOut) bComesUp = true;   // the gun comes back up from below
		bKnife = false;
		if (bOut) SetShowing(false);
		return bOut;
	}
	SetShowing(true);
	CheckArms(Character);
	if (!KnifeHands)
	{
		KnifeHands = MakeShared<FKnifeHands>();
		// The clicks and turns inside a move, for the one who holds it
		KnifeHands->OnCue = [Holder = TWeakObjectPtr<AShooterCharacter>(Character)](FName Set, float Volume)
		{
			if (UKnifeComponent* Knife = Holder.IsValid() ? Holder->GetKnife() : nullptr) Knife->Hear(Set, 0.f, Volume);
		};
	}
	bKnife = true;
#if !UE_BUILD_SHIPPING
	// For comparing by hand: F8 goes through the versions of the knife moves in Saved/Knives/sets
	if (PC->WasInputKeyJustPressed(EKeys::F8))
	{
		TArray<FString> Found;
		IFileManager::Get().FindFiles(Found, *(FPaths::ProjectSavedDir() / TEXT("Knives/sets/*")), false, true);
		Found.Sort();
		Found.Insert(FString(), 0);
		const int32 Next = (Found.Find(FKnifeMoves::GetSet()) + 1) % Found.Num();
		FKnifeMoves::UseSet(Found[Next]);
		if (GEngine) GEngine->AddOnScreenDebugMessage(7741, 4.f, FColor::White, FString::Printf(TEXT("KNIFE VERSION: %s"), Found[Next].IsEmpty() ? TEXT("in the game") : *Found[Next]), true, FVector2D(1.6, 1.6));
	}
#endif
	AimAlpha = 0.f;
	for (const TObjectPtr<UMeshComponent>& Copy : Owned) if (Copy && Copy != Arms.Copy.Get() && Copy->IsVisible()) Copy->SetVisibility(false);
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	if (Copy == nullptr) return true;
	if (!Copy->IsVisible()) Copy->SetVisibility(true);
	if (Copy->bOwnerNoSee) Copy->SetOwnerNoSee(false);
	if (UMaterialInterface* Sleeves = Character->GetFirstPersonClothes(); Copy->GetMaterial(0) != Sleeves) Copy->SetMaterial(0, Sleeves);   // team colours
	const FMinimalViewInfo POV = FOwnShadow::EyeOf(*PC, *Character);
	KnifeHands->Tick(*Character, *Copy, *Knife, FTransform(POV.Rotation, POV.Location), DeltaTime, [](UStaticMeshComponent* Piece)
	{
		Piece->SetCastShadow(false);
		Piece->SetOnlyOwnerSee(true);
		Piece->SetBoundsScale(4.f);
		Piece->SetFirstPersonPrimitiveType(EFirstPersonPrimitiveType::FirstPerson);
	});
	for (const TWeakObjectPtr<UStaticMeshComponent>& Piece : KnifeHands->Parts.Pieces) if (Piece.IsValid() && Piece->bOwnerNoSee) Piece->SetOwnerNoSee(false);
	return true;
}

bool UFirstPersonRigComponent::IsOwnView() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return bShowing && Pawn && Pawn->IsLocallyControlled() && Pawn->IsPlayerControlled();
}

void UFirstPersonRigComponent::Flash(UParticleSystem* Look)
{
	const AWeapon* Weapon = GunFor.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (Look == nullptr || Weapon == nullptr || Weapon->GetWeaponMesh() == nullptr || Weapon->GetFlashShare() <= 0.f || Now - FlashTime < 0.03f) return;
	if (Weapon->bThroughScope && GetSightAlpha() > 0.3f) return;   // the gun is out of the picture
	FlashTime = Now;
	if (RifleFlash && Look->GetFName() == TEXT("P_AssaultRifle_MuzzleFlash")) Look = RifleFlash;
	FTransform At = ToScreenGun(Weapon->GetMuzzleTip());
	At.SetScale3D(FVector(Weapon->GetFlashShare() * FMath::Lerp(FlashSize * Weapon->FirstPersonFlash, FlashSizeAiming * Weapon->FirstPersonFlashAiming, AimAlpha)));
	FlashNow = UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), Look, At);
}

void UFirstPersonRigComponent::FlashOf(const UAnimationAsset* FireAnimation)
{
	const UAnimSequenceBase* Shot = Cast<UAnimSequenceBase>(FireAnimation);
	if (Shot == nullptr || !IsOwnView()) return;
	for (const FAnimNotifyEvent& Event : Shot->Notifies)
	{
		const UAnimNotify_PlayParticleEffect* Burst = Cast<UAnimNotify_PlayParticleEffect>(Event.Notify);
		if (Burst && Burst->PSTemplate && Burst->PSTemplate->GetName().Contains(TEXT("MuzzleFlash"))) { Flash(Burst->PSTemplate); return; }
	}
}

void UFirstPersonRigComponent::AddTrail(UParticleSystemComponent* Trail)
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now > TrailTime) Trails.Reset();   // a new shot: the smoke of the last one stays where it is
	TrailTime = Now;
	Trails.Add(Trail);
}

void UFirstPersonRigComponent::TakeFlash(const AWeapon* Weapon)
{
	if (!IsOwnView() || Weapon == nullptr || Weapon->GetWeaponMesh() == nullptr) return;
	const USkeletalMeshComponent* Gun = Weapon->GetWeaponMesh();
	const TArray<TObjectPtr<USceneComponent>> Children = Gun->GetAttachChildren();   // a copy: putting a flash out takes it off the gun
	for (USceneComponent* Child : Children)
	{
		UParticleSystemComponent* Fire = Cast<UParticleSystemComponent>(Child);
		if (Fire == nullptr || Fire->bOwnerNoSee || !Fire->IsActive() || Fire->Template == nullptr || !Fire->Template->GetName().Contains(TEXT("MuzzleFlash"))) continue;
		Fire->SetOwnerNoSee(true);
		Fire->DeactivateImmediate();   // its light would still show; the screen gun had its flash with the shot
	}
	if (Trails.Num() > 0)
	{
		const FVector Barrel = ToScreenGun(Weapon->GetMuzzleTip()).GetLocation();
		for (const TWeakObjectPtr<UParticleSystemComponent>& Trail : Trails) if (Trail.IsValid()) Trail->SetWorldLocation(Barrel);
		if (GetWorld()->GetTimeSeconds() - TrailTime > 0.12f) Trails.Reset();
	}
	// It stays on the barrel while the player runs and the gun kicks
	if (UParticleSystemComponent* Mine = FlashNow.Get())
	{
		const FTransform At = ToScreenGun(Weapon->GetMuzzleTip());
		Mine->SetWorldLocationAndRotation(At.GetLocation(), At.GetRotation());
	}
}

FTransform UFirstPersonRigComponent::ToScreenGun(const FTransform& RealGunPoint) const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	const APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!bShowing || PC == nullptr || PC->PlayerCameraManager == nullptr) return RealGunPoint;
	FTransform Point = FirstPersonRig::Move(RealGunPoint, Shift);
	// Effects are full size, so only the field of view part applies
	Point.SetLocation(PC->PlayerCameraManager->GetCameraCacheView().TransformWorldToFirstPerson(Point.GetLocation(), true));
	return Point;
}

void UFirstPersonRigComponent::ModifyView(FMinimalViewInfo& View) const
{
	const AShooterCharacter* Character = GetCharacter();
	if (Character && (Character->IsClimbing() || Character->IsUsingBomb())) View.PerspectiveNearClipPlane = 4.f;
	if (!bShowing) return;
	// Working the bolt behind the scope rocks the picture round the cross; the aim itself stays put
	if (const float Bolt = GunFor.IsValid() && AimAlpha > 0.f ? GunFor->GetBoltAge() : -1.f; Bolt > 0.f)
	{
		const float Pulled = FMath::SmoothStep(0.57f, 0.73f, Bolt) * (1.f - FMath::SmoothStep(0.81f, 0.96f, Bolt));
		const float Lifted = FMath::SmoothStep(0.44f, 0.56f, Bolt) * (1.f - FMath::SmoothStep(0.97f, 1.2f, Bolt));
		View.Rotation.Roll += (2.2f * Pulled - 0.8f * Lifted) * AimAlpha;
	}
	if (bKnife && KnifeHands) View.Rotation += KnifeHands->GetView();
	else View.Rotation += FRotator(Head.X, Head.Y, Head.Z) * HeadOn;
	View.bUseFirstPersonParameters = true;
	View.FirstPersonFOV = FMath::Lerp(FirstPersonRig::HipFov, GunFor.IsValid() ? SightNow.OwnFov : FirstPersonRig::AimFov, AimAlpha);
	View.FirstPersonScale = FirstPersonRig::Shrink;
	View.PerspectiveNearClipPlane = FirstPersonRig::NearPlane;
}
