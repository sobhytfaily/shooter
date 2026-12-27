// Spawns and maintains the bots of an offline Play-vs-Bots match (T-0021).

#include "BotManagerComponent.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/Range/RangeGameMode.h"
#include "Shooter/ShooterGameMode.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

UBotManagerComponent::UBotManagerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	BotControllerClass = AShooterAIController::StaticClass();
	BotNames = {
		TEXT("Viper"), TEXT("Ghost"), TEXT("Rook"), TEXT("Havoc"), TEXT("Nova"), TEXT("Bishop"), TEXT("Echo"), TEXT("Razor"),
		TEXT("Cobalt"), TEXT("Sable"), TEXT("Titan"), TEXT("Wraith"), TEXT("Blitz"), TEXT("Orion"), TEXT("Pixel"), TEXT("Maverick"),
		TEXT("Falcon"), TEXT("Onyx"), TEXT("Cipher"), TEXT("Jackal"), TEXT("Drifter")
	};
}

void UBotManagerComponent::OnMatchStateChanged(FName NewState)
{
	AActor* Owner = GetOwner();
	if (Owner == nullptr || !Owner->HasAuthority()) return;
	if (NewState == MatchState::InProgress)
	{
		StartBots();
	}
	else
	{
		// Warmup (before) and Cooldown (after): no new bots; RequestRespawn already refuses outside InProgress
		StopBots();
	}
}

void UBotManagerComponent::StartBots()
{
	if (ARangeGameMode::Is(this)) return;   // the range has its own targets
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UBotMatchSubsystem* BotMatch = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	bBotMatch = BotMatch && BotMatch->IsInBotMatch();
	// An online match gets them only when its host asked for it
	bOnlineFill = !bBotMatch && BotMatch && BotMatch->ShouldFillOnline();
	if (!bBotMatch && !bOnlineFill) return;

	if (bBotMatch && !bTeamsApplied)
	{
		bTeamsApplied = true;
		ApplyPlayerTeamPreference();
	}
	World->GetTimerManager().SetTimer(TopUpTimer, this, &UBotManagerComponent::TopUpBots, SpawnInterval, true, 0.f);
}

void UBotManagerComponent::StopBots()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TopUpTimer);
	}
}

int32 UBotManagerComponent::GetTargetBotCount() const
{
	const UWorld* World = GetWorld();
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	const UBotMatchSubsystem* BotMatch = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	if (BotMatch == nullptr) return 0;
	if (bOnlineFill)
	{
		int32 Humans = 0;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) ++Humans;
		return FMath::Clamp(FMath::Min(BotMatch->GetOnlineSize() - Humans, BotMatch->GetOnlineBots()), 0, UBotMatchSubsystem::MaxBots);
	}
#if !UE_BUILD_SHIPPING
	int32 Forced = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("-PlaytestBots="), Forced)) return Forced;
#endif
	const FBotMatchSettings Settings = BotMatch->GetSettings();
	int32 Count = FMath::Clamp(Settings.BotCount, UBotMatchSubsystem::MinBots, UBotMatchSubsystem::MaxBots);
	if (Settings.bFillTeams && Cast<ATeamsGameMode>(GetOwner()))
	{
		// Even total so both teams end up the same size
		const int32 Humans = World->GetNumPlayerControllers();
		if (((Humans + Count) % 2) != 0)
		{
			++Count;
		}
	}
	return Count;
}

void UBotManagerComponent::TopUpBots()
{
	AShooterGameMode* GameMode = Cast<AShooterGameMode>(GetOwner());
	if (GameMode == nullptr || GameMode->GetMatchState() != MatchState::InProgress) return;

	Bots.RemoveAll([](const TWeakObjectPtr<AShooterAIController>& Bot) { return !Bot.IsValid(); });

	// Safety net: a bot with no pawn that is not waiting on an elim timer (pawn lost some other way) is restarted
	for (const TWeakObjectPtr<AShooterAIController>& Bot : Bots)
	{
		if (Bot.IsValid() && Bot->GetPawn() == nullptr)
		{
			GameMode->RequestRespawn(nullptr, Bot.Get());
		}
	}

	const bool bMayLeave = GameMode->MayBotsLeave();
	if (bEvenLater && bMayLeave) { bEvenLater = false; EvenOut(); }
	if (Bots.Num() > GetTargetBotCount())
	{
		if (bMayLeave) RemoveBot();   // else it plays the round to its end
	}
	else if (Bots.Num() < GetTargetBotCount())
	{
		SpawnBot();
	}
}

void UBotManagerComponent::OnPlayerJoined()
{
	if (bOnlineFill) TopUpBots();
}

