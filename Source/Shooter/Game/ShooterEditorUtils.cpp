#include "ShooterEditorUtils.h"
#include "PhysicsEngine/BodySetup.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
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
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/Level.h"
#include "StaticMeshCompiler.h"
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
#include "StaticMeshOperations.h"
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

int32 UShooterEditorUtils::MovePoints(USkeletalMesh* Mesh, const FVector& Min, const FVector& Max, const FVector& By)
{
	int32 Count = 0;
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return -1;
	const TVertexAttributesRef<FVector3f> Places = Desc.VertexAttributes().GetAttributesRef<FVector3f>(MeshAttribute::Vertex::Position);
	const FBox Area(Min, Max);
	for (const FVertexID V : Desc.Vertices().GetElementIDs())
	{
		if (!Area.IsInsideOrOn(FVector(Places[V]))) continue;
		Places[V] += FVector3f(By);
		++Count;
	}
	if (Count == 0) return 0;
	Mesh->Modify();
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
#endif
	return Count;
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

TArray<FVector> UShooterEditorUtils::SkeletalTriangles(USkeletalMesh* Mesh)
{
	TArray<FVector> Out;
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return Out;
	const auto Positions = FSkeletalMeshAttributes(Desc).GetVertexPositions();
	for (const FTriangleID Triangle : Desc.Triangles().GetElementIDs())
	{
		for (const FVertexInstanceID Corner : Desc.GetTriangleVertexInstances(Triangle)) Out.Add(FVector(Positions[Desc.GetVertexInstanceVertex(Corner)]));
	}
#endif
	return Out;
}

UStaticMesh* UShooterEditorUtils::GrownPart(UStaticMesh* Part, FVector About, float Size)
{
#if WITH_EDITOR
	UStaticMesh* Grown = Part ? DuplicateObject<UStaticMesh>(Part, GetTransientPackage()) : nullptr;
	FMeshDescription* Desc = Grown ? Grown->GetMeshDescription(0) : nullptr;
	if (Desc == nullptr) return nullptr;
	auto Positions = FStaticMeshAttributes(*Desc).GetVertexPositions();
	for (const FVertexID Vertex : Desc->Vertices().GetElementIDs()) Positions[Vertex] = FVector3f(About + (FVector(Positions[Vertex]) - About) * Size);
	return Grown;
#else
	return nullptr;
#endif
}

int32 UShooterEditorUtils::JoinMeshes(UStaticMesh* Mesh, const TArray<UStaticMesh*>& Others, const TArray<UMaterialInterface*>& Looks)
{
#if WITH_EDITOR
	FMeshDescription* Desc = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
	if (Desc == nullptr || Looks.Num() != Others.Num() + 1) return -1;
	const auto SlotOf = [](const UMaterialInterface* Look) { return Look ? Look->GetFName() : FName(TEXT("None")); };
	Mesh->Modify();
	for (const FPolygonGroupID Group : Desc->PolygonGroups().GetElementIDs()) FStaticMeshAttributes(*Desc).GetPolygonGroupMaterialSlotNames()[Group] = SlotOf(Looks[0]);
	for (int32 i = 0; i < Others.Num(); ++i)
	{
		const FMeshDescription* Source = Others[i] ? Others[i]->GetMeshDescription(0) : nullptr;
		if (Source == nullptr) return -1;
		FMeshDescription Part = *Source;
		for (const FPolygonGroupID Group : Part.PolygonGroups().GetElementIDs()) FStaticMeshAttributes(Part).GetPolygonGroupMaterialSlotNames()[Group] = SlotOf(Looks[i + 1]);
		FStaticMeshOperations::FAppendSettings Settings;
		FStaticMeshOperations::AppendMeshDescription(Part, *Desc, Settings);
	}
	TArray<FStaticMaterial> Slots;
	for (UMaterialInterface* Look : Looks)
	{
		if (!Slots.ContainsByPredicate([&](const FStaticMaterial& Slot) { return Slot.MaterialInterface == Look; })) Slots.Emplace(Look, SlotOf(Look), SlotOf(Look));
	}
	Mesh->SetStaticMaterials(Slots);
	Mesh->GetSectionInfoMap().Clear();
	for (int32 i = 0; i < Slots.Num(); ++i) Mesh->GetSectionInfoMap().Set(0, i, FMeshSectionInfo(i));
	const int32 Triangles = Desc->Triangles().Num();
	Mesh->CommitMeshDescription(0);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Triangles;
#else
	return -1;
#endif
}

TArray<FName> UShooterEditorUtils::FillMesh(UStaticMesh* Mesh, const FString& File)
{
	TArray<FName> Names;
#if WITH_EDITOR
	TArray<uint8> Bytes;
	if (Mesh == nullptr || !FFileHelper::LoadFileToArray(Bytes, *File)) return Names;
	int32 At = 0;
	auto Take = [&](void* To, int32 Size) { if (At + Size > Bytes.Num()) return false; FMemory::Memcpy(To, Bytes.GetData() + At, Size); At += Size; return true; };
	uint32 Mark = 0, Groups = 0;
	if (!Take(&Mark, 4) || Mark != 0x48534D4B || !Take(&Groups, 4)) return Names;
	FMeshDescription Desc;
	FStaticMeshAttributes Out(Desc);
	Out.Register();
	auto Positions = Out.GetVertexPositions();
	auto Normals = Out.GetVertexInstanceNormals();
	auto Colors = Out.GetVertexInstanceColors();
	auto UVs = Out.GetVertexInstanceUVs();
	struct FCorner { FVector3f Place, Way; uint8 Colour[4]; FVector2f Uv; };
	for (uint32 i = 0; i < Groups; ++i)
	{
		uint32 Length = 0, Corners = 0, Triangles = 0;
		ANSICHAR Name[64] = {};
		if (!Take(&Length, 4) || Length > 60 || !Take(Name, Length) || !Take(&Corners, 4) || !Take(&Triangles, 4)) return {};
		const FPolygonGroupID Group = Desc.CreatePolygonGroup();
		Names.Add(Name);
		Out.GetPolygonGroupMaterialSlotNames()[Group] = Names.Last();
		TArray<FCorner> All;
		TArray<FVertexID> Points;
		for (uint32 k = 0; k < Corners; ++k)
		{
			FCorner& Each = All.AddDefaulted_GetRef();
			if (!Take(&Each.Place, 12) || !Take(&Each.Way, 12) || !Take(Each.Colour, 4) || !Take(&Each.Uv, 8)) return {};
			Points.Add(Desc.CreateVertex());
			Positions[Points.Last()] = Each.Place;
		}
		for (uint32 k = 0; k < Triangles; ++k)
		{
			uint32 Ids[3];
			if (!Take(Ids, 12) || FMath::Max3(Ids[0], Ids[1], Ids[2]) >= Corners) return {};
			if (Ids[0] == Ids[1] || Ids[1] == Ids[2] || Ids[2] == Ids[0]) continue;   // no surface, and the engine stops at it
			FVertexInstanceID Made[3];
			for (int32 c = 0; c < 3; ++c)
			{
				const FCorner& Each = All[Ids[c]];
				Made[c] = Desc.CreateVertexInstance(Points[Ids[c]]);
				Normals[Made[c]] = Each.Way;
				Colors[Made[c]] = FVector4f(Each.Colour[0], Each.Colour[1], Each.Colour[2], Each.Colour[3]) / 255.f;
				UVs.Set(Made[c], 0, Each.Uv);
			}
			Desc.CreateTriangle(Group, Made);
		}
	}
	Mesh->Modify();
	TArray<FStaticMaterial> Slots;
	for (const FName Name : Names)
	{
		UMaterialInterface* Old = nullptr;
		for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials()) if (Slot.MaterialSlotName == Name) Old = Slot.MaterialInterface;
		Slots.Emplace(Old, Name, Name);
	}
	Mesh->SetStaticMaterials(Slots);
	const float Shares[] = { 1.f, 0.38f, 0.12f, 0.035f };
	Mesh->SetNumSourceModels(UE_ARRAY_COUNT(Shares));
	Mesh->bAutoComputeLODScreenSize = false;
	Mesh->GetSectionInfoMap().Clear();
	for (int32 Lod = 0; Lod < UE_ARRAY_COUNT(Shares); ++Lod)
	{
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(Lod);
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = true;
		Model.BuildSettings.bUseHighPrecisionTangentBasis = true;   // polished steel shows every step
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.ReductionSettings.PercentTriangles = Shares[Lod];
		Model.ScreenSize = Lod == 0 ? 1.f : Lod == 1 ? 0.16f : Lod == 2 ? 0.06f : 0.025f;
		for (int32 i = 0; i < Slots.Num(); ++i) Mesh->GetSectionInfoMap().Set(Lod, i, FMeshSectionInfo(i));
	}
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	Mesh->CommitMeshDescription(0);
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
#endif
	return Names;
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

int32 UShooterEditorUtils::AddWeaponSolid(USkeletalMesh* Mesh, FName Bone, FName Slot, UMaterialInterface* Material, const TArray<FVector>& From, const TArray<FVector>& To)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	const int32 Num = From.Num();
	const int32 BoneIndex = Mesh ? Mesh->GetRefSkeleton().FindBoneIndex(Bone) : INDEX_NONE;
	if (BoneIndex == INDEX_NONE || Num < 3 || To.Num() != Num || !Mesh->CloneMeshDescription(0, Desc)) return -1;
	FSkeletalMeshAttributes Out(Desc);
	auto Names = Out.GetPolygonGroupMaterialSlotNames();
	FPolygonGroupID Group = INDEX_NONE;
	for (const FPolygonGroupID Each : Desc.PolygonGroups().GetElementIDs()) if (Names[Each] == Slot) Group = Each;
	if (Group == INDEX_NONE)
	{
		Group = Desc.CreatePolygonGroup();
		Names[Group] = Slot;
	}
	auto Positions = Out.GetVertexPositions();
	auto Normals = Out.GetVertexInstanceNormals();
	auto Tangents = Out.GetVertexInstanceTangents();
	auto Signs = Out.GetVertexInstanceBinormalSigns();
	auto Colors = Out.GetVertexInstanceColors();
	auto UVs = Out.GetVertexInstanceUVs();
	FSkinWeightsVertexAttributesRef Weights = Out.GetVertexSkinWeights();
	FVector Middle = FVector::ZeroVector;
	TArray<FVertexID> Ids;
	for (const TArray<FVector>* Loop : { &From, &To })
	{
		for (const FVector& Corner : *Loop)
		{
			const FVertexID New = Desc.CreateVertex();
			Positions[New] = FVector3f(Corner);
			const UE::AnimationCore::FBoneWeight Full(static_cast<FBoneIndexType>(BoneIndex), 1.f);
			Weights.Set(New, MakeArrayView(&Full, 1));
			Ids.Add(New);
			Middle += Corner / (2. * Num);
		}
	}
	int32 Triangles = 0;
	auto Side = [&](FVertexID A, FVertexID B, FVertexID C)
	{
		const FVector P(Positions[A]), Q(Positions[B]), R(Positions[C]);
		FVector Normal = FVector::CrossProduct(P - Q, R - Q).GetSafeNormal();
		if (Normal.IsNearlyZero()) return;
		if ((Normal | ((P + Q + R) / 3. - Middle)) < 0.) { Swap(B, C); Normal = -Normal; }
		TArray<FVertexInstanceID> Corners;
		for (const FVertexID Vertex : { A, B, C })
		{
			const FVertexInstanceID New = Desc.CreateVertexInstance(Vertex);
			Normals[New] = FVector3f(Normal);
			Tangents[New] = FVector3f(FVector::CrossProduct(Normal, FMath::Abs(Normal.Z) > 0.9 ? FVector::XAxisVector : FVector::ZAxisVector).GetSafeNormal());
			Signs[New] = 1.f;
			Colors[New] = FVector4f(1.f, 1.f, 1.f, 1.f);
			UVs.Set(New, 0, FVector2f::ZeroVector);
			Corners.Add(New);
		}
		Desc.CreatePolygon(Group, Corners);
		++Triangles;
	};
	for (int32 i = 0; i < Num; ++i)
	{
		const int32 Next = (i + 1) % Num;
		Side(Ids[i], Ids[Next], Ids[Num + Next]);
		Side(Ids[i], Ids[Num + Next], Ids[Num + i]);
		if (i > 0 && Next > 0) { Side(Ids[0], Ids[i], Ids[Next]); Side(Ids[Num], Ids[Num + i], Ids[Num + Next]); }
	}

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
	return Triangles;
#else
	return -1;
#endif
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
	// The engine links a new last section behind the one before it, which would then play on into another gun's reload: nothing leads into ours
	auto Unlink = [Montage, Section]() { for (FCompositeSection& One : Montage->CompositeSections) if (One.NextSectionName == Section && One.SectionName != Section) One.NextSectionName = NAME_None; };
	if (Montage->GetSectionIndex(Section) != INDEX_NONE)
	{
		Montage->Modify();
		Unlink();
		Montage->MarkPackageDirty();
		return true;
	}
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
	Unlink();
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

int32 UShooterEditorUtils::BuildNavigation()
{
	int32 Tiles = 0;
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr) return 0;
	FStaticMeshCompilingManager::Get().FinishAllCompilation();
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorMode);
	FNavigationSystem::Build(*World);
	for (TActorIterator<ARecastNavMesh> It(World); It; ++It) { It->MarkPackageDirty(); Tiles += It->GetNavMeshTilesCount(); }
