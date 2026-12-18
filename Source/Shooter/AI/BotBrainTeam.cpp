// Bot brain: team deathmatch and capture-the-flag behaviour (T-0027, T-0028). Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Flag.h"
#include "Shooter/CaptureTheFlag/FlagZone.h"
#include "EngineUtils.h"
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
	bool FlagAtHome(const AFlag* Flag)
	{
		return Flag && FlagCarrier(Flag) == nullptr && FVector::DistSquared(Flag->GetActorLocation(), Flag->GetIntialTransform().GetLocation()) < 250.f * 250.f;
	}
}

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

bool UBotBrainComponent::UpdateTeamObjective(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UWorld* World = GetWorld();
	if (World == nullptr || Pawn->GetTeam() == ETeam::ET_NoTeam) return false;

	if (Now >= NextTeamEvalTime)
	{
		NextTeamEvalTime = Now + 1.2f;
		bHasTeamGoal = false;
		bool bGoal = bCtfMatch && EvaluateCtf(Pawn, AI, Now);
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
							EnterChase(Theirs.LastKnownLocation, Now);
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

bool UBotBrainComponent::PursueTeamGoal(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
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

	if (bTeamDwelling)
	{
		Pawn->SetBotSprint(false);
		if (Now < TeamDwellEnd) return true;
		bTeamDwelling = false;
	}

	if (Dist2D < 130.f)
	{
		Pawn->SetBotSprint(false);
		StopMoving(AI);
		if (!bCtfMatch || CtfGrabFlag.IsValid())
		{
			return true; // wait at the objective
		}
		// Arrived at a hold position: look around for a few seconds before the next evaluation re-picks
		bTeamDwelling = true;
		TeamDwellEnd = Now + FMath::FRandRange(2.f, 4.f);
		return true;
	}

	if (!bHasMoveGoal || FVector::DistSquared(MoveGoal, TeamGoal) > 250.f * 250.f)
	{
		if (!MoveTo(AI, TeamGoal, 60.f))
		{
			bHasTeamGoal = false;
			return false;
		}
	}
	Pawn->SetBotSprint(Dist2D > 600.f && !Pawn->IsHoldingTheFlag());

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
