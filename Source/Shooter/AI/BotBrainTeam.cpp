// Bot brain: team deathmatch and capture-the-flag behaviour (T-0027, T-0028). Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/AI/BotGround.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Flag.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"
#include "Shooter/CaptureTheFlag/FlagZone.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/BombSite.h"
#include "Shooter/Search/SearchGameMode.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Engine/World.h"

namespace
{
	// Shared character list for all bots (refreshed twice a second)
	struct FCharCache
	{
		TWeakObjectPtr<UWorld> World;
		double Time = -100.0;
		TArray<TWeakObjectPtr<AShooterCharacter>> Chars;
	};
	FCharCache GCharCache;

	const TArray<TWeakObjectPtr<AShooterCharacter>>& GetChars(UWorld* World, double Now)
	{
		if (GCharCache.World.Get() != World)
		{
			GCharCache = FCharCache();
			GCharCache.World = World;
		}
		if (Now - GCharCache.Time >= 0.5)
		{
			GCharCache.Time = Now;
			GCharCache.Chars.Reset();
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				GCharCache.Chars.Add(*It);
			}
		}
		return GCharCache.Chars;
	}

	AShooterCharacter* FlagCarrier(const AFlag* Flag)
	{
		return Flag ? Cast<AShooterCharacter>(Flag->GetOwner()) : nullptr;
	}
	/** Where the other team starts, roughly */
	FVector EnemyBase(UWorld* World, ETeam Mine)
	{
		static TWeakObjectPtr<UWorld> Of;
		static FVector Sum[2];
		if (Of.Get() != World)
		{
			Of = World;
			int32 Count[2] = { 0, 0 };
			Sum[0] = Sum[1] = FVector::ZeroVector;
			for (TActorIterator<ATeamPlayerStart> It(World); It; ++It) { const int32 i = It->Team == ETeam::ET_GreenTeam ? 0 : 1; Sum[i] += It->GetActorLocation(); ++Count[i]; }
			for (int32 i = 0; i < 2; ++i) if (Count[i]) Sum[i] /= Count[i];
		}
		const AShooterGameMode* Mode = World->GetAuthGameMode<AShooterGameMode>();
		return Sum[(Mode ? Mode->GetBaseOf(Mine) : Mine) == ETeam::ET_GreenTeam ? 1 : 0];
	}
	bool FlagAtHome(const AFlag* Flag)
	{
		return Flag && FlagCarrier(Flag) == nullptr && FVector::DistSquared(Flag->GetActorLocation(), Flag->GetIntialTransform().GetLocation()) < 250.f * 250.f;
	}
}

constexpr float MateBlastDistance = 600.f;   // a teammate this near the target: no rockets and launcher grenades
constexpr float MatePastTarget = 1500.f;     // a miss flies on

const TArray<TWeakObjectPtr<AShooterCharacter>>& UBotBrainComponent::GetSoldiers(UWorld* World, double Now) { return GetChars(World, Now); }

