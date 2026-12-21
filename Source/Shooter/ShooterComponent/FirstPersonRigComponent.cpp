#include "FirstPersonRigComponent.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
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
	constexpr float AimFov = 55.f;
	constexpr float BoltRoll = 52.f;     // degrees the hand turns over to take the bolt

	FTransform Rigid(const FTransform& T) { return FTransform(T.GetRotation().GetNormalized(), T.GetLocation()); }
	// Moves a (possibly scaled) component rigidly; the scale stays innermost, so nothing is skewed
	FTransform Move(const FTransform& T, const FTransform& RigidShift)
	{
		return FTransform(RigidShift.GetRotation() * T.GetRotation(), RigidShift.TransformPositionNoScale(T.GetLocation()), T.GetScale3D());
	}
}

TMap<TWeakObjectPtr<UClass>, TMap<int32, FTransform>>& UFirstPersonRigComponent::TypeHolds()
{
	static TMap<TWeakObjectPtr<UClass>, TMap<int32, FTransform>> Holds;   // for the whole game: the next life starts knowing them
	return Holds;
}

void UFirstPersonRigComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	if (GunFor.IsValid() && HeldHands.Num() > 0) TypeHolds().Add(GunFor->GetClass(), HeldHands);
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

float UFirstPersonRigComponent::GetSightAlpha() const
{
	return bShowing ? FMath::SmoothStep(0.85f, 0.99f, AimAlpha) * FMath::SmoothStep(0.8f, 1.f, HoldAlpha) * (1.f - FMath::SmoothStep(0.f, 0.2f, SwapLower)) : 0.f;
}

void UFirstPersonRigComponent::Jolt(float Strength)
{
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
	const double Lens = Glass.X * FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(FirstPersonRig::HipFov, Gun->FirstPersonAimFov, AimAlpha) * 0.5f));
	Middle = FVector2f(FVector2D(Glass.Y, -Glass.Z) / Lens);
	Half = Gun->OpticOpening / Lens;
	const FVector Up = GunViewNow.GetRotation().RotateVector(FVector::UpVector);
	Roll = FMath::Atan2(Up.Y, Up.Z);
	return true;
}

float UFirstPersonRigComponent::GetFurtherAway() const
{
	const bool bScope = GunFor.IsValid() && GunFor->bThroughScope;
	return FMath::Lerp(bScope ? FurtherAwayScoped : FurtherAway, bScope ? 0.f : FurtherAwayAiming, FMath::SmoothStep(0.f, 1.f, AimAlpha));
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
	Copy->SetVisibility(false);
	Copy->RegisterComponent();
	Owned.Add(Copy);
}

