// Fill out your copyright notice in the Description page of Project Settings.


#include "TeamsGameMode.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/AI/BotManagerComponent.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

ATeamsGameMode::ATeamsGameMode()
{
	bTeamMatch = true;
}

void ATeamsGameMode::PostLogin(APlayerController* newPlayer)
{
	// First the team: the first spawn and the bot that makes room both depend on it
	AssignTeam(newPlayer ? newPlayer->GetPlayerState<AShooterPlayerState>() : nullptr);
	Super::PostLogin(newPlayer);
}

void ATeamsGameMode::AssignTeam(AShooterPlayerState* ShooterState)
{
	if (ShooterState == nullptr || ShooterState->GetTeam() != ETeam::ET_NoTeam) return;
	AShooterGameState* ShooterGameState = Cast<AShooterGameState>(UGameplayStatics::GetGameState(this));
	if (ShooterGameState == nullptr) return;
	// Same balancing rule as before: RedTeam array = Green team, BlueTeam array = Grey team
	bool bRed = ShooterGameState->BlueTeam.Num() >= ShooterGameState->RedTeam.Num();
	if (!ShooterState->IsABot())
	{
		// Real players are spread first; the bots then even out the numbers
		auto Humans = [ShooterState](const auto& Team) { int32 N = 0; for (const auto& P : Team) if (P && P != ShooterState && !P->IsABot()) ++N; return N; };
		const int32 InRed = Humans(ShooterGameState->RedTeam), InBlue = Humans(ShooterGameState->BlueTeam);
		if (InRed != InBlue) bRed = InRed < InBlue;
	}
	if (bRed)
	{
		ShooterGameState->RedTeam.AddUnique(ShooterState);
		ShooterState->SetTeam(ETeam::ET_GreenTeam);
	}
	else
	{
		ShooterGameState->BlueTeam.AddUnique(ShooterState);
		ShooterState->SetTeam(ETeam::ET_GreyTeam);
	}
}

void ATeamsGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	// Test runs without the opening go straight in
	if (FParse::Param(FCommandLine::Get(), TEXT("NoIntro"))) return;
	bPicking = bSides = true;
	WarmUpTime = FMath::Max(WarmUpTime, PickSeconds);
}

void ATeamsGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bPicking || GetMatchState() != MatchState::WaitingToStart || CountDownTime <= PickedSeconds) return;
	// Others may still be loading the level
	if (GetNetMode() != NM_Standalone && (NumTravellingPlayers > 0 || GetWorld()->GetTimeSeconds() - LevelStartingTime < 8.f)) return;
	const AShooterGameState* GS = GetGameState<AShooterGameState>();
	if (!bMenuSide)
	{
		// The side set in the bot match menu counts as a pick; it can still be changed
		bMenuSide = true;
		const UBotMatchSubsystem* Bots = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotMatchSubsystem>() : nullptr;
		const APlayerController* First = GetWorld()->GetFirstPlayerController();
		if (Bots && Bots->IsInBotMatch() && First) PickSide(First->GetPlayerState<AShooterPlayerState>(), Bots->GetSettings().PlayerTeam);
	}
	int32 Players = 0;
	if (GS) for (const APlayerState* Each : GS->PlayerArray)
	{
		const AShooterPlayerState* State = Cast<AShooterPlayerState>(Each);
		if (State == nullptr || State->IsABot()) continue;
		if (!State->bPickedSide) return;
		++Players;
	}
	if (Players == 0) return;
	// Everybody has: no need to wait the rest of it
	bPicking = false;
	WarmUpTime -= CountDownTime - PickedSeconds;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AShooterPlayerController* PC = Cast<AShooterPlayerController>(It->Get())) PC->ClientWarmUpChanged(WarmUpTime);
	}
}

void ATeamsGameMode::MoveToTeam(AShooterPlayerState* ShooterState, ETeam Side)
{
	AShooterGameState* GS = GetGameState<AShooterGameState>();
	if (GS == nullptr || ShooterState == nullptr) return;
	// RedTeam array = Green team, BlueTeam array = Grey team
	GS->RedTeam.Remove(ShooterState);
	GS->BlueTeam.Remove(ShooterState);
	(Side == ETeam::ET_GreenTeam ? GS->RedTeam : GS->BlueTeam).AddUnique(ShooterState);
	ShooterState->SetTeam(Side);
}

