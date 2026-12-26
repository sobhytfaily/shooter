// Bot brain v1: roam / engage / chase / search state machine (T-0023).

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/AI/BotAimComponent.h"
#include "Shooter/AI/BotGround.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "NavigationSystem.h"
#include "Navigation/PathFollowingComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/CaptureTheFlagGameMode.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/HUD/MatchIntro.h"

namespace
{
	constexpr float ArriveRadius = 150.f;
	constexpr float LoseSightGrace = 0.5f;
	constexpr float ChaseTimeout = 10.f;
	constexpr float SearchTimeout = 25.f;
	constexpr float IdleInCombatLimit = 1.2f; // never stand still in the open for long while fighting
}

UBotBrainComponent::UBotBrainComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	PrimaryComponentTick.TickInterval = BrainTickInterval;
	SetIsReplicatedByDefault(false);
}

// ================== tick ==================

void UBotBrainComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SetComponentTickInterval(BrainTickInterval);

	AShooterAIController* AI = Cast<AShooterAIController>(GetOwner());
	UWorld* World = GetWorld();
	if (AI == nullptr || World == nullptr || !AI->HasAuthority()) return;

	AShooterCharacter* Pawn = Cast<AShooterCharacter>(AI->GetPawn());
	if (Pawn == nullptr || Pawn->IsElimed())
	{
		if (CachedPawn.IsValid())
		{
			StopFiring(CachedPawn.Get());
			LowerSights(CachedPawn.Get(), World->GetTimeSeconds());
			CachedPawn.Get()->SetBotSprint(false);
			GrenadePhase = EGrenadePhase::None;
			CachedPawn.Reset();
		}
		return;
	}
	const float Now = World->GetTimeSeconds();
	if (CachedPawn.Get() != Pawn)
	{
		ResetForPawn(Pawn, AI);
	}

	// Frozen (warm-up, cooldown): do nothing
	if (Pawn->getDisabledGameplay())
	{
		StopFiring(Pawn);
		LowerSights(Pawn, Now);
		Pawn->SetBotSprint(false);
		StopMoving(AI);
		return;
	}

	// On a ladder the link drives the climb and nobody can shoot: keep the plan until the feet are on a floor again.
	// Changing it on the rungs sent bots up and down the same ladder over and over.
	if (Pawn->bLinkClimb)
	{
		StopFiring(Pawn);
		LowerSights(Pawn, Now);
		Pawn->SetBotSprint(false);
		StateEnterTime += DeltaTime;
		StuckCount = 0;
		StuckSamplePos = Pawn->GetActorLocation();
		NextStuckSampleTime = Now + 1.f;
		HandledNoiseTime = AI->GetLastNoiseTime();   // old news at the end of the climb: it turned round at once and climbed back
		return;
	}

	NoteGround(Pawn, Now);

	FBotTargetMemory Target;
	const bool bHaveTarget = AI->GetBestTarget(Target) && Target.Actor.IsValid();
	const bool bVisible = bHaveTarget && Target.bCurrentlyVisible;

	if (LeaveLedge(Pawn, AI, bVisible, Target, Now)) return;

	// A flag carrier keeps running home: it never stops to fight, chase or fetch (it still shoots from Roam)
	const bool bUrgent = bSearchMatch && IsBombUrgent(Pawn);
	const bool bCarrier = bCtfMatch && Pawn->IsHoldingTheFlag();
	if (bCarrier && State != EBotBrainState::Roam)
	{
		EnterRoam(Now);
	}

	// ---- Transitions ----
	if (bCarrier)
	{
		// stay in Roam
	}
	else if (bVisible)
	{
		LastVisibleTime = Now;
		LastTargetLocation = Target.LastKnownLocation;
		if (State != EBotBrainState::Engage && State != EBotBrainState::Cover && !(State == EBotBrainState::Fetch && IsFetchCommitted(Pawn)))
		{
			EnterEngage(Now);
		}
	}
	else if (State == EBotBrainState::Engage && Now - LastVisibleTime > LoseSightGrace)
	{
		if (bUrgent) EnterRoam(Now); else if (bGuarding) StayOnGuard(LastTargetLocation, Now); else EnterChase(bHaveTarget ? Target.LastKnownLocation : LastTargetLocation, Now);
	}
	else if (bUrgent && !bVisible && (State == EBotBrainState::Chase || State == EBotBrainState::Search || State == EBotBrainState::Fetch)) EnterRoam(Now);

	// Interrupts: being shot, hearing combat
	if (AI->GetLastDamageTime() > HandledDamageTime)
	{
		HandledDamageTime = AI->GetLastDamageTime();
		if (!bCarrier && (State == EBotBrainState::Roam || State == EBotBrainState::Search || (State == EBotBrainState::Fetch && !IsFetchCommitted(Pawn))))
		{
			if (bGuarding || bUrgent) StayOnGuard(AI->GetLastDamageLocation(), Now); else EnterChase(AI->GetLastDamageLocation(), Now);
		}
	}
	if (AI->GetLastNoiseTime() > HandledNoiseTime)
	{
		HandledNoiseTime = AI->GetLastNoiseTime();
		HeardAt = AI->GetLastNoiseLocation();
		HeardTime = Now;
		const bool bFarOff = bSearchMatch && FVector::Dist(AI->GetLastNoiseLocation(), Pawn->GetActorLocation()) > 2200.f;   // one's place matters more
		if (!bCarrier && !bUrgent && !bFarOff && State == EBotBrainState::Roam && Now >= NoiseCooldownEnd)
		{
			NoiseCooldownEnd = Now + 4.f;
			// A shot is heard over half the map: all of them ran there straight through its middle. A few still do, the others come round their own side
			if (bGuarding) StayOnGuard(AI->GetLastNoiseLocation(), Now);
			else
			{
				EnterChase(HeardAt, Now, !IsWorthGoing(Pawn, HeardAt, 2));
			}
		}
	}

	// ---- State update ----
	switch (State)
	{
	case EBotBrainState::Roam:
		UpdateRoam(Pawn, AI, Now);
		break;
	case EBotBrainState::Engage:
		UpdateEngage(Pawn, AI, Target, Now);
		break;
	case EBotBrainState::Chase:
		UpdateChase(Pawn, AI, bHaveTarget, Target, Now);
		break;
	case EBotBrainState::Search:
		UpdateSearch(Pawn, AI, Now);
		break;
	case EBotBrainState::Fetch:
		UpdateFetch(Pawn, AI, Now);
		if (State == EBotBrainState::Fetch && bVisible && GrenadePhase == EGrenadePhase::None)
		{
			// Shoot on the way
			Pawn->SetBotSprint(false);
			UpdateFiring(Pawn, AI, Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f), Now);
		}
		else if (!bVisible) StopFiring(Pawn);
		break;
	case EBotBrainState::Cover:
		UpdateCover(Pawn, AI, bHaveTarget, Target, Now);
		break;
	}

	if (State != EBotBrainState::Engage)
	{
		LastEngageRange = -1.f;
	}
	UpdateGrenades(Pawn, AI, Now);
	UpdateWeapon(Pawn, State == EBotBrainState::Engage, Now);
	UpdateSights(Pawn, AI, bHaveTarget, Target, Now);   // last: a reload, a swap or a throw that has just begun takes them down
	CheckStuck(Pawn, AI, Now);
}

