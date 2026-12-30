// Shooter.Test.HandPose <name>   writes where every bone of the first-person arms is now (Saved/Playtest/<name>.txt):
//   P the pose on screen, S the reference pose of the skeleton, M that of the mesh: number, name, parent, place, turn (component space), then place and turn in the parent
#if !UE_BUILD_SHIPPING
#include "CoreMinimal.h"
#include "Animation/Skeleton.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs WorkCommand(TEXT("Shooter.Test.ReloadAt"), TEXT("Holds the first-person reload at this second: <seconds|-1> [empty]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*)
	{
		UFirstPersonRigComponent::HeldWork = Args.Num() ? FCString::Atof(*Args[0]) : -1.f;
		UFirstPersonRigComponent::bHeldEmpty = Args.Num() > 1;
	}));
	FAutoConsoleCommandWithWorldAndArgs InspectCommand(TEXT("Shooter.Test.InspectAt"), TEXT("Holds the look over the gun at this second, once it is begun: <seconds|-1>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*) { AShooterCharacter::HeldInspect = Args.Num() ? FCString::Atof(*Args[0]) : -1.f; }));
	FAutoConsoleCommandWithWorldAndArgs LoadCommand(TEXT("Shooter.Test.LoadAt"), TEXT("Holds the reload of a gun with one of its own, or the rocket's, at this share: <0..1|-1>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld*) { AShooterCharacter::HeldLoad = Args.Num() ? FCString::Atof(*Args[0]) : -1.f; }));
	// Bones of every gun with the bounds of what hangs on each, and the reload clip's sections: Saved/Grips/bones.txt
	FAutoConsoleCommandWithWorldAndArgs BonesCommand(TEXT("Shooter.Test.GunBones"), TEXT("Writes the bones of every gun and the reload times: Saved/Grips/bones.txt"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		FString Text;
		for (const TCHAR* Name : { TEXT("BP_AK"), TEXT("BP_AssualtRifle"), TEXT("BP_SMG"), TEXT("BP_Pistol"), TEXT("BP_SniperRifle"), TEXT("BP_GranadeLuncher"), TEXT("BP_RocketLuncher"), TEXT("BP_shotgun"), TEXT("BP_LMG"), TEXT("BP_Glock"), TEXT("BP_DesertEagle"), TEXT("BP_Dragunov") })
		{
			UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), Name, Name));
			AWeapon* Gun = Class ? World->SpawnActor<AWeapon>(Class, FTransform(FVector(0., 0., 5000.))) : nullptr;
			USkeletalMesh* Mesh = Gun && Gun->GetWeaponMesh() ? Gun->GetWeaponMesh()->GetSkeletalMeshAsset() : nullptr;
			if (Mesh == nullptr || Mesh->GetResourceForRendering() == nullptr) continue;
			const FVector Size = Gun->GetWeaponMesh()->GetComponentScale();
			Text += FString::Printf(TEXT("GUN %s %s size %.3f %.3f %.3f shell %s\n"), Name, *Mesh->GetName(), Size.X, Size.Y, Size.Z, Gun->FirstPersonShell ? *Gun->FirstPersonShell->GetName() : TEXT("-"));
			const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
			TArray<FTransform> Rest = Bones.GetRefBonePose();
			TArray<FBox> Box; Box.Init(FBox(ForceInit), Rest.Num());
			FSkeletalMeshLODRenderData& Lod = Mesh->GetResourceForRendering()->LODRenderData[0];
			const FSkinWeightVertexBuffer* Weights = Lod.GetSkinWeightVertexBuffer();
			for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
				for (uint32 V = Section.BaseVertexIndex; V < Section.BaseVertexIndex + Section.NumVertices; ++V)
				{
					int32 Most = 0; uint32 Bone = 0;
					for (uint32 k = 0; k < Weights->GetMaxBoneInfluences(); ++k) if (const int32 W = Weights->GetBoneWeight(V, k); W > Most) { Most = W; Bone = Section.BoneMap[Weights->GetBoneIndex(V, k)]; }
					Box[Bone] += FVector(Lod.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(V)) * Size;
				}
			for (int32 Bone = 0; Bone < Rest.Num(); ++Bone)
			{
				if (Bones.GetParentIndex(Bone) != INDEX_NONE) Rest[Bone] *= Rest[Bones.GetParentIndex(Bone)];
				const FVector P = Rest[Bone].GetLocation() * Size;
				Text += FString::Printf(TEXT("  %s < %s at %.2f %.2f %.2f"), *Bones.GetBoneName(Bone).ToString(), Bone ? *Bones.GetBoneName(Bones.GetParentIndex(Bone)).ToString() : TEXT("-"), P.X, P.Y, P.Z);
				if (Box[Bone].IsValid) Text += FString::Printf(TEXT("  box %.1f..%.1f  %.1f..%.1f  %.1f..%.1f"), Box[Bone].Min.X, Box[Bone].Max.X, Box[Bone].Min.Y, Box[Bone].Max.Y, Box[Bone].Min.Z, Box[Bone].Max.Z);
				Text += TEXT("\n");
			}
			Gun->Destroy();
		}
		if (UAnimMontage* Clip = LoadObject<UAnimMontage>(nullptr, TEXT("/Game/BluePrints/Characters/Animation/Reload.Reload")))
			for (int32 i = 0; i < Clip->CompositeSections.Num(); ++i)
			{
				const float From = Clip->GetAnimCompositeSection(i).GetTime(), Long = Clip->GetSectionLength(i);
				Text += FString::Printf(TEXT("SECTION %s from %.3f long %.3f blend out %.2f"), *Clip->GetSectionName(i).ToString(), From, Long, Clip->BlendOut.GetBlendTime());
				for (const FAnimNotifyEvent& Event : Clip->Notifies) if (Event.GetTriggerTime() >= From && Event.GetTriggerTime() < From + Long) Text += FString::Printf(TEXT("  %s %.3f"), *Event.NotifyName.ToString(), Event.GetTriggerTime() - From);
				Text += TEXT("\n");
			}
		FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("Grips/bones.txt")));
	}));

	FAutoConsoleCommandWithWorldAndArgs GripCommand(TEXT("Shooter.Test.Grip"), TEXT("Writes the gun and the hands on it: Saved/Grips/<name>.txt"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const UFirstPersonRigComponent* Rig = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UFirstPersonRigComponent>() : nullptr;
		if (Rig && Args.Num() > 0) UE_LOG(LogTemp, Display, TEXT("[Grip] %s %d"), *Args[0], Rig->WriteGrip(FPaths::ProjectSavedDir() / TEXT("Grips") / Args[0] + TEXT(".txt")));
	}));

	void WritePose(FString& Text, const TCHAR* Kind, const FReferenceSkeleton& Skeleton, const TArray<FTransform>& Local)
	{
		TArray<FTransform> Whole = Local;
		for (int32 i = 0; i < Local.Num() && i < Skeleton.GetNum(); ++i)
		{
			const int32 Up = Skeleton.GetParentIndex(i);
			if (Up != INDEX_NONE) Whole[i] = Local[i] * Whole[Up];
			const FVector A = Whole[i].GetLocation(), B = Local[i].GetLocation();
			const FQuat Q = Whole[i].GetRotation(), R = Local[i].GetRotation();
			Text += FString::Printf(TEXT("%s %d %s %d %.4f %.4f %.4f %.5f %.5f %.5f %.5f %.4f %.4f %.4f %.5f %.5f %.5f %.5f %.3f\n"), Kind, i, *Skeleton.GetBoneName(i).ToString(), Up, A.X, A.Y, A.Z, Q.X, Q.Y, Q.Z, Q.W, B.X, B.Y, B.Z, R.X, R.Y, R.Z, R.W, Whole[i].GetScale3D().X);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("Shooter.Test.HandPose"), TEXT("Writes the pose of the first-person arms"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		const UPoseableMeshComponent* Arms = Me ? Me->FindComponentByClass<UPoseableMeshComponent>() : nullptr;
		const USkeletalMesh* Mesh = Arms ? Cast<USkeletalMesh>(Arms->GetSkinnedAsset()) : nullptr;
		if (Mesh == nullptr || Args.Num() == 0) return;
		FString Text;
		WritePose(Text, TEXT("P"), Mesh->GetRefSkeleton(), Arms->BoneSpaceTransforms);
		WritePose(Text, TEXT("M"), Mesh->GetRefSkeleton(), Mesh->GetRefSkeleton().GetRefBonePose());
		if (const USkeleton* Skeleton = Mesh->GetSkeleton()) WritePose(Text, TEXT("S"), Skeleton->GetReferenceSkeleton(), Skeleton->GetReferenceSkeleton().GetRefBonePose());
		FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("Playtest") / (Args[0] + TEXT(".txt"))));
	}));
}
#endif