bool UBotBrainComponent::IsAllyInLineOfFire(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& TargetLocation) const
{
	UWorld* World = GetWorld();
	if (World == nullptr) return false;
	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector ToTarget = TargetLocation - Eye;
	const float Length = ToTarget.Size();
	if (Length < 1.f) return false;
	const FVector Dir = ToTarget / Length;
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, World->GetTimeSeconds()))
	{
		const AShooterCharacter* Other = Weak.Get();
		if (Other == nullptr || Other == Pawn || Other->IsElimed() || AI->IsEnemy(Other)) continue;
		const FVector ToOther = Other->GetActorLocation() - Eye;
		const float Along = FVector::DotProduct(ToOther, Dir);
		if (Along < 0.f || Along > Length) continue;
		if ((ToOther - Dir * Along).SizeSquared() < 90.f * 90.f) return true;
	}
	if (!bHurtsMates) return false;

	// Friendly damage: also look where the gun really points, past the target too, and where a rocket or grenade would land
	const AWeapon* Gun = Pawn->GetEqiuppedWeapon();
	const bool bBlast = Gun && (Gun->GetWeaponTypeConst() == EWeaponType::EWT_RocketLuncher || Gun->GetWeaponTypeConst() == EWeaponType::EWT_GranadeLuncher);
	if (bBlast && IsAllyNear(Pawn, AI, TargetLocation, MateBlastDistance)) return true;
	const FVector Gaze = AI->GetControlRotation().Vector();
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, World->GetTimeSeconds()))
	{
		const AShooterCharacter* Other = Weak.Get();
		if (Other == nullptr || Other == Pawn || Other->IsElimed() || AI->IsEnemy(Other)) continue;
		// Where they are in a moment: teammates run into the line
		const FVector ToOther = Other->GetActorLocation() + Other->GetVelocity() * 0.15f - Eye;
		const float Along = FVector::DotProduct(ToOther, Gaze);
		if (Along < 0.f || Along > Length + MatePastTarget) continue;
		if ((ToOther - Gaze * Along).SizeSquared() < FMath::Square(80.f + Along * 0.035f)) return true;
	}
	return false;
}

bool UBotBrainComponent::IsAllyNear(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& Location, float Radius) const
{
	UWorld* World = GetWorld();
	if (World == nullptr || AI == nullptr) return false;
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, World->GetTimeSeconds()))
	{
		const AShooterCharacter* Other = Weak.Get();
		if (Other == nullptr || Other == Pawn || Other->IsElimed() || AI->IsEnemy(Other)) continue;
		if (FVector::DistSquared2D(Other->GetActorLocation(), Location) < Radius * Radius) return true;
	}
	return false;
}

namespace
{
	/** For comparing: -SearchSimple=1 the attackers, 2 the defenders, 3 both */
	bool IsSimpleSide(ETeam Team)
	{
		static const int32 Sides = [] { int32 S = 0; FParse::Value(FCommandLine::Get(), TEXT("SearchSimple="), S); return S; }();
		return (Sides & (Team == AShooterGameState::Attackers ? 1 : 2)) != 0;
	}
}

bool UBotBrainComponent::UpdateTeamObjective(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	if (World == nullptr || Pawn->GetTeam() == ETeam::ET_NoTeam) return false;

	if (Now >= NextTeamEvalTime)
	{
		NextTeamEvalTime = Now + (bSearchMatch ? 0.5f : 1.2f);
		bHasTeamGoal = false;
		bLongWay = false;
		bool bGoal = (bCtfMatch && EvaluateCtf(Pawn, AI, Now)) || (bSearchMatch && (AI->GetBotDifficulty() == EBotDifficulty::Recruit || IsSimpleSide(Pawn->GetTeam()) ? EvaluateSearch(Pawn, AI, Now) : EvaluateSearchTeam(Pawn, AI, Now)));
		if (!bGoal)
		{
			// Callout: a teammate sees an enemy this bot has not noticed
			if (Now >= NextCalloutTime)
			{
				FBotTargetMemory Mine;
				if (!(AI->GetBestTarget(Mine) && Mine.bCurrentlyVisible))
				{
					for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, Now))
					{
						const AShooterCharacter* Mate = Weak.Get();
						if (Mate == nullptr || Mate == Pawn || Mate->IsElimed() || AI->IsEnemy(Mate)) continue;
						const AShooterAIController* MateAI = Cast<AShooterAIController>(Mate->GetController());
						FBotTargetMemory Theirs;
						if (MateAI && MateAI->GetBestTarget(Theirs) && Theirs.bCurrentlyVisible && Theirs.Actor.IsValid()
							&& AI->IsEnemy(Theirs.Actor.Get())
							&& FVector::Dist(Pawn->GetActorLocation(), Theirs.LastKnownLocation) < 3500.f)
						{
							NextCalloutTime = Now + 6.f;
							EnterChase(Theirs.LastKnownLocation, Now, !IsWorthGoing(Pawn, Theirs.LastKnownLocation, 2));
							return true;
						}
					}
				}
			}
			bGoal = EvaluateFollowHuman(Pawn, AI, Now);
		}
		if (!bGoal) return false;
	}
	if (!bHasTeamGoal) return false;
	return PursueTeamGoal(Pawn, AI, Now);
}

