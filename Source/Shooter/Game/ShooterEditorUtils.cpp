#include "ShooterEditorUtils.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/Skeleton.h"
#include "Misc/FileHelper.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#if WITH_EDITOR
#include "Editor.h"
#include "AnimGraphNode_AssetPlayerBase.h"
#include "AnimGraphNode_Fabrik.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateNodeBase.h"
#include "AnimStateTransitionNode.h"
#include "AnimationTransitionGraph.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Engine/SkeletalMesh.h"
#include "MeshDescription.h"
#include "SkeletalMeshAttributes.h"
#include "StaticMeshAttributes.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Distributions/DistributionFloatConstant.h"
#include "Particles/Light/ParticleModuleLight.h"
#include "Particles/ParticleEmitter.h"
#include "Particles/ParticleLODLevel.h"
#include "Particles/ParticleSystem.h"
#endif

bool UShooterEditorUtils::ResampleBlendSpace(UBlendSpace* BlendSpace)
{
#if WITH_EDITOR
	if (BlendSpace == nullptr)
	{
		return false;
	}
	BlendSpace->Modify();
	BlendSpace->ResampleData();
	BlendSpace->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

TArray<FString> UShooterEditorUtils::ListAnimBlueprintAssets(UAnimBlueprint* AnimBlueprint)
{
	TArray<FString> Out;
#if WITH_EDITOR
	if (AnimBlueprint == nullptr) return Out;
	TArray<UAnimGraphNode_AssetPlayerBase*> Nodes;
	FBlueprintEditorUtils::GetAllNodesOfClass(AnimBlueprint, Nodes);
	for (UAnimGraphNode_AssetPlayerBase* Node : Nodes)
	{
		const UAnimationAsset* Asset = Node->GetAnimationAsset();
		const UEdGraph* Graph = Node->GetGraph();
		Out.Add(FString::Printf(TEXT("%s | %s | %s"), Graph ? *Graph->GetName() : TEXT("?"),
			*Node->GetNodeTitle(ENodeTitleType::ListView).ToString(), Asset ? *Asset->GetPathName() : TEXT("None")));
	}
#endif
	return Out;
}

int32 UShooterEditorUtils::ReplaceAnimAssetInAnimBlueprint(UAnimBlueprint* AnimBlueprint, UAnimationAsset* From, UAnimationAsset* To)
{
	int32 Count = 0;
#if WITH_EDITOR
	if (AnimBlueprint == nullptr || From == nullptr || To == nullptr) return 0;
	TArray<UAnimGraphNode_AssetPlayerBase*> Nodes;
	FBlueprintEditorUtils::GetAllNodesOfClass(AnimBlueprint, Nodes);
	for (UAnimGraphNode_AssetPlayerBase* Node : Nodes)
	{
		if (Node->GetAnimationAsset() == From)
		{
			Node->Modify();
			Node->SetAnimationAsset(To);
			++Count;
		}
	}
	if (Count > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(AnimBlueprint);
		FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	}
#endif
	return Count;
}

float UShooterEditorUtils::RemoveRootRotation(UAnimSequence* Sequence, FRotator RootRotation)
{
#if WITH_EDITOR
	if (Sequence == nullptr || Sequence->GetSkeleton() == nullptr || Sequence->GetDataModel() == nullptr) return -1.f;

	const FReferenceSkeleton& RefSkel = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	const FName RootName = RefSkel.GetBoneName(0);
	if (!Model->IsValidBoneTrackName(RootName)) return -1.f;

	TArray<FTransform> RootKeys;
	Model->GetBoneTrackTransforms(RootName, RootKeys);
	const int32 NumKeys = RootKeys.Num();
	if (NumKeys == 0) return -1.f;

	// Root' = Fix^-1 * Root and Child' = Child * Fix, so Child' * Root' == Child * Root
	const FTransform Fix(RootRotation.Quaternion());
	const FTransform FixInv = Fix.Inverse();

	TArray<FTransform> NewRoot;
	for (const FTransform& K : RootKeys) NewRoot.Add(FixInv * K);

	TArray<TPair<FName, TArray<FTransform>>> NewTracks;
	float MaxError = 0.f;
	for (int32 Bone = 1; Bone < RefSkel.GetRawBoneNum(); ++Bone)
	{
		if (RefSkel.GetParentIndex(Bone) != 0) continue;
		const FName BoneName = RefSkel.GetBoneName(Bone);
		TArray<FTransform> Keys;
		if (Model->IsValidBoneTrackName(BoneName)) Model->GetBoneTrackTransforms(BoneName, Keys);
		if (Keys.Num() != NumKeys) Keys.Init(RefSkel.GetRefBonePose()[Bone], NumKeys);
		TArray<FTransform> NewKeys;
		for (int32 i = 0; i < NumKeys; ++i)
		{
			NewKeys.Add(Keys[i] * Fix);
			const FTransform Before = Keys[i] * RootKeys[i];
			const FTransform After = NewKeys[i] * NewRoot[i];
			MaxError = FMath::Max(MaxError, (float)FVector::Dist(Before.GetTranslation(), After.GetTranslation()));
			MaxError = FMath::Max(MaxError, (float)FMath::RadiansToDegrees(Before.GetRotation().AngularDistance(After.GetRotation())));
		}
		NewTracks.Emplace(BoneName, MoveTemp(NewKeys));
	}
	NewTracks.Emplace(RootName, MoveTemp(NewRoot));

	IAnimationDataController& Controller = Sequence->GetController();
	bool bAllSet = true;
	Controller.OpenBracket(FText::FromString(TEXT("Remove root rotation")), false);
	for (const TPair<FName, TArray<FTransform>>& Track : NewTracks)
	{
		TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scale;
		for (const FTransform& K : Track.Value)
		{
			Pos.Add(FVector3f(K.GetTranslation()));
			Rot.Add(FQuat4f(K.GetRotation().GetNormalized()));
			Scale.Add(FVector3f(K.GetScale3D()));
		}
		if (!Model->IsValidBoneTrackName(Track.Key)) Controller.AddBoneCurve(Track.Key, false);
		bAllSet &= Controller.SetBoneTrackKeys(Track.Key, Pos, Rot, Scale, false);
	}
	Controller.CloseBracket(false);
	Sequence->MarkPackageDirty();
	return bAllSet ? MaxError : -1.f;
#else
	return -1.f;
#endif
}

#if WITH_EDITOR
static FString DescribeInput(const UEdGraphPin* Pin, int32 Depth = 0)
{
	if (Pin == nullptr) return TEXT("?");
	if (Pin->LinkedTo.Num() == 0) return Pin->DefaultValue;
	const UEdGraphPin* Source = Pin->LinkedTo[0];
	const UEdGraphNode* Node = Source->GetOwningNode();
	FString Text = Node->GetNodeTitle(ENodeTitleType::ListView).ToString().Replace(TEXT("\n"), TEXT(" ")) + TEXT(".") + Source->GetName();
	if (Depth > 5) return Text;
	TArray<FString> In;
	for (const UEdGraphPin* Other : Node->Pins)
	{
		if (Other->Direction == EGPD_Input && Other->PinName != TEXT("self") && Other->PinType.PinCategory != TEXT("exec")) In.Add(DescribeInput(Other, Depth + 1));
	}
	return In.Num() ? Text + TEXT("(") + FString::Join(In, TEXT(", ")) + TEXT(")") : Text;
}
#endif

TArray<FString> UShooterEditorUtils::ListAnimTransitions(UAnimBlueprint* AnimBlueprint)
{
	TArray<FString> Out;
#if WITH_EDITOR
	TArray<UAnimStateTransitionNode*> Nodes;
	if (AnimBlueprint) FBlueprintEditorUtils::GetAllNodesOfClass(AnimBlueprint, Nodes);
	for (const UAnimStateTransitionNode* Node : Nodes)
	{
		const UAnimStateNodeBase* From = Node->GetPreviousState();
		const UAnimStateNodeBase* To = Node->GetNextState();
		FString Rule;
		if (UAnimationTransitionGraph* Graph = Cast<UAnimationTransitionGraph>(Node->BoundGraph))
		{
			if (UAnimGraphNode_TransitionResult* Result = Graph->GetResultNode()) Rule = DescribeInput(Result->FindPin(TEXT("bCanEnterTransition")));
		}
		Out.Add(FString::Printf(TEXT("%s: %s -> %s | auto=%d at %.2f | blend %.2f | %s"), *Node->GetGraph()->GetName(), From ? *From->GetStateName() : TEXT("?"), To ? *To->GetStateName() : TEXT("?"),
			Node->bAutomaticRuleBasedOnSequencePlayerInState, Node->AutomaticRuleTriggerTime, Node->CrossfadeDuration, *Rule));
	}
#endif
	return Out;
}

int32 UShooterEditorUtils::SetTransitionAutomatic(UAnimBlueprint* AnimBlueprint, const FString& Machine, const FString& FromState, const FString& ToState, float TriggerTime, float BlendTime)
{
	int32 Count = 0;
#if WITH_EDITOR
	TArray<UAnimStateTransitionNode*> Nodes;
	if (AnimBlueprint) FBlueprintEditorUtils::GetAllNodesOfClass(AnimBlueprint, Nodes);
	for (UAnimStateTransitionNode* Node : Nodes)
	{
		const UAnimStateNodeBase* From = Node->GetPreviousState();
		const UAnimStateNodeBase* To = Node->GetNextState();
		if (From == nullptr || To == nullptr || Node->GetGraph()->GetName() != Machine || From->GetStateName() != FromState || To->GetStateName() != ToState) continue;
		Node->Modify();
		Node->bAutomaticRuleBasedOnSequencePlayerInState = true;
		Node->AutomaticRuleTriggerTime = TriggerTime;
		Node->CrossfadeDuration = BlendTime;
		++Count;
	}
	if (Count > 0)
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(AnimBlueprint);
		FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	}
#endif
	return Count;
}

