#include "SearchGameMode.h"
#include "Bomb.h"
#include "BombSite.h"
#include "SearchHands.h"
#include "SearchMoney.h"
#include "NavigationSystem.h"
#include "EngineUtils.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Shooter/Props/SmashProps.h"
#include "Shooter/Game/BotMatchSubsystem.h"

EBotMatchMode ASearchGameMode::GetMode() const { return EBotMatchMode::SearchAndDestroy; }
AShooterGameState* ASearchGameMode::State() const { return GetGameState<AShooterGameState>(); }
float ASearchGameMode::GetPhaseEnd() const { const AShooterGameState* GS = State(); return GS ? GS->Search.PhaseEnd : 0.f; }

void ASearchGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	MatchTime = 36000.f;   // the rounds decide when it ends
	CooldownTime = FMath::Max(CooldownTime, 10.f);
	Money = USearchMoney::Make(this);
#if !UE_BUILD_SHIPPING
	FParse::Value(FCommandLine::Get(), TEXT("-FriendlyDamage="), FriendlyDamage);
	FParse::Value(FCommandLine::Get(), TEXT("-SearchWins="), RoundsToWin);
	FParse::Value(FCommandLine::Get(), TEXT("-SearchHalf="), RoundsPerHalf);
	FParse::Value(FCommandLine::Get(), TEXT("-SearchTime="), RoundSeconds);
#endif
}

void ASearchGameMode::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) return;
	bOwnSites = true;
	// The airfield: the crashed jet (A) and the drone in the hangar (B). Attackers walk equally far to both
	const FVector Places[] = { FVector(-13500.f, 5050.f, -35.f), FVector(-6120.f, 5060.f, -20.f) };
	for (int32 i = 0; i < 2; ++i)
	{
		ABombSite* Site = GetWorld()->SpawnActorDeferred<ABombSite>(ABombSite::StaticClass(), FTransform(FRotator(0.f, 90.f, 0.f), Places[i]));
		Site->Index = i;
		Site->FinishSpawning(FTransform(FRotator(0.f, 90.f, 0.f), Places[i]));
	}
}

void ASearchGameMode::HandleMatchHasStarted()
{
	Super::HandleMatchHasStarted();   // teams, and everybody who is here gets a soldier
	StartRound();
}

void ASearchGameMode::SetPhase(ESearchPhase Phase, float Seconds)
{
	AShooterGameState* GS = State();
	if (GS == nullptr) return;
	FSearchRound New = GS->Search;
	New.Phase = Phase;
	New.PhaseEnd = GetWorld()->GetTimeSeconds() + Seconds;
	New.RoundsToWin = RoundsToWin;
	GS->SetSearch(New);
}

void ASearchGameMode::Tell(const FString& Line)
{
	UE_LOG(LogTemp, Log, TEXT("[Search] %s"), *Line);
}

// ---- rounds ----

void ASearchGameMode::ClearField()
{
	Money->Remember();
	if (IsValid(Bomb)) Bomb->Destroy();
	Bomb = nullptr;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		It->DropOrDestroyWeapons();
		It->Destroy();
	}
	if (ASmashProps* Things = ASmashProps::Get(this)) Things->PutBack();
	// What lies around from the last round; guns that wait at their own place stay
	for (TActorIterator<AWeapon> It(GetWorld()); It; ++It) if (It->IsLeftBehind()) It->Destroy();
}

void ASearchGameMode::SwitchSides()
{
	Money->Reset();
	AShooterGameState* GS = State();
	for (APlayerState* Each : GS->PlayerArray)
	{
		AShooterPlayerState* Player = Cast<AShooterPlayerState>(Each);
		if (Player == nullptr || Player->GetTeam() == ETeam::ET_NoTeam) continue;
		Player->SetTeam(Player->GetTeam() == ETeam::ET_GreenTeam ? ETeam::ET_GreyTeam : ETeam::ET_GreenTeam);
		Player->ForceNetUpdate();   // with the scores, not up to a second later
	}
	Swap(GS->RedTeam, GS->BlueTeam);
	Swap(GS->GreenTeamScore, GS->GreyTeamScore);
	GS->ForceNetUpdate();
	Tell(TEXT("sides switched"));
}

