#include "OwnShadow.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogOwnShadow, Log, All);

static TAutoConsoleVariable<int32> CVarOwnShadow(TEXT("rig.OwnShadow"), 1, TEXT("1: the own shadow shows the first-person arms and gun, 0: the body as the others see it"));

bool FOwnShadow::Wanted() { return CVarOwnShadow.GetValueOnGameThread() != 0; }

static bool FromOutside()
{
#if UE_BUILD_SHIPPING
	return false;
#else
	return CVarOwnShadow.GetValueOnGameThread() == 2;
#endif
}

FMinimalViewInfo FOwnShadow::EyeOf(const APlayerController& PC, const AShooterCharacter& Who)
{
	FMinimalViewInfo View = PC.PlayerCameraManager->GetCameraCacheView();
	if (FromOutside()) { View.Rotation = PC.GetControlRotation(); View.Location = Who.GetPawnViewLocation(); }
	return View;
}

bool FOwnShadow::IsOwnEye(const APlayerController& PC, const AShooterCharacter& Who)
{
	if (PC.PlayerCameraManager == nullptr) return false;
	return FromOutside() || (PC.GetViewTarget() == &Who && FVector::DistSquared(PC.PlayerCameraManager->GetCameraLocation(), Who.GetPawnViewLocation()) < FMath::Square(90.));
}

void FOwnShadow::Ready(UMeshComponent& Shade, const UMeshComponent& From)
{
	for (int32 i = 0; i < From.GetNumMaterials(); ++i) Shade.SetMaterial(i, From.GetMaterial(i));
	Shade.SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shade.SetGenerateOverlapEvents(false);
	Shade.SetCanEverAffectNavigation(false);
	Shade.SetReceivesDecals(false);
	Shade.SetHiddenInGame(true);   // never seen, and still in the light's way
	Shade.SetBoundsScale(2.f);
	// Outside the editor the engine takes the size of the rest pose
	if (USkinnedMeshComponent* Skinned = ::Cast<USkinnedMeshComponent>(&Shade)) Skinned->bIncludeComponentLocationIntoBounds = true;
	Shade.RegisterComponent();
	USkinnedMeshComponent* Its = const_cast<USkinnedMeshComponent*>(::Cast<USkinnedMeshComponent>(&From));
	if (USkinnedMeshComponent* To = ::Cast<USkinnedMeshComponent>(&Shade); Its && To)
		for (int32 Lod = 0; Lod < Its->GetNumLODs(); ++Lod) for (int32 i = 0; i < Its->GetNumMaterials(); ++i)
			if (!Its->IsMaterialSectionShown(i, Lod)) To->ShowMaterialSection(i, INDEX_NONE, false, Lod);
}

void FOwnShadow::Cast(UMeshComponent& Shade, bool bOn)
{
	if (Shade.bCastHiddenShadow != bOn) Shade.SetCastHiddenShadow(bOn);
}

void FOwnShadow::Hush(const TArray<UPrimitiveComponent*>& Real)
{
	for (int32 i = Hushed.Num() - 1; i >= 0; --i)
	{
		UPrimitiveComponent* Each = Hushed[i].Get();
		if (Each && Real.Contains(Each)) continue;
		if (Each) Each->SetCastShadow(true);
		Hushed.RemoveAtSwap(i);
	}
	for (UPrimitiveComponent* Each : Real)
	{
		if (Each == nullptr || !Each->CastShadow) continue;   // glass has none anyway
		Each->SetCastShadow(false);
		Hushed.AddUnique(Each);
	}
}

void FOwnShadow::Off()
{
	if (!bIsOn) return;
	bIsOn = false;
	Hush({});
	if (UMeshComponent* Shade = Figure.Get()) Cast(*Shade, false);
	for (const TPair<TWeakObjectPtr<UMeshComponent>, FPart>& Each : Shades) if (UMeshComponent* Shade = Each.Value.Shade.Get()) Cast(*Shade, false);
}