FRotator UShooterEditorUtils::GetRefRootRotation(UAnimSequence* Sequence)
{
	if (Sequence == nullptr || Sequence->GetSkeleton() == nullptr) return FRotator::ZeroRotator;
	return Sequence->GetSkeleton()->GetReferenceSkeleton().GetRefBonePose()[0].Rotator();
}

int32 UShooterEditorUtils::CopyBoneTracks(UAnimSequence* From, UAnimSequence* To)
{
#if WITH_EDITOR
	if (From == nullptr || To == nullptr || From->GetSkeleton() != To->GetSkeleton()) return -1;
	const IAnimationDataModel* Src = From->GetDataModel();
	const IAnimationDataModel* Dst = To->GetDataModel();
	if (Src == nullptr || Dst == nullptr || Src->GetNumberOfKeys() != Dst->GetNumberOfKeys()) return -1;

	TArray<FName> Names;
	Src->GetBoneTrackNames(Names);
	int32 Copied = 0;
	IAnimationDataController& Controller = To->GetController();
	Controller.OpenBracket(FText::FromString(TEXT("Copy bone tracks")), false);
	for (const FName& Name : Names)
	{
		TArray<FTransform> Keys;
		Src->GetBoneTrackTransforms(Name, Keys);
		TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scale;
		for (const FTransform& K : Keys)
		{
			Pos.Add(FVector3f(K.GetTranslation()));
			Rot.Add(FQuat4f(K.GetRotation().GetNormalized()));
			Scale.Add(FVector3f(K.GetScale3D()));
		}
		if (!Dst->IsValidBoneTrackName(Name)) Controller.AddBoneCurve(Name, false);
		if (Controller.SetBoneTrackKeys(Name, Pos, Rot, Scale, false)) ++Copied;
	}
	Controller.CloseBracket(false);
	To->MarkPackageDirty();
	return Copied == Names.Num() ? Copied : -1;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::KeepOnlyBones(USkeletalMesh* Mesh, const TArray<FName>& Bones, float JointRadius)
{
#if WITH_EDITOR
	if (Mesh == nullptr) return -1;
	FMeshDescription Desc;
	if (!Mesh->CloneMeshDescription(0, Desc)) return -1;

	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	TSet<int32> Keep;
	for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
	{
		const int32 Parent = Ref.GetRawParentIndex(Bone);
		if (Bones.Contains(Ref.GetBoneName(Bone)) || (Parent != INDEX_NONE && Keep.Contains(Parent))) Keep.Add(Bone);
	}

	TArray<FVector> Joints;
	for (const FName& Bone : Bones)
	{
		FTransform Pose = FTransform::Identity;
		for (int32 i = Ref.FindRawBoneIndex(Bone); i != INDEX_NONE; i = Ref.GetRawParentIndex(i)) Pose = Pose * Ref.GetRawRefBonePose()[i];
		Joints.Add(Pose.GetLocation());
	}
	const FSkeletalMeshConstAttributes Attributes(Desc);
	const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
	const FSkinWeightsVertexAttributesConstRef Weights = Attributes.GetVertexSkinWeights();
	auto KeptWeight = [&](FVertexID Vertex)
	{
		float Sum = 0.f;
		for (const UE::AnimationCore::FBoneWeight Weight : Weights.Get(Vertex))
		{
			if (Keep.Contains(Weight.GetBoneIndex())) Sum += Weight.GetWeight();
		}
		for (const FVector& Joint : Joints)
		{
			if (FVector::DistSquared(Joint, FVector(Positions[Vertex])) < FMath::Square(JointRadius)) return 1.f;
		}
		return Sum;
	};
	TArray<FPolygonID> Remove;
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs())
	{
		bool bKeep = false;
		for (const FVertexID Vertex : Desc.GetPolygonVertices(Polygon)) bKeep |= KeptWeight(Vertex) >= 0.5f;
		if (!bKeep) Remove.Add(Polygon);
	}
	Mesh->Modify();
	Desc.DeletePolygons(Remove);
	FElementIDRemappings Remap;
	Desc.Compact(Remap);
	const int32 Left = Desc.Triangles().Num();
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Left;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::GivePiecesToBone(USkeletalMesh* Mesh, const FVector& Min, const FVector& Max, FName Bone)
{
#if WITH_EDITOR
	const int32 Index = Mesh ? Mesh->GetRefSkeleton().FindRawBoneIndex(Bone) : INDEX_NONE;
	FMeshDescription Desc;
	if (Index == INDEX_NONE || !Mesh->CloneMeshDescription(0, Desc)) return -1;
	const TVertexAttributesRef<FVector3f> Places = Desc.VertexAttributes().GetAttributesRef<FVector3f>(MeshAttribute::Vertex::Position);
	// What hangs together: the same triangle, or the same place
	TMap<FVertexID, FVertexID> Up;
	TMap<FIntVector, FVertexID> At;
	auto Root = [&Up](FVertexID V) { while (Up[V] != V) V = Up[V] = Up[Up[V]]; return V; };
	for (const FVertexID V : Desc.Vertices().GetElementIDs())
	{
		const FVector3f P = Places[V] * 100.f;
		const FVertexID First = At.FindOrAdd(FIntVector(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y), FMath::RoundToInt(P.Z)), V);
		Up.Add(V, V);
		Up[V] = Root(First);
	}
	for (const FTriangleID T : Desc.Triangles().GetElementIDs())
	{
		const TArrayView<const FVertexID> Corners = Desc.GetTriangleVertices(T);
		for (int32 i = 1; i < 3; ++i) Up[Root(Corners[i])] = Root(Corners[0]);
	}
	TMap<FVertexID, FBox> Sizes;
	for (const FVertexID V : Desc.Vertices().GetElementIDs()) Sizes.FindOrAdd(Root(V), FBox(ForceInit)) += FVector(Places[V]);
	FSkeletalMeshAttributes Attributes(Desc);
	FSkinWeightsVertexAttributesRef Weights = Attributes.GetVertexSkinWeights();
	const FBox Area(Min, Max);
	int32 Count = 0;
	for (const FVertexID V : Desc.Vertices().GetElementIDs())
	{
		const FBox& Size = Sizes[Root(V)];
		if (!Area.IsInsideOrOn(Size.Min) || !Area.IsInsideOrOn(Size.Max)) continue;
		Weights.Set(V, { UE::AnimationCore::FBoneWeight((FBoneIndexType)Index, 1.f) });
		++Count;
	}
	if (Count == 0) return 0;
	Mesh->Modify();
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Count;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::GiveBonesMaterial(USkeletalMesh* Mesh, const TArray<FName>& Bones, FName Slot, UMaterialInterface* Material, float BeyondX)
{
#if WITH_EDITOR
	if (Mesh == nullptr || Material == nullptr) return -1;
	FMeshDescription Desc;
	if (!Mesh->CloneMeshDescription(0, Desc)) return -1;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	TSet<int32> Mine;
	for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
	{
		const int32 Parent = Ref.GetRawParentIndex(Bone);
		if (Bones.Contains(Ref.GetBoneName(Bone)) || (Parent != INDEX_NONE && Mine.Contains(Parent))) Mine.Add(Bone);
	}
	FSkeletalMeshAttributes Attributes(Desc);
	const FSkinWeightsVertexAttributesRef Weights = Attributes.GetVertexSkinWeights();
	TArray<FPolygonID> Change;
	const TVertexAttributesRef<FVector3f> Places = Desc.VertexAttributes().GetAttributesRef<FVector3f>(MeshAttribute::Vertex::Position);
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs())
	{
		float Sum = 0.f;
		const TArray<FVertexID> Corners = Desc.GetPolygonVertices(Polygon);
		for (const FVertexID Vertex : Corners)
		{
			for (const UE::AnimationCore::FBoneWeight Weight : Weights.Get(Vertex)) if (Mine.Contains(Weight.GetBoneIndex())) Sum += Weight.GetWeight();
		}
		// Everything past a distance from the middle as well, so the edge is a clean ring
		bool bBeyond = BeyondX > 0.f;
		for (const FVertexID Vertex : Corners) bBeyond = bBeyond && FMath::Abs(Places[Vertex].X) >= BeyondX;
		if (bBeyond || Sum >= 0.5f * Corners.Num()) Change.Add(Polygon);
	}
	TPolygonGroupAttributesRef<FName> Names = Desc.PolygonGroupAttributes().GetAttributesRef<FName>(TEXT("ImportedMaterialSlotName"));
	if (!Names.IsValid()) return -1;
	FPolygonGroupID Group = INDEX_NONE;
	for (const FPolygonGroupID Each : Desc.PolygonGroups().GetElementIDs()) if (Names[Each] == Slot) Group = Each;
	if (Group == INDEX_NONE)
	{
		Group = Desc.CreatePolygonGroup();
		Names[Group] = Slot;
	}
	for (const FPolygonID Polygon : Change) Desc.SetPolygonPolygonGroup(Polygon, Group);

	Mesh->Modify();
	TArray<FSkeletalMaterial> Materials = Mesh->GetMaterials();
	FSkeletalMaterial* Existing = Materials.FindByPredicate([&](const FSkeletalMaterial& M) { return M.MaterialSlotName == Slot; });
	if (Existing) Existing->MaterialInterface = Material;
	else Materials.Add(FSkeletalMaterial(Material, Slot, Slot));
	Mesh->SetMaterials(Materials);
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Change.Num();
#else
	return -1;
#endif
}

