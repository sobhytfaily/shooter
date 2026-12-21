// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterGameMode.h"
#include "ShooterCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/AI/BotManagerComponent.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Props/SmashProps.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
namespace MatchState
{
	const FName Cooldown = FName("Cooldown");
}
AShooterGameMode::AShooterGameMode()
{
	bDelayedStart = true;
	BotManager = CreateDefaultSubobject<UBotManagerComponent>(TEXT("BotManager"));
}

void AShooterGameMode::BeginPlay()
{
	Super::BeginPlay();
	LevelStartingTime = GetWorld()->GetTimeSeconds();
#if !UE_BUILD_SHIPPING
	// Tests: -PlaytestMatchTime=20 for a short match
	FParse::Value(FCommandLine::Get(), TEXT("-PlaytestMatchTime="), MatchTime);
#endif
	GetWorld()->SpawnActor<ASmashProps>();
	// First-launch "Medium quality" default now lives in AShooterPlayerController::BeginPlay (local controller only).
}
void AShooterGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (MatchState == MatchState::WaitingToStart)
	{
		CountDownTime = WarmUpTime - GetWorld()->GetTimeSeconds() + LevelStartingTime;
		if (CountDownTime <= 0.f)
		{
			StartMatch();
		}
		
	}
	else if (MatchState == MatchState::InProgress)
	{
		CountDownTime = WarmUpTime + MatchTime - GetWorld()->GetTimeSeconds() + LevelStartingTime;
		if (CountDownTime <= 0.f)
		{
			SetMatchState(MatchState::Cooldown);
		}
	}
	else if (MatchState == MatchState::Cooldown)
	{
		CountDownTime = CooldownTime + WarmUpTime + MatchTime - GetWorld()->GetTimeSeconds() + LevelStartingTime;
		if (CountDownTime <= 0.f && !bRestartRequested)
		{
			bRestartRequested = true;
			RestartSameMatch();
		}
	}
}
void AShooterGameMode::RestartSameMatch()
{
	UWorld* World = GetWorld();
	// The world's URL holds the map and every option it was opened with (game mode, bots, difficulty, listen)
	FString Address = World->URL.Map;
	for (const FString& Option : World->URL.Op)
	{
		Address += TEXT("?") + Option;
	}
	UE_LOG(LogTemp, Log, TEXT("[Match] Next match: %s"), *Address);
	if (World->GetNetMode() == NM_Standalone)
	{
		UGameplayStatics::OpenLevel(this, FName(*World->URL.Map), true, Address.Mid(World->URL.Map.Len() + 1));
	}
	else
	{
		World->ServerTravel(Address, true);   // absolute: players come along to the same map
	}
}

void AShooterGameMode::OnMatchStateSet()
{
	Super::OnMatchStateSet();
	 
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(*It);
		if (ShooterPlayer)
		{
			ShooterPlayer->OnMatchStateSet(MatchState, bTeamMatch);
		}
	}
	if (BotManager)
	{
		BotManager->OnMatchStateChanged(MatchState);
	}
}
float AShooterGameMode::CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage)
{
	return BaseDamage;
}
void AShooterGameMode::PlayerEliminated(AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController)
{
	AShooterPlayerState* AttackerPlayerState = AttackerController ? Cast<AShooterPlayerState>(AttackerController->PlayerState) : nullptr;
	AShooterPlayerState* VictemPlayerState = VictemController ? Cast<AShooterPlayerState>(VictemController->PlayerState) : nullptr;
	
	AShooterGameState* ShooterGameState = GetGameState<AShooterGameState>();

	// Only score while the match is running (not during warmup/cooldown)
	const bool bMatchInProgress = GetMatchState() == MatchState::InProgress;

	// A teammate is nobody's kill
	const bool bMate = AttackerPlayerState && AttackerPlayerState->IsMateOf(VictemPlayerState);
	if (bMatchInProgress && AttackerPlayerState && AttackerPlayerState != VictemPlayerState && !bMate && ShooterGameState)
	{
		AttackerPlayerState->AddToScore(1.f);
		ShooterGameState->UpdateTopScore(AttackerPlayerState);
	}
	if (bMatchInProgress && VictemPlayerState)
	{
		VictemPlayerState->AddToDeaths(1);
	}
	if (ElimedCharacter)
	{
		ElimedCharacter->Elim(false);
	}

	for (FConstPlayerControllerIterator it = GetWorld()->GetPlayerControllerIterator(); it; ++it)
	{
		AShooterPlayerController* ShooterPlayer = Cast<AShooterPlayerController>(*it);
		if (ShooterPlayer && AttackerPlayerState && VictemPlayerState)
		{
			ShooterPlayer->BroadcastElim(AttackerPlayerState, VictemPlayerState, ElimedCharacter && ElimedCharacter->bLastHitHead, ElimedCharacter ? ElimedCharacter->LastDamageCause : AShooterCharacter::CauseNone);
		}
	}
}
void AShooterGameMode::RequestRespawn(ACharacter* ElimmedCharacter, AController* ElimmedController)
{
	if (ElimmedCharacter)
	{
		ElimmedCharacter->Reset();
		ElimmedCharacter->Destroy();
	}
	// No respawn outside InProgress (a pawn spawned during Cooldown would have gameplay enabled)
	if (ElimmedController && GetMatchState() == MatchState::InProgress)
	{
		if (AActor* Start = ChooseSafestStart(ElimmedController))
		{
			RestartPlayerAtPlayerStart(ElimmedController, Start);
		}
		else
		{
			RestartPlayer(ElimmedController);
		}
	}
}

