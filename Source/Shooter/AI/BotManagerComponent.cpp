// Spawns and maintains the bots of an offline Play-vs-Bots match (T-0021).

#include "BotManagerComponent.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/ShooterGameMode.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

UBotManagerComponent::UBotManagerComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	BotControllerClass = AShooterAIController::StaticClass();
	BotNames = {
		TEXT("Viper"), TEXT("Ghost"), TEXT("Rook"), TEXT("Havoc"), TEXT("Nova"), TEXT("Bishop"), TEXT("Echo"), TEXT("Razor"),
		TEXT("Cobalt"), TEXT("Sable"), TEXT("Titan"), TEXT("Wraith"), TEXT("Blitz"), TEXT("Orion"), TEXT("Pixel"), TEXT("Maverick")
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
	UWorld* World = GetWorld();
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	UBotMatchSubsystem* BotMatch = GameInstance ? GameInstance->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	// Only offline Play-vs-Bots matches get bots, never online ones
	bBotMatch = BotMatch && BotMatch->IsInBotMatch();
	if (!bBotMatch) return;

	if (!bTeamsApplied)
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

	if (Bots.Num() < GetTargetBotCount())
	{
		SpawnBot();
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

	if (BotMatch)
	{
		Bot->SetBotDifficulty(BotMatch->GetSettings().Difficulty);
	}
	if (Bot->PlayerState)
	{
		Bot->PlayerState->SetPlayerName(PickBotName());
		if (ATeamsGameMode* TeamsMode = Cast<ATeamsGameMode>(GameMode))
		{
			TeamsMode->AssignTeam(Cast<AShooterPlayerState>(Bot->PlayerState));
		}
	}
	Bots.Add(Bot);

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
		if (State == nullptr || State->GetTeam() == Preferred) continue;
		// RedTeam array = Green team, BlueTeam array = Grey team (see ATeamsGameMode::AssignTeam)
		GameState->RedTeam.Remove(State);
		GameState->BlueTeam.Remove(State);
		(Preferred == ETeam::ET_GreenTeam ? GameState->RedTeam : GameState->BlueTeam).AddUnique(State);
		State->SetTeam(Preferred);
	}
}