void UBotManagerComponent::EvenOut()
{
	const AShooterGameMode* GameMode = Cast<AShooterGameMode>(GetOwner());
	if (GameMode && !GameMode->MayBotsLeave()) { bEvenLater = true; return; }
	const AShooterGameState* GameState = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (GameState && Bots.Num() > 0 && FMath::Abs(GameState->RedTeam.Num() - GameState->BlueTeam.Num()) > 1) RemoveBot();
}

void UBotManagerComponent::SendAcross(int32 Green)
{
	ATeamsGameMode* Mode = Cast<ATeamsGameMode>(GetOwner());
	const AShooterGameState* GameState = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	if (Mode == nullptr || GameState == nullptr) return;
	// RedTeam array = Green team, BlueTeam array = Grey team
	for (int32 i = Bots.Num(); i > 0 && GameState->RedTeam.Num() != Green; --i)
	{
		const ETeam Bigger = GameState->RedTeam.Num() > Green ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
		const AShooterAIController* Bot = FindLeastMissed(Bigger);
		AShooterPlayerState* State = Bot ? Bot->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (State == nullptr || State->GetTeam() != Bigger) return;
		Mode->PutAcross(State);
	}
}

AShooterAIController* UBotManagerComponent::FindLeastMissed(ETeam From) const
{
	const UWorld* World = GetWorld();
	AShooterAIController* Best = nullptr;
	float BestScore = -1.f;
	for (const TWeakObjectPtr<AShooterAIController>& Weak : Bots)
	{
		AShooterAIController* Bot = Weak.Get();
		if (Bot == nullptr) continue;
		const AShooterCharacter* Pawn = Cast<AShooterCharacter>(Bot->GetPawn());
		float Score = 1.e7f;
		if (Pawn && !Pawn->IsElimed())
		{
			for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
			{
				const APawn* Human = It->IsValid() ? (*It)->GetPawn() : nullptr;
				if (Human) Score = FMath::Min(Score, (float)FVector::Dist(Human->GetActorLocation(), Pawn->GetActorLocation()));
			}
		}
		if (Pawn && Pawn->IsHoldingTheFlag()) Score *= 0.01f;
		const AShooterPlayerState* State = Bot->GetPlayerState<AShooterPlayerState>();
		if (From != ETeam::ET_NoTeam && State && State->GetTeam() == From) Score += 1.e8f;
		if (Score > BestScore)
		{
			BestScore = Score;
			Best = Bot;
		}
	}
	return Best;
}

void UBotManagerComponent::RemoveBot()
{
	const AShooterGameState* GameState = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	// In team modes it leaves from the bigger team
	ETeam Bigger = ETeam::ET_NoTeam;
	if (GameState && Cast<ATeamsGameMode>(GetOwner()) && GameState->RedTeam.Num() != GameState->BlueTeam.Num())
	{
		Bigger = GameState->RedTeam.Num() > GameState->BlueTeam.Num() ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam;
	}
	AShooterAIController* Best = FindLeastMissed(Bigger);
	if (Best == nullptr) return;
	Bots.Remove(Best);
	if (AShooterGameMode* GameMode = Cast<AShooterGameMode>(GetOwner()))
	{
		if (Best->PlayerState) GameMode->BroadcastFeedMessage(FString::Printf(TEXT("%s (bot) made room"), *Best->PlayerState->GetPlayerName()), nullptr);
	}
	AShooterCharacter* Pawn = Cast<AShooterCharacter>(Best->GetPawn());
	Best->Destroy();   // the game mode's Logout takes it off its team and sends a carried flag home
	if (Pawn)
	{
		if (!Pawn->IsElimed()) Pawn->DropOrDestroyWeapons();
		Pawn->Destroy();
	}
}

FString UBotManagerComponent::PickBotName() const
{
	TArray<FString> Free = BotNames;
	for (const TWeakObjectPtr<AShooterAIController>& Bot : Bots)
	{
		if (Bot.IsValid() && Bot->PlayerState)
		{
			Free.Remove(Bot->PlayerState->GetPlayerName());
		}
	}
	if (Free.Num() > 0)
	{
		return Free[FMath::RandRange(0, Free.Num() - 1)];
	}
	return FString::Printf(TEXT("Bot %d"), Bots.Num() + 1);
}