void UFirstPersonRigComponent::PoseArms(const FTransform& Camera)
{
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	UPoseableMeshComponent* Copy = Cast<UPoseableMeshComponent>(Arms.Copy.Get());
	if (Body == nullptr || Copy == nullptr || Body->GetSkeletalMeshAsset() == nullptr) return;
	const FReferenceSkeleton& Skeleton = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
	TArray<FTransform> Pose = Body->GetComponentSpaceTransforms();
	if (Pose.Num() != Skeleton.GetNum() || Copy->BoneSpaceTransforms.Num() != Pose.Num()) return;

	// Camera space -> the body mesh's own space, before the set is shifted to the screen
	const FTransform& BodyWorld = Body->GetComponentTransform();
	auto ToBody = [&](const FVector& InCamera) { return BodyWorld.InverseTransformPosition(Shift.InverseTransformPositionNoScale(Camera.TransformPositionNoScale(InCamera))); };

	// The real arm can fall short of the handguard in some stances; these arms have no such limit
	const float GripAlpha = FMath::SmoothStep(0.f, 1.f, HoldAlpha);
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
				const FQuat Curl(Axis.GetSafeNormal(), FMath::DegreesToRadians((GunFor->FirstPersonFingerCurl + More) * GripAlpha));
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
		const FQuat Lay = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(Pose[ThumbTip].GetLocation() - Pivot, Along), GripAlpha);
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
	if (GunFor.IsValid() && GunFor->GetWeaponMesh() && LeftArm != INDEX_NONE && RightArm != INDEX_NONE)
	{
		const FTransform GunWorld = GunFor->GetWeaponMesh()->GetComponentTransform();
		const FTransform GunInBody(BodyWorld.InverseTransformRotation(GunWorld.GetRotation()), BodyWorld.InverseTransformPosition(GunWorld.GetLocation()));
		const UCharacterMovementComponent* Legs = Character->GetCharacterMovement();
		// Walking against a wall plays the walk as well, without any speed. Crouched, the trigger hand slips off the grip
		const bool bOtherClip = (Legs && (Legs->IsFalling() || !Legs->GetCurrentAcceleration().IsNearlyZero())) || Character->IsSliding() || Character->IsSprinting() || Character->bIsCrouched || Character->GetVelocity().SizeSquared2D() > 400.f;
		const bool bNormal = Character->GetBeltLoad() < 0.f && !bOtherClip && HoldAlpha >= 1.f && Character->GetLyraGripAlpha() > 0.98f;
		HeldAlpha = Character->IsPlayingSwap() ? 1.f : FMath::FInterpConstantTo(HeldAlpha, bNormal ? 0.f : 1.f, GetWorld()->GetDeltaSeconds(), bNormal ? 3.f : 10.f);
		const bool bGuessFirst = LeftHand != INDEX_NONE && !HeldHands.Contains(LeftHand) && !Character->IsPlayingSwap();
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			if (Bone != LeftArm && Bone != RightArm && !Skeleton.BoneIsChildOf(Bone, LeftArm) && !Skeleton.BoneIsChildOf(Bone, RightArm)) continue;
			// Standing still gives the real grip; until there is one, any steady hold will do, so a throw right after spawning still has the gun in hand
			if ((bNormal && HeldAlpha <= 0.f) || (bGuessFirst && HoldAlpha >= 1.f && Character->GetLyraGripAlpha() > 0.98f)) HeldHands.Add(Bone, Pose[Bone].GetRelativeTransform(GunInBody));
			else if (const FTransform* Held = HeldHands.Find(Bone))
			{
				const FTransform Now = Pose[Bone];
				Pose[Bone].Blend(Now, *Held * GunInBody, HeldAlpha * GripAlpha);
			}
		}
	}

	// Hands a little lower or further back than the third-person hold, so they don't cover the gun's moving parts
	const FVector HandsOffset = GunFor.IsValid() ? GunFor->FirstPersonHandsOffset : FVector::ZeroVector;
	if (!HandsOffset.IsZero() && GunFor->GetWeaponMesh())
	{
		const FVector Step = BodyWorld.InverseTransformVectorNoScale(GunFor->GetWeaponMesh()->GetComponentQuat().RotateVector(HandsOffset)) * GripAlpha;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Bone == RightHand || Skeleton.BoneIsChildOf(Bone, LeftHand) || Skeleton.BoneIsChildOf(Bone, RightHand)) Pose[Bone].AddToTranslation(Step);
		}
	}

	// Laying in a belt: the left hand goes from part to part, open or closed
	if (const float Belt = Character->GetBeltLoad(); Belt >= 0.f && GunFor.IsValid() && GunFor->GetWeaponMesh() && LeftHand != INDEX_NONE)
	{
		const FReloadKey Key = GunFor->GetReloadHand(Belt);
		const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
		FTransform Ref = FTransform::Identity;
		for (int32 Bone = LeftHand; Bone != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone)) Ref = Ref * Skeleton.GetRefBonePose()[Bone];
		const FQuat Aim = FRotationMatrix::MakeFromXY(Key.Fingers, Key.Thumb).ToQuat();
		const FTransform Old = Pose[LeftHand];
		FTransform New = Old;
		New.SetLocation(BodyWorld.InverseTransformPosition(Gun.TransformPositionNoScale(Key.Wrist)));
		// Never quite still, and on its way between two parts it trails behind side steps and footfalls
		const float Time = GetWorld()->GetTimeSeconds(), Free = FMath::Clamp(Key.Open / 22.f, 0.f, 1.f);
		const FVector Shake(FMath::PerlinNoise1D(Time * 3.1f + 5.f), FMath::PerlinNoise1D(Time * 2.7f + 31.f), FMath::PerlinNoise1D(Time * 3.4f + 67.f));
		const FVector Trail(-MoveLag.X * 1.2f, -MoveLag.Y * 2.6f + FMath::Sin(BobPhase) * BobAmount * 0.8f, -FMath::Pow(FMath::Abs(FMath::Cos(BobPhase)), 1.6f) * BobAmount * 0.9f);
		const FVector InView = Shake * (0.18f + 0.35f * Free) + Trail * Free;
		New.AddToTranslation(BodyWorld.InverseTransformVector(Shift.Inverse().TransformVectorNoScale(Camera.TransformVectorNoScale(InView))));
		const FQuat Wrist = FRotator(Shake.X * (1.5f + 3.f * Free), Shake.Y * (1.5f + 3.f * Free), Shake.Z * (2.f + 4.f * Free) + MoveLag.Y * 8.f * Free).Quaternion();
		New.SetRotation(BodyWorld.InverseTransformRotation(Gun.GetRotation() * Wrist * Aim * Ref.GetRotation()));
		const FTransform MoveHand = FirstPersonRig::Rigid(Old).Inverse() * FirstPersonRig::Rigid(New);
		for (int32 Bone = LeftHand; Bone < Pose.Num(); ++Bone)
		{
			if (Bone == LeftHand || Skeleton.BoneIsChildOf(Bone, LeftHand)) Pose[Bone] = FirstPersonRig::Move(Pose[Bone], MoveHand);
		}
		if (Key.Open > 0.f)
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
	if (BoltHand > 0.f && GunFor.IsValid() && RightHand != INDEX_NONE && Finger != INDEX_NONE && BigThumb != INDEX_NONE)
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
		if (Side == 0 && GripAlpha < 1.f && !bLeftHasGun && GunFor.IsValid() && GunFor->GetAttachParentSocketName() == TEXT("RightHandSocket"))
		{
			const FVector At = Camera.InverseTransformPositionNoScale(Shift.TransformPositionNoScale(BodyWorld.TransformPosition(OldWrist)));
			const FVector Limited(FMath::Max(At.X, 31.), At.Y, FMath::Min(At.Z, -9.));
			FVector Step = (ToBody(Limited) - ToBody(At)) * (1.f - GripAlpha);
			Step += ReachForMag(Pose, Skeleton, Step) * (1.f - GripAlpha);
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
		if (const float Belt = Side == 0 ? Character->GetBeltLoad() : -1.f; Belt >= 0.f)
		{
			const double Held = FMath::SmoothStep(0.f, 0.05f, Belt) * (1.f - FMath::SmoothStep(0.90f, 0.99f, Belt));
			Stretch = FMath::Lerp(1., FMath::Max(1., Reach / ((UpperLen + LowerLen) * 0.96)), Held);
			UpperLen *= Stretch;
			LowerLen *= Stretch;
		}
		const double MaxReach = (UpperLen + LowerLen) * 0.96;
		if (Reach > MaxReach)
		{
			if (Side == 0 && GripAlpha < 1.f && !bLeftHasGun)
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
		Reach = FMath::Max(Reach, FMath::Abs(UpperLen - LowerLen) + 1.);
		const FVector Bend = FVector::VectorPlaneProject(Pole - Shoulder, ToWrist).GetSafeNormal();
		const double Along = (UpperLen * UpperLen - LowerLen * LowerLen + Reach * Reach) / (2. * Reach);
		const double Off = FMath::Sqrt(FMath::Max(0., UpperLen * UpperLen - Along * Along));
		const FVector Elbow = Shoulder + ToWrist * Along + Bend * Off;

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
	}
	// The glove's thumbs are as thick as the wrist, and this close to the camera they hide the gun: slimmer ones here
	for (const TCHAR* Root : { TEXT("thumb_01_l"), TEXT("thumb_01_r") })
	{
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
	MagDistance = Raw.Size();
	MagDrop = Raw.Z;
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

bool UFirstPersonRigComponent::IsRocket() const
{
	return GunFor.IsValid() && GunFor->GetWeaponType() == EWeaponType::EWT_RocketLuncher;
}

FTransform UFirstPersonRigComponent::GetRocketWork() const
{
	const FQuat Turn = FRotationMatrix::MakeFromYZ(FVector(0.25f, -0.55f, 0.72f).GetSafeNormal(), FVector(-1.f, 0.f, 0.3f)).ToQuat();
	return FTransform(Turn, FVector(41.f, 3.f, -7.5f) - Turn.RotateVector(FVector(0.f, 47.f, 15.6f)));
}

FVector UFirstPersonRigComponent::ReachWithRocket(const TArray<FTransform>& Pose, const FReferenceSkeleton& Skeleton, const FVector& Moved)
{
	const USkeletalMeshComponent* Body = Cast<USkeletalMeshComponent>(Arms.Source.Get());
	const int32 Finger = Skeleton.FindBoneIndex(TEXT("index_02_l")), Thumb = Skeleton.FindBoneIndex(TEXT("thumb_03_l"));
	if (Body == nullptr || Finger == INDEX_NONE || Thumb == INDEX_NONE) return Moved;
	const FTransform Gun = FirstPersonRig::Rigid(GunFor->GetWeaponMesh()->GetComponentTransform());
	const FTransform& BodyWorld = Body->GetComponentTransform();
	const float Load = GetCharacter()->GetRocketLoad();
	const FVector Fist = Gun.InverseTransformPositionNoScale(BodyWorld.TransformPosition((Pose[Finger].GetLocation() + Pose[Thumb].GetLocation()) * 0.5));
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
	if (Body == nullptr || Finger == INDEX_NONE || Thumb == INDEX_NONE || Knuckle == INDEX_NONE || GetCharacter()->GetCombatState() != ECombatState::ECS_Reloading || HoldAlpha > 0.5f)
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
		if (Load >= 0.f) ShellAt = AShooterCharacter::GetRocketWay(Load, RocketHeld) * Gun;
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
	if (UPoseableMeshComponent* Old = MagGun.Get())
	{
		Owned.Remove(Old);
		Old->DestroyComponent();
	}
	MagGun = nullptr;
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
	if (GunFor.IsValid() && HeldHands.Num() > 0) { KnownHolds.Add(GunFor, HeldHands); TypeHolds().Add(GunFor->GetClass(), HeldHands); }
	for (auto It = KnownHolds.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	GunFor = Weapon;
	HeldAlpha = 1.f;
	if (Weapon == nullptr) return;
	if (const TMap<int32, FTransform>* Known = KnownHolds.Find(Weapon)) HeldHands = *Known;
	else if (const TMap<int32, FTransform>* Type = TypeHolds().Find(Weapon->GetClass())) HeldHands = *Type;   // held in an earlier life
	else GuessHold(Weapon);

	TInlineComponentArray<UMeshComponent*> Meshes(Weapon);
	for (UMeshComponent* Mesh : Meshes)
	{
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
	if (GunMesh && GunMesh->GetSkeletalMeshAsset() && Weapon->GetWeaponType() != EWeaponType::EWT_ShotGun && !Weapon->LoadsBelt())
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
	bHasChestView = false;
}

FTransform UFirstPersonRigComponent::ComputeGunView(const AWeapon* Weapon, float DeltaTime)
{
	AShooterCharacter* Character = GetCharacter();
	const UCharacterMovementComponent* Move = Character->GetCharacterMovement();
	const float Speed = Character->GetVelocity().Size2D();
	const bool bAir = Move && Move->IsFalling();
	const bool bAim = Character->IsAiming();

	AimAlpha = FMath::FInterpTo(AimAlpha, bAim && Character->GetBeltLoad() < 0.f ? 1.f : 0.f, DeltaTime, 16.f);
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

	// Gun axes are X left, Y barrel, Z up; the camera's are X forward, Y right, Z up
	const FQuat GunToView = FRotator(0.f, -90.f, 0.f).Quaternion();
	// From the hip the barrel points at the crosshair, not parallel to the view: the gun visibly aims where the shot goes
	const USkeletalMeshComponent* GunMesh = Weapon->GetWeaponMesh();
	const FVector MuzzleInGun = GunMesh ? GunMesh->GetSocketTransform(TEXT("MuzzleFlash"), RTS_Component).GetLocation() : FVector::ZeroVector;
	const FVector BarrelStart = Weapon->FirstPersonHipOffset + FVector(0.f, 0.f, MuzzleInGun.Z);
	const FQuat Converge = (FVector(220.f, 0.f, 0.f) - BarrelStart).Rotation().Quaternion();
	const FTransform Hip(Converge * Weapon->FirstPersonHipRotation.Quaternion() * GunToView, Weapon->FirstPersonHipOffset);
	const FQuat AimRotation = Weapon->FirstPersonAimRotation.Quaternion() * GunToView;
	const FTransform Aim(AimRotation, FVector(Weapon->FirstPersonAimDistance, 0.f, 0.f) - AimRotation.RotateVector(Weapon->FirstPersonSight));
	FTransform Gun;
	Gun.Blend(Hip, Aim, FMath::SmoothStep(0.f, 1.f, AimAlpha));

	const float Loose = FMath::Lerp(1.f, 0.03f, AimAlpha);   // aimed: the sights stay on the point the shot goes to
	FVector Offset = FVector::ZeroVector;
	FRotator Turned = FRotator::ZeroRotator;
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

	// The bolt: rolled over to the hand, pulled back with it, pushed home again
	const float Bolt = Weapon->GetBoltAge();
	BoltHand = Bolt < 0.f || HoldAlpha < 1.f || SwapLower > 0.f ? 0.f : FMath::SmoothStep(0.24f, 0.45f, Bolt) * (1.f - FMath::SmoothStep(1.09f, 1.34f, Bolt));
	// The machine gun's handle is racked with the same hand, last thing in its reload
	const float Belt = Character->GetBeltLoad();
	if (Belt >= 0.f) BoltHand = FMath::SmoothStep(0.84f, 0.88f, Belt) * (1.f - FMath::SmoothStep(0.955f, 0.99f, Belt));
	if (BoltHand > 0.f)
	{
		const float Pulled = FMath::SmoothStep(0.57f, 0.73f, Bolt) * (1.f - FMath::SmoothStep(0.81f, 0.96f, Bolt));
		Offset += FVector(3.5f - 1.6f * Pulled, -1.2f, 0.6f - 0.8f * Pulled) * BoltHand * Loose;
		Turned += FRotator(3.f + 2.5f * Pulled, -4.f, -13.f + 3.f * Pulled) * BoltHand * Loose;
	}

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
		{ 0.912f, FVector(2.8, -1.2, 0.6), FVector(10., -1., -9.) },      // back with the handle
		{ 0.945f, FVector(6.2, -1.8, 0.), FVector(2., -2., -3.) },        // and forward as it snaps home
		{ 1.00f, FVector(0., 0., 0.), FVector(0., 0., 0.) } };
	FVector WantAt = FVector::ZeroVector, WantTurn = FVector::ZeroVector;
	if (Belt >= 0.f)
	{
		int32 Next = 1;
		while (Next + 1 < UE_ARRAY_COUNT(Beats) && Beats[Next].At <= Belt) ++Next;
		const FBeat& From = Beats[Next - 1];
		const FBeat& To = Beats[Next];
		const double T = FMath::SmoothStep(0., 1., double((Belt - From.At) / FMath::Max(To.At - From.At, 0.001f)));
		WantAt = FMath::Lerp(From.Move, To.Move, T);
		WantTurn = FMath::Lerp(From.Turn, To.Turn, T);
	}
	BeltSway = FMath::FInterpConstantTo(BeltSway, Belt >= 0.f && Belt < 0.93f ? 1.f : 0.f, DeltaTime, 3.5f);
	for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 1.f / 240.f)
	{
		const float Dt = FMath::Min(Left, 1.f / 240.f);
		BeltSpeed += (260. * (WantAt - BeltAt) - 20. * BeltSpeed) * Dt;
		BeltAt += BeltSpeed * Dt;
		BeltTurnSpeed += (230. * (WantTurn - BeltTurn) - 17. * BeltTurnSpeed) * Dt;
		BeltTurn += BeltTurnSpeed * Dt;
	}
	Offset += BeltAt;
	Turned += FRotator(BeltTurn.X, BeltTurn.Y, BeltTurn.Z);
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

void UFirstPersonRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	using namespace FirstPersonRig;

	AShooterCharacter* Character = GetCharacter();
	if (Character == nullptr) return;
	const APlayerController* PC = Cast<APlayerController>(Character->GetController());
	if (PC == nullptr || !PC->IsLocalController() || PC->PlayerCameraManager == nullptr || !IsAvailable())
	{
		SetShowing(false);
		return;
	}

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
	// Over the shoulder the scope is looked through as well
	SetShowing((Character->IsInFirstPersonView() || Character->IsScoped()) && !Character->IsElimed() && !Character->IsOnLadderState() && !Character->IsClimbing() && !Character->IsUsingBomb() && bInHand);
	// Hands were busy without the gun: it comes back up from below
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
		SwapLower = 1.f;
	}
	const bool bDown = bGoingAway;
	SwapLower = FMath::FInterpConstantTo(SwapLower, bDown ? 1.f : 0.f, DeltaTime, bDown ? 3.2f : 3.0f);
	// Hands at work jerk the gun about: the sling flew up in front of the eyes
	SetStrapSwing(Weapon, bSwapping || SwapLower > 0.f || Character->IsPlayingHandsAction() ? 0.f : 1.f);

	const FMinimalViewInfo& POV = PC->PlayerCameraManager->GetCameraCacheView();
	// All of it is placed for an eye a little further ahead
	const FTransform Camera(POV.Rotation, POV.Location + POV.Rotation.Vector() * GetFurtherAway());
	const FTransform RealGun = Rigid(Weapon->GetWeaponMesh()->GetComponentTransform());
	const FTransform Chest = Rigid(Body->GetSocketTransform(TEXT("spine_03")));

	// Normal hold: the gun decides where everything goes. Reload, swap, throw: the chest does, so the hands' work is visible.
	const FTransform Hold = ComputeGunView(Weapon, DeltaTime);
	const bool bAction = Character->IsPlayingHandsAction() && !bSwapping;
	HoldAlpha = bHasChestView ? FMath::FInterpConstantTo(HoldAlpha, bAction ? 0.f : 1.f, DeltaTime, bAction ? 8.f : 5.f) : 1.f;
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
			Work.AddToTranslation(FVector(11.f, -1.f, 0.f));
			Work.SetRotation(FRotator(16.f, 8.f, 34.f).Quaternion() * Hold.GetRotation());
			const FTransform Raw = Action;
			Action.Blend(Raw, Work, 0.85f);
			const float Load = Character->GetRocketLoad();
			if (Load >= 0.f) Action.Blend(Hold, GetRocketWork(), FMath::SmoothStep(0.f, 0.24f, Load) * (1.f - FMath::SmoothStep(0.84f, 1.f, Load)));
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
	else ThrowView = 0.f;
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
		if (Copy->GetMaterial(0) != Body->GetMaterial(0)) Copy->SetMaterial(0, Body->GetMaterial(0)); // team colours
	}
	Place(Grenade, Grenade.Source.IsValid() && Grenade.Source->IsVisible());
	const bool bMagOut = MagGun.IsValid() && MagInHand > 0.f;
	for (const FCopy& Part : GunParts)
	{
		Place(Part, !bAtScope && Part.Source.IsValid() && Part.Source->IsVisible() && !Part.Source->bHiddenInGame && !(bMagOut && Part.Source.Get() == Weapon->GetWeaponMesh()));
		if (ThrowGun > 0.f && Part.Copy.IsValid() && Part.Copy->IsVisible()) Part.Copy->SetWorldTransform(Move(Part.Source->GetComponentTransform(), GunShift));
	}
	if (MagGun.IsValid()) Place(FCopy{ Weapon->GetWeaponMesh(), MagGun.Get() }, bMagOut);
	if (UStaticMeshComponent* Round = Shell.Get())
	{
		if (Round->IsVisible() != ShellIn > 0.f) Round->SetVisibility(ShellIn > 0.f);
		if (Round->bOwnerNoSee) Round->SetOwnerNoSee(false);
		if (ShellIn > 0.f) Round->SetWorldTransform(FirstPersonRig::Move(ShellAt, Shift));
	}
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
	if (Look == nullptr || Weapon == nullptr || Weapon->GetWeaponMesh() == nullptr || Now - FlashTime < 0.03f) return;
	if (Weapon->bThroughScope && GetSightAlpha() > 0.3f) return;   // the gun is out of the picture
	FlashTime = Now;
	if (RifleFlash && Look->GetFName() == TEXT("P_AssaultRifle_MuzzleFlash")) Look = RifleFlash;
	FTransform At = ToScreenGun(Weapon->GetWeaponMesh()->GetSocketTransform(TEXT("MuzzleFlash")));
	At.SetScale3D(FVector(FMath::Lerp(FlashSize * Weapon->FirstPersonFlash, FlashSizeAiming * Weapon->FirstPersonFlashAiming, AimAlpha)));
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
		const FVector Barrel = ToScreenGun(Gun->GetSocketTransform(TEXT("MuzzleFlash"))).GetLocation();
		for (const TWeakObjectPtr<UParticleSystemComponent>& Trail : Trails) if (Trail.IsValid()) Trail->SetWorldLocation(Barrel);
		if (GetWorld()->GetTimeSeconds() - TrailTime > 0.12f) Trails.Reset();
	}
	// It stays on the barrel while the player runs and the gun kicks
	if (UParticleSystemComponent* Mine = FlashNow.Get())
	{
		const FTransform At = ToScreenGun(Gun->GetSocketTransform(TEXT("MuzzleFlash")));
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
	View.bUseFirstPersonParameters = true;
	View.FirstPersonFOV = FMath::Lerp(FirstPersonRig::HipFov, GunFor.IsValid() ? GunFor->FirstPersonAimFov : FirstPersonRig::AimFov, AimAlpha);
	View.FirstPersonScale = FirstPersonRig::Shrink;
	View.PerspectiveNearClipPlane = FirstPersonRig::NearPlane;
}
