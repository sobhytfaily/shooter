// Bot brain: Search and Destroy as a team. Attackers gather, throw something in and go together; defenders watch the way in and take a planted bomb back
// as a group. What the team agreed on lies in the game mode (FSearchTactics). Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Shooter/AI/BotGround.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/ShooterNavLinkProxy.h"
#include "NavLinkCustomComponent.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"

namespace BotSearch
{
	constexpr float StageBefore = 2700.f;     // along the way, from the site
	constexpr float EntryBefore = 1600.f;
	constexpr float WaitMost = 34.f;          // seconds into the round
	constexpr float WaitShort = 18.f;         // the same while they divide the map: the place to gather is often its middle
	constexpr float LastCall = 42.f;          // seconds left: no more waiting

	/** The place this far before the end of the way. OutLength: the whole way, 0 without one */
	FVector OnTheWay(UWorld* World, const FVector& From, const FVector& To, float Before, float& OutLength)
	{
		OutLength = 0.f;
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, To);
		if (Path == nullptr || !Path->IsValid() || Path->IsPartial() || Path->PathPoints.Num() < 2) return To;
		OutLength = Path->GetPathLength();
		for (int32 i = Path->PathPoints.Num() - 1; i > 0; --i)
		{
			const FVector Step = Path->PathPoints[i - 1] - Path->PathPoints[i];
			const float Length = Step.Size();
			if (Length >= Before) return Path->PathPoints[i] + Step / FMath::Max(Length, 1.f) * Before;
			Before -= Length;
		}
		return Path->PathPoints[0];
	}
}

void UBotBrainComponent::PrepareTactics(ASearchGameMode* Mode, const FVector& AttackersAt, float Now) const
{
	using namespace BotSearch;
	UWorld* World = GetWorld();
	const AShooterGameState* GS = World->GetGameState<AShooterGameState>();
	FSearchTactics& T = Mode->Tactics;
	if (T.Round == GS->Search.Round) return;
	T = FSearchTactics();
	T.Round = GS->Search.Round;
	T.LiveAt = Now;
	float Length = 0.f;
	for (TActorIterator<ABombSite> It(World); It; ++It) if (It->Index >= 0 && It->Index < 2) T.Entry[It->Index] = OnTheWay(World, AttackersAt, It->GetActorLocation(), EntryBefore, Length);
	const ABombSite* Plan = Mode->GetPlan();
	if (Plan == nullptr) return;
	const FVector Site = Plan->GetActorLocation();
	T.Stage[0] = OnTheWay(World, AttackersAt, Site, StageBefore, Length);
	const float Draw = FMath::FRand();
	if (BotSplit::IsOn())
	{
		// Two groups by two ways, one round each side if the map has them, otherwise one straight on. They meet at the site
		const FBotGround& Ground = FBotGround::Get(World, AttackersAt);
		const float First = FMath::RandBool() ? 1.f : -1.f;
		const bool bOne = Ground.FindWayRound(World, AttackersAt, Site, First, T.Via[0]), bOther = Ground.FindWayRound(World, AttackersAt, Site, -First, T.Via[1]);
		if (!bOne) T.Via[0] = FVector::ZeroVector;
		if (!bOther) T.Via[1] = FVector::ZeroVector;
		if (bOne || bOther)
		{
			float There = 0.f;
			for (int32 i = 0; i < 2; ++i) T.Stage[i] = T.Via[i].IsZero() ? T.Stage[0] : OnTheWay(World, T.Via[i], Site, StageBefore, There);
			if (T.Via[1].IsZero()) T.Stage[1] = OnTheWay(World, AttackersAt, Site, StageBefore, There);
			T.Style = Length < StageBefore * 1.4f || Draw < 0.25f ? ESearchStyle::Rush : ESearchStyle::TwoSides;
			UE_LOG(LogTemp, Log, TEXT("[Tactics] round %d site %s style %d, group ways by %s and %s"), T.Round, Plan->GetLetter(), (int32)T.Style, *T.Via[0].ToCompactString(), *T.Via[1].ToCompactString());
			return;
		}
	}
	T.Style = Length < StageBefore * 1.4f || Draw < 0.2f ? ESearchStyle::Rush : Draw < (BotSplit::IsOn() ? 0.85f : 0.6f) ? ESearchStyle::TwoSides : ESearchStyle::Together;
	if (T.Style != ESearchStyle::TwoSides) return;
	// A second way in, well away from the first and not much longer
	const FVector First = (T.Stage[0] - Site).GetSafeNormal2D();
	T.Style = ESearchStyle::Together;
	for (const float Angle : { 95.f, -95.f, 70.f, -70.f, 130.f, -130.f })
	{
		FVector Spot;
		if (!ProjectToNav(Site + First.RotateAngleAxis(Angle, FVector::UpVector) * 2300.f, Spot)) continue;
		float There = 0.f, In = 0.f;
		OnTheWay(World, AttackersAt, Spot, 0.f, There);
		OnTheWay(World, Spot, Site, 0.f, In);
		if (There <= 0.f || In <= 0.f || There + In > Length * 1.7f || In > 4200.f) continue;
		T.Stage[1] = Spot;
		T.Style = ESearchStyle::TwoSides;
		break;
	}
	UE_LOG(LogTemp, Log, TEXT("[Tactics] round %d site %s style %d way %.0f"), T.Round, Plan->GetLetter(), (int32)T.Style, Length);
}