void UBotBrainComponent::ResetForPawn(AShooterCharacter* NewPawn, AShooterAIController* AI)
{
	CachedPawn = NewPawn;
	const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	State = EBotBrainState::Roam;
	StateEnterTime = Now;
	bHasMoveGoal = false;
	bRoamDwelling = false;
	bHoldingFire = false;
	StuckCount = 0;
	StuckSamplePos = NewPawn->GetActorLocation();
	NextStuckSampleTime = Now + 1.f;
	LastMovingTime = Now;
	LastVisibleTime = -1000.f;
	GrenadePhase = EGrenadePhase::None;
	bBotCrouching = false;
	SightsGun.Reset();
	SightsFor = 0;
	bWantsSights = false;
	SightsRestUntil = 0.f;
	NextRetreatTime = 0.f;
	NextCoverTime = Now + 3.f;
	FlankUntil = 0.f;
	FetchTarget.Reset();
	bHasTeamGoal = false;
	bTeamDwelling = false;
	NextTeamEvalTime = 0.f;
	// Another life, another way
	SideUntil = 0.f;
	LedgeUntil = 0.f;
	SearchGroup = INDEX_NONE;
	bPassedVia = false;
	LedgeCount = 0;
	NextGroundLook = 0.f;
	BeenAt.Reset();
	bLongWay = bWayRound = false;
	WayTo = FVector::ZeroVector;
	bTeamsMatch = GetWorld() && Cast<ATeamsGameMode>(GetWorld()->GetAuthGameMode()) != nullptr;
	bHurtsMates = bTeamsMatch && Cast<ATeamsGameMode>(GetWorld()->GetAuthGameMode())->FriendlyDamage > 0.f;
	bSearchMatch = GetWorld() && Cast<ASearchGameMode>(GetWorld()->GetAuthGameMode()) != nullptr;
	SearchHoldUntil = 0.f;
	SearchThrowUntil = 0.f;
	SearchNoticedUntil = 0.f;
	bGuarding = false;
	SearchWatch = FVector::ZeroVector;
	bCtfMatch = GetWorld() && Cast<ACaptureTheFlagGameMode>(GetWorld()->GetAuthGameMode()) != nullptr;
	LastEngageRange = -1.f;
	NextItemScanTime = Now + FMath::FRandRange(3.f, 8.f); // let the spawn weapon settle, spread the bots' scans
	NextGrenadeCheckTime = Now + FMath::FRandRange(3.f, 6.f);
	HandledNoiseTime = AI->GetLastNoiseTime();
	HandledDamageTime = AI->GetLastDamageTime();
	AI->ClearLookOverride();
}

