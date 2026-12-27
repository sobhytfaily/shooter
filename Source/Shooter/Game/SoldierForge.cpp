#include "SoldierForge.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Misc/FileHelper.h"
#if WITH_EDITOR
#include "MeshDescription.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshAttributes.h"
#include "StaticMeshAttributes.h"

namespace SoldierForge
{
	struct FCorner { FVector3f Place, Way, Along; float Side; FVector2f Uv; uint8 Colour[4]; uint8 Bone[4]; uint8 Weight[4]; };
	struct FStep { TArray<FCorner> Corners; TArray<uint32> Ids; };

	/** "SOL1", steps, for each: corners, triangles, the corners, the triangles */
	static bool Read(const FString& File, TArray<FStep>& Steps)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File)) return false;
		int64 At = 0;
		auto Take = [&](void* To, int64 Size) { if (At + Size > Bytes.Num()) return false; FMemory::Memcpy(To, Bytes.GetData() + At, Size); At += Size; return true; };
		uint32 Mark = 0, Num = 0;
		if (!Take(&Mark, 4) || Mark != 0x314C4F53 || !Take(&Num, 4) || Num == 0 || Num > 8) return false;
		static_assert(sizeof(FCorner) == 60);
		for (uint32 i = 0; i < Num; ++i)
		{
			FStep& Step = Steps.AddDefaulted_GetRef();
			uint32 Corners = 0, Triangles = 0;
			if (!Take(&Corners, 4) || !Take(&Triangles, 4) || Corners > 4000000 || Triangles > 4000000) return false;
			Step.Corners.SetNumUninitialized(Corners);
			Step.Ids.SetNumUninitialized(Triangles * 3);
			if (!Take(Step.Corners.GetData(), (int64)Corners * sizeof(FCorner)) || !Take(Step.Ids.GetData(), (int64)Triangles * 12)) return false;
			for (const uint32 Id : Step.Ids) if (Id >= Corners) return false;
		}
		return true;
	}

	/** Bones: the numbers in the file are those of the mesh the forge has read (ShooterEditorUtils.write_skinned) */
	static int32 Build(FMeshDescription& Desc, FStaticMeshAttributes& Out, const FStep& Step, FName Slot, FSkinWeightsVertexAttributesRef* Weights)
	{
		auto Positions = Out.GetVertexPositions();
		auto Normals = Out.GetVertexInstanceNormals();
		auto Tangents = Out.GetVertexInstanceTangents();
		auto Signs = Out.GetVertexInstanceBinormalSigns();
		auto Colors = Out.GetVertexInstanceColors();
		auto UVs = Out.GetVertexInstanceUVs();
		const FPolygonGroupID Group = Desc.CreatePolygonGroup();
		Out.GetPolygonGroupMaterialSlotNames()[Group] = Slot;
		TArray<FVertexID> Points;
		// Corners that differ only in their picture are one point, or the surface would open at the seams when it is reduced
		TMap<FIntVector, FVertexID> Known;
		for (const FCorner& Each : Step.Corners)
		{
			const FIntVector Key(FMath::RoundToInt(Each.Place.X * 2000.f), FMath::RoundToInt(Each.Place.Y * 2000.f), FMath::RoundToInt(Each.Place.Z * 2000.f));
			if (const FVertexID* Old = Known.Find(Key)) { Points.Add(*Old); continue; }
			const FVertexID New = Known.Add(Key, Desc.CreateVertex());
			Points.Add(New);
			Positions[New] = Each.Place;
			if (Weights)
			{
				TArray<UE::AnimationCore::FBoneWeight> Skin;
				for (int32 w = 0; w < 4; ++w) if (Each.Weight[w] > 0) Skin.Add(UE::AnimationCore::FBoneWeight((FBoneIndexType)Each.Bone[w], Each.Weight[w] / 255.f));
				Weights->Set(New, UE::AnimationCore::FBoneWeights::Create(Skin));
			}
		}
		for (int32 t = 0; t + 2 < Step.Ids.Num(); t += 3)
		{
			const uint32* Ids = &Step.Ids[t];
			if (Points[Ids[0]] == Points[Ids[1]] || Points[Ids[1]] == Points[Ids[2]] || Points[Ids[2]] == Points[Ids[0]]) continue;
			FVertexInstanceID Made[3];
			for (int32 c = 0; c < 3; ++c)
			{
				const FCorner& Each = Step.Corners[Ids[c]];
				Made[c] = Desc.CreateVertexInstance(Points[Ids[c]]);
				Normals[Made[c]] = Each.Way;
				Tangents[Made[c]] = Each.Along;
				Signs[Made[c]] = Each.Side;
				Colors[Made[c]] = FVector4f(Each.Colour[0], Each.Colour[1], Each.Colour[2], Each.Colour[3]) / 255.f;
				UVs.Set(Made[c], 0, Each.Uv);
			}
			Desc.CreateTriangle(Group, Made);
		}
		return Desc.Triangles().Num();
	}
}
#endif

