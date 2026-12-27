// For the renovated soldiers: puts new clothes on one soldier of a running match, and writes down where the bones are. Not in the released game.
#include "Containers/Ticker.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "TimerManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shooter/Game/SoldierWardrobe.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/Ladder.h"

#if !UE_BUILD_SHIPPING
namespace SoldierTest
{
	static AShooterCharacter* Who(UWorld* World, const TArray<FString>& A)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || A.Num() < 2 || A[0] == TEXT("me")) return Me;
		int32 Nth = FCString::Atoi(*A[1]);
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			if (*It != Me && !It->IsElimed() && (Me->GetTeam() != ETeam::ET_NoTeam && It->GetTeam() == Me->GetTeam()) == (A[0] == TEXT("mate")) && Nth-- == 0) return *It;
		return nullptr;
	}

	static FAutoConsoleCommandWithWorldAndArgs Wear(TEXT("soldier.Wear"), TEXT("soldier.Wear mate|foe|me n body headwear material [holster]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 4 ? Who(World, A) : nullptr;
		if (Man == nullptr) return;
		FTeamLook Look;
		Look.Body = LoadObject<USkeletalMesh>(nullptr, *A[2]);
		Look.Headwear = LoadObject<UStaticMesh>(nullptr, *A[3]);
		Look.Clothes = LoadObject<UMaterialInterface>(nullptr, *A[4]);
		if (A.Num() > 5) Look.Holster = LoadObject<UStaticMesh>(nullptr, *A[5]);
		UE_LOG(LogTemp, Display, TEXT("[Soldier] %s wears %s %s %s"), *Man->GetName(), *GetNameSafe(Look.Body), *GetNameSafe(Look.Headwear), *GetNameSafe(Look.Clothes));
		if (Look.Body == nullptr) return;
		Man->OwnLook = Look;
		const ETeam Team = Man->GetLookTeam();
		Man->SetTeamColor(Team == ETeam::ET_GreyTeam ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam);   // dressed anew only when the side changes
		Man->SetTeamColor(Team);
	}));

	static void Again(AShooterCharacter* Man)
	{
		const ETeam Team = Man->GetLookTeam();
		Man->SetTeamColor(Team == ETeam::ET_GreyTeam ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam);   // dressed anew only when the side changes
		Man->SetTeamColor(Team);
	}

	static FAutoConsoleCommandWithWorldAndArgs As(TEXT("soldier.As"), TEXT("soldier.As mate|foe|me n k: the k-th soldier of the wardrobe (old or new, see soldier.Old)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		AShooterCharacter* Man = A.Num() > 2 ? Who(World, A) : nullptr;
		if (Man == nullptr || Man->Wardrobe == nullptr || Man->Wardrobe->Soldiers.Num() == 0) return;
		const FNewClothes& One = Man->Wardrobe->Soldiers[FCString::Atoi(*A[2]) % Man->Wardrobe->Soldiers.Num()];
		Man->OwnLook = FTeamLook();
		Man->OwnLook.Body = One.Body;
		Man->OwnLook.Headwear = One.Headwear;
		Man->OwnLook.Clothes = One.Clothes ? One.Clothes.Get() : One.Body->GetMaterials()[0].MaterialInterface.Get();
		// The sleeves he had before, for comparing in first person: SM_Chr_Soldier_Male_01 had SK_FP_Arms_Soldier01
		FString Arms = One.Body->GetName().Replace(TEXT("SM_Chr_"), TEXT("")).Replace(TEXT("_Male_"), TEXT(""));
		if (Arms.StartsWith(TEXT("Ghillie")) || Arms.StartsWith(TEXT("Pilot"))) Arms.LeftChopInline(2);
		for (const TCHAR* Where : { TEXT("FirstPerson"), TEXT("Arctic"), TEXT("RangePilot") })
			if (Man->OwnLook.Arms == nullptr) Man->OwnLook.Arms = LoadObject<USkeletalMesh>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Characters/%s/SK_FP_Arms_%s.SK_FP_Arms_%s"), Where, *Arms, *Arms), nullptr, LOAD_NoWarn | LOAD_Quiet);
		Again(Man);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Tap(TEXT("soldier.Tap"), TEXT("soldier.Tap key [hold]: presses a key for the own player; hold leaves it down"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC == nullptr || A.Num() == 0) return;
		auto Send = [](APlayerController* To, FKey Key, EInputEvent Event) { To->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, Event, Event == IE_Pressed ? 1.f : 0.f, false, 0)); };
		const FKey Key(*A[0]);
		Send(PC, Key, IE_Pressed);
		if (A.Num() > 1) return;
		FTimerHandle Later;
		World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(PC, [PC, Key, Send] { Send(PC, Key, IE_Released); }), 0.06f, false);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Kneel(TEXT("soldier.Bomb"), TEXT("soldier.Bomb 0|1: the own player works at the bomb, wherever it is"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr; Me && A.Num() && Me->HasAuthority()) Me->SetUsingBomb(A[0] != TEXT("0"));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Rungs(TEXT("soldier.Ladder"), TEXT("soldier.Ladder [below the top] [pitch]: the own player hangs on the first ladder and looks at it"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || !Me->HasAuthority()) return;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			FLadder Found;
			if (It->IsA<APawn>() || !FLadder::FindNear(World, It->GetActorLocation(), Found) || Found.Top - Found.Rung.Z < 250.f) continue;
			const FRotator Way((-Found.Out).Rotation());
			Me->TeleportTo(FVector(Found.Stand().X, Found.Stand().Y, Found.Top - (A.Num() ? FCString::Atof(*A[0]) : 150.f)), Way, false, true);
			PC->SetControlRotation(FRotator(A.Num() > 1 ? FCString::Atof(*A[1]) : 0.f, Way.Yaw, 0.f));
			TArray<AActor*> Touched;
			Me->GetOverlappingActors(Touched);
			FLadder Mine;
			UE_LOG(LogTemp, Display, TEXT("[Soldier] ladder of %s at %s, touches %d, takes it %d"), *It->GetName(), *Me->GetActorLocation().ToCompactString(), Touched.Num(), FLadder::Find(Me, Mine) ? 1 : 0);
			if (!Mine.bValid) continue;
			Me->SetIsOnLadder(true);
			return;
		}
	}));

	static FAutoConsoleCommandWithWorldAndArgs Eye(TEXT("soldier.Eye"), TEXT("soldier.Eye name: writes where the eye is, seen from the first-person arms: place, way, up, degrees (Saved/Playtest/<name>.eye)"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		const UPoseableMeshComponent* Arms = Me ? Me->FindComponentByClass<UPoseableMeshComponent>() : nullptr;
		if (Arms == nullptr || PC->PlayerCameraManager == nullptr || A.Num() == 0) return;
		const FTransform At = Arms->GetComponentTransform();
		const FRotator Way = PC->PlayerCameraManager->GetCameraRotation();
		const FVector P = At.InverseTransformPosition(PC->PlayerCameraManager->GetCameraLocation()), F = At.InverseTransformVectorNoScale(Way.Vector()), U = At.InverseTransformVectorNoScale(FRotationMatrix(Way).GetUnitAxis(EAxis::Z));
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("%f %f %f %f %f %f %f %f %f %f"), P.X, P.Y, P.Z, F.X, F.Y, F.Z, U.X, U.Y, U.Z, PC->PlayerCameraManager->GetFOVAngle()), *(FPaths::ProjectSavedDir() / TEXT("Playtest") / (A[0] + TEXT(".eye"))));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Track(TEXT("soldier.Track"), TEXT("soldier.Track name count step: writes the pose of the first-person arms and the eye every so many frames, as name_000, name_001 ..."), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr || GEngine == nullptr || A.Num() < 3) return;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak = TWeakObjectPtr<UWorld>(World), Name = A[0], Count = FCString::Atoi(*A[1]), Step = FMath::Max(1, FCString::Atoi(*A[2])), At = 0](float) mutable
		{
			UWorld* Now = Weak.Get();
			if (Now == nullptr || At >= Count * Step) return false;
			if (At++ % Step) return true;
			const APlayerController* PC = Now->GetFirstPlayerController();
			const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			const UPoseableMeshComponent* Arms = Me ? Me->FindComponentByClass<UPoseableMeshComponent>() : nullptr;
			if (Arms == nullptr || !Arms->IsVisible()) return true;
			const FString Each = FString::Printf(TEXT("%s_%03d"), *Name, (At - 1) / Step);
			GEngine->Exec(Now, *(TEXT("Shooter.Test.HandPose ") + Each));
			GEngine->Exec(Now, *(TEXT("soldier.Eye ") + Each));
			return true;
		}));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Stand(TEXT("soldier.Stand"), TEXT("soldier.Stand pitch yaw [x y z]: the own player looks there, from there"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC == nullptr || PC->GetPawn() == nullptr || A.Num() < 2) return;
		const FRotator Way(FCString::Atof(*A[0]), FCString::Atof(*A[1]), 0.f);
		if (A.Num() > 4) PC->GetPawn()->TeleportTo(FVector(FCString::Atof(*A[2]), FCString::Atof(*A[3]), FCString::Atof(*A[4])), FRotator(0.f, Way.Yaw, 0.f));
		PC->SetControlRotation(Way);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Hold(TEXT("soldier.Hold"), TEXT("soldier.Hold 0|1|2|off [flat]: stops the game and shows the own arms with the sleeves of before (0) or the new ones (1) in exactly the same pose; 2: as they are; flat: one plain colour, for outlines"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		UPoseableMeshComponent* Arms = Me ? Me->FindComponentByClass<UPoseableMeshComponent>() : nullptr;
		if (Arms == nullptr || A.Num() == 0) return;
		if (A[0] == TEXT("off")) { PC->SetPause(false); return; }
		PC->SetPause(true);
		World->bIsCameraMoveableWhenPaused = true;   // else a paused picture keeps blending in what was there before the pause: the other sleeves
		const FTeamLook* New = Me->GetNewSleeves();
		USkeletalMesh* Mesh = A[0] == TEXT("0") ? Me->OwnLook.Arms.Get() : A[0] == TEXT("1") && New ? New->Arms.Get() : Cast<USkeletalMesh>(Arms->GetSkinnedAsset());
		if (Mesh == nullptr) { UE_LOG(LogTemp, Display, TEXT("[Soldier] hold: no arms")); return; }
		const TArray<FTransform> Pose = Arms->BoneSpaceTransforms;
		Arms->EmptyOverrideMaterials();
		if (Mesh != Arms->GetSkinnedAsset()) Arms->SetSkinnedAssetAndUpdate(Mesh, false);
		if (A[0] == TEXT("0") && Me->OwnLook.Clothes) Arms->SetMaterial(0, Me->OwnLook.Clothes);
		if (A.Num() > 1) if (UMaterialInterface* Flat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/BluePrints/Characters/Renovated/Test/M_Flat.M_Flat"))) for (int32 i = 0; i < Arms->GetNumMaterials(); ++i) Arms->SetMaterial(i, Flat);
		float Off = 0.f;
		for (int32 i = 0; i < Pose.Num() && i < Arms->BoneSpaceTransforms.Num(); ++i) Off = FMath::Max(Off, (float)(Pose[i].GetLocation() - Arms->BoneSpaceTransforms[i].GetLocation()).Size());
		Arms->BoneSpaceTransforms = Pose;
		Arms->RefreshBoneTransforms();
		Arms->MarkRenderTransformDirty();
		Arms->MarkRenderDynamicDataDirty();
		UE_LOG(LogTemp, Display, TEXT("[Soldier] hold: %s, %d bones, %d materials, pose was reset by %.4f and put back"), *Mesh->GetName(), Pose.Num(), Arms->GetNumMaterials(), Off);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Lift(TEXT("soldier.Lift"), TEXT("soldier.Lift much [tint]: how much of their own colour the new clothes give in the dark, to try values"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (A.Num() == 0) return;
		int32 Set = 0;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			TArray<UMeshComponent*> All;
			It->GetComponents(All);
			for (UMeshComponent* Each : All)
			{
				UMaterialInterface* Look = Each->GetMaterial(0);
				float Now = 0.f;
				if (Look == nullptr || !Look->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Lift")), Now)) continue;
				UMaterialInstanceDynamic* Copy = Each->CreateDynamicMaterialInstance(0);
				if (Copy == nullptr) continue;
				Copy->SetScalarParameterValue(TEXT("Lift"), FCString::Atof(*A[0]));
				if (A.Num() > 1) Copy->SetVectorParameterValue(TEXT("Tint"), FLinearColor(FCString::Atof(*A[1]), FCString::Atof(*A[1]), FCString::Atof(*A[1])));
				++Set;
			}
		}
		UE_LOG(LogTemp, Display, TEXT("[Soldier] lift %s on %d parts"), *A[0], Set);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Dress(TEXT("soldier.Dress"), TEXT("soldier.Dress 0|1: everybody into the old or the new clothes, now"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (A.Num() > 0) if (IConsoleVariable* Old = IConsoleManager::Get().FindConsoleVariable(TEXT("soldier.Old"))) Old->Set(A[0] == TEXT("0") ? 1 : 0);
		int32 New = 0, All = 0;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			if (It->IsElimed() || It->GetLookTeam() == ETeam::ET_MAX) continue;
			Again(*It);
			bool bNew = false;
			It->GetWornLook(It->GetLookTeam(), &bNew);
			++All;
			New += bNew;
		}
		UE_LOG(LogTemp, Display, TEXT("[Soldier] %d of %d in new clothes"), New, All);
	}));

	static FAutoConsoleCommandWithWorldAndArgs Bones(TEXT("soldier.Bones"), TEXT("soldier.Bones mate|foe|me n name: bones of the mesh in its own space -> Saved/Playtest/<name>.pose"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		const AShooterCharacter* Man = A.Num() > 2 ? Who(World, A) : nullptr;
		if (Man == nullptr || Man->GetMesh() == nullptr || Man->GetMesh()->GetSkeletalMeshAsset() == nullptr) return;
		const FReferenceSkeleton& Ref = Man->GetMesh()->GetSkeletalMeshAsset()->GetRefSkeleton();
		const TArray<FTransform>& Pose = Man->GetMesh()->GetComponentSpaceTransforms();
		FString Text;
		auto Line = [&Text](const FString& Name, const FTransform& X) { const FQuat Q = X.GetRotation(); const FVector L = X.GetLocation(), S = X.GetScale3D(); Text += FString::Printf(TEXT("%s %.4f %.4f %.4f %.6f %.6f %.6f %.6f %.4f %.4f %.4f\n"), *Name, L.X, L.Y, L.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z); };
		for (int32 i = 0; i < Pose.Num() && i < Ref.GetNum(); ++i) Line(Ref.GetBoneName(i).ToString(), Pose[i]);
		if (const UStaticMeshComponent* Hat = Man->GetHeadwear()) Line(TEXT("#headwear"), Hat->GetComponentTransform().GetRelativeTransform(Man->GetMesh()->GetComponentTransform()));
		TArray<FTransform> Rest = Ref.GetRefBonePose();
		for (int32 i = 0; i < Rest.Num(); ++i) { if (Ref.GetParentIndex(i) != INDEX_NONE) Rest[i] = Rest[i] * Rest[Ref.GetParentIndex(i)]; Line(TEXT("@") + Ref.GetBoneName(i).ToString(), Rest[i]); }
		if (const UStaticMeshComponent* Hat = Man->GetHeadwear()) Line(TEXT("#hatscale"), Hat->GetRelativeTransform());
		Line(TEXT("#mesh"), Man->GetMesh()->GetComponentTransform().GetRelativeTransform(Man->GetActorTransform()));
		FFileHelper::SaveStringToFile(Text, *(FPaths::ProjectSavedDir() / TEXT("Playtest") / (A[2] + TEXT(".pose"))));
		UE_LOG(LogTemp, Display, TEXT("[Soldier] bones of %s in %s.pose"), *Man->GetName(), *A[2]);
	}));
}
#endif