// Allies follow the human teammate loosely: every other bot (by rank) trails the nearest living human within a few
// hundred units; the others keep roaming and holding areas.
bool UBotBrainComponent::EvaluateFollowHuman(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	const ETeam MyTeam = Pawn->GetTeam();
	TArray<uint32> BotIds;
	const AShooterCharacter* Human = nullptr;
	float BestDist = TNumericLimits<float>::Max();
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, Now))
	{
		AShooterCharacter* C = Weak.Get();
		if (C == nullptr || C->IsElimed() || C->GetTeam() != MyTeam) continue;
		if (C->IsPlayerControlled())
		{
			const float D = FVector::DistSquared(C->GetActorLocation(), Pawn->GetActorLocation());
			if (D < BestDist) { BestDist = D; Human = C; }
		}
		else
		{
			BotIds.Add(C->GetUniqueID());
		}
	}
	if (Human == nullptr) return false;
	BotIds.Sort();
	const int32 Rank = BotIds.IndexOfByKey(Pawn->GetUniqueID());
	if (Rank == INDEX_NONE || (Rank % 2) != 0) return false;
	if (BotSplit::IsOn())
	{
		// One of them keeps near and moves about him, the others have their own ways: half a team stood where the player stood
		if (Rank != 0) return false;
		if (!(FVector::Dist2D(Human->GetActorLocation(), FollowSpot) < 1100.f && FVector::Dist2D(Pawn->GetActorLocation(), FollowSpot) > 150.f)
			&& !(RandomNavPoint(Human->GetActorLocation(), 1000.f, FollowSpot))) return false;
		TeamGoal = FollowSpot;
		bHasTeamGoal = true;
		bTeamDwelling = false;
		return true;
	}

	// Stay within ~700 uu: only move when drifted out, then pick a spot spread around the human by rank
	if (FVector::Dist2D(Human->GetActorLocation(), Pawn->GetActorLocation()) < 700.f)
	{
		bTeamDwelling = true;
		TeamDwellEnd = Now + 1.2f;
		bHasTeamGoal = true;
		TeamGoal = Pawn->GetActorLocation();
		return true;
	}
	const float Angle = FMath::DegreesToRadians(Rank * 137.f);
	const FVector Wanted = Human->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * FMath::FRandRange(350.f, 600.f);
	FVector OnNav;
	if (!ProjectToNav(Wanted, OnNav)) return false;
	TeamGoal = OnNav;
	bHasTeamGoal = true;
	bTeamDwelling = false;
	return true;
}