// ================== state entry ==================

void UBotBrainComponent::EnterState(EBotBrainState NewState, float Now)
{
	if (bBotCrouching && NewState != EBotBrainState::Cover)
	{
		bBotCrouching = false;
		if (AShooterCharacter* Crouched = CachedPawn.Get()) Crouched->UnCrouch();
	}
	if (NewState != EBotBrainState::Roam && CachedPawn.IsValid()) CachedPawn->SetUsingBomb(false);   // hands back on the gun
	State = NewState;
	StateEnterTime = Now;
	bHasMoveGoal = false;
	StuckCount = 0;
	if (AShooterAIController* AI = Cast<AShooterAIController>(GetOwner()))
	{
		AI->ClearLookOverride();
	}
}

void UBotBrainComponent::EnterRoam(float Now)
{
	EnterState(EBotBrainState::Roam, Now);
	bRoamDwelling = false;
	StopFiring(CachedPawn.Get());
}

void UBotBrainComponent::EnterEngage(float Now)
{
	EnterState(EBotBrainState::Engage, Now);
	NextStrafeTime = 0.f;
	StrafeSign = FMath::RandBool() ? 1.f : -1.f;
	LastMovingTime = Now;
	PauseEndTime = Now + FMath::FRandRange(0.05f, 0.25f); // tiny reaction delay
}

void UBotBrainComponent::EnterChase(const FVector& Goal, float Now, bool bRound)
{
	bChaseRound = bRound && BotSplit::IsOn();
	bLongWay = bChaseRound;
	bWayRound = false;
	WayTo = FVector::ZeroVector;
	EnterState(EBotBrainState::Chase, Now);
	StopFiring(CachedPawn.Get());
	ChaseGoal = Goal;
	ChaseStartTime = Now;
}

FString UBotBrainComponent::Describe() const
{
	return FString::Printf(TEXT("%s%s%s%s"), *UEnum::GetValueAsString(State).RightChop(17), bGuarding ? TEXT(" guard") : TEXT(""), State == EBotBrainState::Roam ? bTeamDwelling ? TEXT(" stands") : TEXT(" walks") : TEXT(""),
		CachedPawn.IsValid() && CachedPawn->IsAimingConst() ? TEXT(" aims") : TEXT(""));
}

void UBotBrainComponent::StayOnGuard(const FVector& LookAt, float Now)
{
	if (State != EBotBrainState::Roam) EnterRoam(Now);
	SearchNoticed = LookAt;
	SearchNoticedUntil = Now + FMath::FRandRange(3.f, 5.f);
}

void UBotBrainComponent::EnterSearch(const FVector& Center, float Now)
{
	if (bSearchMatch) { EnterRoam(Now); return; }   // the round has a clock: back to the objective
	EnterState(EBotBrainState::Search, Now);
	StopFiring(CachedPawn.Get());
	SearchPoints.Reset();
	SearchIndex = 0;
	bSearchDwelling = false;
	// A look round, not a camp: with everybody searching where the shots are the middle was always full
	if (CachedPawn.IsValid() && !IsWorthGoing(CachedPawn.Get(), Center, 2, true)) { EnterRoam(Now); return; }
	const int32 NumPoints = BotSplit::IsOn() ? FMath::RandRange(2, 3) : FMath::RandRange(3, 5);
	for (int32 i = 0; i < NumPoints; ++i)
	{
		FVector P;
		if (RandomNavPoint(Center, 1200.f, P))
		{
			SearchPoints.Add(P);
		}
	}
	if (SearchPoints.Num() == 0)
	{
		EnterRoam(Now);
	}
}

// ================== state updates ==================