bool ASearchGameMode::MayBotsLeave() const
{
	const AShooterGameState* GS = State();
	return GS == nullptr || (GS->Search.Phase != ESearchPhase::Live && GS->Search.Phase != ESearchPhase::Planted);
}

void ASearchGameMode::TakeSideChanges()
{
	AShooterGameState* GS = State();
	TArray<AShooterPlayerState*> Asked, Go;
	for (APlayerState* Each : GS->PlayerArray)
	{
		AShooterPlayerState* Player = Cast<AShooterPlayerState>(Each);
		if (Player && Player->bChangesSide) Asked.Add(Player);
	}
	// Somebody may have come or left since they asked. If there are too few places now, whoever asked last stays
	Asked.Sort([](const AShooterPlayerState& A, const AShooterPlayerState& B) { return A.AskedForSide > B.AskedForSide; });
	for (AShooterPlayerState* Player : Asked)
	{
		Player->bChangesSide = false;
		if (CanChangeSide(GS, Player, GetWorld()->GetTimeSeconds()) != ESideChange::Yes) continue;
		Player->bChangesSide = true;   // still counts for the next one
		Go.Add(Player);
	}
	for (AShooterPlayerState* Player : Asked)
	{
		Player->bChangesSide = false;
		Player->ForceNetUpdate();
	}
	TakeSideChange(Go);
}

bool ASearchGameMode::HasPlayers(ETeam Team) const
{
	const AShooterGameState* GS = State();
	if (GS) for (const APlayerState* Each : GS->PlayerArray)
	{
		const AShooterPlayerState* Player = Cast<AShooterPlayerState>(Each);
		if (Player && Player->GetTeam() == Team && !Player->IsInactive() && !Player->IsOnlyASpectator()) return true;
	}
	return false;
}

void ASearchGameMode::StartRound(bool bAgain)
{
	AShooterGameState* GS = State();
	if (GS == nullptr || GetMatchState() != MatchState::InProgress) return;
	const bool bFirst = !bOpened;
	const bool bSwitch = GS->Search.Round == RoundsPerHalf && !bAgain;
	bOpened = true;
	if (!bFirst)
	{
		ClearField();
		if (bSwitch) SwitchSides();
		if (!bAgain && GS->Search.Round == 2 * RoundsPerHalf) Money->FillAll();
		TakeSideChanges();   // after the switch: they are told the team they really play for
	}
	FSearchRound New = GS->Search;
	if (!bAgain) ++New.Round;
	New.bSwitched = bSwitch;
	New.Winner = ETeam::ET_NoTeam;
	New.How = ERoundEnd::None;
	New.Phase = ESearchPhase::Prepare;
	New.RoundsToWin = RoundsToWin;
	// The first time the opening still dives down and the bots come in one after the other
	New.PhaseEnd = GetWorld()->GetTimeSeconds() + PrepareSeconds + (bFirst ? 2.f : bSwitch ? 1.5f : 0.f);
	SearchMvp::StartRound(*GS, bFirst);
	GS->SetSearch(New);
	Tell(FString::Printf(TEXT("round %d"), New.Round));

	TArray<ABombSite*> Sites;
	for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) Sites.Add(*It);
	Alarm = nullptr;
	Plan = Sites.Num() ? Sites[FMath::RandHelper(Sites.Num())] : nullptr;

	if (bFirst)
	{
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) ArmPlayer(*It);
		return;
	}
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Each = It->Get();
		const AShooterPlayerState* Player = Each ? Each->GetPlayerState<AShooterPlayerState>() : nullptr;
		if (Player == nullptr || Player->GetTeam() == ETeam::ET_NoTeam || Player->IsOnlyASpectator()) continue;
		if (AActor* Start = ChooseSafestStart(Each)) RestartPlayerAtPlayerStart(Each, Start);
	}
}

