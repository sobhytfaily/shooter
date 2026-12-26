// Fill out your copyright notice in the Description page of Project Settings.


#include "ShooterGameMode.h"
#include "ShooterCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Shooter/Weapon.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Levels/KillHow.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/AI/BotManagerComponent.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "MultiplayerSessionsSubsystem.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/Search/SearchShop.h"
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

EBotMatchMode AShooterGameMode::GetMode() const { return EBotMatchMode::FreeForAll; }

void AShooterGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	KeepOwnThings(GetWorld(), GetMode());
}

void AShooterGameMode::KeepOwnThings(UWorld* World, EBotMatchMode Mode)
{
	if (World == nullptr) return;
	if (Mode == EBotMatchMode::SearchAndDestroy) SearchShop::ClearMap(World);
	const FName Mine(TEXT("Only.") + StaticEnum<EBotMatchMode>()->GetNameStringByValue((int64)Mode));
	TArray<AActor*> Others;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->Tags.Num() == 0 || It->Tags.Contains(Mine)) continue;
		if (It->Tags.ContainsByPredicate([](const FName& Tag) { return Tag.ToString().StartsWith(TEXT("Only.")); })) Others.Add(*It);
	}
	// By force: the server does this before anything is announced to the clients, so they have to take away what it owns too
	for (AActor* Each : Others) World->DestroyActor(Each, true);
	if (Others.Num()) UE_LOG(LogTemp, Log, TEXT("[Match] %s: %d things of other modes taken away"), *Mine.ToString(), Others.Num());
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
	FString Map = World->URL.Map;
	// The maps of the mode come in turn, unless one was picked
	const UBotMatchSubsystem* Bots = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	const bool bTurn = Bots && UBotMatchSubsystem::MapsOf(GetMode()).Contains(FName(*FPackageName::GetShortName(Map)));
	if (bTurn) Map = TEXT("/Game/Maps/") + UBotMatchSubsystem::TakeNextMap(GetMode(), Bots->GetMapChoice(GetMode(), World->GetNetMode() != NM_Standalone)).ToString();
	FString Address = Map;
	bool bRules = false;
	for (const FString& Option : World->URL.Op)
	{
		Address += TEXT("?") + Option;
		bRules |= Option.StartsWith(TEXT("game="));
	}
	if (bTurn && !bRules) Address += TEXT("?game=") + Bots->GetGameModeFor(GetMode()).ToString();   // the other map may stand for another mode
	UE_LOG(LogTemp, Log, TEXT("[Match] Next match: %s"), *Address);
	if (World->GetNetMode() == NM_Standalone)
	{
		UGameplayStatics::OpenLevel(this, FName(*Map), true, Address.Mid(Map.Len() + 1));
	}
	else
	{
		// Seamless: nobody disconnects. A hard travel closes the host's Steam socket and opens a new one in the same frame; Steam has
		// not let go of the old one yet, so that fails, and host and players all ended up in the main menu
		bUseSeamlessTravel = true;
		World->ServerTravel(Address, true);   // absolute: players come along to the same map
	}
}

void AShooterGameMode::GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList)
{
	// The bots go with this level. Off the list too: the engine walks it again on the way and meets what is left of them
	if (GameState) GameState->PlayerArray.RemoveAll([](const APlayerState* Each) { return Each == nullptr || Each->IsABot(); });
	Super::GetSeamlessTravelActorList(bToTransition, ActorList);
}

void AShooterGameMode::HandleSeamlessTravelPlayer(AController*& C)
{
	// Everybody gets a new controller, as from the lobby: AGameMode keeps the old one when the class is the same, with the last match's screens and clocks
	AGameModeBase::HandleSeamlessTravelPlayer(C);
	if (BotManager) BotManager->OnPlayerJoined();   // a slow one may arrive after the start: a bot makes room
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
	uint16 How = 0;
	if (bMatchInProgress && VictemPlayerState)
	{
		if (AttackerPlayerState && AttackerPlayerState != VictemPlayerState && !bMate)
		{
			How = HowKilled(ElimedCharacter, AttackerPlayerState, VictemPlayerState);
			++AttackerPlayerState->Streak;
			if (How & KillHow::Payback) AttackerPlayerState->KilledBy = nullptr;
			VictemPlayerState->KilledBy = AttackerPlayerState;
			bSomebodyDied = true;
		}
		VictemPlayerState->Streak = 0;
	}
	if (bMatchInProgress && AttackerPlayerState && AttackerPlayerState != VictemPlayerState && !bMate && ShooterGameState)
	{
		AttackerPlayerState->AddToScore(1.f);
		ShooterGameState->UpdateTopScore(AttackerPlayerState);
	}
	else if (bMatchInProgress && bMate && AttackerPlayerState != VictemPlayerState && ShooterGameState)
	{
		AttackerPlayerState->LoseKill();
		ShooterGameState->RecomputeTopScore(nullptr);
		UE_LOG(LogTemp, Log, TEXT("[Kill] a teammate: %s has %.0f kills left, %d made"), *AttackerPlayerState->GetPlayerName(), AttackerPlayerState->GetScore(), AttackerPlayerState->GetKillsMade());
	}
	if (bMatchInProgress && VictemPlayerState)
	{
		VictemPlayerState->AddToDeaths(1);
	}
	if (VictemPlayerState)
	{
		VictemPlayerState->SetDown(true);
		GiveAssists(VictemPlayerState, bMatchInProgress ? AttackerPlayerState : nullptr);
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
			ShooterPlayer->BroadcastElim(AttackerPlayerState, VictemPlayerState, ElimedCharacter && ElimedCharacter->bLastHitHead, ElimedCharacter ? ElimedCharacter->LastDamageCause : AShooterCharacter::CauseNone, How);
		}
	}
}