bool UBotBrainComponent::PickLookout(AShooterCharacter* Pawn, const FVector& Around, float Reach, FVector& OutSpot, FVector& OutLook) const
{
	UWorld* World = GetWorld();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BotLookout), true, Pawn);
	int32 Found = 0;
	for (TActorIterator<AShooterNavLinkProxy> It(World); It; ++It)
	{
		const UNavLinkCustomComponent* Link = It->GetSmartLinkComp();
		if (Link == nullptr) continue;
		const FVector A = Link->GetStartPoint(), B = Link->GetEndPoint(), Top = A.Z > B.Z ? A : B;
		FVector Spot;
		if (FVector::Dist2D(Top, Around) > Reach || !RandomNavPoint(Top, 260.f, Spot) || FMath::Abs(Spot.Z - Top.Z) > 80.f) continue;
		if (IsAllyNear(Pawn, Cast<AShooterAIController>(GetOwner()), Top, 600.f)) continue;
		if (FMath::RandRange(0, Found++) != 0) continue;
		// Out over the edge, the farthest view there is
		const FVector Eye = Spot + FVector(0.f, 0.f, 150.f);
		float Best = 0.f;
		for (int32 k = 0; k < 12; ++k)
		{
			const FVector Way = FRotator(-12.f, k * 30.f, 0.f).Vector();
			FHitResult Hit;
			const float Far = World->LineTraceSingleByChannel(Hit, Eye, Eye + Way * 9000.f, ECC_Visibility, Params) ? Hit.Distance : 9000.f;
			if (Far * FMath::FRandRange(0.8f, 1.f) > Best) { Best = Far; OutLook = Way; }
		}
		OutSpot = Spot;
	}
	return Found > 0;
}

bool UBotBrainComponent::GuardSpot(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& Around, float Reach, const FVector& Watch, FVector& Out) const
{
	UWorld* World = GetWorld();
	const FVector My = Pawn->GetActorLocation();
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BotGuard), true, Pawn);
	float Best = -100.f;
	for (int32 i = 0; i < 13; ++i)
	{
		FVector P, Look;
		// The last try is from above, if there is a ladder near
		const bool bHigh = i == 12;
		if (bHigh ? !PickLookout(Pawn, Around, Reach * 2.4f, P, Look) : !RandomNavPoint(Around, Reach, P) || FMath::Abs(P.Z - Around.Z) > 450.f) continue;
		if ( IsAllyNear(Pawn, AI, P, 280.f)) continue;
		const FVector Eye = P + FVector(0.f, 0.f, 150.f);
		float Score = -FVector::Dist2D(My, P) / 3500.f + (bHigh ? 0.9f : 0.f);
		if (BotSplit::IsOn() && IsAllyNear(Pawn, AI, P, 750.f)) Score -= 0.8f;   // each his own corner
		// Sees what matters, from a useful distance
		if (!World->LineTraceTestByChannel(Eye, Watch + FVector(0.f, 0.f, 90.f), ECC_Visibility, Params)) Score += 1.6f;
		const float Far = FVector::Dist2D(P, Watch);
		if (Far > 500.f && Far < 2400.f) Score += 0.5f;
		// Something solid beside or behind, but not walled in
		int32 Walls = 0;
		for (int32 k = 0; k < 8; ++k) if (World->LineTraceTestByChannel(P + FVector(0.f, 0.f, 70.f), P + FVector(0.f, 0.f, 70.f) + FRotator(0.f, k * 45.f, 0.f).Vector() * 130.f, ECC_Visibility, Params)) ++Walls;
		if (Walls >= 1 && Walls <= 4) Score += 0.7f;
		if (Score > Best) { Best = Score; Out = P; }
	}
	return Best > -50.f;
}