void ASearchGameMode::RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot)
{
	// Who arrives while a round is running waits for the next one
	const AShooterGameState* GS = State();
	if (GS && GS->Search.Phase != ESearchPhase::None && GS->Search.Phase != ESearchPhase::Prepare)
	{
		// The leaderboard counts them as out
		if (AShooterPlayerState* Waiting = NewPlayer && NewPlayer->GetPawn() == nullptr ? NewPlayer->GetPlayerState<AShooterPlayerState>() : nullptr) Waiting->SetDown(true);
		return;
	}
	Super::RestartPlayerAtPlayerStart(NewPlayer, StartSpot);
	FaceIntoTown(NewPlayer ? NewPlayer->GetPawn() : nullptr);
	if (GS && GS->Search.Phase == ESearchPhase::Prepare) ArmPlayer(NewPlayer ? Cast<AShooterCharacter>(NewPlayer->GetPawn()) : nullptr);
}

void ASearchGameMode::FaceIntoTown(APawn* Pawn) const
{
	// Facing into the town, between the two sites: some starts faced the edge of the map, and the opening dive ended at a wall.
	// Also called after a soldier is moved to its own side's start (SetSpawnPoint): the camera must turn with it.
	AController* Who = Pawn ? Pawn->GetController() : nullptr;
	FVector Middle = FVector::ZeroVector;
	int32 Sites = 0;
	for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) { Middle += It->GetActorLocation(); ++Sites; }
	if (Pawn == nullptr || Sites == 0 || FVector::Dist2D(Middle / Sites, Pawn->GetActorLocation()) < 200.f) return;
	const FRotator Face(0.f, (Middle / Sites - Pawn->GetActorLocation()).Rotation().Yaw, 0.f);
	Pawn->SetActorRotation(Face);
	if (Who)
	{
		Who->SetControlRotation(Face);
		Who->ClientSetRotation(Face, true);
	}
}

void ASearchGameMode::ArmPlayer(AShooterCharacter* Who)
{
	if (!IsValid(Who) || Who->IsElimed()) return;
	Who->bDisableGameplay = true;
	Money->Arm(Who);
}

bool ASearchGameMode::HasKit(const AShooterCharacter* Who) const { return Money && Money->HasKit(Who); }

void ASearchGameMode::SetFrozen(bool bFrozen)
{
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (!It->IsElimed()) It->bDisableGameplay = bFrozen;
}

FVector ASearchGameMode::FindBombSpot(const FVector& Middle, const FVector& Way, float Front) const
{
	// Open floor a few steps ahead that everybody sees and can walk to. Straight ahead there may be a wreck, and on top
	// of it nobody gets to the bomb
	UWorld* World = GetWorld();
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FCollisionQueryParams Params(NAME_None, true);
	for (TActorIterator<AShooterCharacter> It(World); It; ++It) Params.AddIgnoredActor(*It);
	FHitResult Under;
	const FVector Floor = World->LineTraceSingleByChannel(Under, Middle, Middle - FVector(0.f, 0.f, 600.f), ECC_Visibility, Params) ? FVector(Under.ImpactPoint) : Middle - FVector(0.f, 0.f, 90.f);
	const FVector Side(-Way.Y, Way.X, 0.f);
	FNavLocation Start;
	if (Nav && Nav->ProjectPointToNavigation(Floor, Start, FVector(300.f, 300.f, 150.f)))
	{
		for (const float Ahead : { 450.f, 330.f, 220.f, 600.f, 100.f, -50.f })
		{
			for (const float Aside : { 0.f, 150.f, -150.f, 320.f, -320.f, 500.f, -500.f })
			{
				FNavLocation On;
				const FVector Want = Floor + Way * (Front + Ahead) + Side * Aside;
				if (!Nav->ProjectPointToNavigation(Want, On, FVector(40.f, 40.f, 70.f))) continue;
				FVector Edge;
				if (FVector::Dist2D(On.Location, Start.Location) > 100.f && UNavigationSystemV1::NavigationRaycast(World, Start.Location, On.Location, Edge)) continue;   // something to walk round
				FHitResult Block;
				if (World->LineTraceSingleByChannel(Block, Floor + FVector(0.f, 0.f, 150.f), On.Location + FVector(0.f, 0.f, 30.f), ECC_Visibility, Params)) continue;
				if (World->OverlapBlockingTestByChannel(On.Location + FVector(0.f, 0.f, 85.f), FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(60.f), Params)) continue;
				return On.Location;
			}
		}
	}
	return Floor;
}