uint16 AShooterGameMode::HowKilled(const AShooterCharacter* Victim, const AShooterPlayerState* Killer, const AShooterPlayerState* Killed) const
{
	uint16 How = 0;
	const AShooterGameState* State = GetGameState<AShooterGameState>();
	if (!bSomebodyDied) How |= KillHow::First;
	if (Killer->KilledBy == Killed) How |= KillHow::Payback;
	if (State && Killed->GetScore() >= 3.f && Killed->GetScore() > Killer->GetScore() && State->TopScoringPlayers.Contains(Killed)) How |= KillHow::Leader;
	if (State && State->IsSearch() && State->Search.Phase == ESearchPhase::Planted) How |= KillHow::Planted;
	const AShooterCharacter* By = Killer->GetPawn<AShooterCharacter>();
	if (By == nullptr || By->IsElimed() || Victim == nullptr) return How;   // a grenade can outlive who threw it
	if (By->getHealth() < By->getMaxHealth() * KillHow::HurtBelow) How |= KillHow::Hurt;
	const ELevelGun Gun = (ELevelGun)Victim->LastDamageGun;
	if (Gun >= ELevelGun::Rocket && Victim->LastDamageCause != AShooterCharacter::CauseKnife) return How;   // where one stands says nothing about something thrown
	const FVector Eye = By->GetPawnViewLocation(), Head = Victim->GetPawnViewLocation();
	const float Away = FVector::Dist(Eye, Head);
	if (Away >= KillHow::FarFrom) How |= KillHow::Far;
	if (Away <= KillHow::CloseTo) How |= KillHow::Close;
	if (By->IsSliding()) How |= KillHow::Slide;
	else if (By->GetCharacterMovement()->IsFalling()) How |= KillHow::Air;
	if (FMath::Abs(By->GetLeanAlpha()) > 0.5f) How |= KillHow::Lean;
	if (Gun == ELevelGun::Sniper && !By->IsAimingConst()) How |= KillHow::NoScope;
	if (ASmokeCloud::ClearView(GetWorld(), Eye, Head) < 0.25f) How |= KillHow::Smoke;
	return How;
}
void AShooterGameMode::GiveAssists(AShooterPlayerState* Victim, const AShooterPlayerState* Killer)
{
	if (GameState == nullptr) return;
	// A fall or their own grenade is nobody's kill, so nobody helped with it
	const bool bKilled = Killer && Killer != Victim && Killer->GetTeam() != ETeam::ET_NoTeam;   // and in Free for All everybody plays for themselves
	for (APlayerState* Each : GameState->PlayerArray)
	{
		AShooterPlayerState* Helper = Cast<AShooterPlayerState>(Each);
		if (Helper == nullptr || Helper == Victim) continue;
		if (bKilled && Helper != Killer && !Helper->IsMateOf(Victim) && Helper->GetHurtLately(Victim) >= AShooterPlayerState::AssistDamage) Helper->AddAssist(Victim);
		Helper->ForgetHurt(Victim);   // their next life starts clean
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

bool AShooterGameMode::IsThemselves(const FString& Address, const FUniqueNetIdRepl& UniqueId)
{
	const int32 At = Address.Find(TEXT("7656119"));
	const FString Knocks = At == INDEX_NONE ? FString() : Address.Mid(At, 17), Says = UniqueId.IsValid() ? UniqueId->ToString() : FString();
	if (Knocks.Len() != 17 || !Knocks.IsNumeric()) return true;   // no Steam address: a test over the local network
	return Knocks == Says;
}

void AShooterGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && !IsThemselves(Address, UniqueId)) ErrorMessage = TEXT("Steam could not verify your account");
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