bool UBotBrainComponent::EvaluateSearchTeam(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	using namespace BotSearch;
	UWorld* World = GetWorld();
	const AShooterGameState* GS = World->GetGameState<AShooterGameState>();
	ASearchGameMode* Mode = World->GetAuthGameMode<ASearchGameMode>();
	const ABomb* Bomb = ABomb::Get(this);
	if (GS == nullptr || Mode == nullptr || Bomb == nullptr) return false;
	const ESearchPhase Phase = GS->Search.Phase;
	if (Phase != ESearchPhase::Live && Phase != ESearchPhase::Planted) return false;
	if (Pawn->IsUsingBomb()) { TeamGoal = Pawn->GetActorLocation(); bHasTeamGoal = true; return true; }

	const FVector My = Pawn->GetActorLocation();
	const bool bAttacker = Pawn->GetTeam() == AShooterGameState::Attackers;
	const bool bPlanted = Phase == ESearchPhase::Planted;
	const float Left = GS->Search.PhaseEnd - Now;

	TArray<const AShooterCharacter*> Mates;
	FVector AttackersAt = FVector::ZeroVector, NearestEnemy = FVector::ZeroVector;
	int32 Standing = 0;   // of this side, players as well
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetSoldiers(World, Now))
	{
		AShooterCharacter* C = Weak.Get();
		if (C == nullptr || C->IsElimed()) continue;
		if (C->GetTeam() == AShooterGameState::Attackers) AttackersAt = C->GetActorLocation();
		if (C->GetTeam() == Pawn->GetTeam()) ++Standing;
		else if (C->GetTeam() != ETeam::ET_NoTeam && (NearestEnemy.IsZero() || FVector::DistSquared(C->GetActorLocation(), My) < FVector::DistSquared(NearestEnemy, My))) NearestEnemy = C->GetActorLocation();
		if (!C->IsPlayerControlled() && C->GetTeam() == Pawn->GetTeam()) Mates.Add(C);
	}
	// The last soldier has fallen but his bomb still ticks: somebody has to go and stop it
	if (AttackersAt.IsZero() && !bPlanted) return false;
	if (!AttackersAt.IsZero()) PrepareTactics(Mode, AttackersAt, Now);
	FSearchTactics& T = Mode->Tactics;
	Mates.Sort([](const AShooterCharacter& A, const AShooterCharacter& B) { return A.GetUniqueID() < B.GetUniqueID(); });
	const int32 Rank = FMath::Max(0, Mates.IndexOfByKey(Pawn));
	// Each round somebody else goes about alone and keeps an eye on the rest of the map
	const bool bLoner = BotSplit::IsOn() && Mates.Num() >= 4 && Rank == 2 + T.Round % (Mates.Num() - 2);   // the first two hold a site each
	bLongWay = !bAttacker && !bPlanted && Bomb->GetState() != EBombState::Dropped;
	auto Nearer = [&](const FVector& To) { int32 N = 0; for (const AShooterCharacter* C : Mates) if (C != Pawn && FVector::DistSquared(C->GetActorLocation(), To) < FVector::DistSquared(My, To)) ++N; return N; };
	auto GoTo = [&](const FVector& Spot)
	{
		FVector OnNav;
		if (!ProjectToNav(Spot, OnNav)) return false;
		bGuarding = false;
		TeamGoal = OnNav;
		bHasTeamGoal = true;
		return true;
	};
	/** A place near Around from which Watch is seen, kept for a while */
	auto Guard = [&](const FVector& Around, float Reach, const FVector& Watch, float Least, float Most)
	{
		SearchWatch = Watch;
		if (Now < SearchHoldUntil && FVector::Dist2D(SearchHoldAt, Around) < Reach * 1.3f)
		{
			bGuarding = FVector::Dist2D(My, SearchHoldAt) < 700.f; 
			TeamGoal = SearchHoldAt;
			bHasTeamGoal = true;
			return true;
		}
		FVector Spot;
		if (!GuardSpot(Pawn, AI, Around, Reach, Watch, Spot)) return GoTo(Around);
		SearchHoldAt = Spot;
		SearchHoldUntil = Now + FVector::Dist2D(My, Spot) / 500.f + FMath::FRandRange(Least, Most);
		TeamGoal = Spot;
		bHasTeamGoal = true;
		return true;
	};
	auto UseBomb = [&]()
	{
		StopMoving(AI);
		StopFiring(Pawn);
		Pawn->SetUsingBomb(true);
		TeamGoal = My;
		bHasTeamGoal = true;
		return true;
	};
	/** The nearest ones with something left in the slot throw it at a place */
	auto ThrowAt = [&](const FVector& Place, int32 Most)
	{
		const UCombatComponent* Combat = Pawn->GetCombatComponent();
		const float Far = FVector::Dist(My, Place);
		if (T.Thrown >= Most || Combat == nullptr || Combat->GetSmokeGernades() <= 0 || Far < 800.f || Far > 2700.f || Now < SearchThrowUntil) return;
		++T.Thrown;
		SearchThrowAt = Place + FVector(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), 0.f);
		SearchThrowUntil = Now + 4.f;
	};

	bTeamDwelling = bTeamDwelling && Now < TeamDwellEnd;
	SearchWatch = FVector::ZeroVector;
	FBotTargetMemory Seen;
	const bool bThreat = AI->GetBestTarget(Seen) && Seen.bCurrentlyVisible;

	// Somebody of the team fights close by: take a place from where his enemy is seen as well
	auto Help = [&](float Reach)
	{
		const AShooterCharacter* Best = nullptr;
		FVector Enemy;
		float Nearest = Reach;
		for (const AShooterCharacter* C : Mates)
		{
			const float D = FVector::Dist2D(C->GetActorLocation(), My);
			const AShooterAIController* Other = C != Pawn && D < Nearest ? Cast<AShooterAIController>(C->GetController()) : nullptr;
			FBotTargetMemory Theirs;
			if (Other == nullptr || !Other->GetBestTarget(Theirs) || Now - Theirs.LastPerceivedTime > 2.5f || FVector::Dist2D(Theirs.LastKnownLocation, My) > 4200.f) continue;
			Nearest = D;
			Best = C;
			Enemy = Theirs.LastKnownLocation;
		}
		if (Best == nullptr) return false;
		bTeamDwelling = false;
		const FVector At = Best->GetActorLocation(), Side = (Enemy - At).GetSafeNormal2D().RotateAngleAxis(FVector::DotProduct(My - At, FVector::CrossProduct(FVector::UpVector, Enemy - At)) > 0.f ? 90.f : -90.f, FVector::UpVector);
		return Guard(At + Side * 550.f, 520.f, Enemy, 2.f, 4.f);
	};

	// ---------------- attackers ----------------
	if (bAttacker)
	{
		bSearchCareful = false;
		const FVector At = Bomb->GetActorLocation();
		if (bPlanted)
		{
			// Somebody works on it: the nearest two go in, the others keep their eyes on it
			if (Bomb->GetUser() && Nearer(At) < 2) { bTeamDwelling = false; return GoTo(At); }
			return Guard(At, 1250.f, At, 7.f, 14.f);
		}
		if (Bomb->GetState() == EBombState::Dropped)
		{
			// Not getting any nearer to it for a while: it cannot be reached from here. Fight instead of standing there
			const float Gap = FVector::Dist(My, At);
			if (Now - BombLastLook > 1.5f || Gap < BombWaitNearest - 120.f) { BombWaitSince = Now; BombWaitNearest = Gap; }
			BombLastLook = Now;
			if (Now - BombWaitSince > 6.f && Now >= BombGiveUpUntil)
			{
				BombGiveUpUntil = Now + 20.f;
				BombWaitSince = Now;
				UE_LOG(LogTemp, Log, TEXT("[Search] %s cannot get to the bomb at %s from %s"), *Pawn->GetName(), *At.ToCompactString(), *My.ToCompactString());
			}
			if (Now < BombGiveUpUntil && !NearestEnemy.IsZero())
			{
				bTeamDwelling = false;
				if (!bThreat && GoTo(NearestEnemy)) return true;
				if (bThreat) return false;
			}
			return Nearer(At) < 2 ? GoTo(At) : Guard(At, 900.f, At, 3.f, 6.f);
		}
		const ABombSite* Plan = Mode->GetPlan();
		if (Plan == nullptr) return false;
		const FVector Site = Plan->GetActorLocation();
		const AShooterCharacter* Carrier = Bomb->GetCarrier();
		const bool bCarrier = Carrier == Pawn;

		// A player has the bomb: that is where the team goes
		if (Carrier && Carrier->IsPlayerControlled())
		{
			const float Angle = FMath::DegreesToRadians(Rank * 120.f + 40.f);
			const FVector Him = Carrier->GetActorLocation();
			if (Rank % 3 == 2) return Guard(Him, 1300.f, FVector::Dist2D(Him, T.Entry[0]) < FVector::Dist2D(Him, T.Entry[1]) ? T.Entry[0] : T.Entry[1], 2.f, 4.f);
			if (FVector::Dist2D(My, Him) < 450.f && Carrier->GetVelocity().SizeSquared2D() < 100.f * 100.f) return Guard(Him, 600.f, Him + Carrier->GetActorForwardVector() * 1500.f, 2.f, 4.f);
			return GoTo(Him + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 330.f);
		}

		// One of them makes noise at the other site now and then
		const bool bDecoy = !bCarrier && Mates.Num() >= 5 && T.Round % 2 == 0 && Rank == Mates.Num() - 1;
		if (bDecoy && Left > LastCall)
		{
			for (TActorIterator<ABombSite> It(World); It; ++It) if (*It != Plan) return Guard(It->GetActorLocation(), 1300.f, It->GetActorLocation(), 5.f, 9.f);
		}

		// Gather outside, until enough have come, somebody fell or the clock runs down
		if (bLoner && !bCarrier && !T.bGo) { bGuarding = false; return false; }
		if (BotSplit::IsOn())
		{
			// The own way, kept for the whole round whoever falls
			if (SearchGroup == INDEX_NONE) SearchGroup = Rank % 2;
			const FVector& Via = T.Via[SearchGroup];
			if (Via.IsZero() || FVector::Dist2D(My, Via) < 500.f || FVector::Dist2D(My, Site) < FVector::Dist2D(Via, Site) * 0.8f || Left < LastCall) bPassedVia = true;
			if (!bPassedVia && !bThreat) { bTeamDwelling = false; if (GoTo(Via)) return true; }
		}
		const int32 Group = BotSplit::IsOn() && SearchGroup >= 0 && T.Style == ESearchStyle::TwoSides ? SearchGroup : T.Style == ESearchStyle::TwoSides && !bCarrier && Rank % 2 == 1 ? 1 : 0;
		if (!T.bGo)
		{
			int32 There = 0, All = 0;
			for (const AShooterCharacter* C : Mates)
			{
				if (bDecoy && C == Pawn) continue;
				++All;
				if (FMath::Min(FVector::Dist2D(C->GetActorLocation(), T.Stage[0]), T.Style == ESearchStyle::TwoSides ? FVector::Dist2D(C->GetActorLocation(), T.Stage[1]) : 1e9f) < 800.f || FVector::Dist2D(C->GetActorLocation(), Site) < StageBefore * 0.7f) ++There;
			}
			const bool bFell = T.FellTeam == AShooterGameState::Attackers && T.FellTime > T.LiveAt && FVector::Dist2D(T.FellAt, Site) < StageBefore * 1.5f;
			if (T.Style == ESearchStyle::Rush || There >= FMath::Max(2, FMath::CeilToInt(All * (BotSplit::IsOn() ? 0.5f : 0.75f))) || All <= 2 || bFell || Now - T.LiveAt > (BotSplit::IsOn() ? WaitShort : WaitMost) || Left < LastCall)
			{
				T.bGo = true;
				T.GoAt = Now;
				UE_LOG(LogTemp, Log, TEXT("[Tactics] go after %.0f s with %d of %d"), Now - T.LiveAt, There, All);
			}
			else
			{
				const FVector Stage = T.Stage[Group];
				SearchWatch = Site;
				if (FVector::Dist2D(My, Stage) > 700.f)
				{
					const float Angle = FMath::DegreesToRadians(Rank * 137.f);
					return GoTo(Stage + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * (BotSplit::IsOn() ? 480.f : 260.f)) || GoTo(Stage);
				}
				return Guard(Stage, 520.f, Site, 4.f, 8.f);
			}
		}

		// In: first whatever blinds them, then the front, then the bomb
		const float Since = Now - T.GoAt;
		if (!bCarrier && T.Style != ESearchStyle::Rush && Since < 5.f) ThrowAt(Site, 2);
		const float Distance = FVector::Dist2D(My, Site);
		const bool bFront = Nearer(Site) < 2;
		if (T.Style != ESearchStyle::Rush && Distance > 1500.f && Since < (bCarrier ? 4.2f : bFront ? 1.8f : 2.6f) && Left > LastCall * 0.6f) return Guard(My, 300.f, Site, 1.f, 2.f);
		if (bCarrier)
		{
			bTeamDwelling = false;
			if (!bThreat && Plan->Contains(My) && Distance < Plan->Radius * 0.75f && Bomb->WhatCanDo(Pawn) == EBombUse::Plant) return UseBomb();
			return GoTo(Site);
		}
		if (!bThreat && Help(2200.f)) return true;
		// Around the site, eyes outwards to where the defenders come from
		const FVector Back = T.Entry[Plan->Index];
		return Guard(Site, 850.f, Site + (Site - Back).GetSafeNormal2D() * 1500.f, 4.f, 8.f);
	}

	// ---------------- defenders ----------------
	bSearchCareful = bPlanted && !AttackersAt.IsZero() && FVector::Dist2D(My, Bomb->GetActorLocation()) < 2300.f && Left > Mode->DefuseSecondsOf(Pawn) + 6.f;
	if (bPlanted)
	{
		const FVector At = Bomb->GetActorLocation();
		const float Need = Mode->DefuseSecondsOf(Pawn);
		const float Distance = FVector::Dist2D(My, At);
		if (Bomb->GetUser() != Pawn && Left < Need - 0.3f && Distance < ABomb::KillReach + 300.f)
		{
			const FVector Away = My + (My - At).GetSafeNormal2D() * 2600.f;
			bTeamDwelling = false;
			return GoTo(Away) || Guard(Away, 900.f, At, 2.f, 3.f);
		}
		if (!T.bRetake)
		{
			int32 Close = 0;
			for (const AShooterCharacter* C : Mates) if (FVector::Dist2D(C->GetActorLocation(), At) < 2300.f) ++Close;
			if (Close >= FMath::CeilToInt(Mates.Num() * 0.7f) || Left < Need + 15.f)
			{
				T.bRetake = true;
				T.RetakeAt = Now;
				T.Thrown = 0;
				UE_LOG(LogTemp, Log, TEXT("[Tactics] retake with %d of %d, %.0f s left"), Close, Mates.Num(), Left);
			}
			else if (Distance > 1900.f) return GoTo(At);
			else return Guard(My, 350.f, At, 2.f, 3.f);
		}
		if (AttackersAt.IsZero())
		{
			bTeamDwelling = false;
			return Bomb->GetUser() == nullptr && Nearer(At) == 0 && Distance < ABomb::DefuseReach * 0.7f && Bomb->WhatCanDo(Pawn) == EBombUse::Defuse ? UseBomb() : GoTo(At);
		}
		if (Now - T.RetakeAt < 4.f && Nearer(At) > 0) ThrowAt(At, 1);
		if (Nearer(At) == 0 && Bomb->GetUser() == nullptr)
		{
			bTeamDwelling = false;
			if ((!bThreat || Left < Need + 5.f) && Distance < ABomb::DefuseReach * 0.7f && Bomb->WhatCanDo(Pawn) == EBombUse::Defuse) return UseBomb();
			return GoTo(At);
		}
		// The others stand round it and look outwards
		const FVector Out = At + FRotator(0.f, Rank * 137.f, 0.f).Vector() * 1500.f;
		return Guard(At, 750.f, Out, 3.f, 6.f);
	}

	// The last defender: guarding a site alone it stood looking round one spot until the clock ran out. It goes and finds them
	if (Standing == 1 && !NearestEnemy.IsZero() && !bThreat)
	{
		bTeamDwelling = false;
		const FVector Around = NearestEnemy + FRotator(0.f, float(Pawn->GetUniqueID() * 137 % 360), 0.f).Vector() * 500.f;   // the same side of him each look, no zigzag
		if (FVector::Dist2D(My, NearestEnemy) > 900.f ? GoTo(Around) || GoTo(NearestEnemy) : GoTo(NearestEnemy)) return true;
	}

	TArray<const ABombSite*> Sites;
	for (TActorIterator<ABombSite> It(World); It; ++It) Sites.Add(*It);
	if (Sites.Num() == 0) return false;
	Sites.Sort([](const ABombSite& A, const ABombSite& B) { return A.Index < B.Index; });
	const ABombSite* Post = Sites[(Rank + T.Round) % Sites.Num()];
	if (bThreat)
	{
		const AShooterCharacter* Enemy = Cast<AShooterCharacter>(Seen.Actor.Get());
		const ABombSite* Near = nullptr;
		for (const ABombSite* Site : Sites) if (Near == nullptr || FVector::Dist2D(Seen.LastKnownLocation, Site->GetActorLocation()) < FVector::Dist2D(Seen.LastKnownLocation, Near->GetActorLocation())) Near = Site;
		// One soldier may be a trick, the bomb is not
		if (Enemy && Enemy == Bomb->GetCarrier()) { Mode->RaiseAlarm(Near); T.bBombSeen = true; T.BombSeenAt = Now; }
		if (Enemy) T.Seen.Add(Enemy, { Near->Index, Now });
		int32 Together = 0;
		for (const auto& Each : T.Seen) if (Each.Value.Key == Near->Index && Now - Each.Value.Value < 9.f && Each.Key.IsValid() && !Each.Key->IsElimed()) ++Together;
		if (Together >= 3) { T.bBombSeen = true; T.BombSeenAt = Now; Mode->RaiseAlarm(Near); }
		else if (FVector::Dist2D(Seen.LastKnownLocation, Near->GetActorLocation()) < 5000.f && !(T.bBombSeen && Now - T.BombSeenAt < 12.f)) Mode->RaiseAlarm(Near);
	}
	if (!bThreat && Help(2600.f)) return true;
	if (const ABombSite* Alarm = Mode->GetAlarm(); Alarm && Alarm != Post)
	{
		const bool bSure = T.bBombSeen && Now - T.BombSeenAt < 12.f;
		if (bSure || Rank >= Sites.Num() + (BotSplit::IsOn() ? 1 : 0)) Post = Alarm;   // one soldier seen is not the bomb: both sites stay held
	}
	if (bLoner && !bThreat && Mode->GetAlarm() == nullptr) { bGuarding = false; return false; }
	const FVector Site = Post->GetActorLocation(), Entry = T.Entry[FMath::Clamp(Post->Index, 0, 1)];
	return Guard(Site, 1100.f, Entry, 9.f, 18.f);
}

bool UBotBrainComponent::IsAtHome() const
{
	return CachedPawn.IsValid() && CachedPawn->GetTeam() == AShooterGameState::Defenders;
}
