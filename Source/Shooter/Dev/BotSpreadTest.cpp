// Test: where bots go and how they climb. "bot.Spread 1" writes every living bot's place once a second, and every climb.
// docs/systems/combat.md says how to read it (docs/maps/bot_spread.py counts it).

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "NavLinkCustomComponent.h"
#include "NavigationSystem.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/ShooterNavLinkProxy.h"
#include "Shooter/Flag.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/ShooterCharacter.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogBotSpread, Display, All);

namespace BotSpreadTesting
{
	struct FClimbTally { float Seconds = 0.f, Shown = 0.f, Led = 0.f, Over = 0.f; FVector From = FVector::ZeroVector; };
	TMap<TWeakObjectPtr<AShooterCharacter>, FClimbTally> Climbs;

	void WriteMap(UWorld* World)
	{
		auto Say = [](const TCHAR* Kind, const FVector& At, int32 Of) { UE_LOG(LogBotSpread, Display, TEXT("[MAP] %s %.0f %.0f %.0f %d"), Kind, At.X, At.Y, At.Z, Of); };
		FVector Any = FVector::ZeroVector;
		for (TActorIterator<APlayerStart> It(World); It; ++It) { Any = It->GetActorLocation(); const ATeamPlayerStart* Base = Cast<ATeamPlayerStart>(*It); Say(TEXT("start"), Any, Base ? (int32)Base->Team : -1); }
		for (TActorIterator<ABombSite> It(World); It; ++It) Say(TEXT("site"), It->GetActorLocation(), It->Index);
		for (TActorIterator<AFlag> It(World); It; ++It) Say(TEXT("flag"), It->GetActorLocation(), (int32)It->GetTeam());
		for (TActorIterator<ABotHintPoint> It(World); It; ++It) Say(TEXT("hint"), It->GetActorLocation(), (int32)It->HintType);
		for (TActorIterator<AShooterNavLinkProxy> It(World); It; ++It) { Say(TEXT("ladder"), It->GetSmartLinkComp()->GetStartPoint(), 0); Say(TEXT("ladder"), It->GetSmartLinkComp()->GetEndPoint(), 1); }
		// The ground there is to stand on
		const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		FNavLocation P;
		for (int32 i = 0; Nav && i < 3000; ++i) if (Nav->GetRandomReachablePointInRadius(Any, 60000.f, P)) Say(TEXT("ground"), P.Location, 0);
	}

	void Look(UWorld* World, bool bAlone)
	{
		// Without the player, who only stands there in a test and keeps half a team around him
		APlayerController* PC = bAlone ? World->GetFirstPlayerController() : nullptr;
		if (AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr) { Me->DropOrDestroyWeapons(); Me->Destroy(); }
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			const AShooterAIController* AI = Cast<AShooterAIController>(It->GetController());
			if (AI == nullptr || It->IsElimed()) continue;
			const FVector At = It->GetActorLocation();
			UE_LOG(LogBotSpread, Display, TEXT("[AT] %.1f %u %d %.0f %.0f %.0f %.0f %d %s"), World->GetTimeSeconds(), It->GetUniqueID(), (int32)It->GetTeam(), At.X, At.Y, At.Z, It->GetVelocity().Size(), It->getDisabledGameplay() ? 1 : 0,
				AI->GetBotBrain() ? *AI->GetBotBrain()->Describe() : TEXT("-"));
		}
	}

	void WatchClimbs(UWorld* World, float Step)
	{
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			if (!It->bLinkClimb && !Climbs.Contains(*It)) continue;
			FClimbTally& C = Climbs.FindOrAdd(*It);
			if (It->bLinkClimb)
			{
				if (C.Seconds == 0.f) C.From = It->GetActorLocation();
				C.Seconds += Step;
				if (It->bLinkOver) C.Over += Step;
				else if (It->IsClimbing() && It->GetLadder().bValid) C.Shown += Step;
				if (It->GetCharacterMovement()->MovementMode == MOVE_None || !It->GetCharacterMovement()->IsComponentTickEnabled()) C.Led += Step;
				continue;
			}
			UE_LOG(LogBotSpread, Display, TEXT("[CLIMB] %u from %s to %s: %.1f s, %.1f of them over the edge, climbing seen for %.1f of the other %.1f, moved by the link for %.1f"), It->GetUniqueID(), *C.From.ToCompactString(), *It->GetActorLocation().ToCompactString(),
				C.Seconds, C.Over, C.Shown, C.Seconds - C.Over, C.Led);
			Climbs.Remove(*It);
		}
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("bot.Spread"), TEXT("Test: writes where the bots are, every so many seconds; \"alone\": takes the player off the field"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (World == nullptr) return;
		const bool bAlone = A.Contains(TEXT("alone"));
		if (A.Num() > 2) World->GetWorldSettings()->SetTimeDilation(FCString::Atof(*A[2]));   // slomo only works for a player alone in his world
		WriteMap(World);
		FTimerHandle Places, Ladders;
		World->GetTimerManager().SetTimer(Places, FTimerDelegate::CreateWeakLambda(World, [World, bAlone] { Look(World, bAlone); }), A.Num() ? FMath::Max(FCString::Atof(*A[0]), 0.1f) : 1.f, true);
		World->GetTimerManager().SetTimer(Ladders, FTimerDelegate::CreateWeakLambda(World, [World] { WatchClimbs(World, 0.05f); }), 0.05f, true);
	}));
}
#endif