void AShooterGameMode::BroadcastFeedMessage(const FString& Message, AController* Skip)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AShooterPlayerController* PC = Cast<AShooterPlayerController>(It->Get());
		if (PC && PC != Skip) PC->ClientFeedMessage(Message);
	}
}

void AShooterGameMode::GenericPlayerInitialization(AController* Player)
{
	Super::GenericPlayerInitialization(Player);
	if (AShooterPlayerState* State = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr) State->bIsHost = Player->IsLocalPlayerController() && GetNetMode() == NM_ListenServer;
}

void AShooterGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	const UMultiplayerSessionsSubsystem* Sessions = GetGameInstance() ? GetGameInstance()->GetSubsystem<UMultiplayerSessionsSubsystem>() : nullptr;
	if (ErrorMessage.IsEmpty() && Sessions && !Sessions->IsWelcome(Options)) ErrorMessage = TEXT("This match is private");
}

void AShooterGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	// Players arriving with the map load (match start) are not "joining"; only announce later arrivals
	if (NewPlayer && NewPlayer->PlayerState && GetWorld() && GetWorld()->GetTimeSeconds() > 5.f)
	{
		BroadcastFeedMessage(FString::Printf(TEXT("%s joined the match"), *NewPlayer->PlayerState->GetPlayerName()), NewPlayer);
	}
	if (BotManager) BotManager->OnPlayerJoined();
}

void AShooterGameMode::Logout(AController* Exiting)
{
	if (APlayerController* LeavingPC = Cast<APlayerController>(Exiting))
	{
		if (LeavingPC->PlayerState)
		{
			BroadcastFeedMessage(FString::Printf(TEXT("%s left the match"), *LeavingPC->PlayerState->GetPlayerName()), LeavingPC);
		}
	}
	// Recompute the winners without the leaving player (covers disconnects that skip the leave menu)
	AShooterPlayerState* LeavingState = Exiting ? Exiting->GetPlayerState<AShooterPlayerState>() : nullptr;
	AShooterGameState* ShooterGameState = GetGameState<AShooterGameState>();
	if (LeavingState && ShooterGameState)
	{
		ShooterGameState->RecomputeTopScore(LeavingState);
	}
	Super::Logout(Exiting);
}

void AShooterGameMode::PlayerLeftGame(AShooterPlayerState* LeavingPlayer)
{
	if (LeavingPlayer == nullptr) return;
	AShooterGameState* ShooterGameState = GetGameState<AShooterGameState>();
	if (ShooterGameState)
	{
		ShooterGameState->RecomputeTopScore(LeavingPlayer);
	}
	AShooterCharacter* CharacterLeaving =  Cast<AShooterCharacter>(LeavingPlayer->GetPawn());
	if (CharacterLeaving)
	{
		CharacterLeaving->Elim(true);
	}
}



AActor* AShooterGameMode::ChooseSafestStart(AController* Player)
{
	TArray<AActor*> StartActors;
	UGameplayStatics::GetAllActorsOfClass(this, APlayerStart::StaticClass(), StartActors);
	if (StartActors.Num() == 0) return nullptr;

	// With teams: the own base, if the map has one
	const AShooterPlayerState* State = Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr;
	const ETeam Team = State ? State->GetTeam() : ETeam::ET_NoTeam;
	if (Team != ETeam::ET_NoTeam)
	{
		const TArray<AActor*> Own = StartActors.FilterByPredicate([Home = GetBaseOf(Team)](const AActor* Start) { const ATeamPlayerStart* Base = Cast<ATeamPlayerStart>(Start); return Base && Base->Team == Home; });
		if (Own.Num() > 0) StartActors = Own;
	}

	TArray<FVector> EnemyLocations, Friends;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		AShooterCharacter* Other = *It;
		if (Other && !Other->IsElimed() && Other->GetController() != Player)
		{
			(Team != ETeam::ET_NoTeam && Other->GetTeam() == Team ? Friends : EnemyLocations).Add(Other->GetActorLocation());
		}
	}
	// Nobody on top of a teammate, as long as there is another spot
	const TArray<AActor*> Free = StartActors.FilterByPredicate([&Friends](const AActor* Start) { return !Friends.ContainsByPredicate([Start](const FVector& At) { return FVector::DistSquared(At, Start->GetActorLocation()) < 150.f * 150.f; }); });
	if (Free.Num() > 0) StartActors = Free;
	if (EnemyLocations.Num() == 0)
	{
		return StartActors[FMath::RandRange(0, StartActors.Num() - 1)];
	}

	// Score = distance to the nearest enemy; pick randomly among the best 3 so spawns aren't predictable
	TArray<TPair<float, AActor*>> Scored;
	for (AActor* Start : StartActors)
	{
		float Nearest = TNumericLimits<float>::Max();
		for (const FVector& Enemy : EnemyLocations)
		{
			Nearest = FMath::Min(Nearest, FVector::DistSquared(Start->GetActorLocation(), Enemy));
		}
		Scored.Add(TPair<float, AActor*>(Nearest, Start));
	}
	Scored.Sort([](const TPair<float, AActor*>& A, const TPair<float, AActor*>& B) { return A.Key > B.Key; });
	const int32 Pool = FMath::Min(3, Scored.Num());
	return Scored[FMath::RandRange(0, Pool - 1)].Value;
}

AActor* AShooterGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	if (AActor* Start = ChooseSafestStart(Player))
	{
		return Start;
	}
	return Super::ChoosePlayerStart_Implementation(Player);
}