#endif
	return Tiles;
}

bool UShooterEditorUtils::ForgetBakedLight()
{
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr) return false;
	World->PersistentLevel->Modify();
	World->PersistentLevel->MapBuildData = nullptr;
	World->PersistentLevel->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

int32 UShooterEditorUtils::WakeCollision()
{
	int32 Made = 0;
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr) return 0;
	FStaticMeshCompilingManager::Get().FinishAllCompilation();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TInlineComponentArray<UPrimitiveComponent*> All(*It);
		for (UPrimitiveComponent* Each : All)
		{
			if (!Each->IsRegistered()) Each->RegisterComponent();
			if (!Each->IsPhysicsStateCreated()) { Each->RecreatePhysicsState(); Made += Each->IsPhysicsStateCreated(); }
		}
	}
	UE_LOG(LogTemp, Display, TEXT("[Wake] physics scene %d, made %d"), World->GetPhysicsScene() != nullptr, Made);
#endif
	return Made;
}

bool UShooterEditorUtils::DropOldHull(UStaticMesh* Mesh)
{
#if WITH_EDITOR
	UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
	if (Body == nullptr || Body->CollisionTraceFlag != CTF_UseComplexAsSimple) return false;
	Body->Modify();
	Body->RemoveSimpleCollision();
	Body->InvalidatePhysicsData();
	Body->CreatePhysicsMeshes();
	Mesh->CreateNavCollision(true);
	Mesh->MarkPackageDirty();
	return Body->AggGeom.GetElementCount() == 0;
#else
	return false;
#endif
}