void UBotBrainComponent::UpdateRoam(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	if (Now >= NextItemScanTime && !(bSearchMatch && (Pawn->IsUsingBomb() || IsBombUrgent(Pawn))))
	{
		NextItemScanTime = Now + FMath::FRandRange(1.5f, 2.5f);
		if (bSearchMatch ? TryStartFetch(Pawn, AI, Now, 900.f) : TryStartFetch(Pawn, AI, Now))
		{
			return;
		}
	}
	if (bTeamsMatch && UpdateTeamObjective(Pawn, AI, Now))
	{
		return;
	}
	if (bRoamDwelling)
	{
		Pawn->SetBotSprint(false);
		AI->SetLookOverride(Pawn->GetPawnViewLocation() + RoamLookDir.RotateAngleAxis(bOnLookout ? FMath::Sin(Now * 0.45f) * 50.f : 0.f, FVector::UpVector) * 1000.f);
		if (Now >= RoamDwellEnd)
		{
			bRoamDwelling = false;
			bHasMoveGoal = false;
			AI->ClearLookOverride();
		}
		return;
	}

	if (!bHasMoveGoal)
	{
		FVector Goal, LookDir;
		if (!PickRoamGoal(Pawn, Goal, LookDir) || !MoveTo(AI, Goal, 80.f))
		{
			// Nothing reachable right now: wait a moment and try again
			bRoamDwelling = true;
			RoamDwellEnd = Now + 0.5f;
			RoamLookDir = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
			return;
		}
		RoamLookDir = LookDir;
	}

	const FVector ToGoal = MoveGoal - Pawn->GetActorLocation();
	Pawn->SetBotSprint(ToGoal.Size2D() > 600.f);
	if (HasArrived(Pawn, AI, ArriveRadius))
	{
		bRoamDwelling = true;
		if (BotSplit::IsOn())
		{
			// Mostly straight on to the next place, now and then a short look round
			if (!bOnLookout && FMath::FRand() < 0.6f) { bRoamDwelling = false; bHasMoveGoal = false; return; }
			RoamDwellEnd = Now + (bOnLookout ? FMath::FRandRange(6.f, 12.f) : FMath::FRandRange(0.5f, 1.5f));
		}
		else RoamDwellEnd = Now + (bOnLookout ? FMath::FRandRange(10.f, 20.f) : FMath::FRandRange(1.f, 3.f));
		StopMoving(AI);
	}
}

void UBotBrainComponent::UpdateEngage(AShooterCharacter* Pawn, AShooterAIController* AI, const FBotTargetMemory& Target, float Now)
{
	Pawn->SetBotSprint(false);
	AActor* Enemy = Target.Actor.Get();
	if (Enemy == nullptr) return;
	const FVector EnemyLocation = Enemy->GetActorLocation();
	LastEngageRange = FVector::Dist(Pawn->GetActorLocation(), EnemyLocation);
	if (TacticalEngageCheck(Pawn, AI, Target, Now))
	{
		return;
	}
	if (Now >= NextCombatItemScanTime)
	{
		NextCombatItemScanTime = Now + 2.f;
		EWeaponType P1, S1; bool bSec1 = false; int32 R1 = 0, F1 = 0, Sm1 = 0;
		const bool bOneGun = Pawn->GetBotLoadout(P1, bSec1, S1, R1, F1, Sm1) && !bSec1;
		int32 Mag1 = 0, Cap1 = 0, Carried1 = 0; bool bAuto1 = true, bSecUsable1 = false;
		Pawn->GetBotWeaponStatus(Mag1, Cap1, Carried1, bAuto1, bSecUsable1);
		const bool bDry = Mag1 + Carried1 <= 0 && !bSecUsable1;   // nothing to shoot with: go anywhere for a gun or ammo
		// Never turn away from somebody close by to pick something up
		const float GrabRadius = bDry ? 100000.f : (LastEngageRange < 900.f ? 0.f : (IsUnderArmed(Pawn) ? 1200.f : (bOneGun ? 700.f : 0.f)));
		if (GrabRadius > 0.f && TryStartFetch(Pawn, AI, Now, GrabRadius))
		{
			return;
		}
	}
	if (bBotCrouching && Now > CrouchUntil)
	{
		bBotCrouching = false;
		Pawn->UnCrouch();
	}

	if (Pawn->GetVelocity().SizeSquared2D() > 50.f * 50.f)
	{
		LastMovingTime = Now;
	}
	// In the scope they stand still. What sends them on is the shot
	const bool bInScope = IsHoldingScope(Pawn, Now);
	if (bInScope)
	{
		if (bHasMoveGoal) StopMoving(AI);
		LastMovingTime = Now;
	}
	const bool bIdleTooLong = Now - LastMovingTime > IdleInCombatLimit;
	if (!bInScope && (Now >= NextStrafeTime || bIdleTooLong))
	{
		PickStrafeDestination(Pawn, AI, EnemyLocation, Now);
		if (bIdleTooLong)
		{
			LastMovingTime = Now;
		}
	}

	if (GrenadePhase == EGrenadePhase::None)
	{
		UpdateFiring(Pawn, AI, EnemyLocation + FVector(0.f, 0.f, 40.f), Now);
	}
	else
	{
		StopFiring(Pawn);
	}
}