// Capture the flag: roles come from the flag state and this bot's rank among its living teammate bots.
//  carrier  -> own capture zone        defender -> hold the own flag / chase the enemy carrier / return a dropped flag
//  attacker -> enemy flag (or the dropped one)   escort -> trail the teammate carrying the enemy flag
bool UBotBrainComponent::EvaluateCtf(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	const ETeam MyTeam = Pawn->GetTeam();
	AFlag* OwnFlag = nullptr;
	AFlag* EnemyFlag = nullptr;
	for (TActorIterator<AFlag> It(World); It; ++It)
	{
		if (It->GetTeam() == MyTeam) OwnFlag = *It; else EnemyFlag = *It;
	}
	if (OwnFlag == nullptr || EnemyFlag == nullptr) return false;
	const FVector OwnHome = OwnFlag->GetIntialTransform().GetLocation();

	CtfGrabFlag.Reset();
	bTeamDwelling = false;

	// Carrying the enemy flag: run to the capture zone
	if (Pawn->IsHoldingTheFlag())
	{
		FVector Home = OwnHome;
		for (TActorIterator<AFlagZone> It(World); It; ++It)
		{
			if (It->Team == MyTeam) { Home = It->GetActorLocation(); break; }
		}
		FVector OnNav;
		if (!ProjectToNav(Home, OnNav)) return false;
		TeamGoal = OnNav;
		bHasTeamGoal = true;
		return true;
	}

	// Rank among the living teammate bots
	TArray<uint32> BotIds;
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, Now))
	{
		const AShooterCharacter* C = Weak.Get();
		if (C && !C->IsElimed() && !C->IsPlayerControlled() && const_cast<AShooterCharacter*>(C)->GetTeam() == MyTeam)
		{
			BotIds.Add(C->GetUniqueID());
		}
	}
	BotIds.Sort();
	const int32 Rank = FMath::Max(0, BotIds.IndexOfByKey(Pawn->GetUniqueID()));
	const int32 Count = BotIds.Num();
	const int32 NumDefenders = Count >= 2 ? FMath::Max(1, Count / 3) : 0;
	const bool bDefender = Rank < NumDefenders;

	AShooterCharacter* OwnCarrier = FlagCarrier(OwnFlag);   // an enemy holding our flag
	AShooterCharacter* EnemyCarrier = FlagCarrier(EnemyFlag); // a teammate holding theirs
	const bool bOwnDropped = OwnCarrier == nullptr && !FlagAtHome(OwnFlag);
	const FVector MyLocation = Pawn->GetActorLocation();

	FVector Goal = FVector::ZeroVector;
	bool bGoal = false;
	if (OwnCarrier && AI->IsEnemy(OwnCarrier) && (bDefender || (Rank % 2) == 0))
	{
		Goal = OwnCarrier->GetActorLocation(); // chase the carrier (carriers are public knowledge)
		bGoal = true;
	}
	else if (bOwnDropped && (bDefender || FVector::Dist(MyLocation, OwnFlag->GetActorLocation()) < 2500.f))
	{
		Goal = OwnFlag->GetActorLocation(); // touching our dropped flag returns it
		bGoal = true;
	}
	else if (EnemyCarrier && EnemyCarrier != Pawn && !bDefender)
	{
		// Three at his side are enough, the others keep the enemy busy elsewhere
		if (BotSplit::IsOn() && Rank >= NumDefenders + 3) return false;
		// Escort: trail the carrier, spread around it by rank
		const float Angle = FMath::DegreesToRadians(Rank * 120.f);
		Goal = EnemyCarrier->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 300.f;
		bGoal = true;
	}
	else if (!bDefender)
	{
		Goal = EnemyFlag->GetActorLocation();
		CtfGrabFlag = EnemyFlag;
		bGoal = true;
		bLongWay = true;   // each round its own side, not all of them through the middle
	}
	else
	{
		// Defender: stand around our own flag (a FlagDefense hint near it when the map has one)
		float BestDist = 1500.f * 1500.f;
		const ABotHintPoint* BestHint = nullptr;
		for (const ABotHintPoint* Hint : ABotHintPoint::GetHintsOfType(this, EBotHintType::FlagDefense, MyTeam))
		{
			const float D = FVector::DistSquared2D(Hint->GetActorLocation(), OwnHome);
			if (D < BestDist && !IsAllyNear(Pawn, AI, Hint->GetActorLocation(), 250.f)) { BestDist = D; BestHint = Hint; }
		}
		if (BestHint)
		{
			Goal = BestHint->GetActorLocation();
		}
		else if (!RandomNavPoint(OwnHome, 700.f, Goal))
		{
			Goal = OwnHome;
		}
		bGoal = true;
	}
	if (!bGoal) return false;
	FVector OnNav;
	if (!ProjectToNav(Goal, OnNav)) return false;
	TeamGoal = OnNav;
	bHasTeamGoal = true;
	return true;
}