bool ATeamsGameMode::PickSide(AShooterPlayerState* ShooterState, ETeam Side)
{
	const AShooterGameState* GS = GetGameState<AShooterGameState>();
	if (GS == nullptr || ShooterState == nullptr || (Side != ETeam::ET_GreenTeam && Side != ETeam::ET_GreyTeam)) return false;
	APlayerController* Chooser = ShooterState->GetPlayerController();
	if (GetMatchState() == MatchState::InProgress && Choosing.Contains(Chooser))
	{
		if (ShooterState->bPickedSide || !HasRoom(GS, ShooterState, Side)) return false;
		ShooterState->bPickedSide = true;
		MoveToTeam(ShooterState, Side);
		if (BotManager) BotManager->EvenOut();
		// The screen needs a moment to leave
		FTimerHandle Soon;
		GetWorldTimerManager().SetTimer(Soon, FTimerDelegate::CreateUObject(this, &ATeamsGameMode::LetIn, Chooser), 0.9f, false);
		return true;
	}
	if (GetMatchState() != MatchState::WaitingToStart) return false;
	int32 There = 0;
	for (const APlayerState* Each : GS->PlayerArray)
	{
		const AShooterPlayerState* State = Cast<AShooterPlayerState>(Each);
		if (State && State != ShooterState && State->bPickedSide && State->GetTeam() == Side) ++There;
	}
	if (There >= MaxPerSide) return false;
	ShooterState->bPickedSide = true;
	MoveToTeam(ShooterState, Side);
	return true;
}

bool ATeamsGameMode::HasRoom(const AGameStateBase* GS, const AShooterPlayerState* For, ETeam Side)
{
	int32 There = 0, Across = 0;
	bool bBots = false;
	if (GS) for (const APlayerState* Each : GS->PlayerArray)
	{
		const AShooterPlayerState* State = Cast<AShooterPlayerState>(Each);
		if (State && State->IsABot()) bBots = true;
		if (State == nullptr || State == For || State->IsABot() || State->GetTeam() == ETeam::ET_NoTeam) continue;
		++(State->GetTeam() == Side ? There : Across);
	}
	return bBots ? There < 6 : There <= Across;   // bots make up for friends on one side
}

void ATeamsGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	const AShooterPlayerState* State = NewPlayer ? NewPlayer->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (bSides && State && !State->bPickedSide && GetMatchState() == MatchState::InProgress)
	{
		Choosing.Add(NewPlayer);
		FTimerHandle Late;
		GetWorldTimerManager().SetTimer(Late, FTimerDelegate::CreateUObject(this, &ATeamsGameMode::LetIn, NewPlayer), JoinPickSeconds + 1.f, false);
		return;
	}
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}

void ATeamsGameMode::LetIn(APlayerController* Player)
{
	if (!IsValid(Player) || Choosing.Remove(Player) == 0) return;
	if (Player->GetPawn() == nullptr) Super::HandleStartingNewPlayer_Implementation(Player);
}

