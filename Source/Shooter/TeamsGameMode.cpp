// Fill out your copyright notice in the Description page of Project Settings.


#include "TeamsGameMode.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "HostSettings.h"
#include "Shooter/AI/BotManagerComponent.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

EBotMatchMode ATeamsGameMode::GetMode() const { return EBotMatchMode::Teams; }

#if !UE_BUILD_SHIPPING
ETeam ATeamsGameMode::GetBaseOf(ETeam Team) const
{
	static const bool bSwap = FParse::Param(FCommandLine::Get(), TEXT("PlaytestSwapSides"));
	return !bSwap ? Team : Team == ETeam::ET_GreenTeam ? ETeam::ET_GreyTeam : Team == ETeam::ET_GreyTeam ? ETeam::ET_GreenTeam : Team;
}
#endif

ATeamsGameMode::ATeamsGameMode()
{
	bTeamMatch = true;
}

void ATeamsGameMode::GenericPlayerInitialization(AController* Player)
{
	Super::GenericPlayerInitialization(Player);
	// The team before anything else: the first spawn and the bot that makes room both depend on it. Not in PostLogin: whoever
	// comes back gets the old player state only inside it, and players from the lobby never go through it. They ended up without a team
	AssignTeam(Player ? Player->GetPlayerState<AShooterPlayerState>() : nullptr);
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
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-PlaytestPickTime="), PickSeconds);   // tests: a match that begins before everybody is there
	if (PickSeconds < WarmUpTime) WarmUpTime = PickSeconds;
#endif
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
	if (There >= PlacesPerSide(GS)) return false;
	ShooterState->bPickedSide = true;
	MoveToTeam(ShooterState, Side);
	return true;
}

int32 ATeamsGameMode::PlacesPerSide(const AGameStateBase* GS)
{
	return FHostSettings::MostOn(GS ? UGameplayStatics::GetCurrentLevelName(GS, true) : FString()) / 2;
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
	return bBots ? There < PlacesPerSide(GS) : There <= Across;   // bots make up for friends on one side
}

ESideChange ATeamsGameMode::CanChangeSide(const AShooterGameState* GS, const AShooterPlayerState* Who, float ServerTime)
{
	if (GS == nullptr || Who == nullptr || Who->GetTeam() == ETeam::ET_NoTeam || GS->GetMatchState() != MatchState::InProgress || GS->Search.Phase == ESearchPhase::Done) return ESideChange::NotNow;
	if (Who->bChangesSide) return ESideChange::NextRound;
	if (ServerTime < Who->NextSideChange) return ESideChange::Soon;
	// Whoever is on the way already counts for where they go
	int32 There = 0, Here = 0, Bots = 0, BotsThere = 0, Coming = 0, Leaving = 0;
	for (const APlayerState* Each : GS->PlayerArray)
	{
		const AShooterPlayerState* State = Cast<AShooterPlayerState>(Each);
		if (State == nullptr || State == Who || State->IsInactive() || State->GetTeam() == ETeam::ET_NoTeam) continue;
		if (State->IsABot())
		{
			++Bots;
			if (State->GetTeam() != Who->GetTeam()) ++BotsThere;
			continue;
		}
		if (State->bChangesSide) ++(State->GetTeam() == Who->GetTeam() ? Coming : Leaving);
		++((State->GetTeam() == Who->GetTeam()) != State->bChangesSide ? Here : There);
	}
	// One for one with a bot, or with a player who wants the other way: that leaves both teams as large as they were
	if (BotsThere + Leaving > Coming) return ESideChange::Yes;
	if (BotsThere > 0) return ESideChange::Uneven;   // others asked for those places first
	// Only players over there: never more than two ahead, and that only if a bot can make up for it
	return There <= Here + (Bots > 0 ? 1 : 0) && There < PlacesPerSide(GS) ? ESideChange::Yes : ESideChange::Uneven;
}

void ATeamsGameMode::ChangeSide(AShooterPlayerState* Who)
{
	const AShooterGameState* GS = GetGameState<AShooterGameState>();
	if (GS == nullptr || Who == nullptr || Choosing.Contains(Who->GetPlayerController())) return;
	const ESideChange Can = CanChangeSide(GS, Who, GetWorld()->GetTimeSeconds());
	if (Can != ESideChange::Yes && Can != ESideChange::NextRound) return;
	if (!GS->IsSearch()) { TakeSideChange({ Who }); return; }
	Who->bChangesSide = !Who->bChangesSide;   // ASearchGameMode::StartRound
	Who->AskedForSide = GetWorld()->GetTimeSeconds();
	Who->ForceNetUpdate();
}

void ATeamsGameMode::TakeSideChange(const TArray<AShooterPlayerState*>& Who)
{
	const AShooterGameState* GS = GetGameState<AShooterGameState>();
	if (GS == nullptr || Who.Num() == 0) return;
	const int32 Green = GS->RedTeam.Num();   // RedTeam array = Green team
	for (AShooterPlayerState* Each : Who)
	{
		Each->bPickedSide = true;
		Each->NextSideChange = GetWorld()->GetTimeSeconds() + SideChangePause;
		PutAcross(Each);
		AShooterPlayerController* PC = Cast<AShooterPlayerController>(Each->GetPlayerController());
		if (PC) PC->ClientSideChanged(Each->GetTeam());
		BroadcastFeedMessage(FString::Printf(TEXT("%s changed teams"), *Each->GetPlayerName()), PC);
	}
	if (BotManager) BotManager->SendAcross(Green);
}

void ATeamsGameMode::PutAcross(AShooterPlayerState* Who)
{
	if (Who == nullptr || Who->GetTeam() == ETeam::ET_NoTeam || GameState == nullptr) return;
	// Fallen first: the body keeps the clothes it was seen in
	AShooterCharacter* Body = Who->GetPawn<AShooterCharacter>();
	if (IsValid(Body) && !Body->IsElimed())
	{
		Who->SetDown(true);
		Body->FallQuietly();
	}
	for (APlayerState* Each : GameState->PlayerArray) if (AShooterPlayerState* State = Cast<AShooterPlayerState>(Each)) State->ForgetHurt(Who);
	MoveToTeam(Who, Who->GetTeam() == ETeam::ET_GreenTeam ? ETeam::ET_GreyTeam : ETeam::ET_GreenTeam);
	Who->ForceNetUpdate();   // otherwise up to a second late
	UE_LOG(LogTemp, Log, TEXT("[Side] %s is on team %d now"), *Who->GetPlayerName(), (int32)Who->GetTeam());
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
	AssignTeam(Player->GetPlayerState<AShooterPlayerState>());   // nobody goes in without one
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
	// Before anybody gets a soldier
	EvenOutSides();
	if (const AShooterGameState* ShooterGameState = GetGameState<AShooterGameState>())
	{
		for (APlayerState* Each : ShooterGameState->PlayerArray) AssignTeam(Cast<AShooterPlayerState>(Each));
	}
	Super::HandleMatchHasStarted();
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