AActor* UShooterEditorUtils::PlantMany(UStaticMesh* Mesh, const TArray<FTransform>& Where, UMaterialInterface* Look, float FarStart, float FarEnd, bool bShadow, bool bThin)
{
#if WITH_EDITOR
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr || Mesh == nullptr || Where.Num() == 0) return nullptr;
	AActor* Bed = World->SpawnActor<AActor>();
	UHierarchicalInstancedStaticMeshComponent* All = NewObject<UHierarchicalInstancedStaticMeshComponent>(Bed, TEXT("All"), RF_Transactional);
	Bed->SetRootComponent(All);
	Bed->AddInstanceComponent(All);
	All->SetMobility(EComponentMobility::Static);
	All->SetStaticMesh(Mesh);
	if (Look) for (int32 i = 0; i < Mesh->GetStaticMaterials().Num(); ++i) All->SetMaterial(i, Look);
	All->SetCollisionProfileName(TEXT("NoCollision"));
	All->SetCanEverAffectNavigation(false);
	All->SetCastShadow(bShadow);
	All->bAffectDistanceFieldLighting = false;
	All->bAffectDynamicIndirectLighting = false;
	All->bEnableDensityScaling = bThin;
	All->SetCullDistances(FMath::RoundToInt32(FarStart), FMath::RoundToInt32(FarEnd));
	All->RegisterComponent();
	All->AddInstances(Where, false, true);
	All->BuildTreeIfOutdated(false, true);
	Bed->MarkPackageDirty();
	return Bed;
#else
	return nullptr;
#endif
}