EBotDifficulty UBotManagerComponent::PickMixedSkill(const AShooterAIController* For) const
{
	constexpr int32 Levels = static_cast<int32>(EBotDifficulty::Mixed);
	auto TeamOf = [](const AShooterAIController* Bot)
	{
		const AShooterPlayerState* State = Bot ? Bot->GetPlayerState<AShooterPlayerState>() : nullptr;
		return State ? State->GetTeam() : ETeam::ET_NoTeam;
	};
	int32 Own[Levels] = {}, Other[Levels] = {};
	const ETeam Team = TeamOf(For);
	for (const TWeakObjectPtr<AShooterAIController>& Bot : Bots)
	{
		const int32 Level = Bot.IsValid() && Bot.Get() != For ? static_cast<int32>(Bot->GetBotDifficulty()) : INDEX_NONE;
		if (Level >= 0 && Level < Levels) ++(TeamOf(Bot.Get()) == Team ? Own : Other)[Level];
	}
	// Fewest on the own side; of those the one the other side has most of; of those any
	int32 Best = 0;
	float BestCost = MAX_flt;
	for (int32 i = 0; i < Levels; ++i)
	{
		const float Cost = Own[i] * 100.f - Other[i] + FMath::FRand() * 0.5f;
		if (Cost < BestCost) { BestCost = Cost; Best = i; }
	}
	return static_cast<EBotDifficulty>(Best);
}

bool UBotManagerComponent::SpawnBot()
{
	UWorld* World = GetWorld();
	AShooterGameMode* GameMode = Cast<AShooterGameMode>(GetOwner());
	if (World == nullptr || GameMode == nullptr) return false;

	UGameInstance* GameInstance = World->GetGameInstance();
	UBotMatchSubsystem* BotMatch = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;

	TSubclassOf<AShooterAIController> ControllerClass = BotControllerClass ? BotControllerClass : TSubclassOf<AShooterAIController>(AShooterAIController::StaticClass());
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AShooterAIController* Bot = World->SpawnActor<AShooterAIController>(ControllerClass, FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (Bot == nullptr) return false;

	if (Bot->PlayerState)
	{
		Bot->PlayerState->SetPlayerName(PickBotName());
		Bot->PlayerState->SetIsABot(true);
		if (ATeamsGameMode* TeamsMode = Cast<ATeamsGameMode>(GameMode))
		{
			TeamsMode->AssignTeam(Cast<AShooterPlayerState>(Bot->PlayerState));
		}
	}
	if (BotMatch)
	{
		// After the team: a mix is dealt out per side
		const EBotDifficulty Skill = BotMatch->GetBotSkill();
		Bot->SetBotDifficulty(Skill == EBotDifficulty::Mixed ? PickMixedSkill(Bot) : Skill);
		if (AShooterPlayerState* Its = Bot->GetPlayerState<AShooterPlayerState>()) Its->SetWorth(1 + FMath::Clamp((int32)Bot->GetBotDifficulty(), 0, 3));   // what killing it counts for the levels
		UE_LOG(LogTemp, Log, TEXT("[Bots] %s team=%d skill=%s"), *GetNameSafe(Bot->PlayerState), Bot->GetPlayerState<AShooterPlayerState>() ? (int32)Bot->GetPlayerState<AShooterPlayerState>()->GetTeam() : -1, *UEnum::GetValueAsString(Bot->GetBotDifficulty()));
	}
	Bots.Add(Bot);
	Bot->bCarriesFlash = FMath::FRand() < (Cast<ASearchGameMode>(GameMode) ? 0.6f : 0.35f);

	if (AActor* Start = GameMode->ChooseSafestStart(Bot))
	{
		GameMode->RestartPlayerAtPlayerStart(Bot, Start);
	}
	else
	{
		GameMode->RestartPlayer(Bot);
	}
	return true;
}

void UBotManagerComponent::ApplyPlayerTeamPreference()
{
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UBotMatchSubsystem* BotMatch = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	AShooterGameState* GameState = World ? World->GetGameState<AShooterGameState>() : nullptr;
	if (BotMatch == nullptr || GameState == nullptr || Cast<ATeamsGameMode>(GetOwner()) == nullptr) return;

	const ETeam Preferred = BotMatch->GetSettings().PlayerTeam;
	if (Preferred != ETeam::ET_GreenTeam && Preferred != ETeam::ET_GreyTeam) return;

	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		AShooterPlayerState* State = It->IsValid() ? (*It)->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (State == nullptr || State->GetTeam() == Preferred || State->bPickedSide) continue;   // chosen at the start of the match
		// RedTeam array = Green team, BlueTeam array = Grey team (see ATeamsGameMode::AssignTeam)
		GameState->RedTeam.Remove(State);
		GameState->BlueTeam.Remove(State);
		(Preferred == ETeam::ET_GreenTeam ? GameState->RedTeam : GameState->BlueTeam).AddUnique(State);
		State->SetTeam(Preferred);
	}
}
