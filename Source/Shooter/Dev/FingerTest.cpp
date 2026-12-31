// Test: do the fingers of the first-person hands run through each other? "hand.Fingers <name>" begins to measure every picture, "hand.Fingers" writes what was found and stops.
// Every finger is a chain of round pieces as thick as the glove that is worn; the gap between two neighbours is below 0 where they are inside each other
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"

DEFINE_LOG_CATEGORY_STATIC(LogFingers, Display, All);

namespace FingerTesting
{
	struct FPiece { FName Bone; FVector A, B; double Thick = 0.; };   // in the bone's own axes
	struct FFinger { TArray<FPiece> Pieces; };
	struct FWorst { double Gap = 100., At = 0., First = 100.; FString Said; double SaidAt = -1.; };
	FString Name;
	FDelegateHandle Watch;
	TWeakObjectPtr<const USkeletalMesh> Knows;
	FFinger Fingers[2][5];
	FWorst Worst[2][4];
	const TCHAR* const Names[5] = { TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };

	/** How thick and how long each finger bone's part of the mesh is, in the pose it was made in */
	void Learn(const USkeletalMesh& Mesh)
	{
		Knows = &Mesh;
		const FReferenceSkeleton& Bones = Mesh.GetRefSkeleton();
		TArray<FTransform> Rest = Bones.GetRefBonePose();
		for (int32 b = 0; b < Rest.Num(); ++b) if (Bones.GetParentIndex(b) != INDEX_NONE) Rest[b] *= Rest[Bones.GetParentIndex(b)];
		FSkeletalMeshLODRenderData& Lod = Mesh.GetResourceForRendering()->LODRenderData[0];
		const FSkinWeightVertexBuffer* Weights = Lod.GetSkinWeightVertexBuffer();
		TMap<int32, TArray<FVector>> Of;
		for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
			for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices; ++V)
				for (uint32 k = 0; k < Weights->GetMaxBoneInfluences(); ++k)
					if (Weights->GetBoneWeight(V, k) > 0.6 * 65535.) Of.FindOrAdd(Section.BoneMap[Weights->GetBoneIndex(V, k)]).Add(FVector(Lod.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(V)));
		for (int32 Side = 0; Side < 2; ++Side) for (int32 f = 0; f < 5; ++f)
		{
			Fingers[Side][f].Pieces.Reset();
			FString Text;
			for (int32 j = 1; j <= 3; ++j)
			{
				const FName Bone(*FString::Printf(TEXT("%s_0%d_%s"), Names[f], j, Side ? TEXT("l") : TEXT("r"))), After(*FString::Printf(TEXT("%s_0%d_%s"), Names[f], j + 1, Side ? TEXT("l") : TEXT("r")));
				const int32 Is = Bones.FindBoneIndex(Bone);
				if (Is == INDEX_NONE) continue;
				const TArray<FVector>* Skin = Of.Find(Is);
				FVector Way = FVector::ZeroVector;
				if (j < 3) Way = Rest[Bones.FindBoneIndex(After)].GetLocation() - Rest[Is].GetLocation();
				else if (Skin) { for (const FVector& P : *Skin) Way += P - Rest[Is].GetLocation(); Way /= FMath::Max(Skin->Num(), 1); }   // nothing comes after the tip: towards the middle of its skin
				double Long = j < 3 ? Way.Size() : 0.;
				Way.Normalize();
				TArray<double> Far;
				double End = 0.;
				if (Skin) for (const FVector& P : *Skin)
				{
					const FVector D = P - Rest[Is].GetLocation();
					Far.Add((D - Way * (D | Way)).Size());
					End = FMath::Max(End, D | Way);
				}
				Far.Sort();
				FPiece& Piece = Fingers[Side][f].Pieces.AddDefaulted_GetRef();
				Piece.Bone = Bone;
				Piece.Thick = Far.Num() ? Far[Far.Num() / 2] : 0.8;
				if (j == 3) Long = FMath::Max(End - Piece.Thick, 0.5);
				Piece.A = FVector::ZeroVector;
				Piece.B = Rest[Is].InverseTransformVectorNoScale(Way * Long);
				Text += FString::Printf(TEXT(" %.2f/%.2f"), Long, Piece.Thick);
			}
			UE_LOG(LogFingers, Display, TEXT("[Fingers] %s %s long/thick%s, %s"), Side ? TEXT("left") : TEXT("right"), Names[f], *Text, *Mesh.GetName());
		}
	}

	void Look(UWorld* World, ELevelTick, float)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr) return;
		TArray<UPoseableMeshComponent*> All;
		Me->GetComponents(All);
		UPoseableMeshComponent* Arms = nullptr;
		for (UPoseableMeshComponent* One : All) if (One->GetSkinnedAsset() && One->GetBoneIndex(TEXT("pinky_03_r")) != INDEX_NONE && (Arms == nullptr || One->IsVisible())) Arms = One;
		const USkeletalMesh* Mesh = Arms ? Cast<USkeletalMesh>(Arms->GetSkinnedAsset()) : nullptr;
		if (Mesh == nullptr || Mesh->GetResourceForRendering() == nullptr) return;
		if (Knows.Get() != Mesh) Learn(*Mesh);
		const double Size = Arms->GetComponentScale().X;
		static double Said = 0.;
		if (Said != Size) { Said = Size; UE_LOG(LogFingers, Display, TEXT("[Fingers] size %.3f"), Size); }
		const double Time = Me->GetInspectTime();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			TArray<TPair<FVector, FVector>> Lines[5];
			for (int32 f = 0; f < 5; ++f) for (const FPiece& P : Fingers[Side][f].Pieces)
			{
				const FTransform At = Arms->GetSocketTransform(P.Bone);
				Lines[f].Emplace(At.TransformPositionNoScale(P.A * Size), At.TransformPositionNoScale(P.B * Size));
			}
			for (int32 f = 1; f < 4; ++f)
			{
				double Gap = 100.;
				int32 Which[2] = {};
				for (int32 a = 0; a < Lines[f].Num(); ++a) for (int32 b = 0; b < Lines[f + 1].Num(); ++b)
				{
					if (a == 0 && b == 0) continue;   // the knuckles share the skin between them
					FVector P, Q;
					FMath::SegmentDistToSegmentSafe(Lines[f][a].Key, Lines[f][a].Value, Lines[f + 1][b].Key, Lines[f + 1][b].Value, P, Q);
					const double Is = FVector::Dist(P, Q) - (Fingers[Side][f].Pieces[a].Thick + Fingers[Side][f + 1].Pieces[b].Thick) * Size;
					if (Is < Gap) { Gap = Is; Which[0] = a + 1; Which[1] = b + 1; }
				}
				FWorst& W = Worst[Side][f];
				if (W.First > 99.) W.First = Gap;
				if (Gap < W.Gap) { W.Gap = Gap; W.At = Time; W.Said = FString::Printf(TEXT("joints %d and %d"), Which[0], Which[1]); }
			}
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("hand.Fingers"), TEXT("Test: measures how far the fingers go into each other: <name> begins, nothing ends and writes"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (Watch.IsValid())
		{
			FWorldDelegates::OnWorldPostActorTick.Remove(Watch);
			Watch.Reset();
			for (int32 Side = 0; Side < 2; ++Side) for (int32 f = 1; f < 4; ++f)
			{
				const FWorst& W = Worst[Side][f];
				UE_LOG(LogFingers, Display, TEXT("[Fingers] %s %s %s-%s: gap at first %.2f, least %.2f at %.2f s, %s"), *Name, Side ? TEXT("left") : TEXT("right"), Names[f], Names[f + 1], W.First, W.Gap, W.At, *W.Said);
			}
		}
		if (Args.Num() == 0) return;
		Name = Args[0];
		for (auto& Side : Worst) for (FWorst& W : Side) W = FWorst();
		Watch = FWorldDelegates::OnWorldPostActorTick.AddStatic(&Look);
	}));
}
#endif