TArray<int32> USoldierForge::FillBody(USkeletalMesh* Mesh, const FString& File, const TArray<float>& ScreenSizes)
{
	TArray<int32> Made;
#if WITH_EDITOR
	using namespace SoldierForge;
	TArray<FStep> Steps;
	if (Mesh == nullptr || !Read(File, Steps)) return Made;
	Mesh->Modify();
	const FName Slot(TEXT("Soldier"));
	UMaterialInterface* Look = Mesh->GetMaterials().Num() ? Mesh->GetMaterials()[0].MaterialInterface.Get() : nullptr;
	Mesh->SetMaterials({ FSkeletalMaterial(Look, Slot, Slot) });
	while (Mesh->GetLODNum() > Steps.Num()) Mesh->RemoveLODInfo(Mesh->GetLODNum() - 1);
	{
		FScopedSkeletalMeshPostEditChange Hold(Mesh);
		for (int32 i = 0; i < Steps.Num(); ++i)
		{
			if (Mesh->GetLODInfo(i) == nullptr) Mesh->AddLODInfo();
			if (!Mesh->HasMeshDescription(i) && Mesh->GetImportedModel() && !Mesh->GetImportedModel()->LODModels.IsValidIndex(i)) Mesh->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
			FSkeletalMeshLODInfo& Lod = *Mesh->GetLODInfo(i);
			Lod.BuildSettings.bRecomputeNormals = false;
			Lod.BuildSettings.bRecomputeTangents = false;
			Lod.BuildSettings.bUseFullPrecisionUVs = true;
			Lod.BuildSettings.bUseHighPrecisionTangentBasis = true;
			Lod.BuildSettings.ThresholdPosition = 0.0001f;
			Lod.ReductionSettings.NumOfTrianglesPercentage = 1.f;
			Lod.ReductionSettings.NumOfVertPercentage = 1.f;
			Lod.ReductionSettings.BaseLOD = i;
			Lod.bHasBeenSimplified = false;
			Lod.LODMaterialMap.Reset();
			Lod.ScreenSize = FPerPlatformFloat(ScreenSizes.IsValidIndex(i) ? ScreenSizes[i] : i == 0 ? 1.f : 0.3f / i);
			Lod.LODHysteresis = 0.02f;
			FMeshDescription Desc;
			FSkeletalMeshAttributes Out(Desc);
			Out.Register();
			FSkinWeightsVertexAttributesRef Weights = Out.GetVertexSkinWeights();
			Made.Add(Build(Desc, Out, Steps[i], Slot, &Weights));
			Mesh->CreateMeshDescription(i, MoveTemp(Desc));
			if (!Mesh->CommitMeshDescription(i)) return {};
		}
	}
	Mesh->MarkPackageDirty();
#endif
	return Made;
}

TArray<int32> USoldierForge::FillHeadwear(UStaticMesh* Mesh, const FString& File, const TArray<float>& ScreenSizes)
{
	TArray<int32> Made;
#if WITH_EDITOR
	using namespace SoldierForge;
	TArray<FStep> Steps;
	if (Mesh == nullptr || !Read(File, Steps)) return Made;
	Mesh->Modify();
	const FName Slot(TEXT("Soldier"));
	Mesh->SetStaticMaterials({ FStaticMaterial(Mesh->GetMaterial(0), Slot, Slot) });
	Mesh->SetNumSourceModels(Steps.Num());
	Mesh->bAutoComputeLODScreenSize = false;
	Mesh->GetSectionInfoMap().Clear();
	for (int32 i = 0; i < Steps.Num(); ++i)
	{
		FMeshDescription Desc;
		FStaticMeshAttributes Out(Desc);
		Out.Register();
		Made.Add(Build(Desc, Out, Steps[i], Slot, nullptr));
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(i);
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;
		Model.BuildSettings.bUseHighPrecisionTangentBasis = true;
		Model.BuildSettings.bUseFullPrecisionUVs = true;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.ReductionSettings.PercentTriangles = 1.f;
		Model.ReductionSettings.BaseLODModel = i;
		Model.ScreenSize = FPerPlatformFloat(ScreenSizes.IsValidIndex(i) ? ScreenSizes[i] : i == 0 ? 1.f : 0.3f / i);
		Mesh->GetSectionInfoMap().Set(i, 0, FMeshSectionInfo(0));
		Mesh->CreateMeshDescription(i, MoveTemp(Desc));
		Mesh->CommitMeshDescription(i);
	}
	Mesh->PostEditChange();
	Mesh->MarkPackageDirty();
#endif
	return Made;
}

