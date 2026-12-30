// Bot brain: cover, retreat, flanking and per-weapon ranges (T-0024). Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/AI/BotAimComponent.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "NavigationSystem.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

void UBotBrainComponent::GetPreferredRange(AShooterCharacter* Pawn, float& OutMin, float& OutMax) const
{
	EWeaponType Prim = EWeaponType::EWT_AssualtRifle, Sec = EWeaponType::EWT_Pistol;
	bool bHasSec = false;
	int32 SecRounds = 0, Frags = 0, Smokes = 0;
	if (Pawn == nullptr || !Pawn->GetBotLoadout(Prim, bHasSec, Sec, SecRounds, Frags, Smokes)) return;
	switch (Prim)
	{
	case EWeaponType::EWT_LMG:            OutMin = 900.f;  OutMax = 3000.f; break;
	case EWeaponType::EWT_ShotGun:        OutMin = 200.f;  OutMax = 650.f;  break;
	case EWeaponType::EWT_SMG:            OutMin = 300.f;  OutMax = 1300.f; break;
	case EWeaponType::EWT_Pistol:         OutMin = 300.f;  OutMax = 1200.f; break;
	case EWeaponType::EWT_SniperRifle:    OutMin = 1500.f; OutMax = 4000.f; break;
	case EWeaponType::EWT_Marksman:       OutMin = 1200.f; OutMax = 3500.f; break;
	case EWeaponType::EWT_RocketLuncher:  OutMin = 800.f;  OutMax = 2500.f; break;
	case EWeaponType::EWT_GranadeLuncher: OutMin = 700.f;  OutMax = 2200.f; break;
	default: break; // assault rifle keeps the component's PreferredMin/MaxRange
	}
}

// Finds a spot within [MinDist, MaxDist] that the threat has no line of sight to. Cover hint points first, then random
// reachable navmesh points. Cost = walking distance; spots nearer to the threat than the bot are rejected when asked.
bool UBotBrainComponent::FindCoverPoint(AShooterCharacter* Pawn, const FVector& ThreatLocation, float MinDist, float MaxDist, bool bMustBeFartherFromThreat, FVector& OutPos) const
{
	UWorld* World = GetWorld();
	if (World == nullptr || Pawn == nullptr) return false;
	const FVector My = Pawn->GetActorLocation();
	const float MyThreatDist = FVector::Dist(My, ThreatLocation);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BotCover), true, Pawn);
	const FVector ThreatEye = ThreatLocation + FVector(0.f, 0.f, 60.f);

	auto Acceptable = [&](const FVector& P) -> bool
	{
		const float D = FVector::Dist2D(My, P);
		if (D < MinDist || D > MaxDist) return false;
		if (bMustBeFartherFromThreat && FVector::Dist(P, ThreatLocation) < MyThreatDist + 150.f) return false;
		return World->LineTraceTestByChannel(ThreatEye, P + FVector(0.f, 0.f, 70.f), ECC_Visibility, Params);
	};

	float BestCost = TNumericLimits<float>::Max();
	bool bFound = false;
	for (const ABotHintPoint* Hint : ABotHintPoint::GetHintsOfType(this, EBotHintType::Cover, Pawn->GetTeam()))
	{
		if (Hint == nullptr) continue;
		const FVector P = Hint->GetActorLocation();
		if (!Acceptable(P)) continue;
		const float Cost = FVector::Dist2D(My, P) - FMath::Max(Hint->Weight, 0.f) * 50.f;
		if (Cost < BestCost)
		{
			BestCost = Cost;
			OutPos = P;
			bFound = true;
		}
	}
	if (!bFound)
	{
		UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		if (NavSys == nullptr) return false;
		for (int32 i = 0; i < 8; ++i)
		{
			FNavLocation Result;
			if (!NavSys->GetRandomReachablePointInRadius(My, MaxDist, Result)) continue;
			if (!Acceptable(Result.Location)) continue;
			const float Cost = FVector::Dist2D(My, Result.Location);
			if (Cost < BestCost)
			{
				BestCost = Cost;
				OutPos = Result.Location;
				bFound = true;
			}
		}
	}
	if (!bFound) return false;
	if (UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World))
	{
		FNavLocation Projected;
		if (NavSys->ProjectPointToNavigation(OutPos, Projected, FVector(250.f, 250.f, 400.f)))
		{
			OutPos = Projected.Location;
			return true;
		}
	}
	return false;
}

void UBotBrainComponent::EnterCover(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& Pos, bool bRetreat, const FVector& Threat, float Now)
{
	EnterState(EBotBrainState::Cover, Now);
	StopFiring(Pawn);
	bCoverRetreat = bRetreat;
	bCoverArrived = false;
	CoverPos = Pos;
	CoverThreat = Threat;
	CoverHoldTime = bRetreat ? 8.f : FMath::FRandRange(1.2f, 2.4f);
	if (!MoveTo(AI, Pos, 60.f))
	{
		EnterRoam(Now);
	}
}