void UBotBrainComponent::UpdateChase(AShooterCharacter* Pawn, AShooterAIController* AI, bool bHaveTarget, const FBotTargetMemory& Target, float Now)
{
	// New information about the enemy (heard again, hit again) re-aims the chase
	if (bHaveTarget && Target.LastPerceivedTime > ChaseStartTime && FVector::DistSquared(Target.LastKnownLocation, ChaseGoal) > 300.f * 300.f)
	{
		ChaseGoal = Target.LastKnownLocation;
		ChaseStartTime = Now;
		bHasMoveGoal = false;
	}

	if (TryOpportunisticFetch(Pawn, AI, Now))
	{
		return;
	}

	if (!bHasMoveGoal)
	{
		FVector Dest;
		if (!ProjectToNav(ChaseGoal, Dest) || !MoveTo(AI, bChaseRound ? NextOnWay(Pawn, Dest) : Dest, 100.f))
		{
			EnterSearch(Pawn->GetActorLocation(), Now);
			return;
		}
	}

	const float DistToGoal = FVector::Dist2D(Pawn->GetActorLocation(), MoveGoal);
	Pawn->SetBotSprint(DistToGoal > 500.f);
	if (bWayRound && (DistToGoal < 400.f || HasArrived(Pawn, AI, ArriveRadius)))
	{
		// Round the side: from here straight to it
		bWayRound = false;
		bHasMoveGoal = false;
		return;
	}
	if (HasArrived(Pawn, AI, ArriveRadius) || Now - StateEnterTime > ChaseTimeout * (bChaseRound ? 2.f : 1.f))
	{
		Pawn->SetBotSprint(false);
		EnterSearch(MoveGoal, Now);
	}
}

void UBotBrainComponent::UpdateSearch(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	Pawn->SetBotSprint(false);
	if (TryOpportunisticFetch(Pawn, AI, Now))
	{
		return;
	}
	if (SearchIndex >= SearchPoints.Num() || Now - StateEnterTime > SearchTimeout)
	{
		EnterRoam(Now);
		return;
	}

	if (bSearchDwelling)
	{
		// Sweep the view left to right while standing at the point
		const float Duration = FMath::Max(SearchDwellEnd - SearchDwellStart, 0.1f);
		const float Alpha = FMath::Clamp((Now - SearchDwellStart) / Duration, 0.f, 1.f);
		const FRotator Look(0.f, SearchBaseYaw - 70.f + Alpha * 140.f, 0.f);
		AI->SetLookOverride(Pawn->GetPawnViewLocation() + Look.Vector() * 1000.f);
		if (Now >= SearchDwellEnd)
		{
			bSearchDwelling = false;
			bHasMoveGoal = false;
			++SearchIndex;
			AI->ClearLookOverride();
		}
		return;
	}

	if (!bHasMoveGoal)
	{
		if (!MoveTo(AI, SearchPoints[SearchIndex], 80.f))
		{
			++SearchIndex;
			return;
		}
	}
	if (HasArrived(Pawn, AI, ArriveRadius))
	{
		StopMoving(AI);
		bSearchDwelling = true;
		SearchDwellStart = Now;
		SearchDwellEnd = Now + FMath::FRandRange(1.f, 1.8f);
		SearchBaseYaw = AI->GetControlRotation().Yaw;
	}
}

// ================== combat ==================

void UBotBrainComponent::StopFiring(AShooterCharacter* Pawn)
{
	if (!bHoldingFire || Pawn == nullptr)
	{
		bHoldingFire = false;
		return;
	}
	bHoldingFire = false;
	if (UCombatComponent* Combat = Pawn->GetCombatComponent())
	{
		Combat->FireButtonPressed(false);
	}
}