int32 USoldierForge::DressArms(USkeletalMesh* Mesh, USkeletalMesh* From, const FString& File, const FString& Lining)
{
#if WITH_EDITOR
	struct FWear { FVector3f Way, Along; float Side; FVector2f Uv; };
	static_assert(sizeof(FWear) == 36);
	TArray<uint8> Bytes;
	FMeshDescription Was, Desc;
	if (Mesh == nullptr || From == nullptr || !FFileHelper::LoadFileToArray(Bytes, *File) || !From->CloneMeshDescription(0, Was)) return -1;
	// The cloth inside the elbow, or a slit opens between the two stiff sleeves when the arm is bent far
	struct FInner { FVector3f At; int32 Upper, Lower; float Share; };
	static_assert(sizeof(FInner) == 24);
	TArray<uint8> Inside;
	const FInner* Inner = nullptr;
	const FIntVector* Faces = nullptr;
	int32 NewPoints = 0, NewFaces = 0;
	if (!Lining.IsEmpty())
	{
		if (!FFileHelper::LoadFileToArray(Inside, *Lining) || Inside.Num() < 16) return -4;
		const int32* Count = reinterpret_cast<const int32*>(Inside.GetData());
		if (Count[0] != Was.Vertices().Num() || Count[1] != Was.Triangles().Num()) return -5;
		NewPoints = Count[2]; NewFaces = Count[3];
		if (NewPoints < 0 || NewFaces < 0 || Inside.Num() != 16 + NewPoints * (int32)sizeof(FInner) + NewFaces * (int32)sizeof(FIntVector)) return -6;
		Inner = reinterpret_cast<const FInner*>(Inside.GetData() + 16);
		Faces = reinterpret_cast<const FIntVector*>(Inner + NewPoints);
	}
	if (Bytes.Num() != (Was.Triangles().Num() + NewFaces) * 3 * (int32)sizeof(FWear)) return -2;
	const FWear* Wear = reinterpret_cast<const FWear*>(Bytes.GetData());
	const FSkeletalMeshConstAttributes In(Was);
	FSkeletalMeshAttributes Out(Desc);
	Out.Register();
	// Points and weights are the old ones, untouched
	TMap<FVertexID, FVertexID> Points;
	TArray<FVertexID> InOrder;
	for (const FVertexID V : Was.Vertices().GetElementIDs())
	{
		const FVertexID New = Desc.CreateVertex();
		Points.Add(V, New);
		InOrder.Add(New);
		Out.GetVertexPositions()[New] = In.GetVertexPositions()[V];
		TArray<UE::AnimationCore::FBoneWeight> Skin;
		const auto Old = In.GetVertexSkinWeights().Get(V);
		for (int32 w = 0; w < Old.Num(); ++w) Skin.Add(Old[w]);
		Out.GetVertexSkinWeights().Set(New, Skin, UE::AnimationCore::FBoneWeightsSettings().SetNormalizeType(UE::AnimationCore::EBoneWeightNormalizeType::None));
	}
	for (int32 i = 0; i < NewPoints; ++i)
	{
		const FVertexID New = Desc.CreateVertex();
		InOrder.Add(New);
		Out.GetVertexPositions()[New] = Inner[i].At;
		TArray<UE::AnimationCore::FBoneWeight> Skin;
		if (Inner[i].Share < 1.f) Skin.Emplace((FBoneIndexType)Inner[i].Upper, 1.f - Inner[i].Share);
		if (Inner[i].Share > 0.f) Skin.Emplace((FBoneIndexType)Inner[i].Lower, Inner[i].Share);
		Out.GetVertexSkinWeights().Set(New, Skin);
	}
	TMap<FPolygonGroupID, FPolygonGroupID> Groups;
	for (const FPolygonGroupID G : Was.PolygonGroups().GetElementIDs())
	{
		Groups.Add(G, Desc.CreatePolygonGroup());
		Out.GetPolygonGroupMaterialSlotNames()[Groups[G]] = In.GetPolygonGroupMaterialSlotNames()[G];
	}
	auto Face = [&](const FVertexID (&At)[3], FPolygonGroupID Group)
	{
		FVertexInstanceID Made[3];
		for (int32 c = 0; c < 3; ++c, ++Wear)
		{
			Made[c] = Desc.CreateVertexInstance(At[c]);
			Out.GetVertexInstanceNormals()[Made[c]] = Wear->Way;
			Out.GetVertexInstanceTangents()[Made[c]] = Wear->Along;
			Out.GetVertexInstanceBinormalSigns()[Made[c]] = Wear->Side;
			Out.GetVertexInstanceColors()[Made[c]] = FVector4f(1.f, 1.f, 1.f, 1.f);
			Out.GetVertexInstanceUVs().Set(Made[c], 0, Wear->Uv);
		}
		Desc.CreateTriangle(Group, Made);
	};
	for (const FTriangleID T : Was.Triangles().GetElementIDs())
	{
		const auto Corner = Was.GetTriangleVertexInstances(T);
		const FVertexID At[3] = { Points[Was.GetVertexInstanceVertex(Corner[0])], Points[Was.GetVertexInstanceVertex(Corner[1])], Points[Was.GetVertexInstanceVertex(Corner[2])] };
		Face(At, Groups[Was.GetTrianglePolygonGroup(T)]);
	}
	for (int32 i = 0; i < NewFaces; ++i)
	{
		if (!InOrder.IsValidIndex(Faces[i].X) || !InOrder.IsValidIndex(Faces[i].Y) || !InOrder.IsValidIndex(Faces[i].Z)) return -7;
		const FVertexID At[3] = { InOrder[Faces[i].X], InOrder[Faces[i].Y], InOrder[Faces[i].Z] };
		Face(At, Groups.CreateConstIterator().Value());
	}
	Mesh->Modify();
	{
		FScopedSkeletalMeshPostEditChange Hold(Mesh);
		FSkeletalMeshLODInfo& Lod = *Mesh->GetLODInfo(0);
		Lod.BuildSettings.bRecomputeNormals = false;
		Lod.BuildSettings.bRecomputeTangents = false;
		Lod.BuildSettings.bUseFullPrecisionUVs = true;
		Lod.BuildSettings.bUseHighPrecisionTangentBasis = true;
		Lod.BuildSettings.ThresholdPosition = 0.f;
		Mesh->CreateMeshDescription(0, MoveTemp(Desc));
		if (!Mesh->CommitMeshDescription(0)) return -3;
	}
	Mesh->MarkPackageDirty();
	return Was.Triangles().Num() + NewFaces;
#else
	return -1;
#endif
}