TArray<FString> UShooterEditorUtils::SetFabrikRotation(UAnimBlueprint* AnimBlueprint, bool bCopyTargetRotation)
{
	TArray<FString> Out;
#if WITH_EDITOR
	if (AnimBlueprint == nullptr) return Out;
	TArray<UAnimGraphNode_Fabrik*> Nodes;
	FBlueprintEditorUtils::GetAllNodesOfClass(AnimBlueprint, Nodes);
	for (UAnimGraphNode_Fabrik* Fabrik : Nodes)
	{
		FString Line = FString::Printf(TEXT("%s: %s -> %s, space %d target %s, rotation source %d, pins:"), *Fabrik->GetName(), *Fabrik->Node.RootBone.BoneName.ToString(), *Fabrik->Node.TipBone.BoneName.ToString(),
			(int32)Fabrik->Node.EffectorTransformSpace.GetValue(), *Fabrik->Node.EffectorTarget.BoneReference.BoneName.ToString(), (int32)Fabrik->Node.EffectorRotationSource.GetValue());
		for (const UEdGraphPin* Pin : Fabrik->Pins) Line += FString::Printf(TEXT(" %s(%d)%s"), *Pin->PinName.ToString(), Pin->LinkedTo.Num(), Pin->LinkedTo.Num() ? *(TEXT("<-") + Pin->LinkedTo[0]->PinName.ToString()) : TEXT(""));
		Out.Add(Line);
		if (bCopyTargetRotation)
		{
			Fabrik->Modify();
			Fabrik->Node.EffectorRotationSource = BRS_CopyFromTarget;
		}
	}
	if (bCopyTargetRotation && Nodes.Num())
	{
		FBlueprintEditorUtils::MarkBlueprintAsModified(AnimBlueprint);
		FKismetEditorUtilities::CompileBlueprint(AnimBlueprint);
	}
#endif
	return Out;
}

