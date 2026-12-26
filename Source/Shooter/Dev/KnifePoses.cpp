// Looks at single moments of the knife moves without starting the game again.
//   Shooter.KnifePoses   reads Saved/Playtest/poses.txt whenever it changes and takes one picture per line (Saved/Playtest/<name>.png), then writes poses.done:
//     pose <name> <knife> <move> <time> [pitch yaw roll distance]   the last four look at the hand from another side
//     con <console command>
//     wait <pictures>
//     gun <BP_name>, attach <DA_name>, snap <name>   a gun in the hands, something on it, a picture as it is
#if !UE_BUILD_SHIPPING
#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shooter/Knife/KnifeHands.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponAttachment.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "UnrealClient.h"

namespace
{
	struct FPoses
	{
		TWeakObjectPtr<UWorld> World;
		FDateTime Read;
		TArray<FString> Lines;
		int32 Line = 0, Wait = 0;
		FString Shot, Report;
		bool bBusy = false;

		bool Tick(float)
		{
			const FString Dir = FPaths::ProjectSavedDir() / TEXT("Playtest");
			if (!World.IsValid()) return false;
			if (!bBusy)
			{
				const FDateTime Changed = IFileManager::Get().GetTimeStamp(*(Dir / TEXT("poses.txt")));
				if (Changed == FDateTime::MinValue() || Changed == Read || !FFileHelper::LoadFileToStringArray(Lines, *(Dir / TEXT("poses.txt")))) return true;
				Read = Changed; Line = 0; bBusy = true; Wait = 40; Report.Reset();   // the moves are read again meanwhile
			}
			if (Wait-- > 0) return true;
			const APlayerController* PC = World->GetFirstPlayerController();
			AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			if (!Shot.IsEmpty())
			{
				const UFirstPersonRigComponent* Rig = Me ? Me->FindComponentByClass<UFirstPersonRigComponent>() : nullptr;
				Report += FString::Printf(TEXT("%s knife %.0f left %.0f(%.0f) right %.0f(%.0f) |"), *Shot, Rig ? Rig->GetKnifeWrist() : -1.f, Rig ? Rig->WristBend[0] : -1.f, Rig ? Rig->WristWas[0] : -1.f, Rig ? Rig->WristBend[1] : -1.f, Rig ? Rig->WristWas[1] : -1.f);
				FScreenshotRequest::RequestScreenshot(Dir / (Shot + TEXT(".png")), false, false);
				Shot.Reset(); Wait = 2;
				return true;
			}
			if (Line >= Lines.Num())
			{
				FKnifeHands::Posed.bOn = false; bBusy = false;
				FFileHelper::SaveStringToFile(Report, *(Dir / TEXT("poses.done")));
				return true;
			}
			TArray<FString> W;
			const FString Text = Lines[Line++];
			Text.ParseIntoArrayWS(W);
			if (W.Num() == 0 || Me == nullptr) return true;
			if (W[0] == TEXT("con") && GEngine) { GEngine->Exec(World.Get(), *Text.Mid(4)); Wait = 2; }
			else if (W[0] == TEXT("snap") && W.Num() > 1) { Shot = W[1]; Wait = 1; }
			else if (W[0] == TEXT("gun") && W.Num() > 1 && Me->GetCombat())
			{
				UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), *W[1], *W[1]));
				if (AWeapon* Gun = Class ? World->SpawnActor<AWeapon>(Class, Me->GetActorTransform()) : nullptr) Me->GetCombat()->EquipWeapon(Gun);
				Wait = 100;
			}
			else if (W[0] == TEXT("attach") && W.Num() > 1 && Me->GetEqiuppedWeapon())
			{
				if (UWeaponAttachment* What = LoadObject<UWeaponAttachment>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/Attachments/%s.%s"), *W[1], *W[1]))) Me->GetEqiuppedWeapon()->Attach(What);
				Wait = 20;
			}
			else if (W[0] == TEXT("wait") && W.Num() > 1) Wait = FCString::Atoi(*W[1]);
			else if (W[0] == TEXT("pose") && W.Num() >= 5)
			{
				UKnifeComponent* Knife = Me->GetKnife();
				const bool bNew = Knife && Knife->GetKnife() != FName(*W[2]);
				if (bNew) Knife->SetKnife(FName(*W[2]), NAME_None);
				auto N = [&W](int32 i) { return W.IsValidIndex(i) ? FCString::Atof(*W[i]) : 0.f; };
				FKnifeHands::Posed = { true, FName(*W[3]), N(4), FRotator(N(5), N(6), N(7)), N(8) };
				Shot = W[1]; Wait = bNew ? 30 : 4;
			}
			return true;
		}
	};

	FAutoConsoleCommand SetCommand(TEXT("Shooter.KnifeSet"), TEXT("The knife moves of Saved/Knives/sets/<name>; without a name those of the game. F8 goes through all"),
		FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args) { FKnifeMoves::UseSet(Args.Num() ? Args[0] : FString()); }));
	FAutoConsoleCommandWithWorld Command(TEXT("Shooter.KnifePoses"), TEXT("Pictures of single moments of the knife moves, see KnifePoses.cpp"),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			const TSharedRef<FPoses> Poses = MakeShared<FPoses>();
			Poses->World = World;
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Poses](float DeltaTime) { return Poses->Tick(DeltaTime); }));
		}));
}
#endif