void UBotBrainComponent::UpdateCover(AShooterCharacter* Pawn, AShooterAIController* AI, bool bHaveTarget, const FBotTargetMemory& Target, float Now)
{
	auto Leave = [&]()
	{
		Pawn->SetBotSprint(false);
		NextCoverTime = Now + 5.f;
		if (bCoverRetreat) NextRetreatTime = Now + 10.f;
		const bool bRecent = bHaveTarget && Now - Target.LastPerceivedTime < 8.f;
		if (bRecent && !Target.bCurrentlyVisible)
		{
			EnterChase(Target.LastKnownLocation, Now); // peek: walk back out toward where the enemy was
		}
		else
		{
			EnterRoam(Now);
		}
	};

	if (Now - StateEnterTime > 22.f) { Leave(); return; }

	if (!bCoverArrived)
	{
		if (!bHasMoveGoal && !MoveTo(AI, CoverPos, 60.f)) { Leave(); return; }
		Pawn->SetBotSprint(FVector::Dist2D(Pawn->GetActorLocation(), CoverPos) > 400.f);
		if (FVector::Dist2D(Pawn->GetActorLocation(), CoverPos) < 110.f || HasArrived(Pawn, AI, 150.f))
		{
			bCoverArrived = true;
			CoverArriveTime = Now;
			StopMoving(AI);
			Pawn->SetBotSprint(false);
			bBotCrouching = true;
			Pawn->Crouch();
		}
		return;
	}

	Pawn->SetBotSprint(false);
	UCombatComponent* Combat = Pawn->GetCombatComponent();
	int32 Mag = 0, Cap = 0, Carried = 0;
	bool bAuto = true, bSecUsable = false;
	const bool bHasWeapon = Combat && Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable);

	if (Target.bCurrentlyVisible && bHaveTarget && Target.Actor.IsValid())
	{
		// Seen from cover: shoot back (the controller already aims at it)
		AI->ClearLookOverride();
		UpdateFiring(Pawn, AI, Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f), Now);
	}
	else
	{
		StopFiring(Pawn);
		// Pre-aim the corner where the enemy was last seen
		const FVector Eye = Pawn->GetPawnViewLocation();
		const FVector Dir = (CoverThreat - Eye).GetSafeNormal2D();
		AI->SetLookOverride(Eye + Dir * 1000.f);
	}

	// Reload behind cover
	if (bHasWeapon && Carried > 0 && Cap > 0 && Mag * 10 < Cap * 7 && Now >= NextWeaponActionTime
		&& Pawn->GetCombatState() == ECombatState::ECS_Unoccupied)
	{
		NextWeaponActionTime = Now + 1.f;
		Combat->Reload();
	}

	const bool bAmmoOk = !bHasWeapon || Carried <= 0 || Mag * 10 >= Cap * 7;
	if (bCoverRetreat)
	{
		const float HealthFrac = Pawn->getMaxHealth() > 1.f ? Pawn->getHealth() / Pawn->getMaxHealth() : 1.f;
		if (HealthFrac >= 0.6f || Now - CoverArriveTime > 14.f) Leave();
	}
	else if (bAmmoOk && Now - CoverArriveTime >= CoverHoldTime)
	{
		Leave();
	}
}

bool UBotBrainComponent::TacticalEngageCheck(AShooterCharacter* Pawn, AShooterAIController* AI, const FBotTargetMemory& Target, float Now)
{
	const UBotAimComponent* Aim = AI->GetBotAim();
	AActor* Enemy = Target.Actor.Get();
	if (Aim == nullptr || Enemy == nullptr || Pawn->IsHoldingTheFlag()) return false;
	const FBotDifficultyPreset& Preset = Aim->GetPreset();
	const FVector Threat = Enemy->GetActorLocation();
	const float Distance = FVector::Dist(Pawn->GetActorLocation(), Threat);
	const float HealthFrac = Pawn->getMaxHealth() > 1.f ? Pawn->getHealth() / Pawn->getMaxHealth() : 1.f;

	// Retreat: too hurt to keep fighting in the open
	if (Now >= NextRetreatTime && HealthFrac < Preset.RetreatHealthFraction)
	{
		NextRetreatTime = Now + 3.f; // retry cooldown when nothing was found
		FVector Pos;
		if (FindCoverPoint(Pawn, Threat, 700.f, 2500.f, true, Pos))
		{
			EnterCover(Pawn, AI, Pos, true, Threat, Now);
			return State == EBotBrainState::Cover;
		}
	}

	// Duck into cover to reload or after taking a hit
	if (Now >= NextCoverTime && Distance > 350.f)
	{
		int32 Mag = 0, Cap = 0, Carried = 0;
		bool bAuto = true, bSecUsable = false;
		const bool bHasWeapon = Pawn->GetBotWeaponStatus(Mag, Cap, Carried, bAuto, bSecUsable);
		const bool bLowMag = bHasWeapon && Cap > 0 && Mag * 4 <= Cap && Carried > 0;
		const bool bJustHit = AI->GetLastDamageTime() > 0.f && Now - AI->GetLastDamageTime() < 0.6f;
		if (bLowMag || bJustHit)
		{
			NextCoverTime = Now + 4.f;
			if (FMath::FRand() <= Preset.CoverChance * (bLowMag ? 2.f : 1.f))
			{
				FVector Pos;
				if (FindCoverPoint(Pawn, Threat, 200.f, 1200.f, false, Pos))
				{
					EnterCover(Pawn, AI, Pos, false, Threat, Now);
					return State == EBotBrainState::Cover;
				}
			}
		}
	}

	// Flank a distant enemy: wide lateral moves for a few seconds
	if (Now >= NextFlankCheck)
	{
		NextFlankCheck = Now + 8.f;
		if (Distance > 900.f && Distance < 2800.f && FMath::FRand() <= Preset.FlankChance)
		{
			FlankUntil = Now + 6.f;
			NextStrafeTime = 0.f;
		}
	}
	return false;
}