TArray<FString> UShooterEditorUtils::MeshPolygonsInTube(USkeletalMesh* Mesh, float X, float Z, float Radius, float YMin, float YMax, bool bDelete)
{
	TArray<FString> Out;
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return Out;
	const FSkeletalMeshConstAttributes Attributes(Desc);
	const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TArray<FPolygonID> Remove;
	TMap<FIntVector, int32> Rings;
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs())
	{
		bool bIn = true;
		float Near = 1.e6f, Far = 0.f, Low = 1.e6f, High = -1.e6f;
		for (const FVertexID Vertex : Desc.GetPolygonVertices(Polygon))
		{
			const FVector3f P = Positions[Vertex];
			const float R = FMath::Sqrt(FMath::Square(P.X - X) + FMath::Square(P.Z - Z));
			bIn = bIn && R <= Radius && P.Y >= YMin && P.Y <= YMax;
			Near = FMath::Min(Near, R); Far = FMath::Max(Far, R);
			Low = FMath::Min(Low, P.Y); High = FMath::Max(High, P.Y);
		}
		if (!bIn) continue;
		Remove.Add(Polygon);
		++Rings.FindOrAdd(FIntVector(FMath::RoundToInt(Low * 10.f), FMath::RoundToInt(High * 10.f), FMath::RoundToInt(Near * 10.f) * 1000 + FMath::RoundToInt(Far * 10.f)));
	}
	for (const TPair<FIntVector, int32>& Ring : Rings)
	{
		Out.Add(FString::Printf(TEXT("%d polygons y %.1f..%.1f r %.1f..%.1f"), Ring.Value, Ring.Key.X / 10.f, Ring.Key.Y / 10.f, (Ring.Key.Z / 1000) / 10.f, (Ring.Key.Z % 1000) / 10.f));
	}
	if (bDelete && Remove.Num() > 0)
	{
		Mesh->Modify();
		Desc.DeletePolygons(Remove);
		FElementIDRemappings Remap;
		Desc.Compact(Remap);
		Mesh->CreateMeshDescription(0, MoveTemp(Desc));
		if (!Mesh->CommitMeshDescription(0)) Out.Add(TEXT("COMMIT FAILED"));
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}
#endif
	return Out;
}

