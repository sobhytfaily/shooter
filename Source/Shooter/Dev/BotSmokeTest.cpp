// Test: bots fight, clouds go up between them, and every shot is checked for smoke in its way.
// bot.SmokeFights <seconds>, with bot.SmokeEyes 0 for how it was before

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Components/CapsuleComponent.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/SmokeCloud.h"

namespace BotSmokeTest
{
	float ClearestTo(const UWorld* World, const FVector& Eye, const AShooterCharacter* Enemy)
	{
		float Best = 0.f;
		const float Half = Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		for (const float Height : { 0.45f, 0.8f, 0.f, -0.5f }) Best = FMath::Max(Best, ASmokeCloud::ClearView(World, Eye, Enemy->GetActorLocation() + FVector(0.f, 0.f, Half * Height)));
		return Best;
	}

	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		TMap<TWeakObjectPtr<AWeapon>, float> Fired;
		double Until = 0., NextCloud = 0.;
		int32 Walled = 0, Shots = 0, Hidden = 0, Dim = 0, Clouds = 0;
		float Longest = 0.f;                       // still shooting this long after the smoke had closed
		TMap<TWeakObjectPtr<AActor>, float> Closed;  // by bot: since when its enemy is hidden
	};

	bool Tick(TSharedRef<FRun> R)
	{
		UWorld* World = R->World.Get();
		if (World == nullptr) return false;
		const float Now = World->GetTimeSeconds();
		FVector Between = FVector::ZeroVector;
		for (TActorIterator<AShooterAIController> It(World); It; ++It)
		{
			AShooterCharacter* Me = Cast<AShooterCharacter>(It->GetPawn());
			AWeapon* Gun = Me && !Me->IsElimed() ? Me->GetEqiuppedWeapon() : nullptr;
			if (Gun == nullptr) continue;
			const FVector Eye = Me->GetPawnViewLocation(), Aim = It->GetControlRotation().Vector();
			const AShooterCharacter* Enemy = nullptr;
			float Best = FMath::Cos(FMath::DegreesToRadians(15.f));
			for (TActorIterator<AShooterCharacter> Other(World); Other; ++Other)
			{
				const float Along = FVector::DotProduct((Other->GetActorLocation() - Eye).GetSafeNormal(), Aim);
				if (It->IsEnemy(*Other) && Along > Best) { Best = Along; Enemy = *Other; }
			}
			float& Last = R->Fired.FindOrAdd(Gun, Gun->FiredAt);
			const bool bShot = Gun->FiredAt > Last;
			Last = Gun->FiredAt;
			if (bShot && !Gun->KeepOnOwnSide(Gun->GetMuzzleLocation()).Equals(Gun->GetMuzzleLocation(), 0.5)) ++R->Walled;
			if (Enemy == nullptr) { R->Closed.Remove(*It); if (bShot) ++R->Shots; continue; }
			// Whom it takes aim at, not whoever else happens to stand in that direction
			FBotTargetMemory Mark;
			if (It->GetBestTarget(Mark)) if (const AShooterCharacter* Aimed = Cast<AShooterCharacter>(Mark.Actor.Get()); Aimed && !Aimed->IsElimed()) Enemy = Aimed;
			const float Clear = ClearestTo(World, Eye, Enemy);
			if (Clear >= 0.25f) R->Closed.Remove(*It);
			const float Since = Clear < 0.25f ? Now - R->Closed.FindOrAdd(*It, Now) : 0.f;
			if (bShot)
			{
				++R->Shots;
				if (Clear < 0.07f) ++R->Hidden; else if (Clear < 0.25f) ++R->Dim;
				if (Clear < 0.25f)
				{
					R->Longest = FMath::Max(R->Longest, Since);
					FBotTargetMemory At;
					It->GetBestTarget(At);
					UE_LOG(LogTemp, Display, TEXT("[SmokeFights] %s %s shot at %s: clear %.2f, closed for %.2f s, off by %.1f deg, %.0f away, takes aim at %s seen %d, seen target clear %.2f, %s"), *Me->GetName(), *Gun->GetName(), *Enemy->GetName(), Clear, Since,
						FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1.f, Best))), FVector::Dist(Eye, Enemy->GetActorLocation()), *GetNameSafe(At.Actor.Get()), At.bCurrentlyVisible, At.Actor.IsValid() ? ClearestTo(World, Eye, Cast<AShooterCharacter>(At.Actor.Get())) : -1.f, It->GetBotBrain() ? *It->GetBotBrain()->Describe() : TEXT(""));
				}
			}
			FBotTargetMemory Target;
			const float Far = FVector::Dist(Eye, Enemy->GetActorLocation());
			if (Between.IsZero() && Now > R->NextCloud && Clear > 0.9f && Far > 900.f && Far < 3500.f && It->GetBestTarget(Target) && Target.bCurrentlyVisible && Target.Actor.Get() == Enemy) Between = (Eye + Enemy->GetActorLocation()) * 0.5f;
		}
		if (!Between.IsZero())
		{
			FHitResult Floor;
			if (World->LineTraceSingleByChannel(Floor, Between, Between - FVector(0.f, 0.f, 600.f), ECC_Visibility)) Between = Floor.Location + FVector(0.f, 0.f, 10.f);
			ASmokeCloud::Deploy(World, Between, nullptr);
			R->NextCloud = Now + 1.5f;
			++R->Clouds;
		}
		if (Now < R->Until) return true;
		UE_LOG(LogTemp, Display, TEXT("[SmokeFights] %d clouds, %d shots: %d at somebody hidden, %d at a shadow, longest %.2f s after the smoke had closed, %d with the muzzle past a wall"), R->Clouds, R->Shots, R->Hidden, R->Dim, R->Longest, R->Walled);
		return false;
	}

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("bot.SmokeFights"), TEXT("Test: clouds between fighting bots, and how many shots go through them"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr) return;
		TSharedRef<FRun> R = MakeShared<FRun>();
		R->World = World;
		R->Until = World->GetTimeSeconds() + (Args.Num() ? FCString::Atof(*Args[0]) : 40.f);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([R](float) { return Tick(R); }));
	}));
}
#endif