void FOwnShadow::Tick(AShooterCharacter& Who, UPoseableMeshComponent& Arms, const TArray<UMeshComponent*>& Parts, const TArray<UPrimitiveComponent*>& Real, bool bKeepParts, const FVector& Eye, float Aim)
{
#if !UE_BUILD_SHIPPING
	const double Began = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		static double Sum = 0.;
		static int32 Times = 0;
		Sum += FPlatformTime::Seconds() - Began;
		if (++Times % 300 == 0) { UE_LOG(LogOwnShadow, Display, TEXT("own shadow: %.3f ms a picture"), Sum / 300. * 1000.); Sum = 0.; }
	};
#endif
	USkeletalMeshComponent* Body = Who.GetMesh();
	USkeletalMesh* Mesh = Body && Body->GetSkeletalMeshAsset() ? Who.GetWholeBody() : nullptr;   // with his hands: under won gloves the body has none
	const USkinnedAsset* ArmsMesh = Arms.GetSkinnedAsset();
	if (Mesh == nullptr || ArmsMesh == nullptr) { Off(); return; }
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	const FReferenceSkeleton& ArmBones = ArmsMesh->GetRefSkeleton();
	const TArray<FTransform>& Pose = Body->GetComponentSpaceTransforms();
	if (Pose.Num() != Bones.GetNum() || Arms.BoneSpaceTransforms.Num() != ArmBones.GetNum()) { Off(); return; }

	if (!Figure.IsValid() || Figure->GetSkinnedAsset() != Mesh)
	{
		if (Figure.IsValid()) Figure->DestroyComponent();
		UPoseableMeshComponent* New = NewObject<UPoseableMeshComponent>(&Who, NAME_None, RF_Transient);
		New->SetSkinnedAssetAndUpdate(Mesh);
		Ready(*New, *Body);
		Figure = New;
	}
	if (Figure->BoneSpaceTransforms.Num() != Bones.GetNum()) { Off(); return; }
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i) if (Figure->GetMaterial(i) != Body->GetMaterial(i)) Figure->SetMaterial(i, Body->GetMaterial(i));   // arriving, team colours

	// The first-person arms in the world
	TArray<FTransform> Seen;
	Seen.SetNum(ArmBones.GetNum());
	for (int32 Bone = 0; Bone < Seen.Num(); ++Bone)
	{
		const int32 Parent = ArmBones.GetParentIndex(Bone);
		Seen[Bone] = Arms.BoneSpaceTransforms[Bone] * (Parent == INDEX_NONE ? Arms.GetComponentTransform() : Seen[Parent]);
	}
	const FTransform World = Body->GetComponentTransform();
	auto Place = [&](int32 Bone) { return World.InverseTransformPosition(Seen[Bone].GetLocation()); };
	auto Turn = [&](int32 Bone) { return (World.GetRotation().Inverse() * Seen[Bone].GetRotation()).GetNormalized(); };

	struct FArm { int32 Upper, Lower, Hand, FpLower, FpHand; FVector Shoulder; double A, B; FTransform NewUpper, NewLower, NewHand; };
	TArray<FArm, TInlineAllocator<2>> Both;
	for (const TCHAR* Side : { TEXT("_l"), TEXT("_r") })
	{
		FArm Arm;
		Arm.Upper = Bones.FindBoneIndex(*(FString(TEXT("upperarm")) + Side));
		Arm.Lower = Bones.FindBoneIndex(*(FString(TEXT("lowerarm")) + Side));
		Arm.Hand = Bones.FindBoneIndex(*(FString(TEXT("hand")) + Side));
		Arm.FpLower = ArmBones.FindBoneIndex(*(FString(TEXT("lowerarm")) + Side));
		Arm.FpHand = ArmBones.FindBoneIndex(*(FString(TEXT("hand")) + Side));
		if (Arm.Upper == INDEX_NONE || Arm.Lower == INDEX_NONE || Arm.Hand == INDEX_NONE || Arm.FpLower == INDEX_NONE || Arm.FpHand == INDEX_NONE) { Off(); return; }
		Arm.Shoulder = Pose[Arm.Upper].GetLocation();
		Arm.A = FVector::Dist(Arm.Shoulder, Pose[Arm.Lower].GetLocation());
		Arm.B = FVector::Dist(Pose[Arm.Lower].GetLocation(), Pose[Arm.Hand].GetLocation());
		if (Arm.A < 1. || Arm.B < 1.) { Off(); return; }
		Both.Add(Arm);
	}
	// The eye is ahead of the chest and the gun further away than an arm is long: hands and gun come back together until both arms reach
	// They hang from the eye of the picture, so first of all they go to where the head of this figure looks from; before the eye the gun is held higher than a soldier holds it at the hip
	FVector Back = FVector::ZeroVector;
	if (const int32 Head = Bones.FindBoneIndex(TEXT("head")); Head != INDEX_NONE)
	{
		const FVector Own = World.TransformPosition(Pose[Head].GetLocation()) + Who.GetActorForwardVector() * 9. + FVector(0., 0., 7. - 9. * (1. - Aim));
		Back = World.InverseTransformVector(Own - Eye);
	}
	for (int32 Round = 0; Round < 10; ++Round) for (const FArm& Arm : Both)
	{
		const FVector Way = Place(Arm.FpHand) + Back - Arm.Shoulder;
		const double Over = Way.Size() - (Arm.A + Arm.B) * 0.98;
		if (Over > 0.) Back -= Way.GetSafeNormal() * Over;
	}
	for (FArm& Arm : Both)
	{
		const FVector Hand = Place(Arm.FpHand) + Back, Way = Hand - Arm.Shoulder, Ahead = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::YAxisVector);
		const double Far = FMath::Clamp(Way.Size(), FMath::Abs(Arm.A - Arm.B) + 1., (Arm.A + Arm.B) * 0.995);
		// The elbow where the first person has it, a little lower: seen from outside it hangs
		FVector Out = Place(Arm.FpLower) + Back - Arm.Shoulder - FVector(0., 0., 8.);
		Out -= Ahead * (Out | Ahead);
		if (Out.SizeSquared() < 4.) { Out = Pose[Arm.Lower].GetLocation() - Arm.Shoulder; Out -= Ahead * (Out | Ahead); }
		Out = Out.GetSafeNormal(UE_SMALL_NUMBER, -FVector::ZAxisVector);
		const double Along = (FMath::Square(Arm.A) - FMath::Square(Arm.B) + FMath::Square(Far)) / (2. * Far);
		const FVector Elbow = Arm.Shoulder + Ahead * Along + Out * FMath::Sqrt(FMath::Max(0., FMath::Square(Arm.A) - FMath::Square(Along)));
		const FVector Wrist = Arm.Shoulder + Ahead * Far;
		Arm.NewUpper = FTransform(FQuat::FindBetweenVectors(Pose[Arm.Lower].GetLocation() - Arm.Shoulder, Elbow - Arm.Shoulder) * Pose[Arm.Upper].GetRotation(), Arm.Shoulder, Pose[Arm.Upper].GetScale3D());
		Arm.NewLower = FTransform(FQuat::FindBetweenVectors(Place(Arm.FpHand) - Place(Arm.FpLower), Wrist - Elbow) * Turn(Arm.FpLower), Elbow, Pose[Arm.Lower].GetScale3D());
		Arm.NewHand = FTransform(Turn(Arm.FpHand), Wrist, Pose[Arm.Hand].GetScale3D());
	}

	for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
	{
		const int32 Parent = Bones.GetParentIndex(Bone);
		Figure->BoneSpaceTransforms[Bone] = Parent == INDEX_NONE ? Pose[Bone] : Pose[Bone].GetRelativeTransform(Pose[Parent]);
	}
	for (const FArm& Arm : Both)
	{
		const int32 Clavicle = Bones.GetParentIndex(Arm.Upper);
		if (Clavicle != INDEX_NONE) Figure->BoneSpaceTransforms[Arm.Upper] = Arm.NewUpper.GetRelativeTransform(Pose[Clavicle]);
		Figure->BoneSpaceTransforms[Arm.Lower] = Arm.NewLower.GetRelativeTransform(Arm.NewUpper);
		Figure->BoneSpaceTransforms[Arm.Hand] = Arm.NewHand.GetRelativeTransform(Arm.NewLower);
		// The fingers bend as in first person, with the lengths of this hand
		for (int32 Bone = Arm.Hand + 1; Bone < Pose.Num(); ++Bone)
			if (Bones.BoneIsChildOf(Bone, Arm.Hand)) if (const int32 Own = ArmBones.FindBoneIndex(Bones.GetBoneName(Bone)); Own != INDEX_NONE)
				Figure->BoneSpaceTransforms[Bone].SetRotation(Arms.BoneSpaceTransforms[Own].GetRotation());
	}
	Figure->RefreshBoneTransforms();
	Figure->SetWorldTransform(World);
	Cast(*Figure, true);

	// What the hands hold goes with them
	const FVector Shift = World.TransformVector(Back);
	const FTransform Hand(Seen[Both[1].FpHand].GetRotation().GetNormalized(), Seen[Both[1].FpHand].GetLocation());
	for (auto It = Shades.CreateIterator(); It; ++It)
	{
		if (It.Key().IsValid() && Parts.Contains(It.Key().Get())) continue;
		if (UMeshComponent* Old = It.Value().Shade.Get()) Old->DestroyComponent();
		It.RemoveCurrent();
	}
	for (UMeshComponent* From : Parts)
	{
		if (From == nullptr) continue;
		FPart& Part = Shades.FindOrAdd(From);
		const bool bDrawn = From->IsVisible();
		if (!bDrawn && !(bKeepParts && Part.bKnown)) { Part.bKnown = Part.bKnown && bKeepParts; if (UMeshComponent* Shade = Part.Shade.Get()) Cast(*Shade, false); continue; }
		UPoseableMeshComponent* Posed = ::Cast<UPoseableMeshComponent>(From);
		UStaticMeshComponent* Static = ::Cast<UStaticMeshComponent>(From);
		USkeletalMeshComponent* Skeletal = ::Cast<USkeletalMeshComponent>(From);
		if (UStaticMeshComponent* Old = ::Cast<UStaticMeshComponent>(Part.Shade.Get()); Old && Static && Old->GetStaticMesh() != Static->GetStaticMesh()) Old->SetStaticMesh(Static->GetStaticMesh());   // frag or smoke
		if (!Part.Shade.IsValid())
		{
			UMeshComponent* New = nullptr;
			if (Posed) { UPoseableMeshComponent* Made = NewObject<UPoseableMeshComponent>(&Who, NAME_None, RF_Transient); Made->SetSkinnedAssetAndUpdate(Posed->GetSkinnedAsset()); New = Made; }
			else if (Static) { UStaticMeshComponent* Made = NewObject<UStaticMeshComponent>(&Who, NAME_None, RF_Transient); Made->SetMobility(EComponentMobility::Movable); Made->SetStaticMesh(Static->GetStaticMesh()); New = Made; }
			else if (Skeletal) { USkeletalMeshComponent* Made = NewObject<USkeletalMeshComponent>(&Who, NAME_None, RF_Transient); Made->SetSkeletalMeshAsset(Skeletal->GetSkeletalMeshAsset()); Made->SetLeaderPoseComponent(Skeletal->LeaderPoseComponent.IsValid() ? Skeletal->LeaderPoseComponent.Get() : Skeletal); New = Made; }
			if (New == nullptr) continue;
			Ready(*New, *From);
			Part.Shade = New;
		}
		FTransform At = From->GetComponentTransform();
		if (bDrawn)
		{
			Part.InHand = FTransform(At.GetRotation(), At.GetLocation()).GetRelativeTransform(Hand);
			Part.InHand.SetScale3D(At.GetScale3D());
			Part.bKnown = true;
			if (UPoseableMeshComponent* To = ::Cast<UPoseableMeshComponent>(Part.Shade.Get()); To && Posed && To->BoneSpaceTransforms.Num() == Posed->BoneSpaceTransforms.Num())
			{
				To->BoneSpaceTransforms = Posed->BoneSpaceTransforms;
				To->RefreshBoneTransforms();
			}
		}
		else At = FTransform(Hand.GetRotation() * Part.InHand.GetRotation(), Hand.TransformPositionNoScale(Part.InHand.GetLocation()), Part.InHand.GetScale3D());
		At.AddToTranslation(Shift);
		Part.Shade->SetWorldTransform(At);
		Cast(*Part.Shade, true);
	}
	Hush(Real);
	bIsOn = true;
}