TArray<FString> UShooterEditorUtils::MeshPiecesInBox(USkeletalMesh* Mesh, FBox Region, bool bDelete)
{
	TArray<FString> Out;
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return Out;
	const FSkeletalMeshConstAttributes Attributes(Desc);
	const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();

	// Vertices at the same place count as joined, so hard edges don't split a piece
	TMap<FIntVector, int32> Places;
	TArray<int32> Parent;
	auto Root = [&](int32 i) { while (Parent[i] != i) i = Parent[i] = Parent[Parent[i]]; return i; };
	auto PlaceOf = [&](FVertexID Vertex)
	{
		const FVector3f P = Positions[Vertex];
		const FIntVector Key(FMath::RoundToInt(P.X * 100.f), FMath::RoundToInt(P.Y * 100.f), FMath::RoundToInt(P.Z * 100.f));
		if (const int32* Found = Places.Find(Key)) return *Found;
		Parent.Add(Parent.Num());
		return Places.Add(Key, Parent.Num() - 1);
	};
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs())
	{
		int32 First = INDEX_NONE;
		for (const FVertexID Vertex : Desc.GetPolygonVertices(Polygon))
		{
			const int32 Place = PlaceOf(Vertex);
			if (First == INDEX_NONE) First = Place; else Parent[Root(Place)] = Root(First);
		}
	}
	TMap<int32, FBox> Bounds;
	TMap<int32, TArray<FPolygonID>> Members;
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs())
	{
		int32 Piece = INDEX_NONE;
		for (const FVertexID Vertex : Desc.GetPolygonVertices(Polygon))
		{
			Piece = Root(PlaceOf(Vertex));
			Bounds.FindOrAdd(Piece, FBox(ForceInit)) += FVector(Positions[Vertex]);
		}
		Members.FindOrAdd(Piece).Add(Polygon);
	}
	TArray<FPolygonID> Remove;
	for (const TPair<int32, FBox>& Piece : Bounds)
	{
		if (!Region.IsInsideOrOn(Piece.Value.Min) || !Region.IsInsideOrOn(Piece.Value.Max)) continue;
		Out.Add(FString::Printf(TEXT("%d polygons %s .. %s"), Members[Piece.Key].Num(), *Piece.Value.Min.ToCompactString(), *Piece.Value.Max.ToCompactString()));
		Remove.Append(Members[Piece.Key]);
	}
	if (bDelete && Remove.Num() > 0)
	{
		Mesh->Modify();
		Desc.DeletePolygons(Remove);
		FElementIDRemappings Remap;
		Desc.Compact(Remap);
		Mesh->CreateMeshDescription(0, MoveTemp(Desc));
		if (!Mesh->CommitMeshDescription(0)) Out.Add(TEXT("COMMIT FAILED"));
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
	}
#endif
	return Out;
}