bool UShooterEditorUtils::AddMontageNotify(UAnimMontage* Montage, FName Section, const FString& Like, float At, bool bFirst)
{
#if WITH_EDITOR
	const int32 Index = Montage ? Montage->GetSectionIndex(Section) : INDEX_NONE;
	const FAnimNotifyEvent* Found = Montage ? Montage->Notifies.FindByPredicate([&Like](const FAnimNotifyEvent& E) { return E.NotifyName.ToString().Contains(Like); }) : nullptr;
	if (Index == INDEX_NONE || Found == nullptr) return false;
	const FAnimNotifyEvent Copy = *Found;
	const float Start = Montage->GetAnimCompositeSection(Index).GetTime();
	Montage->Modify();
	if (bFirst) Montage->Notifies.RemoveAll([&](const FAnimNotifyEvent& E) { return E.NotifyName == Copy.NotifyName && Montage->GetSectionIndexFromPosition(E.GetTriggerTime()) == Index; });
	FAnimNotifyEvent& Event = Montage->Notifies.Add_GetRef(Copy);
	Event.Link(Montage, Start + At);
	Event.TriggerTimeOffset = GetTriggerTimeOffsetForType(Montage->CalculateOffsetForNotify(Start + At));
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

TArray<FString> UShooterEditorUtils::DescribeMontage(const UAnimMontage* Montage)
{
	TArray<FString> Lines;
#if WITH_EDITOR
	if (Montage == nullptr) return Lines;
	for (const FCompositeSection& Section : Montage->CompositeSections) Lines.Add(FString::Printf(TEXT("section %s %.4f"), *Section.SectionName.ToString(), Section.GetTime()));
	for (const FSlotAnimationTrack& Slot : Montage->SlotAnimTracks)
		for (const FAnimSegment& Clip : Slot.AnimTrack.AnimSegments)
			Lines.Add(FString::Printf(TEXT("clip %.4f %.4f %.4f %.4f %s"), Clip.StartPos, Clip.AnimStartTime, Clip.AnimEndTime, Clip.AnimPlayRate, *GetPathNameSafe(Clip.GetAnimReference())));
#endif
	return Lines;
}

int32 UShooterEditorUtils::FitJoints(UPhysicsAsset* Asset, USkeletalMesh* Mesh, float Size)
{
#if WITH_EDITOR
	if (Asset == nullptr || Mesh == nullptr) return 0;
	Asset->Modify();
	Asset->SetPreviewMesh(Mesh, false);
	const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
	int32 Fitted = 0;
	for (UPhysicsConstraintTemplate* Each : Asset->ConstraintSetup)
	{
		if (Each == nullptr || Bones.FindBoneIndex(Each->DefaultInstance.ConstraintBone1) == INDEX_NONE || Bones.FindBoneIndex(Each->DefaultInstance.ConstraintBone2) == INDEX_NONE) continue;
		Each->Modify();
		Each->DefaultInstance.SnapTransformsToDefault(EConstraintTransformComponentFlags::AllPosition, Asset);
		Each->SetDefaultProfile(Each->DefaultInstance);
		++Fitted;
	}
	for (USkeletalBodySetup* Each : Asset->SkeletalBodySetups)
	{
		if (Each == nullptr || FMath::IsNearlyEqual(Size, 1.f)) continue;
		Each->Modify();
		for (FKSphylElem& Pill : Each->AggGeom.SphylElems) { Pill.Radius *= Size; Pill.Length *= Size; }
		for (FKBoxElem& Box : Each->AggGeom.BoxElems) { Box.X *= Size; Box.Y *= Size; Box.Z *= Size; }
		Each->InvalidatePhysicsData();
		Each->CreatePhysicsMeshes();
	}
	Asset->UpdateBodySetupIndexMap();
	Asset->UpdateBoundsBodiesArray();
	Asset->MarkPackageDirty();
	return Fitted;
#else
	return 0;
#endif
}

bool UShooterEditorUtils::WriteSkinned(USkeletalMesh* Mesh, const FString& File)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return false;
	const FSkeletalMeshConstAttributes In(Desc);
	const auto Places = In.GetVertexPositions();
	const FSkinWeightsVertexAttributesConstRef Weights = In.GetVertexSkinWeights();
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	FString Text;
	TArray<FTransform> Pose = Ref.GetRawRefBonePose();
	for (int32 i = 0; i < Pose.Num(); ++i)
	{
		if (const int32 Up = Ref.GetRawParentIndex(i); Up != INDEX_NONE) Pose[i] = Pose[i] * Pose[Up];
		const FVector At = Pose[i].GetLocation(), X = Pose[i].GetUnitAxis(EAxis::X);
		Text += FString::Printf(TEXT("B %d %s %.4f %.4f %.4f %.4f %.4f %.4f\n"), i, *Ref.GetBoneName(i).ToString(), At.X, At.Y, At.Z, X.X, X.Y, X.Z);
	}
	TMap<FVertexID, int32> Number;
	for (const FVertexID V : Desc.Vertices().GetElementIDs())
	{
		Number.Add(V, Number.Num());
		Text += FString::Printf(TEXT("V %.4f %.4f %.4f"), Places[V].X, Places[V].Y, Places[V].Z);
		for (const UE::AnimationCore::FBoneWeight Weight : Weights.Get(V)) Text += FString::Printf(TEXT(" %d:%.3f"), (int32)Weight.GetBoneIndex(), Weight.GetWeight());
		Text += TEXT("\n");
	}
	for (const FTriangleID T : Desc.Triangles().GetElementIDs())
	{
		const TArrayView<const FVertexID> C = Desc.GetTriangleVertices(T);
		Text += FString::Printf(TEXT("T %d %d %d %d\n"), Number[C[0]], Number[C[1]], Number[C[2]], Desc.GetTrianglePolygonGroup(T).GetValue());
	}
	return FFileHelper::SaveStringToFile(Text, *File);
#else
	return false;
#endif
}