bool UBotBrainComponent::IsBombUrgent(const AShooterCharacter* Pawn) const
{
	const ABomb* Bomb = ABomb::Get(this);
	const AShooterGameState* GS = GetWorld()->GetGameState<AShooterGameState>();
	if (Bomb == nullptr || GS == nullptr) return false;
	const ETeam Team = const_cast<AShooterCharacter*>(Pawn)->GetTeam();
	if (Team == AShooterGameState::Attackers)
	{
		if (Bomb->GetState() != EBombState::Dropped) return Bomb->GetCarrier() == Pawn;
		// It lies around: the nearest two
		int32 Nearer = 0;
		for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(GetWorld(), GetWorld()->GetTimeSeconds()))
		{
			AShooterCharacter* C = Weak.Get();
			if (C && C != Pawn && !C->IsElimed() && !C->IsPlayerControlled() && C->GetTeam() == Team && C->GetSquaredDistanceTo(Bomb) < Pawn->GetSquaredDistanceTo(Bomb)) ++Nearer;
		}
		return Nearer < 2;
	}
	return Bomb->IsPlanted();
}

// Search and Destroy. Attackers: the carrier goes to the planned site and plants, the others go ahead or stay close;
// afterwards they guard the bomb. Defenders: half at each site; once it is planted all go there and one defuses.
bool UBotBrainComponent::EvaluateSearch(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	const AShooterGameState* GS = World->GetGameState<AShooterGameState>();
	ASearchGameMode* Mode = World->GetAuthGameMode<ASearchGameMode>();
	const ABomb* Bomb = ABomb::Get(this);
	if (GS == nullptr || Mode == nullptr || Bomb == nullptr) return false;
	const ESearchPhase Phase = GS->Search.Phase;
	if (Phase != ESearchPhase::Live && Phase != ESearchPhase::Planted) return false;

	const FVector MyLocation = Pawn->GetActorLocation();
	const bool bAttacker = Pawn->GetTeam() == AShooterGameState::Attackers;
	const bool bPlanted = Phase == ESearchPhase::Planted;

	// Busy with the bomb: go on
	if (Pawn->IsUsingBomb()) { TeamGoal = MyLocation; bHasTeamGoal = true; return true; }
	bLongWay = !bPlanted && Bomb->GetState() != EBombState::Dropped;

	// Place among the living bots of the team, and how many of them are nearer to a spot
	TArray<const AShooterCharacter*> Mates;
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, Now))
	{
		AShooterCharacter* C = Weak.Get();
		if (C && !C->IsElimed() && !C->IsPlayerControlled() && C->GetTeam() == Pawn->GetTeam()) Mates.Add(C);
	}
	Mates.Sort([](const AShooterCharacter& A, const AShooterCharacter& B) { return A.GetUniqueID() < B.GetUniqueID(); });
	const int32 Rank = FMath::Max(0, Mates.IndexOfByKey(Pawn));
	auto Nearer = [&](const FVector& To) { int32 N = 0; for (const AShooterCharacter* C : Mates) if (C != Pawn && FVector::DistSquared(C->GetActorLocation(), To) < FVector::DistSquared(MyLocation, To)) ++N; return N; };

	auto GoTo = [&](const FVector& Spot)
	{
		FVector OnNav;
		if (!ProjectToNav(Spot, OnNav)) return false;
		TeamGoal = OnNav;
		bHasTeamGoal = true;
		return true;
	};
	// Takes a place near a spot and stays for a while before choosing the next one
	auto Hold = [&](const FVector& Around, float Reach, float Least, float Most)
	{
		if (Now < SearchHoldUntil && FVector::Dist2D(TeamGoal, Around) < Reach * 1.6f) { bHasTeamGoal = true; return true; }
		FVector Spot;
		bool bFound = false;
		for (int32 i = 0; i < 6 && !bFound; ++i) bFound = RandomNavPoint(Around, Reach, Spot) && !IsAllyNear(Pawn, AI, Spot, 260.f) && FVector::Dist2D(Spot, Around) > Reach * 0.3f;
		if (!bFound) return GoTo(Around);
		SearchHoldUntil = Now + FVector::Dist2D(MyLocation, Spot) / 500.f + FMath::FRandRange(Least, Most);
		TeamGoal = Spot;
		bHasTeamGoal = true;
		return true;
	};

	bTeamDwelling = bTeamDwelling && Now < TeamDwellEnd;
	const ABombSite* Plan = Mode->GetPlan();
	if (bAttacker)
	{
		if (bPlanted) return Hold(Bomb->GetActorLocation(), 950.f, 5.f, 10.f);
		if (Bomb->GetState() == EBombState::Dropped)
		{
			// The nearest two go and get it, the rest closes up
			return Nearer(Bomb->GetActorLocation()) < 2 ? GoTo(Bomb->GetActorLocation()) : Hold(Bomb->GetActorLocation(), 900.f, 3.f, 6.f);
		}
		const AShooterCharacter* Carrier = Bomb->GetCarrier();
		if (Carrier == Pawn)
		{
			if (Plan == nullptr) return false;
			bTeamDwelling = false;
			FBotTargetMemory Seen;
			const bool bThreat = AI->GetBestTarget(Seen) && Seen.bCurrentlyVisible;
			if (!bThreat && Plan->Contains(MyLocation) && FVector::Dist2D(MyLocation, Plan->GetActorLocation()) < Plan->Radius * 0.75f && Bomb->WhatCanDo(Pawn) == EBombUse::Plant)
			{
				StopMoving(AI);
				StopFiring(Pawn);
				Pawn->SetUsingBomb(true);
				TeamGoal = MyLocation;
				bHasTeamGoal = true;
				return true;
			}
			return GoTo(Plan->GetActorLocation());
		}
		// Every third stays with the carrier, the others clear the site. A human carrier is followed by more of them
		const bool bHuman = Carrier && Carrier->IsPlayerControlled();
		if (Carrier && (Rank % 3 == 0 || (bHuman && Rank % 2 == 1)))
		{
			const float Angle = FMath::DegreesToRadians(Rank * 120.f + 40.f);
			if (FVector::Dist2D(MyLocation, Carrier->GetActorLocation()) < 420.f && Carrier->GetVelocity().SizeSquared2D() < 100.f * 100.f) return Hold(Carrier->GetActorLocation(), 500.f, 2.f, 4.f);
			return GoTo(Carrier->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * 330.f);
		}
		// One in three makes trouble at the other site, so the defenders cannot all stand at the right one
		if (Rank % 3 == 2 && GS->Search.Round % 3 != 0)
		{
			for (TActorIterator<ABombSite> It(World); It; ++It) if (*It != Plan) return Hold(It->GetActorLocation(), 1000.f, 5.f, 10.f);
		}
		return Plan ? Hold(Plan->GetActorLocation(), 900.f, 4.f, 8.f) : false;
	}

	if (bPlanted)
	{
		const FVector At = Bomb->GetActorLocation();
		const float Left = GS->Search.PhaseEnd - Now;
		// Too late to save it: get away
		const bool bMeDefusing = Bomb->GetUser() == Pawn;
		if (!bMeDefusing && Left < Mode->DefuseSecondsOf(Pawn) - 0.3f && FVector::Dist2D(MyLocation, At) < ABomb::KillReach + 300.f)
		{
			const FVector Away = MyLocation + (MyLocation - At).GetSafeNormal2D() * 2600.f;
			bTeamDwelling = false;
			return GoTo(Away) || Hold(Away, 900.f, 2.f, 3.f);
		}
		if (Nearer(At) == 0 && Bomb->GetUser() == nullptr)
		{
			bTeamDwelling = false;
			FBotTargetMemory Seen;
			const bool bThreat = AI->GetBestTarget(Seen) && Seen.bCurrentlyVisible;
			// With the last chance to make it, under fire as well
			if ((!bThreat || Left < Mode->DefuseSecondsOf(Pawn) + 5.f) && FVector::Dist2D(MyLocation, At) < ABomb::DefuseReach * 0.7f && Bomb->WhatCanDo(Pawn) == EBombUse::Defuse)
			{
				StopMoving(AI);
				StopFiring(Pawn);
				Pawn->SetUsingBomb(true);
				TeamGoal = MyLocation;
				bHasTeamGoal = true;
				return true;
			}
			return GoTo(At);
		}
		return Hold(At, 800.f, 3.f, 6.f);
	}

	// The last defender: holding a site alone it stood looking round one spot until the clock ran out. It goes and finds them
	{
		int32 Standing = 0;
		FVector NearestEnemy = FVector::ZeroVector;
		for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetChars(World, Now))
		{
			AShooterCharacter* C = Weak.Get();
			if (C == nullptr || C->IsElimed() || C->GetTeam() == ETeam::ET_NoTeam) continue;
			if (C->GetTeam() == Pawn->GetTeam()) ++Standing;
			else if (NearestEnemy.IsZero() || FVector::DistSquared(C->GetActorLocation(), MyLocation) < FVector::DistSquared(NearestEnemy, MyLocation)) NearestEnemy = C->GetActorLocation();
		}
		FBotTargetMemory Seen;
		if (Standing == 1 && !NearestEnemy.IsZero() && !(AI->GetBestTarget(Seen) && Seen.bCurrentlyVisible))
		{
			bTeamDwelling = false;
			const FVector Around = NearestEnemy + FRotator(0.f, float(Pawn->GetUniqueID() * 137 % 360), 0.f).Vector() * 500.f;
			if (FVector::Dist2D(MyLocation, NearestEnemy) > 900.f ? GoTo(Around) || GoTo(NearestEnemy) : GoTo(NearestEnemy)) return true;
		}
	}

	// Before that: half of them at each site
	TArray<const ABombSite*> Sites;
	for (TActorIterator<ABombSite> It(World); It; ++It) Sites.Add(*It);
	if (Sites.Num() == 0) return false;
	Sites.Sort([](const ABombSite& A, const ABombSite& B) { return A.Index < B.Index; });
	const ABombSite* Post = Sites[(Rank + GS->Search.Round) % Sites.Num()];
	FBotTargetMemory Enemy;
	if (AI->GetBestTarget(Enemy) && Enemy.bCurrentlyVisible)
	{
		for (const ABombSite* Site : Sites) if (FVector::Dist2D(Enemy.LastKnownLocation, Site->GetActorLocation()) < 4200.f) Mode->RaiseAlarm(Site);
	}
	// They are coming at the other one: go and help, but one stays
	if (const ABombSite* Alarm = Mode->GetAlarm(); Alarm && Alarm != Post && Rank >= Sites.Num()) return Hold(Alarm->GetActorLocation(), 1000.f, 4.f, 8.f);
	return Hold(Post->GetActorLocation(), 1100.f, 6.f, 14.f);
}