int32 UShooterEditorUtils::BuildWeaponMesh(USkeletalMesh* Mesh, const TArray<UStaticMesh*>& Parts, const TArray<FName>& Bones, FTransform Fit, UMaterialInterface* Material)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || Parts.Num() != Bones.Num() || !Mesh->CloneMeshDescription(0, Desc)) return -1;

	TArray<FPolygonID> Old;
	for (const FPolygonID Polygon : Desc.Polygons().GetElementIDs()) Old.Add(Polygon);
	Desc.DeletePolygons(Old);
	FElementIDRemappings Remap;
	Desc.Compact(Remap);

	FSkeletalMeshAttributes Out(Desc);
	const FName Slot(TEXT("Weapon"));
	const FPolygonGroupID Group = Desc.CreatePolygonGroup();
	Out.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
	auto Positions = Out.GetVertexPositions();
	auto Normals = Out.GetVertexInstanceNormals();
	auto Tangents = Out.GetVertexInstanceTangents();
	auto Signs = Out.GetVertexInstanceBinormalSigns();
	auto Colors = Out.GetVertexInstanceColors();
	auto UVs = Out.GetVertexInstanceUVs();
	FSkinWeightsVertexAttributesRef Weights = Out.GetVertexSkinWeights();

	int32 Triangles = 0;
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		const int32 Bone = Mesh->GetRefSkeleton().FindBoneIndex(Bones[i]);
		const FMeshDescription* Part = Parts[i] ? Parts[i]->GetMeshDescription(0) : nullptr;
		if (Bone == INDEX_NONE || Part == nullptr) return -1;
		const FStaticMeshConstAttributes In(*Part);
		TMap<FVertexID, FVertexID> VertexMap;
		for (const FVertexID Vertex : Part->Vertices().GetElementIDs())
		{
			const FVertexID New = Desc.CreateVertex();
			Positions[New] = FVector3f(Fit.TransformPosition(FVector(In.GetVertexPositions()[Vertex])));
			const UE::AnimationCore::FBoneWeight Full(static_cast<FBoneIndexType>(Bone), 1.f);
			Weights.Set(New, MakeArrayView(&Full, 1));
			VertexMap.Add(Vertex, New);
		}
		TMap<FVertexInstanceID, FVertexInstanceID> InstanceMap;
		for (const FVertexInstanceID Instance : Part->VertexInstances().GetElementIDs())
		{
			const FVertexInstanceID New = Desc.CreateVertexInstance(VertexMap[Part->GetVertexInstanceVertex(Instance)]);
			Normals[New] = FVector3f(Fit.TransformVectorNoScale(FVector(In.GetVertexInstanceNormals()[Instance])));
			Tangents[New] = FVector3f(Fit.TransformVectorNoScale(FVector(In.GetVertexInstanceTangents()[Instance])));
			Signs[New] = In.GetVertexInstanceBinormalSigns()[Instance];
			Colors[New] = FVector4f(1.f, 1.f, 1.f, 1.f);
			UVs.Set(New, 0, In.GetVertexInstanceUVs().Get(Instance, 0));
			InstanceMap.Add(Instance, New);
		}
		for (const FTriangleID Triangle : Part->Triangles().GetElementIDs())
		{
			TArray<FVertexInstanceID> Corners;
			for (const FVertexInstanceID Corner : Part->GetTriangleVertexInstances(Triangle)) Corners.Add(InstanceMap[Corner]);
			Desc.CreatePolygon(Group, Corners);
			++Triangles;
		}
	}

	Mesh->Modify();
	TArray<FSkeletalMaterial> Materials;
	Materials.Add(FSkeletalMaterial(Material, Slot, Slot));
	Mesh->SetMaterials(Materials);
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	const bool bDone = Mesh->CommitMeshDescription(0);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return bDone ? Triangles : -1;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::ScaleEffectLights(UParticleSystem* Effect, float Radius, float Brightness)
{
	int32 Changed = 0;
#if WITH_EDITOR
	if (Effect == nullptr) return 0;
	auto Set = [](UParticleModuleLight* Light, FRawDistributionFloat& Value, float By)
	{
		float Low = 0.f, High = 0.f;
		Value.GetOutRange(Low, High);
		UDistributionFloatConstant* Plain = NewObject<UDistributionFloatConstant>(Light);
		Plain->Constant = High * By;
		Value.Distribution = Plain;
		Plain->bIsDirty = true;
		Value.Initialize();
	};
	for (UParticleEmitter* Emitter : Effect->Emitters)
	{
		if (Emitter == nullptr) continue;
		for (UParticleLODLevel* Level : Emitter->LODLevels)
		{
			if (Level == nullptr) continue;
			for (UParticleModule* Module : Level->Modules)
			{
				if (UParticleModuleLight* Light = Cast<UParticleModuleLight>(Module))
				{
					Light->Modify();
					Set(Light, Light->RadiusScale, Radius);
					if (Brightness != 1.f) Set(Light, Light->BrightnessOverLife, Brightness);
					++Changed;
				}
			}
		}
	}
	Effect->PostEditChange();
	Effect->MarkPackageDirty();
#endif
	return Changed;
}