void ATeamsGameMode::EvenOutSides()
{
	AShooterGameState* GS = GetGameState<AShooterGameState>();
	const UBotMatchSubsystem* Bots = GetGameInstance() ? GetGameInstance()->GetSubsystem<UBotMatchSubsystem>() : nullptr;
	if (GS == nullptr) return;
	// Whoever did not pick goes where somebody is missing
	TArray<AShooterPlayerState*> Open;
	for (APlayerState* Each : GS->PlayerArray)
	{
		AShooterPlayerState* State = Cast<AShooterPlayerState>(Each);
		if (State && !State->IsABot() && !State->bPickedSide) Open.Add(State);
	}
	bool bAnyPick = false;
	for (const APlayerState* Each : GS->PlayerArray) { const AShooterPlayerState* State = Cast<AShooterPlayerState>(Each); bAnyPick |= State && State->bPickedSide; }
	if (!bAnyPick) return;   // everybody is where AssignTeam put them
	for (AShooterPlayerState* State : Open) { GS->RedTeam.Remove(State); GS->BlueTeam.Remove(State); }
	for (AShooterPlayerState* State : Open) MoveToTeam(State, GS->RedTeam.Num() <= GS->BlueTeam.Num() ? ETeam::ET_GreenTeam : ETeam::ET_GreyTeam);
	if (Bots && (Bots->IsInBotMatch() || Bots->ShouldFillOnline())) return;   // bots fill the smaller side
	// No bots: three against one is no match. The last ones of the bigger side change over
	while (FMath::Abs(GS->RedTeam.Num() - GS->BlueTeam.Num()) > 1)
	{
		const bool bRed = GS->RedTeam.Num() > GS->BlueTeam.Num();
		MoveToTeam((bRed ? GS->RedTeam : GS->BlueTeam).Last(), bRed ? ETeam::ET_GreyTeam : ETeam::ET_GreenTeam);
	}
}

void ATeamsGameMode::Logout(AController* Exiting)
{
	AShooterGameState* ShooterGameState = Cast<AShooterGameState>(UGameplayStatics::GetGameState(this));
	AShooterPlayerState* ShooterState = Exiting ? Exiting->GetPlayerState<AShooterPlayerState>() : nullptr;
	if (ShooterGameState && ShooterState)
	{
		if (ShooterGameState->RedTeam.Contains(ShooterState))
		{
			ShooterGameState->RedTeam.Remove(ShooterState);
		}
		if (ShooterGameState->BlueTeam.Contains(ShooterState))
		{
			ShooterGameState->BlueTeam.Remove(ShooterState);
		}
	}
	Super::Logout(Exiting);
}

float ATeamsGameMode::CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage)
{
	if (Attacker == nullptr || Victim == nullptr) return BaseDamage;
	AShooterPlayerState* AttackerPState = Attacker->GetPlayerState<AShooterPlayerState>();
	AShooterPlayerState* VictimPState = Victim->GetPlayerState<AShooterPlayerState>();
	if (AttackerPState == nullptr || VictimPState == nullptr) return BaseDamage;
	if (AttackerPState == VictimPState) return BaseDamage;
	if (AttackerPState->IsMateOf(VictimPState)) return BaseDamage * FriendlyDamage;
	return BaseDamage;
}



void ATeamsGameMode::HandleMatchHasStarted()
{
	EvenOutSides();   // before anybody gets a soldier
	Super::HandleMatchHasStarted();

	AShooterGameState* ShooterGameState = Cast<AShooterGameState>(UGameplayStatics::GetGameState(this));
	if (ShooterGameState)
	{
		for (auto pState : ShooterGameState->PlayerArray)
		{
			AssignTeam(Cast<AShooterPlayerState>(pState.Get()));
		}
		
	}
}
void ATeamsGameMode::PlayerEliminated(AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController)
{
	Super::PlayerEliminated(ElimedCharacter, VictemController, AttackerController);

	AShooterGameState* ShooterGameState = Cast<AShooterGameState>(UGameplayStatics::GetGameState(this));
	AShooterPlayerState* AttackerPlayerState = AttackerController ? Cast<AShooterPlayerState>(AttackerController->PlayerState) : nullptr;
	AShooterPlayerState* VictimPlayerState = VictemController ? Cast<AShooterPlayerState>(VictemController->PlayerState) : nullptr;
	// No team point outside InProgress or for self-kills
	if (GetMatchState() != MatchState::InProgress) return;
	if (ShooterGameState && AttackerPlayerState && AttackerPlayerState != VictimPlayerState && !AttackerPlayerState->IsMateOf(VictimPlayerState))
	{
		if (AttackerPlayerState->GetTeam() == ETeam::ET_GreenTeam)
		{
			ShooterGameState->GreenTeamScores();
		}
		if (AttackerPlayerState->GetTeam() == ETeam::ET_GreyTeam)
		{
			ShooterGameState->GreyTeamScores();
		}
	}
}