bool UBotBrainComponent::PursueTeamGoal(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	const FVector MyLocation = Pawn->GetActorLocation();
	const float Dist2D = FVector::Dist2D(MyLocation, TeamGoal);

	// Grab the enemy flag when standing at it (same equip path a player's E press takes)
	if (AFlag* Flag = CtfGrabFlag.Get())
	{
		if (FVector::Dist2D(MyLocation, Flag->GetActorLocation()) < 140.f)
		{
			Pawn->BotEquipOverlappingWeapon(Flag);
		}
	}

	// Hands on the bomb: stand still until it is done
	if (Pawn->IsUsingBomb())
	{
		Pawn->SetBotSprint(false);
		StopMoving(AI);
		// Exactly: a calm look keeps its direction over something this close, and they knelt with the back to it
		if (const ABomb* Bomb = ABomb::Get(Pawn); Bomb && Bomb->GetAttachParentActor() == nullptr) AI->SetLookOverride(Bomb->GetActorLocation(), true);
		return true;
	}

	if (bTeamDwelling)
	{
		Pawn->SetBotSprint(false);
		if (Now < TeamDwellEnd)
		{
			// Holding a place: the eyes go back and forth over where the others come from
			const ASearchGameMode* Mode = bSearchMatch && !SearchWatch.IsZero() ? World->GetAuthGameMode<ASearchGameMode>() : nullptr;
			if (Mode)
			{
				// Over the place that matters; where somebody of the team has just fallen first
				const bool bFell = Now - Mode->Tactics.FellTime < 4.f && Mode->Tactics.FellTeam == Pawn->GetTeam() && FVector::Dist2D(Mode->Tactics.FellAt, MyLocation) < 2600.f;
				const bool bNoticed = Now < SearchNoticedUntil;
				const FVector Eye = Pawn->GetPawnViewLocation(), Way = ((bNoticed ? SearchNoticed : bFell ? Mode->Tactics.FellAt : SearchWatch + FVector(0.f, 0.f, 90.f)) - Eye).GetSafeNormal();
				AI->SetLookOverride(Eye + Way.RotateAngleAxis(FMath::Sin(Now * 0.7f + Pawn->GetUniqueID() % 7) * (bNoticed || bFell ? 8.f : 24.f), FVector::UpVector) * 1000.f);
			}
			else if (bSearchMatch) AI->SetLookOverride(Pawn->GetPawnViewLocation() + (EnemyBase(World, Pawn->GetTeam()) - MyLocation).GetSafeNormal2D().RotateAngleAxis(FMath::Sin(Now * 0.8f + Pawn->GetUniqueID() % 7) * 50.f, FVector::UpVector) * 1000.f);
			return true;
		}
		bTeamDwelling = false;
		if (bSearchMatch) AI->ClearLookOverride();
	}

	// The watch can also end in the evaluation, when the plan changes: without this they ran on with the eyes on the old place
	if (BotLooks::IsCalm() && GrenadePhase == EGrenadePhase::None) AI->ClearLookOverride();

	if (Dist2D < 130.f)
	{
		Pawn->SetBotSprint(false);
		StopMoving(AI);
		if ((!bCtfMatch && !bSearchMatch) || CtfGrabFlag.IsValid())
		{
			return true; // wait at the objective
		}
		// Arrived at a hold position: look around for a few seconds before the next evaluation re-picks
		bTeamDwelling = true;
		TeamDwellEnd = Now + FMath::FRandRange(2.f, 4.f);
		return true;
	}

	const FVector Next = NextOnWay(Pawn, TeamGoal);
	if (!bHasMoveGoal || FVector::DistSquared(MoveGoal, Next) > 250.f * 250.f)
	{
		if (!MoveTo(AI, Next, 60.f))
		{
			bHasTeamGoal = false;
			return false;
		}
	}
	Pawn->SetBotSprint(Dist2D > 600.f && !Pawn->IsHoldingTheFlag() && !(bSearchMatch && bSearchCareful));

	// A carrier shoots back while running (the controller already aims at a visible enemy)
	if (Pawn->IsHoldingTheFlag())
	{
		FBotTargetMemory Target;
		if (AI->GetBestTarget(Target) && Target.bCurrentlyVisible && Target.Actor.IsValid())
		{
			UpdateFiring(Pawn, AI, Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f), Now);
		}
		else
		{
			StopFiring(Pawn);
		}
	}
	return true;
}
