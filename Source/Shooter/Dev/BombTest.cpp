// Tests of planting and defusing, not in the shipped game.
//   bomb.Log            ten times a second: who is at the bomb, how fast they still are, how far it is, and how far from it they look
//   bomb.Run <cm>       the own soldier stands that far from the site with the bomb and looks at it
//   bomb.Two            two defenders press the key in the same moment. Only one may stay at it

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogBombTest, Display, All);

namespace
{
	AShooterCharacter* Own(UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	}

	FAutoConsoleCommandWithWorldAndArgs LogIt(TEXT("bomb.Log"), TEXT("Who is at the bomb, ten times a second"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak = TWeakObjectPtr<UWorld>(World)](float)
		{
			UWorld* W = Weak.Get();
			const ABomb* Bomb = W ? ABomb::Get(W) : nullptr;
			if (Bomb == nullptr) return W != nullptr;
			int32 Num = 0;
			for (TActorIterator<AShooterCharacter> It(W); It; ++It) Num += It->IsUsingBomb();
			for (TActorIterator<AShooterCharacter> It(W); It; ++It)
			{
				const bool bOwn = *It == Own(W);
				if (!It->IsUsingBomb() && !(bOwn && Bomb->GetCarrier() == *It)) continue;
				const UShooterMovementComponent* Legs = Cast<UShooterMovementComponent>(It->GetCharacterMovement());
				const FVector To = Bomb->GetActorLocation() - It->GetActorLocation();
				UE_LOG(LogBombTest, Display, TEXT("[Bomb] %.1f %s team %d using %d (%d in all) user %d share %.2f state %d speed %.0f slide %d mode %d looks %.0f off, bomb %.0f away"), W->GetTimeSeconds(), bOwn ? TEXT("own") : *It->GetName(), (int32)It->GetTeam(), It->IsUsingBomb(), Num,
					Bomb->GetUser() == *It, Bomb->GetUseShare(), (int32)Bomb->GetState(), It->GetVelocity().Size2D(), Legs && Legs->IsSliding(), (int32)Legs->MovementMode, FMath::FindDeltaAngleDegrees(It->GetActorRotation().Yaw, To.Rotation().Yaw), To.Size2D());
			}
			return true;
		}), 0.1f);
	}));

	FAutoConsoleCommandWithWorldAndArgs Run(TEXT("bomb.Run"), TEXT("<cm>: that far from the site, with the bomb, looking at it"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
		AShooterCharacter* Me = Own(World);
		if (Args.Contains(TEXT("other"))) for (TActorIterator<AShooterCharacter> It(World); It; ++It) if (It->IsPlayerControlled() && *It != Me) { Me = *It; break; }
		if (Bomb == nullptr || Me == nullptr) return;
		const bool bLies = Bomb->GetState() == EBombState::Planted;
		const float Far = Args.Num() ? FCString::Atof(*Args[0]) : 700.f;
		for (TActorIterator<ABombSite> It(World); It; ++It)
		{
			for (float Yaw = 0.f; Yaw < 360.f; Yaw += 15.f)
			{
				// Level ground and nothing in between
				const FVector Way = FRotator(0.f, Yaw, 0.f).Vector(), At = bLies ? Bomb->GetActorLocation() : It->GetActorLocation();
				FHitResult Near, There, Between;
				if (!World->LineTraceSingleByChannel(Near, At + Way * 60.f + FVector(0., 0., 120.), At + Way * 60.f - FVector(0., 0., 400.), ECC_Visibility) || !World->LineTraceSingleByChannel(There, At - Way * Far + FVector(0., 0., 120.), At - Way * Far - FVector(0., 0., 400.), ECC_Visibility)) continue;
				if (FMath::Abs(Near.ImpactPoint.Z - There.ImpactPoint.Z) > 30.f) continue;
				if (World->SweepSingleByChannel(Between, There.ImpactPoint + FVector(0., 0., 110.), Near.ImpactPoint + FVector(0., 0., 110.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(40.f), FCollisionQueryParams(NAME_None, false, Me))) continue;
				Me->TeleportTo(There.ImpactPoint + FVector(0., 0., 92.), Way.Rotation(), false, true);
				if (Me->GetController()) Me->GetController()->SetControlRotation(Way.Rotation());
				if (APlayerController* PC = Cast<APlayerController>(Me->GetController()); PC && !PC->IsLocalController()) PC->ClientSetRotation(Way.Rotation());
				if (!bLies) if (Bomb->GetCarrier() != Me) Bomb->GiveTo(Me);
				UE_LOG(LogBombTest, Display, TEXT("[Bomb] %.0f from the site, yaw %.0f, inside %d"), Far, Yaw, It->Contains(Me->GetActorLocation()));
				return;
			}
		}
		UE_LOG(LogBombTest, Display, TEXT("[Bomb] no free way of %.0f"), Far);
	}));

	FAutoConsoleCommandWithWorldAndArgs Two(TEXT("bomb.Two"), TEXT("Two defenders at once"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
		if (Bomb == nullptr) return;
		TArray<TWeakObjectPtr<AShooterCharacter>> Both;
		for (TActorIterator<AShooterCharacter> It(World); It && Both.Num() < 2; ++It)
		{
			if (It->IsElimed() || It->GetTeam() != AShooterGameState::Defenders) continue;
			const FVector Side(Both.Num() ? -80.f : 80.f, 0.f, 0.f);
			It->TeleportTo(Bomb->GetActorLocation() + Side + FVector(0.f, 0.f, 92.f), (-Side).Rotation(), false, true);
			Both.Add(*It);
		}
		// Both keep the key down for three seconds, as people do; then the first one is killed or lets go and the other one may
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Both, Weak = TWeakObjectPtr<UWorld>(World), Age = 0.f, Print = 0.f](float Dt) mutable
		{
			UWorld* W = Weak.Get();
			const ABomb* B = W ? ABomb::Get(W) : nullptr;
			if (B == nullptr || (Age += Dt) > 6.f) return false;
			int32 Before = 0, Can = 0;
			FString Who;
			for (int32 i = 0; i < Both.Num(); ++i)
			{
				AShooterCharacter* Each = Both[i].Get();
				if (Each == nullptr) continue;
				if (i == 0 && Age > 3.f) { Each->SetUsingBomb(false); continue; }
				Before += Each->IsUsingBomb();
				Can += B->WhatCanDo(Each) != EBombUse::None;
				if (Each->IsUsingBomb()) Who += FString::Printf(TEXT("%d "), i);
				else if (B->WhatCanDo(Each) == EBombUse::Defuse) Each->SetUsingBomb(true);
			}
			if ((Print += Dt) > 0.3f) { Print = 0.f; UE_LOG(LogBombTest, Display, TEXT("[Bomb] two: %.1f at it %d (%s) allowed %d share %.2f state %d"), Age, Before, *Who, Can, B->GetUseShare(), (int32)B->GetState()); }
			return true;
		}));
	}));
}
#endif
