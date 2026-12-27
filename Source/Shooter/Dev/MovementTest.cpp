// For the movement of the whole bodies: how the animation graph is wired, and where head, chest and feet are in every frame. Not in the released game.
#include "Animation/AnimClassInterface.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNodeBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Containers/Ticker.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterAnimInstance.h"
#include "UObject/UnrealType.h"

#if !UE_BUILD_SHIPPING
namespace MovementTest
{
	static void Links(const UStruct* Struct, const void* Data, const FString& Path, FString& Out)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			auto One = [&](const FStructProperty* P, const void* At, const FString& Name)
			{
				if (P->Struct->IsChildOf(FPoseLinkBase::StaticStruct())) Out += FString::Printf(TEXT("  %s=%d"), *Name, static_cast<const FPoseLinkBase*>(At)->LinkID);
			};
			if (const FStructProperty* P = CastField<FStructProperty>(*It)) One(P, P->ContainerPtrToValuePtr<void>(Data), P->GetName());
			else if (const FArrayProperty* A = CastField<FArrayProperty>(*It))
				if (const FStructProperty* In = CastField<FStructProperty>(A->Inner))
				{
					FScriptArrayHelper Array(A, A->ContainerPtrToValuePtr<void>(Data));
					for (int32 i = 0; i < Array.Num(); ++i) One(In, Array.GetRawPtr(i), FString::Printf(TEXT("%s%d"), *A->GetName(), i));
				}
		}
	}

	static FAutoConsoleCommand Graph(TEXT("move.Graph"), TEXT("Writes the nodes of the soldiers' animation graph and how they hang together: Saved/Playtest/graph.txt"), FConsoleCommandDelegate::CreateLambda([]()
	{
		UClass* Class = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/BluePrints/Characters/Animation/BP_AnimBp.BP_AnimBp_C"));
		const IAnimClassInterface* Anim = Class ? IAnimClassInterface::GetFromClass(Class) : nullptr;
		if (Anim == nullptr) return;
		FString Text;
		const TArray<FStructProperty*>& Nodes = Anim->GetAnimNodeProperties();
		for (int32 i = 0; i < Nodes.Num(); ++i)
		{
			const void* Data = Nodes[i]->ContainerPtrToValuePtr<void>(Class->GetDefaultObject());
			Text += FString::Printf(TEXT("%d %s %s"), i, *Nodes[i]->Struct->GetName(), *Nodes[i]->GetName());
			Links(Nodes[i]->Struct, Data, FString(), Text);
			for (TFieldIterator<FProperty> It(Nodes[i]->Struct); It; ++It)
			{
				FString Value;
				It->ExportTextItem_InContainer(Value, Data, nullptr, nullptr, PPF_None);
				if (Value.Len() > 0 && Value.Len() < 700 && !Value.Contains(TEXT("LinkID"))) Text += FString::Printf(TEXT("\n      %s = %s"), *It->GetName(), *Value);
			}
			Text += TEXT("\n");
		}
		FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("Playtest/graph.txt")));
		UE_LOG(LogTemp, Display, TEXT("[Move] graph %d nodes"), Nodes.Num());
	}));

	// One line for every soldier and frame: time, who, capsule middle, half height, yaw, speed, states, then the bones in the world
	static const TCHAR* const Bones[] = { TEXT("head"), TEXT("spine_03"), TEXT("pelvis"), TEXT("foot_l"), TEXT("ball_l"), TEXT("foot_r"), TEXT("ball_r"), TEXT("hand_l"), TEXT("hand_r"), TEXT("calf_l"), TEXT("calf_r") };
	static FString Lines, File;
	static float Until = 0.f;
	static TWeakObjectPtr<UWorld> Where;
	static FDelegateHandle Handle;

	static void Write(UWorld* World, ELevelTick, float)
	{
		if (World != Where.Get()) return;
		const float Now = World->GetTimeSeconds();
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			const USkeletalMeshComponent* Body = It->GetMesh();
			if (Body == nullptr || It->IsElimed()) continue;
			const FVector L = It->GetActorLocation(), V = It->GetVelocity();
			Lines += FString::Printf(TEXT("%.4f %d %d %.2f %.2f %.2f %.1f %.2f %.1f %.1f %.1f %d %d %d %d %d"), Now, It->GetUniqueID(), (int32)It->IsPlayerControlled(), L.X, L.Y, L.Z, It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
				float(It->GetActorRotation().Yaw), V.X, V.Y, V.Z, (int32)It->bIsCrouched, (int32)It->IsAiming(), (int32)It->IsSprinting(), (int32)It->GetCharacterMovement()->IsFalling(), (int32)It->IsInFirstPersonView());
			for (const TCHAR* Bone : Bones) { const FVector P = Body->GetBoneLocation(Bone); Lines += FString::Printf(TEXT(" %.2f %.2f %.2f"), P.X, P.Y, P.Z); }
			UShooterAnimInstance* Anim = Cast<UShooterAnimInstance>(Body->GetAnimInstance());
			Lines += TEXT(" ") + (Anim ? Anim->TellMoves() : FString(TEXT("-2 0 0 0 0 0 0"))) + TEXT("\n");
		}
		if (Now < Until) return;
		FFileHelper::SaveStringToFile(Lines, *File);
		UE_LOG(LogTemp, Display, TEXT("[Move] log written: %s"), *File);
		Lines.Reset();
		FWorldDelegates::OnWorldPostActorTick.Remove(Handle);
		Handle.Reset();
	}

	static FAutoConsoleCommandWithWorldAndArgs Log(TEXT("move.Log"), TEXT("move.Log seconds name: every frame of every soldier -> Saved/Playtest/<name>.mv"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (A.Num() < 2 || World == nullptr || Handle.IsValid()) return;
		Where = World; Until = World->GetTimeSeconds() + FCString::Atof(*A[0]); Lines.Reset();
		File = FPaths::ProjectSavedDir() / TEXT("Playtest") / (A[1] + TEXT(".mv"));
		Handle = FWorldDelegates::OnWorldPostActorTick.AddStatic(&Write);
	}));
}
#endif