void ASearchGameMode::LayOutBomb()
{
	// Where the attackers start, and which way the town is
	FVector Sites = FVector::ZeroVector, Middle = FVector::ZeroVector;
	int32 SiteCount = 0;
	for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) { Sites += It->GetActorLocation(); ++SiteCount; }
	TArray<FVector> Starts;
	// Where they stand now; the map has more places than are in use
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) if (!It->IsElimed() && It->GetTeam() == AShooterGameState::Attackers) { Starts.Add(It->GetActorLocation()); Middle += Starts.Last(); }
	if (SiteCount == 0 || Starts.Num() == 0) return;
	Middle /= Starts.Num();
	const FVector Way = (Sites / SiteCount - Middle).GetSafeNormal2D();
	float Front = 0.f;
	for (const FVector& Each : Starts) Front = FMath::Max(Front, (float)FVector::DotProduct(Each - Middle, Way));
	Bomb = GetWorld()->SpawnActor<ABomb>();
	Bomb->PlantSeconds = PlantSeconds;
	Bomb->DefuseSeconds = DefuseSeconds;
	Bomb->KitDefuseSeconds = KitDefuseSeconds;
	Bomb->bCanPickUp = false;   // from GoLive on
	State()->Bomb = Bomb;
	Bomb->LayDown(FindBombSpot(Middle, Way, Front) + FVector(0.f, 0.f, 60.f));
	Tell(FString::Printf(TEXT("bomb lies at %s"), *Bomb->GetActorLocation().ToCompactString()));
}

void ASearchGameMode::GoLive()
{
	if (!IsValid(Bomb)) LayOutBomb();
	if (IsValid(Bomb))
	{
		Bomb->bCanPickUp = true;
		bool bPlayer = false;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) bPlayer |= !It->IsElimed() && It->IsPlayerControlled() && It->GetTeam() == AShooterGameState::Attackers;
		Bomb->PlayersFirstUntil = GetWorld()->GetTimeSeconds() + (bPlayer ? 3.f : 0.f);
	}
	SetFrozen(false);
	bHadAttackers = bHadDefenders = false;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsElimed()) continue;
		(It->GetTeam() == AShooterGameState::Attackers ? bHadAttackers : bHadDefenders) = true;
	}
	SetPhase(ESearchPhase::Live, RoundSeconds);
	Money->GoLive();
}

void ASearchGameMode::EndRound(ETeam Winner, ERoundEnd How)
{
	AShooterGameState* GS = State();
	if (GS == nullptr || (GS->Search.Phase != ESearchPhase::Live && GS->Search.Phase != ESearchPhase::Planted)) return;
	Money->EndRound(Winner, How);
	if (Winner == ETeam::ET_GreenTeam) GS->GreenTeamScores(); else GS->GreyTeamScores();
	FSearchRound New = GS->Search;
	New.Phase = ESearchPhase::RoundOver;
	New.PhaseEnd = GetWorld()->GetTimeSeconds() + RoundOverSeconds;
	New.Winner = Winner;
	New.How = How;
	SearchMvp::EndRound(*GS, Winner, How == ERoundEnd::Exploded);
	GS->SetSearch(New);
	if (IsValid(Bomb)) Bomb->bCanPickUp = false;
	Tell(FString::Printf(TEXT("round %d to %s by %s, %d - %d"), New.Round, Winner == ETeam::ET_GreenTeam ? TEXT("green") : TEXT("grey"), *UEnum::GetValueAsString(How), (int32)GS->GreenTeamScore, (int32)GS->GreyTeamScore));
}

void ASearchGameMode::FinishMatch()
{
	// The clock of the base class counts from the level start: pretend this was the planned length
	MatchTime = GetWorld()->GetTimeSeconds() - LevelStartingTime - WarmUpTime;
	SearchMvp::EndMatch(*State());
	if (State()->MatchMvp.IsSet()) CooldownTime += SearchMvp::MomentSeconds;
	SetPhase(ESearchPhase::Done, CooldownTime);
	SetMatchState(MatchState::Cooldown);
}