FString USoldierForge::SameShape(USkeletalMesh* A, USkeletalMesh* B)
{
#if WITH_EDITOR
	FMeshDescription One, Two;
	if (A == nullptr || B == nullptr || !A->CloneMeshDescription(0, One) || !B->CloneMeshDescription(0, Two)) return TEXT("nothing to compare");
	const FSkeletalMeshConstAttributes a(One), b(Two);
	const int32 MorePoints = Two.Vertices().Num() - One.Vertices().Num(), MoreFaces = Two.Triangles().Num() - One.Triangles().Num();
	if (MorePoints < 0 || MoreFaces < 0) return TEXT("other numbers");
	int32 Moved = 0, Heavier = 0, Turned = 0, Bones = 0;
	TArray<FVertexID> Va, Vb;
	for (const FVertexID V : One.Vertices().GetElementIDs()) Va.Add(V);
	for (const FVertexID V : Two.Vertices().GetElementIDs()) Vb.Add(V);
	for (int32 i = 0; i < Va.Num(); ++i)
	{
		if (a.GetVertexPositions()[Va[i]] != b.GetVertexPositions()[Vb[i]]) ++Moved;
		const auto Wa = a.GetVertexSkinWeights().Get(Va[i]), Wb = b.GetVertexSkinWeights().Get(Vb[i]);
		bool bSame = Wa.Num() == Wb.Num();
		for (int32 w = 0; bSame && w < Wa.Num(); ++w) bSame = Wa[w].GetBoneIndex() == Wb[w].GetBoneIndex() && Wa[w].GetRawWeight() == Wb[w].GetRawWeight();
		if (!bSame) ++Heavier;
	}
	TArray<FTriangleID> Ta, Tb;
	for (const FTriangleID T : One.Triangles().GetElementIDs()) Ta.Add(T);
	for (const FTriangleID T : Two.Triangles().GetElementIDs()) Tb.Add(T);
	for (int32 i = 0; i < Ta.Num(); ++i)
	{
		const auto Ca = One.GetTriangleVertices(Ta[i]), Cb = Two.GetTriangleVertices(Tb[i]);
		for (int32 c = 0; c < 3; ++c) if (Va.IndexOfByKey(Ca[c]) != Vb.IndexOfByKey(Cb[c])) { ++Turned; break; }
	}
	const TArray<FTransform>& Ra = A->GetRefSkeleton().GetRawRefBonePose();
	const TArray<FTransform>& Rb = B->GetRefSkeleton().GetRawRefBonePose();
	if (Ra.Num() != Rb.Num()) return TEXT("other bones");
	for (int32 i = 0; i < Ra.Num(); ++i) if (!Ra[i].Equals(Rb[i], 0.f)) ++Bones;
	return FString::Printf(TEXT("%d points, %d triangles: %d moved, %d other weights, %d other triangles, %d other bones; added inside: %d points, %d triangles"), Va.Num(), Ta.Num(), Moved, Heavier, Turned, Bones, MorePoints, MoreFaces);
#else
	return FString();
#endif
}