int32 UShooterEditorUtils::FillHands(USkeletalMesh* Mesh, USkeletalMesh* From, const FString& File, const TArray<FName>& Off, float OffWeight)
{
#if WITH_EDITOR
	TArray<uint8> Bytes;
	FMeshDescription Was, Desc;
	if (Mesh == nullptr || From == nullptr || !FFileHelper::LoadFileToArray(Bytes, *File) || !From->CloneMeshDescription(0, Was)) return -1;
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	// The sleeves are copied over one by one: the mesh as it was made from the asset can't be added to, its lists have different lengths
	FSkeletalMeshAttributes Out(Desc);
	Out.Register();
	Desc.SetNumUVChannels(4);
	Out.GetVertexInstanceUVs().SetNumChannels(4);
	auto Positions = Out.GetVertexPositions();
	auto Normals = Out.GetVertexInstanceNormals();
	auto Colors = Out.GetVertexInstanceColors();
	auto UVs = Out.GetVertexInstanceUVs();
	FSkinWeightsVertexAttributesRef Weights = Out.GetVertexSkinWeights();
	struct FWeave { FVector At[3]; FVector2f Uv[3]; FPolygonGroupID Group; };
	TArray<FWeave> Weave;
	{
		FSkeletalMeshConstAttributes In(Was);
		TSet<int32> Gone;
		for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone) if (Off.Contains(Ref.GetBoneName(Bone)) || Gone.Contains(Ref.GetRawParentIndex(Bone))) Gone.Add(Bone);
		const auto InPlaces = In.GetVertexPositions();
		const auto InWays = In.GetVertexInstanceNormals();
		const auto InColors = In.GetVertexInstanceColors();
		const auto InUVs = In.GetVertexInstanceUVs();
		const auto InWeights = In.GetVertexSkinWeights();
		FVector Wrists[2] = { FVector(-1.e6, 0., 0.), FVector(1.e6, 0., 0.) };
		for (const FName Name : Off)
		{
			FTransform At = FTransform::Identity;
			for (int32 Bone = Ref.FindRawBoneIndex(Name); Bone != INDEX_NONE; Bone = Ref.GetRawParentIndex(Bone)) At = At * Ref.GetRawRefBonePose()[Bone];
			Wrists[At.GetLocation().X < 0. ? 0 : 1] = At.GetLocation();
		}
		TMap<FVertexID, FVertexID> Points;
		TMap<FPolygonGroupID, FPolygonGroupID> Groups;
		for (const FPolygonGroupID Group : Was.PolygonGroups().GetElementIDs())
		{
			Groups.Add(Group, Desc.CreatePolygonGroup());
			Out.GetPolygonGroupMaterialSlotNames()[Groups[Group]] = In.GetPolygonGroupMaterialSlotNames()[Group];
		}
		for (const FTriangleID Triangle : Was.Triangles().GetElementIDs())
		{
			bool bOff = true;
			for (const FVertexID Vertex : Was.GetTriangleVertices(Triangle))
			{
				float Sum = 0.f;
				for (const UE::AnimationCore::FBoneWeight Weight : InWeights.Get(Vertex)) if (Gone.Contains(Weight.GetBoneIndex())) Sum += Weight.GetWeight();
				bOff &= Sum >= OffWeight;
			}
			// What reaches past the wrist is glove, and so is the narrow piece inside the sleeve; the sleeve's own end is wider
			bool bPast = false, bNarrow = true, bNear = false;
			for (const FVertexID Vertex : Was.GetTriangleVertices(Triangle))
			{
				const FVector At(InPlaces[Vertex]);
				const FVector& Wrist = Wrists[At.X < 0. ? 0 : 1];
				const double Along = FMath::Abs(At.X) - FMath::Abs(Wrist.X);
				bPast |= Along > 1.;
				bNear |= Along > -3.6;
				bNarrow &= FVector2D(At.Y - Wrist.Y, At.Z - Wrist.Z).Size() < 4.6;
			}
			// The sleeve too, from the elbow on; its picture goes to the new one
			bool bSleeve = true;
			for (const FVertexID Vertex : Was.GetTriangleVertices(Triangle)) bSleeve &= FMath::Abs(InPlaces[Vertex].X) - FMath::Abs(Wrists[InPlaces[Vertex].X < 0.f ? 0 : 1].X) > -24.5;
			if (bSleeve && !bPast && !(bNarrow && bNear))
			{
				FWeave& Each = Weave.AddDefaulted_GetRef();
				Each.Group = Groups[Was.GetTrianglePolygonGroup(Triangle)];
				int32 k = 0;
				for (const FVertexInstanceID Corner : Was.GetTriangleVertexInstances(Triangle))
				{
					Each.At[k] = FVector(InPlaces[Was.GetVertexInstanceVertex(Corner)]);
					Each.Uv[k++] = InUVs.Get(Corner, 0);
				}
			}
			if (bSleeve || bOff || bPast || (bNarrow && bNear)) continue;
			FVertexInstanceID Made[3];
			int32 c = 0;
			for (const FVertexInstanceID Corner : Was.GetTriangleVertexInstances(Triangle))
			{
				const FVertexID Vertex = Was.GetVertexInstanceVertex(Corner);
				if (!Points.Contains(Vertex))
				{
					const FVertexID New = Points.Add(Vertex, Desc.CreateVertex());
					// The cuffs were made for mittens: closer round a real wrist, as wide as before at the elbow
					FVector Place(InPlaces[Vertex]);
					const FVector& Wrist = Wrists[Place.X < 0. ? 0 : 1];
					const double Slim = FMath::Lerp(1., 0.80, FMath::SmoothStep(-24., -7., FMath::Abs(Place.X) - FMath::Abs(Wrist.X)));
					Place.Y = Wrist.Y + (Place.Y - Wrist.Y) * Slim;
					Place.Z = Wrist.Z + (Place.Z - Wrist.Z) * Slim;
					Positions[New] = FVector3f(Place);
					TArray<UE::AnimationCore::FBoneWeight> Skin;
					for (const UE::AnimationCore::FBoneWeight Weight : InWeights.Get(Vertex)) Skin.Add(Weight);
					Weights.Set(New, UE::AnimationCore::FBoneWeights::Create(Skin));
				}
				Made[c] = Desc.CreateVertexInstance(Points[Vertex]);
				Normals[Made[c]] = InWays[Corner];
				Colors[Made[c]] = InColors[Corner];
				UVs.Set(Made[c], 0, InUVs.Get(Corner, 0));
				++c;
			}
			Desc.CreateTriangle(Groups[Was.GetTrianglePolygonGroup(Triangle)], Made);
		}
	}
	int32 At = 0;
	auto Take = [&](void* To, int32 Size) { if (At + Size > Bytes.Num()) return false; FMemory::Memcpy(To, Bytes.GetData() + At, Size); At += Size; return true; };
	auto Word = [&](FName& Name) { uint32 Length = 0; ANSICHAR Text[64] = {}; if (!Take(&Length, 4) || Length > 60 || !Take(Text, Length)) return false; Name = Text; return true; };
	uint32 Mark = 0, BoneNum = 0, Groups = 0;
	if (!Take(&Mark, 4) || Mark != 0x32444E48 || !Take(&BoneNum, 4) || BoneNum > 200) return -1;   // "HND2"
	TArray<int32> Bones;
	TArray<TPair<int32, FVector>> Joints;   // these hands have their own places for the knuckles
	for (uint32 i = 0; i < BoneNum; ++i)
	{
		FName Name;
		uint32 bMoved = 0;
		FVector3f Place;
		if (!Word(Name) || !Take(&bMoved, 4) || !Take(&Place, 12)) return -1;
		Bones.Add(Ref.FindRawBoneIndex(Name));
		if (Bones.Last() == INDEX_NONE) return -1;
		if (bMoved) Joints.Emplace(Bones.Last(), FVector(Place));
	}
	if (!Take(&Groups, 4)) return -1;
	struct FCorner { FVector3f Place, Way; uint8 Colour[4]; FVector2f Uv[4]; uint8 Bone[4]; uint8 Weight[4]; };
	TArray<FSkeletalMaterial> Slots = From->GetMaterials();
	for (uint32 i = 0; i < Groups; ++i)
	{
		FName Name;
		uint32 Corners = 0, Triangles = 0;
		if (!Word(Name) || !Take(&Corners, 4) || !Take(&Triangles, 4)) return -1;
		const bool bWoven = Name == TEXT("Sleeve");   // wears the picture of the old one
		const FPolygonGroupID Group = bWoven ? FPolygonGroupID(0) : Desc.CreatePolygonGroup();
		if (!bWoven) Out.GetPolygonGroupMaterialSlotNames()[Group] = Name;
		UMaterialInterface* Old = nullptr;
		for (const FSkeletalMaterial& Slot : Mesh->GetMaterials()) if (Slot.MaterialSlotName == Name) Old = Slot.MaterialInterface;
		if (!bWoven) Slots.Emplace(Old, Name, Name);
		TArray<FCorner> All;
		TArray<FVertexID> Points;
		for (uint32 k = 0; k < Corners; ++k)
		{
			FCorner& Each = All.AddDefaulted_GetRef();
			if (!Take(&Each.Place, 12) || !Take(&Each.Way, 12) || !Take(Each.Colour, 4) || !Take(Each.Uv, 32) || !Take(Each.Bone, 4) || !Take(Each.Weight, 4)) return -1;
			Points.Add(Desc.CreateVertex());
			Positions[Points.Last()] = Each.Place;
			TArray<UE::AnimationCore::FBoneWeight> Skin;
			for (int32 w = 0; w < 4; ++w) if (Each.Weight[w] > 0 && Bones.IsValidIndex(Each.Bone[w])) Skin.Add(UE::AnimationCore::FBoneWeight((FBoneIndexType)Bones[Each.Bone[w]], Each.Weight[w] / 255.f));
			Weights.Set(Points.Last(), UE::AnimationCore::FBoneWeights::Create(Skin));
		}
		for (uint32 k = 0; k < Triangles; ++k)
		{
			uint32 Ids[3];
			if (!Take(Ids, 12) || FMath::Max3(Ids[0], Ids[1], Ids[2]) >= Corners) return -1;
			if (Ids[0] == Ids[1] || Ids[1] == Ids[2] || Ids[2] == Ids[0]) continue;
			FVertexInstanceID Made[3];
			for (int32 c = 0; c < 3; ++c)
			{
				const FCorner& Each = All[Ids[c]];
				Made[c] = Desc.CreateVertexInstance(Points[Ids[c]]);
				Normals[Made[c]] = Each.Way;
				Colors[Made[c]] = FVector4f(Each.Colour[0], Each.Colour[1], Each.Colour[2], Each.Colour[3]) / 255.f;
				for (int32 u = 0; u < 4; ++u) UVs.Set(Made[c], u, Each.Uv[u]);
			}
			const FWeave* Near = nullptr;
			if (bWoven)
			{
				const FVector Middle = FVector(All[Ids[0]].Place + All[Ids[1]].Place + All[Ids[2]].Place) / 3.;
				double Best = 1.e9;
				for (const FWeave& Each : Weave)
				{
					const double Far = (FMath::ClosestPointOnTriangleToPoint(Middle, Each.At[0], Each.At[1], Each.At[2]) - Middle).SizeSquared();
					if (Far < Best) { Best = Far; Near = &Each; }
				}
			}
			if (Near) for (int32 c = 0; c < 3; ++c)
			{
				const FVector On = FMath::ClosestPointOnTriangleToPoint(FVector(All[Ids[c]].Place), Near->At[0], Near->At[1], Near->At[2]);
				const FVector Share = FMath::ComputeBaryCentric2D(On, Near->At[0], Near->At[1], Near->At[2]);
				UVs.Set(Made[c], 0, Near->Uv[0] * (float)Share.X + Near->Uv[1] * (float)Share.Y + Near->Uv[2] * (float)Share.Z);
			}
			Desc.CreateTriangle(Near ? Near->Group : Group, Made);
		}
	}
	const int32 Left = Desc.Triangles().Num();
	Mesh->Modify();
	Mesh->SetMaterials(Slots);
	{
		// Only where the joints are; how they are turned is what the animations count on
		TArray<FTransform> Local = Ref.GetRawRefBonePose(), Whole;
		for (int32 Bone = 0; Bone < Local.Num(); ++Bone) Whole.Add(Ref.GetRawParentIndex(Bone) == INDEX_NONE ? Local[Bone] : Local[Bone] * Whole[Ref.GetRawParentIndex(Bone)]);
		for (const TPair<int32, FVector>& Joint : Joints) Whole[Joint.Key].SetLocation(Joint.Value);
		FReferenceSkeletonModifier Change(Mesh->GetRefSkeleton(), Mesh->GetSkeleton());
		for (const TPair<int32, FVector>& Joint : Joints)
		{
			Local[Joint.Key].SetLocation(Whole[Joint.Key].GetRelativeTransform(Whole[Ref.GetRawParentIndex(Joint.Key)]).GetLocation());
			Change.UpdateRefPoseTransform(Joint.Key, Local[Joint.Key]);
		}
	}
	Mesh->GetRefBasesInvMatrix().Reset();
	Mesh->CalculateInvRefMatrices();
	if (FSkeletalMeshLODInfo* Lod = Mesh->GetLODInfo(0))
	{
		Lod->BuildSettings.bRecomputeNormals = false;
		Lod->BuildSettings.bRecomputeTangents = true;
		Lod->BuildSettings.bUseFullPrecisionUVs = true;
	}
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Left;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::SetLodShares(USkeletalMesh* Mesh, const TArray<float>& Shares)
{
#if WITH_EDITOR
	if (Mesh == nullptr) return -1;
	int32 Set = 0;
	for (int32 i = 0; i < Shares.Num(); ++i)
	{
		FSkeletalMeshLODInfo* Lod = Mesh->GetLODInfo(i);
		if (Lod == nullptr) break;
		Lod->ReductionSettings.TerminationCriterion = SMTC_NumOfTriangles;
		Lod->ReductionSettings.NumOfTrianglesPercentage = Shares[i];
		Lod->ReductionSettings.BaseLOD = 0;
		++Set;
	}
	return Set;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::TrimHands(USkeletalMesh* Mesh, float Beyond)
{
#if WITH_EDITOR
	if (Mesh == nullptr) return -1;
	int32 All = 0;
	float Edge = 0.f;   // where the sleeve ends
	// The levels for further away are meshes of their own
	for (int32 Lod = 0; Lod < Mesh->GetLODNum(); ++Lod)
	{
		FMeshDescription Desc;
		if (!Mesh->HasMeshDescription(Lod) || !Mesh->CloneMeshDescription(Lod, Desc)) continue;
		FSkeletalMeshConstAttributes In(Desc);
		const auto Places = In.GetVertexPositions();
		const auto UVs = In.GetVertexInstanceUVs();
		// Pieces as they are cut out in the picture: a sleeve and its closing edge are others than the glove in it
		TMap<FIntVector, int32> Known;
		TArray<int32> Of, First;
		TArray<float> From;
		auto Top = [&Of](int32 Id) { while (Of[Id] != Id) Id = Of[Id] = Of[Of[Id]]; return Id; };
		TArray<FTriangleID> All3;
		for (const FTriangleID Each : Desc.Triangles().GetElementIDs())
		{
			int32 One = INDEX_NONE;
			for (const FVertexInstanceID Corner : Desc.GetTriangleVertexInstances(Each))
			{
				const FVertexID Vertex = Desc.GetVertexInstanceVertex(Corner);
				const FVector2f UV = UVs.Get(Corner, 0);
				const FIntVector Key(Vertex.GetValue(), FMath::RoundToInt(UV.X * 2000.f), FMath::RoundToInt(UV.Y * 2000.f));
				int32* Has = Known.Find(Key);
				const int32 Id = Has ? *Has : Known.Add(Key, Of.Add(Of.Num()));
				if (Has == nullptr) From.Add(FMath::Abs(Places[Vertex].X));
				if (One == INDEX_NONE) { One = Id; First.Add(Id); All3.Add(Each); continue; }
				const int32 A = Top(One), B = Top(Id);
				if (A != B) { Of[B] = A; From[A] = FMath::Min(From[A], From[B]); }
			}
		}
		TArray<FTriangleID> Gone;
		for (int32 i = 0; i < All3.Num(); ++i)
		{
			float Far = 0.f;
			for (const FVertexID Vertex : Desc.GetTriangleVertices(All3[i])) Far = FMath::Max(Far, FMath::Abs(Places[Vertex].X));
			// In the levels for further away the pieces have grown together: what is past the sleeve's edge of the first level goes in any case
			if (From[Top(First[i])] > Beyond || (Lod > 0 && Far > Edge + 0.6f)) Gone.Add(All3[i]);
			else if (Lod == 0) Edge = FMath::Max(Edge, Far);
		}
		if (Lod == 0)
		{
			// What there is round the wrist, to find where a sleeve ends and the glove in it begins
			TMap<int32, FBox3f> Pieces;
			TMap<int32, int32> Sizes;
			for (int32 i = 0; i < All3.Num(); ++i)
			{
				++Sizes.FindOrAdd(Top(First[i]));
				for (const FVertexID Vertex : Desc.GetTriangleVertices(All3[i])) Pieces.FindOrAdd(Top(First[i]), FBox3f(ForceInit)) += FVector3f(FMath::Abs(Places[Vertex].X), Places[Vertex].Y, Places[Vertex].Z);
			}
			for (const TPair<int32, FBox3f>& Each : Pieces) if (Each.Value.Max.X > 68.f)
				UE_LOG(LogTemp, Display, TEXT("[Trim] piece of %d: %.1f to %.1f, %.1f wide, %.1f high"), Sizes[Each.Key], Each.Value.Min.X, Each.Value.Max.X, Each.Value.GetSize().Y, Each.Value.GetSize().Z);
		}
		UE_LOG(LogTemp, Display, TEXT("[Trim] %s level %d: %d of %d triangles off"), *Mesh->GetName(), Lod, Gone.Num(), All3.Num());
		if (Gone.IsEmpty()) continue;
		Desc.DeleteTriangles(Gone);
		FElementIDRemappings Map;
		Desc.Compact(Map);
		Mesh->Modify();
		Mesh->CreateMeshDescription(Lod, MoveTemp(Desc));
		if (!Mesh->CommitMeshDescription(Lod)) return -1;
		All += Gone.Num();
	}
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return All;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::SaveHands(USkeletalMesh* Mesh, FName Slot, const FString& File)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return -1;
	FSkeletalMeshConstAttributes In(Desc);
	const auto Places = In.GetVertexPositions();
	const auto Ways = In.GetVertexInstanceNormals();
	const auto Colors = In.GetVertexInstanceColors();
	const auto UVs = In.GetVertexInstanceUVs();
	const auto Weights = In.GetVertexSkinWeights();
	TArray<uint8> Out;
	auto Put = [&Out](const void* From, int32 Size) { Out.Append(static_cast<const uint8*>(From), Size); };
	auto Number = [&Put](uint32 Value) { Put(&Value, 4); };
	auto Word = [&](FName Name) { const FString Text = Name.ToString(); Number(Text.Len()); Put(TCHAR_TO_ANSI(*Text), Text.Len()); };
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	Number(0x32444E48);
	Number(Ref.GetRawBoneNum());
	for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
	{
		FTransform At = FTransform::Identity;
		for (int32 Up = Bone; Up != INDEX_NONE; Up = Ref.GetRawParentIndex(Up)) At = At * Ref.GetRawRefBonePose()[Up];
		Word(Ref.GetBoneName(Bone));
		Number(0);
		const FVector3f Place(At.GetLocation());
		Put(&Place, 12);
	}
	TArray<FVertexInstanceID> Corners;
	TArray<uint32> Ids;
	TMap<FVertexInstanceID, uint32> Known;
	for (const FTriangleID Triangle : Desc.Triangles().GetElementIDs())
	{
		if (In.GetPolygonGroupMaterialSlotNames()[Desc.GetTrianglePolygonGroup(Triangle)] != Slot) continue;
		for (const FVertexInstanceID Corner : Desc.GetTriangleVertexInstances(Triangle))
		{
			const uint32* Has = Known.Find(Corner);
			Ids.Add(Has ? *Has : Known.Add(Corner, Corners.Add(Corner)));
		}
	}
	Number(1);
	Word(Slot);
	Number(Corners.Num());
	Number(Ids.Num() / 3);
	for (const FVertexInstanceID Corner : Corners)
	{
		const FVertexID Vertex = Desc.GetVertexInstanceVertex(Corner);
		const FVector3f Place = Places[Vertex], Way = Ways[Corner];
		const FVector4f Colour = Colors[Corner];
		FVector2f Uv[4] = {};
		for (int32 u = 0; u < FMath::Min(4, UVs.GetNumChannels()); ++u) Uv[u] = UVs.Get(Corner, u);
		uint8 Tone[4], Bone[4] = {}, Share[4] = {};
		for (int32 i = 0; i < 4; ++i) Tone[i] = (uint8)FMath::Clamp(FMath::RoundToInt32(Colour[i] * 255.f), 0, 255);
		int32 k = 0;
		for (const UE::AnimationCore::FBoneWeight Each : Weights.Get(Vertex)) if (k < 4) { Bone[k] = (uint8)Each.GetBoneIndex(); Share[k++] = (uint8)FMath::RoundToInt32(Each.GetWeight() * 255.f); }
		Put(&Place, 12);
		Put(&Way, 12);
		Put(Tone, 4);
		Put(Uv, 32);
		Put(Bone, 4);
		Put(Share, 4);
	}
	Put(Ids.GetData(), Ids.Num() * 4);
	return FFileHelper::SaveArrayToFile(Out, *File) ? Ids.Num() / 3 : -1;
#else
	return -1;
#endif
}

int32 UShooterEditorUtils::SplitHand(USkeletalMesh* Mesh, float Beyond)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	if (Mesh == nullptr || !Mesh->CloneMeshDescription(0, Desc)) return -1;
	FSkeletalMeshAttributes Out(Desc);
	auto Slots = Out.GetPolygonGroupMaterialSlotNames();
	FPolygonGroupID Hand = INDEX_NONE;
	for (const FPolygonGroupID Group : Desc.PolygonGroups().GetElementIDs())
	{
		if (Slots[Group] == TEXT("Band")) return 0;
		if (Slots[Group] == TEXT("Hand")) Hand = Group;
	}
	if (Hand == INDEX_NONE) return -1;
	const auto Places = Out.GetVertexPositions();
	TArray<FPolygonID> Moved;
	for (const FPolygonID Each : Desc.GetPolygonGroupPolygonIDs(Hand))
	{
		bool bArm = true;
		for (const FVertexID Vertex : Desc.GetPolygonVertices(Each)) bArm &= FMath::Abs(Places[Vertex].X) < Beyond;
		if (bArm) Moved.Add(Each);
	}
	if (Moved.IsEmpty()) return 0;
	const FPolygonGroupID Band = Desc.CreatePolygonGroup();
	Slots[Band] = TEXT("Band");
	for (const FPolygonID Each : Moved) Desc.SetPolygonPolygonGroup(Each, Band);
	TArray<FSkeletalMaterial> All = Mesh->GetMaterials();
	UMaterialInterface* Worn = nullptr;
	for (const FSkeletalMaterial& Slot : All) if (Slot.MaterialSlotName == TEXT("Hand")) Worn = Slot.MaterialInterface;
	All.Emplace(Worn, FName(TEXT("Band")), FName(TEXT("Band")));
	Mesh->Modify();
	Mesh->SetMaterials(All);
	Mesh->CreateMeshDescription(0, MoveTemp(Desc));
	if (!Mesh->CommitMeshDescription(0)) return -1;
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
	return Moved.Num();
#else
	return -1;
#endif
}