void UBotBrainComponent::UpdateFiring(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& TargetLocation, float Now)
{
	UCombatComponent* Combat = Pawn->GetCombatComponent();
	int32 Mag = 0, Capacity = 0, Carried = 0;
	bool bAutomatic = true, bSecondaryUsable = false;
	if (Combat == nullptr || !Pawn->GetBotWeaponStatus(Mag, Capacity, Carried, bAutomatic, bSecondaryUsable)
		|| Mag <= 0 || Pawn->IsSprinting() || Pawn->GetCombatState() != ECombatState::ECS_Unoccupied)
	{
		StopFiring(Pawn);
		return;
	}

	const FVector Eye = Pawn->GetPawnViewLocation();
	const FVector ToTarget = TargetLocation - Eye;
	const float Distance = ToTarget.Size();
	// The control rotation points at the (error-offset) aim point, so allow the current aim error on top of the base cone
	const UBotAimComponent* Aim = AI->GetBotAim();
	const FBotDifficultyPreset Preset = Aim ? Aim->GetPreset() : FBotDifficultyPreset();
	const float ToleranceDeg = (Distance < 500.f ? 20.f : 10.f) + (Aim ? Aim->GetErrorDegrees() : 0.f);
	// Nobody is shot while the opening still dives down to them
	const AShooterGameMode* Mode = GetWorld()->GetAuthGameMode<AShooterGameMode>();
	const bool bOpening = Mode && Mode->MatchTime - Mode->GetCountdownTime() < AMatchIntroCamera::DiveSeconds + 0.5f;
	// Nor while fresh from the spawn, when nobody can hurt it: a magazine for nothing
	FBotTargetMemory Before;
	const AShooterCharacter* Fresh = AI->GetBestTarget(Before) ? Cast<AShooterCharacter>(Before.Actor.Get()) : nullptr;
	const bool bShielded = Fresh && Fresh->GetSpawnProtectionLeft() > 0.f;
	const bool bReacted = !bOpening && !bShielded && (Aim == nullptr || Aim->IsReadyToFire());
	const bool bAligned = bReacted && Distance > 1.f && Distance < MaxFireRange
		&& FVector::DotProduct(ToTarget / Distance, AI->GetControlRotation().Vector()) >= FMath::Cos(FMath::DegreesToRadians(FMath::Min(ToleranceDeg, 60.f)))
		&& !(bTeamsMatch && IsAllyInLineOfFire(Pawn, AI, TargetLocation)); // never shoot through a teammate

	// Through the sights far off: short bursts with a look in between, not the whole magazine in one go. Aimed shots hit two to three times
	// as often as those from the hip, so they fire about a third as many: aiming is meant to look right, not to make them much deadlier (measured with bot.Stats)
	const float Careful = Pawn->IsAimingConst() ? FMath::SmoothStep(400.f, 1200.f, Distance) : 0.f;
	const bool bSteady = AreSightsReady(Pawn, Distance, Now) && (Aim == nullptr || !Pawn->IsScoped() || Aim->IsReadyForScope());
	if (bAutomatic)
	{
		if (bHoldingFire)
		{
			if (!bAligned || Now >= BurstEndTime)
			{
				StopFiring(Pawn);
				PauseEndTime = Now + FMath::FRandRange(Preset.PauseMin, FMath::Max(Preset.PauseMin, Preset.PauseMax)) + 0.95f * Careful;
			}
		}
		else if (bAligned && bSteady && Now >= PauseEndTime)
		{
			bHoldingFire = true;
			BurstEndTime = Now + FMath::FRandRange(Preset.BurstMin, FMath::Max(Preset.BurstMin, Preset.BurstMax)) * FMath::Lerp(1.f, 0.4f, Careful);
			Combat->FireButtonPressed(true);
		}
	}
	else if (bAligned && bSteady && Now >= PauseEndTime)
	{
		// Semi-auto: a press-release per shot; the weapon's own fire delay gates the rate
		Combat->FireButtonPressed(true);
		Combat->FireButtonPressed(false);
		if (Careful > 0.f) PauseEndTime = Now + FMath::FRandRange(0.3f, 0.5f) * Careful;
	}
}

void UBotBrainComponent::UpdateWeapon(AShooterCharacter* Pawn, bool bEngaging, float Now)
{
	if (Now < NextWeaponActionTime || Pawn->GetCombatState() != ECombatState::ECS_Unoccupied) return;
	UCombatComponent* Combat = Pawn->GetCombatComponent();
	int32 Mag = 0, Capacity = 0, Carried = 0;
	bool bAutomatic = true, bSecondaryUsable = false;
	if (Combat == nullptr || !Pawn->GetBotWeaponStatus(Mag, Capacity, Carried, bAutomatic, bSecondaryUsable)) return;

	if (Mag <= 0)
	{
		StopFiring(Pawn);
		NextWeaponActionTime = Now + 0.6f;
		if (Carried <= 0 && bSecondaryUsable)
		{
			Pawn->BotSwapWeapon();
		}
		else if (Carried > 0)
		{
			Combat->Reload();
		}
	}
	else if (!bEngaging && Carried > 0 && Capacity > 0 && Mag * 2 < Capacity)
	{
		// Calm moment and the magazine is under half: top it up
		NextWeaponActionTime = Now + 1.f;
		Combat->Reload();
	}
	else if (GrenadePhase == EGrenadePhase::None && ChooseWeaponForRange(Pawn, bEngaging, Now))
	{
		NextWeaponActionTime = Now + 2.f;
	}
}

// ================== stuck handling ==================

void UBotBrainComponent::CheckStuck(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	if (Now < NextStuckSampleTime) return;
	NextStuckSampleTime = Now + 1.f;
	const FVector Pos = Pawn->GetActorLocation();
	// Engage is excluded: arriving at a strafe point and waiting is normal (it has its own idle limit)
	const bool bShouldBeMoving = bHasMoveGoal && State != EBotBrainState::Engage && !bRoamDwelling && !bSearchDwelling;
	if (bShouldBeMoving && FVector::DistSquared(Pos, StuckSamplePos) < 50.f * 50.f)
	{
		++StuckCount;
		if (StuckCount >= 2)
		{
			OnStuck(Pawn, AI, Now);
		}
	}
	else
	{
		StuckCount = 0;
	}
	StuckSamplePos = Pos;
}

