// Tests for the MVP of Search and Destroy, on the console and in playtest scripts:
//   Shooter.Test.MvpState <tag>    what this machine knows: MVP of the round and the match, everybody's stars
//   Shooter.Test.MvpMate [damage]  host: the own soldier hurts a teammate that much, without a number to death
//   Shooter.Test.MvpLeaves         host: the MVP of the round leaves the match

#if !UE_BUILD_SHIPPING

#include "CoreMinimal.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"

namespace MvpTest
{
	AShooterCharacter* Own(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs State(TEXT("Shooter.Test.MvpState"), TEXT("What this machine knows of the MVP"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const AShooterGameState* GS = World ? World->GetGameState<AShooterGameState>() : nullptr;
			if (GS == nullptr) return;
			FString Stars;
			for (const APlayerState* Each : GS->PlayerArray) if (const AShooterPlayerState* Who = Cast<AShooterPlayerState>(Each)) if (Who->MvpStars) Stars += FString::Printf(TEXT("%s=%d "), *Who->GetPlayerName(), Who->MvpStars);
			const FSearchMvp& R = GS->RoundMvp; const FSearchMvp& M = GS->MatchMvp;
			UE_LOG(LogTemp, Display, TEXT("[MvpState] %s round %d phase %d %.0f-%.0f | round: %s, %s, known %d | match: %s, %s, stars %d, known %d, plants %d defuses %d, left %.1f | %s"), Args.Num() ? *Args[0] : TEXT("-"), GS->Search.Round, (int32)GS->Search.Phase, GS->GreenTeamScore, GS->GreyTeamScore,
				R.IsSet() ? *R.Name : TEXT("nobody"), *R.Words(), R.Who != nullptr, M.IsSet() ? *M.Name : TEXT("nobody"), *M.Words(), M.Stars, M.Who != nullptr, M.Plants, M.Defuses, World->GetFirstPlayerController() ? CastChecked<AShooterPlayerController>(World->GetFirstPlayerController())->GetPhaseTimeLeft() : 0.f, *Stars);
		}));

	FAutoConsoleCommandWithWorldAndArgs Mate(TEXT("Shooter.Test.MvpMate"), TEXT("Hurts a teammate"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AShooterCharacter* Me = Own(World);
			if (Me == nullptr || !Me->HasAuthority()) return;
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				if (*It == Me || It->IsElimed() || It->GetTeam() != Me->GetTeam()) continue;
				const float Before = It->getHealth();
				UGameplayStatics::ApplyDamage(*It, Args.Num() ? FCString::Atof(*Args[0]) : 999.f, Me->GetController(), Me, UDamageType::StaticClass());
				UE_LOG(LogTemp, Display, TEXT("[MvpState] teammate %s %.0f -> %.0f"), *It->GetPlayerState()->GetPlayerName(), Before, It->getHealth());
				return;
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Leaves(TEXT("Shooter.Test.MvpLeaves"), TEXT("The MVP of the round leaves"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const AShooterGameState* GS = World ? World->GetGameState<AShooterGameState>() : nullptr;
			AController* Who = GS && World->GetAuthGameMode() && GS->RoundMvp.Who ? Cast<AController>(GS->RoundMvp.Who->GetOwner()) : nullptr;
			if (Who == nullptr) return;
			UE_LOG(LogTemp, Display, TEXT("[MvpState] %s leaves"), *GS->RoundMvp.Name);
			APlayerController* Player = Cast<APlayerController>(Who);
			if (Player && !Player->IsLocalController()) World->GetAuthGameMode()->GameSession->KickPlayer(Player, FText::FromString(TEXT("test")));
			else if (Player == nullptr)
			{
				if (APawn* Body = Who->GetPawn()) Body->Destroy();
				Who->Destroy();
			}
		}));
}

#endif