void ASearchGameMode::CountAlive()
{
	AShooterGameState* GS = State();
	uint8 Green = 0, Grey = 0;
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsElimed()) continue;
		const ETeam Team = It->GetTeam();
		if (Team == ETeam::ET_GreenTeam) ++Green; else if (Team == ETeam::ET_GreyTeam) ++Grey;
	}
	if (Green != GS->Search.AliveGreen || Grey != GS->Search.AliveGrey)
	{
		FSearchRound New = GS->Search;
		New.AliveGreen = Green;
		New.AliveGrey = Grey;
		GS->SetSearch(New);
	}
}

void ASearchGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	AShooterGameState* GS = State();
	if (GS == nullptr || GetMatchState() != MatchState::InProgress || GS->Search.Phase == ESearchPhase::None) return;
	const float Now = GetWorld()->GetTimeSeconds(), Left = GS->Search.PhaseEnd - Now;
	CountAlive();
	Money->Tick();

	switch (GS->Search.Phase)
	{
	case ESearchPhase::Prepare:
		SetFrozen(true);   // also those who came a moment later
		if (!IsValid(Bomb) && Left < PrepareSeconds - 0.7f) LayOutBomb();   // everybody is in place by now
		if (Left <= 0.f) GoLive();
		break;
	case ESearchPhase::Live:
	case ESearchPhase::Planted:
	{
		const bool bPlanted = GS->Search.Phase == ESearchPhase::Planted;
		if (!bHadAttackers || !bHadDefenders)
		{
			// Nobody to play against: wait for somebody, then play this round from the start
			if (HasPlayers(AShooterGameState::Attackers) && HasPlayers(AShooterGameState::Defenders)) StartRound(true);
			else if (Left < RoundSeconds - 10.f) SetPhase(ESearchPhase::Live, RoundSeconds);
			break;
		}
		const int32 Attack = GS->Search.AliveOf(AShooterGameState::Attackers), Defend = GS->Search.AliveOf(AShooterGameState::Defenders);
		if (bHadDefenders && Defend == 0) EndRound(AShooterGameState::Attackers, ERoundEnd::Eliminated);
		else if (!bPlanted && bHadAttackers && Attack == 0) EndRound(AShooterGameState::Defenders, ERoundEnd::Eliminated);
		else if (!bPlanted && Left <= 0.f)
		{
			// Somebody on the last second of planting may finish
			if (!(IsValid(Bomb) && Bomb->GetUser() && Left > -PlantSeconds)) EndRound(AShooterGameState::Defenders, ERoundEnd::TimeUp);
		}
		break;
	}
	case ESearchPhase::RoundOver:
		if (Left <= 0.f)
		{
			if (FMath::Max(GS->GreenTeamScore, GS->GreyTeamScore) >= RoundsToWin) FinishMatch(); else StartRound();
		}
		break;
	default:
		break;
	}
}

// ---- lives ----

void ASearchGameMode::PlayerEliminated(AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController)
{
	if (const APawn* By = AttackerController ? AttackerController->GetPawn() : nullptr; By && ElimedCharacter && By != ElimedCharacter)
	{
		const FVector Way = By->GetActorLocation() - ElimedCharacter->GetActorLocation();
		float Site = 1e6f;
		for (TActorIterator<ABombSite> It(GetWorld()); It; ++It) Site = FMath::Min(Site, (float)FVector::Dist2D(It->GetActorLocation(), ElimedCharacter->GetActorLocation()));
		const AShooterAIController* Bot = Cast<AShooterAIController>(VictemController);
		const AShooterPlayerState* Killer = AttackerController->GetPlayerState<AShooterPlayerState>();
		const bool bMate = Killer && VictemController && Killer->IsMateOf(VictemController->GetPlayerState<AShooterPlayerState>());
		UE_LOG(LogTemp, Log, TEXT("[Kill] %s falls%s dist %.0f off %.0f speed %.0f site %.0f state %s"), ElimedCharacter->GetTeam() == AShooterGameState::Attackers ? TEXT("attacker") : TEXT("defender"), bMate ? TEXT(" BY A TEAMMATE") : TEXT(""), Way.Size(),
			FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(Way.GetSafeNormal2D(), ElimedCharacter->GetControlRotation().Vector().GetSafeNormal2D()))), ElimedCharacter->GetVelocity().Size2D(), Site, Bot && Bot->GetBotBrain() ? *Bot->GetBotBrain()->Describe() : TEXT("-"));
	}
	Money->OnKill(AttackerController, ElimedCharacter, VictemController);
	if (ElimedCharacter)
	{
		Tactics.FellAt = ElimedCharacter->GetActorLocation();
		Tactics.FellTime = GetWorld()->GetTimeSeconds();
		Tactics.FellTeam = ElimedCharacter->GetTeam();
	}
	SearchMvp::Kill(AttackerController ? AttackerController->GetPlayerState<AShooterPlayerState>() : nullptr, VictemController ? VictemController->GetPlayerState<AShooterPlayerState>() : nullptr);
	// Kills are the player's own; the team's score is its rounds
	AShooterGameMode::PlayerEliminated(ElimedCharacter, VictemController, AttackerController);
}