void UBotBrainComponent::OnStuck(AShooterCharacter* Pawn, AShooterAIController* AI, float Now)
{
	UE_LOG(LogTemp, Log, TEXT("[BotStuck] %s at %s goal %s %s count %d"), *Pawn->GetName(), *Pawn->GetActorLocation().ToCompactString(),
		*MoveGoal.ToCompactString(), *Describe(), StuckCount);
	if (ACharacter* AsCharacter = Cast<ACharacter>(Pawn))
	{
		AsCharacter->Jump();
	}
	bHasMoveGoal = false;
	switch (State)
	{
	case EBotBrainState::Roam:
		bRoamDwelling = false;
		break;
	case EBotBrainState::Chase:
		EnterSearch(Pawn->GetActorLocation(), Now);
		break;
	case EBotBrainState::Search:
		++SearchIndex;
		break;
	case EBotBrainState::Engage:
		NextStrafeTime = 0.f;
		break;
	case EBotBrainState::Cover:
		EnterRoam(Now);
		break;
	case EBotBrainState::Fetch:
		if (AActor* Item = FetchTarget.Get())
		{
			FetchBlacklist.Add(Item, Now + 30.f);
		}
		EnterRoam(Now);
		break;
	}
	if (StuckCount >= 4)
	{
		// Still wedged: head for a random point nearby
		FVector P;
		if (RandomNavPoint(Pawn->GetActorLocation(), 1500.f, P))
		{
			MoveTo(AI, P, 80.f);
		}
		StuckCount = 0;
	}
}

// ================== movement helpers ==================

bool UBotBrainComponent::MoveTo(AShooterAIController* AI, const FVector& Dest, float Acceptance)
{
	if (AI == nullptr) return false;
	// On a ladder the link drives the climb: a new move now made bots strafe through the air at the top
	if (const AShooterCharacter* Climber = Cast<AShooterCharacter>(AI->GetPawn()); Climber && Climber->bLinkClimb) return false;
	const EPathFollowingRequestResult::Type Result = AI->MoveToLocation(Dest, Acceptance, true, true, false, true);
	if (Result == EPathFollowingRequestResult::Failed)
	{
		bHasMoveGoal = false;
		return false;
	}
	MoveGoal = Dest;
	bHasMoveGoal = true;
	return true;
}

bool UBotBrainComponent::HasArrived(const AShooterCharacter* Pawn, const AShooterAIController* AI, float Radius) const
{
	if (!bHasMoveGoal) return false;
	// The foot of a ladder is not the deck above it
	const FVector Here = Pawn->GetActorLocation();
	if (FVector::Dist2D(Here, MoveGoal) < Radius && FMath::Abs(Here.Z - MoveGoal.Z) < 250.f) return true;
	return AI->GetMoveStatus() == EPathFollowingStatus::Idle;
}

void UBotBrainComponent::StopMoving(AShooterAIController* AI)
{
	const AShooterCharacter* Climber = AI ? Cast<AShooterCharacter>(AI->GetPawn()) : nullptr;
	if (AI && !(Climber && Climber->bLinkClimb))
	{
		AI->StopMovement();
	}
	bHasMoveGoal = false;
}

bool UBotBrainComponent::RandomNavPoint(const FVector& Origin, float Radius, FVector& Out) const
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (NavSys == nullptr) return false;
	FNavLocation Result;
	if (NavSys->GetRandomReachablePointInRadius(Origin, Radius, Result))
	{
		Out = Result.Location;
		return true;
	}
	return false;
}

bool UBotBrainComponent::ProjectToNav(const FVector& Point, FVector& Out) const
{
	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (NavSys == nullptr) return false;
	FNavLocation Result;
	// The floor of this storey first: close to a wall the engine would otherwise take the floor above or the roof
	if (NavSys->ProjectPointToNavigation(Point, Result, FVector(250.f, 250.f, 160.f)) ||
		NavSys->ProjectPointToNavigation(Point, Result, FVector(250.f, 250.f, 400.f)))
	{
		Out = Result.Location;
		return true;
	}
	return false;
}