bool UShooterEditorUtils::SetMeshSocket(USkeletalMesh* Mesh, FName Socket, FName Bone, FVector Location, FRotator Rotation)
{
#if WITH_EDITOR
	if (Mesh == nullptr || Mesh->GetRefSkeleton().FindBoneIndex(Bone) == INDEX_NONE) return false;
	Mesh->Modify();
	USkeletalMeshSocket* Mine = nullptr;
	for (USkeletalMeshSocket* Each : Mesh->GetMeshOnlySocketList()) if (Each && Each->SocketName == Socket) Mine = Each;
	if (Mine == nullptr)
	{
		Mine = NewObject<USkeletalMeshSocket>(Mesh);
		Mine->SocketName = Socket;
		Mesh->GetMeshOnlySocketList().Add(Mine);
	}
	Mine->BoneName = Bone;
	Mine->RelativeLocation = Location;
	Mine->RelativeRotation = Rotation;
	Mesh->RebuildSocketMap();
	Mesh->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

bool UShooterEditorUtils::LeanBoneForward(UAnimSequence* Sequence, FName Bone, float Degrees)
{
#if WITH_EDITOR
	if (Sequence == nullptr || Sequence->GetSkeleton() == nullptr || Sequence->GetDataModel() == nullptr) return false;
	const FReferenceSkeleton& Ref = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	const int32 Index = Ref.FindBoneIndex(Bone);
	if (Index == INDEX_NONE || !Model->IsValidBoneTrackName(Bone)) return false;
	TArray<FTransform> Keys;
	Model->GetBoneTrackTransforms(Bone, Keys);

	TArray<FQuat> ParentRotation;
	ParentRotation.Init(FQuat::Identity, Keys.Num());
	for (int32 Up = Ref.GetParentIndex(Index); Up != INDEX_NONE; Up = Ref.GetParentIndex(Up))
	{
		TArray<FTransform> UpKeys;
		if (Model->IsValidBoneTrackName(Ref.GetBoneName(Up))) Model->GetBoneTrackTransforms(Ref.GetBoneName(Up), UpKeys);
		for (int32 i = 0; i < Keys.Num(); ++i)
		{
			ParentRotation[i] = (UpKeys.IsValidIndex(i) ? UpKeys[i] : Ref.GetRefBonePose()[Up]).GetRotation() * ParentRotation[i];
		}
	}
	// The mesh faces +Y, so forward is a turn about -X
	const FQuat Lean(FVector(-1., 0., 0.), FMath::DegreesToRadians(Degrees));
	TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scale;
	for (int32 i = 0; i < Keys.Num(); ++i)
	{
		const FQuat P = ParentRotation[i];
		Pos.Add(FVector3f(Keys[i].GetTranslation()));
		Rot.Add(FQuat4f((P.Inverse() * Lean * P * Keys[i].GetRotation()).GetNormalized()));
		Scale.Add(FVector3f(Keys[i].GetScale3D()));
	}
	const bool bSet = Sequence->GetController().SetBoneTrackKeys(Bone, Pos, Rot, Scale, false);
	Sequence->MarkPackageDirty();
	return bSet;
#else
	return false;
#endif
}

bool UShooterEditorUtils::AddMontageSection(UAnimMontage* Montage, FName Section, UAnimSequence* Clip, float Seconds, float FinishAt)
{
#if WITH_EDITOR
	if (Montage == nullptr || Clip == nullptr || Seconds <= 0.f || Montage->SlotAnimTracks.Num() == 0) return false;
	if (Montage->GetSectionIndex(Section) != INDEX_NONE) return true;
	const FAnimNotifyEvent* Finish = Montage->Notifies.FindByPredicate([](const FAnimNotifyEvent& E) { return E.NotifyName.ToString().Contains(TEXT("ReloadFinished")); });
	if (Finish == nullptr) return false;
	const FAnimNotifyEvent Copy = *Finish;
	const float Start = Montage->GetPlayLength();
	Montage->Modify();
	FAnimSegment Segment;
	Segment.SetAnimReference(Clip, true);
	Segment.StartPos = Start;
	Segment.AnimStartTime = 0.f;
	Segment.AnimEndTime = FMath::Min(Clip->GetPlayLength(), Seconds);
	Segment.LoopingCount = 1;
	Segment.AnimPlayRate = Segment.AnimEndTime / Seconds;
	Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.Add(Segment);
	Montage->SetCompositeLength(Start + Seconds);
	const int32 Added = Montage->AddAnimCompositeSection(Section, Start);
	if (Added == INDEX_NONE) return false;
	Montage->CompositeSections[Added].NextSectionName = NAME_None;
	FAnimNotifyEvent& Event = Montage->Notifies.Add_GetRef(Copy);
	Event.Link(Montage, Start + FinishAt);
	Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Montage->CalculateOffsetForNotify(Start + FinishAt));
	Event.Guid = FGuid::NewGuid();
	Montage->PostEditChange();
	Montage->RefreshCacheData();
	Montage->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

int32 UShooterEditorUtils::AddClosingFrame(UAnimSequence* Sequence, bool bEaseLast)
{
#if WITH_EDITOR
	if (Sequence == nullptr || Sequence->GetDataModel() == nullptr) return -1;
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	TArray<FName> Names;
	Model->GetBoneTrackNames(Names);
	TMap<FName, TArray<FTransform>> Tracks;
	for (const FName& Name : Names) Model->GetBoneTrackTransforms(Name, Tracks.Add(Name));
	IAnimationDataController& Controller = Sequence->GetController();
	Controller.OpenBracket(FText::FromString(TEXT("Closing frame")), false);
	Controller.SetNumberOfFrames(FFrameNumber(Model->GetNumberOfFrames() + 1), false);
	int32 Done = 0;
	for (TPair<FName, TArray<FTransform>>& Track : Tracks)
	{
		TArray<FTransform>& Keys = Track.Value;
		if (Keys.Num() < 3) continue;
		if (bEaseLast) Keys.Last().Blend(Keys[Keys.Num() - 2], Keys[0], 0.5f);
		const FTransform First = Keys[0];
		Keys.Add(First);
		TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scale;
		for (const FTransform& K : Keys)
		{
			Pos.Add(FVector3f(K.GetTranslation()));
			Rot.Add(FQuat4f(K.GetRotation()));
			Scale.Add(FVector3f(K.GetScale3D()));
		}
		if (Controller.SetBoneTrackKeys(Track.Key, Pos, Rot, Scale, false)) ++Done;
	}
	Controller.CloseBracket(false);
	Sequence->MarkPackageDirty();
	return Done;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::CloseLoop(UAnimSequence* Sequence, int32 Frames, const TArray<FName>& SmoothBones, int32 SmoothPasses)
{
#if WITH_EDITOR
	if (Sequence == nullptr || Sequence->GetSkeleton() == nullptr || Sequence->GetDataModel() == nullptr) return -1;
	const FReferenceSkeleton& Ref = Sequence->GetSkeleton()->GetReferenceSkeleton();
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	TArray<FName> Names;
	Model->GetBoneTrackNames(Names);
	int32 Done = 0;
	for (const FName& Name : Names)
	{
		TArray<FTransform> Keys;
		Model->GetBoneTrackTransforms(Name, Keys);
		const int32 Last = Keys.Num() - 1;
		if (Last < Frames + 2) continue;
		// What has to be added to the last key to land on the first one, spread over the last Frames keys
		const FQuat Turn = Keys[0].GetRotation() * Keys[Last].GetRotation().Inverse();
		const FVector Shift = Keys[0].GetTranslation() - Keys[Last].GetTranslation();
		for (int32 i = Last - Frames; i <= Last; ++i)
		{
			const float Alpha = FMath::SmoothStep(0.f, 1.f, float(i - (Last - Frames)) / Frames);
			Keys[i].SetRotation((FQuat::Slerp(FQuat::Identity, Turn, Alpha) * Keys[i].GetRotation()).GetNormalized());
			Keys[i].AddToTranslation(Shift * Alpha);
		}
		bool bSmooth = false;
		for (int32 Bone = Ref.FindBoneIndex(Name); Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone)) bSmooth |= SmoothBones.Contains(Ref.GetBoneName(Bone));
		for (int32 Pass = 0; bSmooth && Pass < SmoothPasses; ++Pass)
		{
			const TArray<FTransform> Old = Keys;
			for (int32 i = 0; i <= Last; ++i)
			{
				const FTransform& Before = Old[i == 0 ? Last - 1 : i - 1];
				const FTransform& After = Old[i == Last ? 1 : i + 1];
				const FQuat Around = FQuat::Slerp(Before.GetRotation(), After.GetRotation(), 0.5f);
				Keys[i].SetRotation(FQuat::Slerp(Old[i].GetRotation(), Around, 0.5f).GetNormalized());
				Keys[i].SetTranslation(FMath::Lerp(Old[i].GetTranslation(), (Before.GetTranslation() + After.GetTranslation()) * 0.5, 0.5));
			}
		}
		TArray<FVector3f> Pos; TArray<FQuat4f> Rot; TArray<FVector3f> Scale;
		for (const FTransform& K : Keys)
		{
			Pos.Add(FVector3f(K.GetTranslation()));
			Rot.Add(FQuat4f(K.GetRotation()));
			Scale.Add(FVector3f(K.GetScale3D()));
		}
		if (Sequence->GetController().SetBoneTrackKeys(Name, Pos, Rot, Scale, false)) ++Done;
	}
	Sequence->MarkPackageDirty();
	return Done;
#else
	return -1;
#endif
}

TArray<FString> UShooterEditorUtils::SampleTopDown(FVector2D Center, float Size, int32 Cells, float TopZ, float BottomZ, const FString& File)
{
	TArray<FString> Names;
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr || Cells < 2) return Names;
	TMap<FString, int32> Index;
	TArray<uint8> Bytes;
	Bytes.Reserve(Cells * Cells * 8);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TopDown), true);
	for (int32 Row = 0; Row < Cells; ++Row)
	{
		for (int32 Col = 0; Col < Cells; ++Col)
		{
			const float X = Center.X + Size * (0.5f - (Row + 0.5f) / Cells), Y = Center.Y + Size * ((Col + 0.5f) / Cells - 0.5f);
			FHitResult Hit;
			float Z = BottomZ;
			int32 Which = -1;
			if (World->LineTraceSingleByObjectType(Hit, FVector(X, Y, TopZ), FVector(X, Y, BottomZ), FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllStaticObjects), Params))
			{
				Z = Hit.ImpactPoint.Z;
				const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent());
				const FString Name = Mesh ? GetNameSafe(Mesh->GetStaticMesh()) : GetNameSafe(Hit.GetComponent());
				const int32* Found = Index.Find(Name);
				Which = Found ? *Found : Index.Add(Name, Names.Add(Name));
			}
			Bytes.Append((const uint8*)&Z, 4);
			Bytes.Append((const uint8*)&Which, 4);
		}
	}
	FFileHelper::SaveArrayToFile(Bytes, *File);
#endif
	return Names;
}