bool USoldierForge::WriteLook(UObject* Asset, const FString& File)
{
#if WITH_EDITOR
	FMeshDescription Desc;
	FString Text;
	USkeletalMesh* Body = Cast<USkeletalMesh>(Asset);
	if (Body != nullptr)
	{
		if (!Body->CloneMeshDescription(0, Desc)) return false;
		const FReferenceSkeleton& Ref = Body->GetRefSkeleton();
		TArray<FTransform> Pose = Ref.GetRawRefBonePose();
		for (int32 i = 0; i < Pose.Num(); ++i)
		{
			if (const int32 Up = Ref.GetRawParentIndex(i); Up != INDEX_NONE) Pose[i] = Pose[i] * Pose[Up];
			const FVector At = Pose[i].GetLocation(), X = Pose[i].GetUnitAxis(EAxis::X);
			Text += FString::Printf(TEXT("B %d %s %.4f %.4f %.4f %.4f %.4f %.4f\n"), i, *Ref.GetBoneName(i).ToString(), At.X, At.Y, At.Z, X.X, X.Y, X.Z);
		}
	}
	else if (UStaticMesh* Thing = Cast<UStaticMesh>(Asset))
	{
		const FMeshDescription* Source = Thing->GetMeshDescription(0);
		if (Source == nullptr) return false;
		Desc = *Source;
	}
	else return false;
	const FStaticMeshConstAttributes In(Desc);
	const auto Places = In.GetVertexPositions();
	const auto Uvs = In.GetVertexInstanceUVs();
	TMap<FVertexID, int32> Number;
	for (const FVertexID V : Desc.Vertices().GetElementIDs())
	{
		Number.Add(V, Number.Num());
		Text += FString::Printf(TEXT("V %.4f %.4f %.4f"), Places[V].X, Places[V].Y, Places[V].Z);
		if (Body != nullptr) for (const UE::AnimationCore::FBoneWeight Weight : FSkeletalMeshConstAttributes(Desc).GetVertexSkinWeights().Get(V)) Text += FString::Printf(TEXT(" %d:%.3f"), (int32)Weight.GetBoneIndex(), Weight.GetWeight());
		Text += TEXT("\n");
	}
	TMap<FPolygonGroupID, int32> Slots;
	for (const FPolygonGroupID G : Desc.PolygonGroups().GetElementIDs()) Slots.Add(G, Slots.Num());
	for (const FTriangleID T : Desc.Triangles().GetElementIDs())
	{
		const TArrayView<const FVertexInstanceID> C = Desc.GetTriangleVertexInstances(T);
		Text += TEXT("T");
		for (const FVertexInstanceID& I : C) Text += FString::Printf(TEXT(" %d"), Number[Desc.GetVertexInstanceVertex(I)]);
		Text += FString::Printf(TEXT(" %d"), Slots[Desc.GetTrianglePolygonGroup(T)]);
		for (const FVertexInstanceID& I : C) { const FVector2f Uv = Uvs.Get(I, 0); Text += FString::Printf(TEXT(" %.5f %.5f"), Uv.X, Uv.Y); }
		Text += TEXT("\n");
	}
	return FFileHelper::SaveStringToFile(Text, *File);
#else
	return false;
#endif
}