bool UBotBrainComponent::PickRoamGoal(AShooterCharacter* Pawn, FVector& OutGoal, FVector& OutLookDir)
{
	const FVector MyLocation = Pawn->GetActorLocation();
	OutLookDir = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();

	// Now and then up a ladder, to look around from there for a while
	bOnLookout = !bSearchMatch && FMath::FRand() < 0.16f && PickLookout(Pawn, MyLocation, 6000.f, OutGoal, OutLookDir);
	if (bOnLookout) return true;
	if (BotSplit::IsOn() && PickArea(Pawn, OutGoal, OutLookDir)) return true;

	// Mostly go to a hand-placed hint, sometimes just wander
	if (FMath::FRand() < 0.7f)
	{
		static const EBotHintType RoamTypes[] = { EBotHintType::PatrolPoint, EBotHintType::Overlook, EBotHintType::Cover,
			EBotHintType::SniperSpot, EBotHintType::Ambush, EBotHintType::FlagDefense };
		TArray<ABotHintPoint*> Candidates;
		float TotalWeight = 0.f;
		for (const EBotHintType Type : RoamTypes)
		{
			for (ABotHintPoint* Hint : ABotHintPoint::GetHintsOfType(this, Type, Pawn->GetTeam()))
			{
				if (Hint && FVector::DistSquared2D(Hint->GetActorLocation(), MyLocation) > 300.f * 300.f
					&& !(bTeamsMatch && IsAllyNear(Pawn, Cast<AShooterAIController>(GetOwner()), Hint->GetActorLocation(), 350.f))) // squad spread
				{
					Candidates.Add(Hint);
					TotalWeight += FMath::Max(Hint->Weight, 0.01f);
				}
			}
		}
		if (Candidates.Num() > 0)
		{
			float Roll = FMath::FRandRange(0.f, TotalWeight);
			for (ABotHintPoint* Hint : Candidates)
			{
				Roll -= FMath::Max(Hint->Weight, 0.01f);
				if (Roll <= 0.f || Hint == Candidates.Last())
				{
					FVector OnNav;
					if (ProjectToNav(Hint->GetActorLocation(), OnNav))
					{
						OutGoal = OnNav;
						OutLookDir = Hint->GetFacingDirection();
						return true;
					}
					break;
				}
			}
		}
	}

	return RandomNavPoint(MyLocation, 4000.f, OutGoal);
}

void UBotBrainComponent::PickStrafeDestination(AShooterCharacter* Pawn, AShooterAIController* AI, const FVector& TargetLocation, float Now)
{
	const FVector MyLocation = Pawn->GetActorLocation();
	FVector ToTarget = (TargetLocation - MyLocation);
	const float Distance = ToTarget.Size2D();
	ToTarget.Z = 0.f;
	ToTarget = ToTarget.GetSafeNormal();
	const FVector Right(ToTarget.Y, -ToTarget.X, 0.f);

	float MinRange = PreferredMinRange, MaxRange = PreferredMaxRange;
	GetPreferredRange(Pawn, MinRange, MaxRange); // per weapon: shotgun close, rifle mid, sniper far
	float Forward = FMath::FRandRange(-100.f, 150.f);
	if (Distance > MaxRange) Forward = 500.f;
	else if (Distance < MinRange) Forward = -400.f;
	if (bGuarding) Forward = FMath::FRandRange(-120.f, 60.f);
	if (Now < RetreatUntil) Forward = -450.f; // just threw a smoke: back off behind it

	NextStrafeTime = Now + FMath::FRandRange(0.8f, 1.6f);
	if (bGuarding && Distance > 900.f && FMath::FRand() < 0.45f && Now >= RetreatUntil)
	{
		// Down on one knee and steady, instead of dancing about
		bBotCrouching = true;
		CrouchUntil = NextStrafeTime;
		Pawn->Crouch();
		StopMoving(AI);
		return;
	}
	const bool bFlanking = Now < FlankUntil;
	if (!bFlanking && FMath::FRand() < 0.6f)
	{
		StrafeSign = -StrafeSign;
	}
	if (bFlanking)
	{
		Forward = FMath::Max(Forward, 150.f); // circle in while going around
	}
	else if (Distance > 1500.f && !bBotCrouching && FMath::FRand() < 0.2f)
	{
		// Crouch-peek at long range: smaller target, steadier shot
		bBotCrouching = true;
		CrouchUntil = Now + 1.5f;
		Pawn->Crouch();
	}
	else if (Distance < 700.f && FMath::FRand() < 0.06f && Pawn->GetCharacterMovement() && Pawn->GetCharacterMovement()->IsMovingOnGround())
	{
		Cast<ACharacter>(Pawn)->Jump();
	}

	for (int32 Attempt = 0; Attempt < 2; ++Attempt)
	{
		const float Lateral = bFlanking ? FMath::FRandRange(700.f, 1100.f) : bGuarding ? FMath::FRandRange(120.f, 280.f) : FMath::FRandRange(250.f, 450.f);
		const FVector Wanted = MyLocation + Right * StrafeSign * Lateral + ToTarget * Forward;
		FVector OnNav;
		if (ProjectToNav(Wanted, OnNav) && MoveTo(AI, OnNav, 40.f))
		{
			return;
		}
		StrafeSign = -StrafeSign; // blocked on this side
	}

	FVector Fallback;
	if (RandomNavPoint(MyLocation, 500.f, Fallback))
	{
		MoveTo(AI, Fallback, 40.f);
	}
}
