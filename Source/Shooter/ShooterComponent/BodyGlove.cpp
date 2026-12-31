#include "BodyGlove.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	struct FGloveJoint { const TCHAR* Bone; FVector At; };
	const FGloveJoint GloveJoints[] = {
#include "BodyGloveJoints.inl"
	};
}

UBodyGlove::UBodyGlove()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;   // a body that falls is only where it is after physics
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
	bUseAttachParentBound = true;
}

void UBodyGlove::Follow(USkinnedMeshComponent* NewBody, USkeletalMesh* Shape)
{
	if (USkinnedMeshComponent* Old = Body.Get(); Old && Old != NewBody) RemoveTickPrerequisiteComponent(Old);
	Body = NewBody;
	if (GetSkinnedAsset() != Shape) SetSkinnedAssetAndUpdate(Shape);
	if (!IsRegistered()) RegisterComponent();
	if (NewBody) AddTickPrerequisiteComponent(NewBody);
	RefreshBoneTransforms();
}

void UBodyGlove::Learn()
{
	const USkinnedMeshComponent* Leader = Body.Get();
	LearnedFrom = GetSkinnedAsset();
	LearnedTo = Leader->GetSkinnedAsset();
	const FReferenceSkeleton& Own = GetSkinnedAsset()->GetRefSkeleton();
	Bones.Reset();
	Bones.SetNum(Own.GetNum());
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		FBone& Bone = Bones[i];
		Bone.Parent = Own.GetParentIndex(i);
		Bone.Theirs = Leader->GetSkinnedAsset()->GetRefSkeleton().FindBoneIndex(Own.GetBoneName(i));
		Bone.Rest = Bone.Parent == INDEX_NONE ? Own.GetRefBonePose()[i] : Own.GetRefBonePose()[i] * Bones[Bone.Parent].Rest;
		const FName Name = Own.GetBoneName(i);
		if (Name == TEXT("lowerarm_l")) Bone.Hand = Own.FindBoneIndex(TEXT("hand_l"));
		if (Name == TEXT("lowerarm_r")) Bone.Hand = Own.FindBoneIndex(TEXT("hand_r"));
		for (const FGloveJoint& Joint : GloveJoints)
		{
			if (Name != Joint.Bone) continue;
			Bone.bFinger = true;
			Bone.bRoot = Bone.Parent == INDEX_NONE || !Bones[Bone.Parent].bFinger;
			Bone.Joint = Joint.At;
			break;
		}
	}
}

void UBodyGlove::RefreshBoneTransforms(FActorComponentTickFunction* TickFunction)
{
	const USkinnedMeshComponent* Leader = Body.Get();
	if (Leader == nullptr || GetSkinnedAsset() == nullptr || Leader->GetSkinnedAsset() == nullptr) return;
	// Seen and not seen as he is: the player's own body goes away in the first person and only leaves its shadow
	if (bOwnerNoSee != Leader->bOwnerNoSee) SetOwnerNoSee(Leader->bOwnerNoSee);
	if (bCastHiddenShadow != Leader->bCastHiddenShadow) SetCastHiddenShadow(Leader->bCastHiddenShadow);
	if (CastShadow != Leader->CastShadow) SetCastShadow(Leader->CastShadow);
	if (IsVisible() != Leader->IsVisible()) SetVisibility(Leader->IsVisible());
	if (LearnedFrom != GetSkinnedAsset() || LearnedTo != Leader->GetSkinnedAsset()) Learn();
	const TArray<FTransform>& Theirs = Leader->GetComponentSpaceTransforms();
	TArray<FTransform>& Space = GetEditableComponentSpaceTransforms();
	if (Space.Num() != Bones.Num() || Theirs.Num() != Leader->GetSkinnedAsset()->GetRefSkeleton().GetNum()) return;
	TArray<FVector, TInlineAllocator<128>> Now;   // where the glove's own joints are
	Now.SetNumZeroed(Bones.Num());
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		const FBone& Bone = Bones[i];
		if (Bone.Theirs == INDEX_NONE) { Space[i] = Bone.Parent == INDEX_NONE ? Bone.Rest : Bone.Rest.GetRelativeTransform(Bones[Bone.Parent].Rest) * Space[Bone.Parent]; continue; }
		Space[i] = Theirs[Bone.Theirs];
		if (!Bone.bFinger) continue;
		const FBone& Before = Bones[Bone.Parent];
		if (Bone.bRoot) Now[i] = Space[Bone.Parent].TransformPosition(Before.Rest.InverseTransformPosition(Bone.Joint));
		else Now[i] = Now[Bone.Parent] + (Space[Bone.Parent].GetRotation() * Before.Rest.GetRotation().Inverse()).RotateVector(Bone.Joint - Before.Joint);
		// The skin is bound to his joint and has to turn about its own
		Space[i].SetLocation(Now[i] + (Space[i].GetRotation() * Bone.Rest.GetRotation().Inverse()).RotateVector(Bone.Rest.GetLocation() - Bone.Joint));
	}
	// The cuff bends with the forearm at the wrist, so it goes into the sleeve, but rolls with the hand: his forearm does not, and the cuff was wrung
	for (int32 i = 0; i < Bones.Num(); ++i)
	{
		if (Bones[i].Hand == INDEX_NONE || Bones[i].Theirs == INDEX_NONE || Bones[Bones[i].Hand].Theirs == INDEX_NONE) continue;
		const FTransform& Hand = Space[Bones[i].Hand];
		const FTransform& HandRest = Bones[Bones[i].Hand].Rest;
		const FQuat Turned = Hand.GetRotation() * HandRest.GetRotation().Inverse();
		const FVector Along = Turned.RotateVector(HandRest.GetLocation() - Bones[i].Rest.GetLocation()), Is = Hand.GetLocation() - Theirs[Bones[i].Theirs].GetLocation();
		const FQuat Cuff = FQuat::FindBetweenVectors(Along, Is) * Turned;
		Space[i] = FTransform(Cuff * Bones[i].Rest.GetRotation(), Hand.GetLocation() + Cuff.RotateVector(Bones[i].Rest.GetLocation() - HandRest.GetLocation()), Hand.GetScale3D());
	}
	bNeedToFlipSpaceBaseBuffers = true;
	FinalizeBoneTransform();
	UpdateBounds();
	MarkRenderTransformDirty();
	MarkRenderDynamicDataDirty();
}