void ASearchGameMode::RequestRespawn(ACharacter* ElimmedCharacter, AController* ElimmedController)
{
	// RestartPlayerAtPlayerStart holds everybody back until the next round
	if (ElimmedCharacter) ElimmedCharacter->Destroy();
	const AShooterGameState* GS = State();
	if (GS && GS->Search.Phase == ESearchPhase::Prepare) Super::RequestRespawn(nullptr, ElimmedController);
}

float ASearchGameMode::CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage)
{
	const AShooterGameState* GS = State();
	if (Attacker == nullptr && IsValid(Bomb) && Bomb->IsStriking()) return BaseDamage;   // the round is over with the bang, the blast is still on its way
	if (GS && GS->Search.Phase != ESearchPhase::Live && GS->Search.Phase != ESearchPhase::Planted) return 0.f;
	// One life a round: a sniper bullet ends it, wherever it hits and from however far
	const AShooterCharacter* Hit = Victim ? Cast<AShooterCharacter>(Victim->GetPawn()) : nullptr;
	if (Hit && BaseDamage > 0.f && Hit->LastDamageCause == (uint8)EWeaponType::EWT_SniperRifle) BaseDamage = FMath::Max(BaseDamage, Hit->getMaxHealth());
	return Super::CalculateDamage(Attacker, Victim, BaseDamage);
}

// ---- the bomb ----

void ASearchGameMode::OnBombPlanted(AShooterCharacter* By, ABombSite* Site)
{
	if (State()->Search.Phase != ESearchPhase::Live) return;
	SetPhase(ESearchPhase::Planted, BombSeconds);
	if (AShooterPlayerState* Who = By ? By->GetPlayerState<AShooterPlayerState>() : nullptr) { ++Who->Plants; SearchMvp::Planted(Who); }
	Money->OnBombUsed(By, false);
	const FString Name = By && By->GetPlayerState() ? By->GetPlayerState()->GetPlayerName() : FString(TEXT("Somebody"));
	BroadcastFeedMessage(FString::Printf(TEXT("%s planted the bomb at %s"), *Name, Site ? Site->GetLetter() : TEXT("?")));
	Tell(FString::Printf(TEXT("%s planted at %s"), *Name, Site ? Site->GetLetter() : TEXT("?")));
}

void ASearchGameMode::OnBombDefused(AShooterCharacter* By)
{
	if (AShooterPlayerState* Who = By ? By->GetPlayerState<AShooterPlayerState>() : nullptr) { ++Who->Defuses; SearchMvp::Defused(Who); }
	Money->OnBombUsed(By, true);
	const FString Name = By && By->GetPlayerState() ? By->GetPlayerState()->GetPlayerName() : FString(TEXT("Somebody"));
	BroadcastFeedMessage(FString::Printf(TEXT("%s defused the bomb"), *Name));
	EndRound(AShooterGameState::Defenders, ERoundEnd::Defused);
}

void ASearchGameMode::OnBombExploded() { EndRound(AShooterGameState::Attackers, ERoundEnd::Exploded); }
void ASearchGameMode::OnBombDropped() { Tell(TEXT("bomb dropped")); }
void ASearchGameMode::OnBombTaken(AShooterCharacter* By)
{
	Tell(FString::Printf(TEXT("%s took the bomb"), By && By->GetPlayerState() ? *By->GetPlayerState()->GetPlayerName() : TEXT("?")));
}
