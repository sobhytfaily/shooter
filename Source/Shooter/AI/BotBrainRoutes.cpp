// Bot brain: who goes where, so that they spread over the map instead of meeting in its middle. Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationSystem.h"
#include "Shooter/AI/BotGround.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterGameMode.h"

const UBotBrainComponent* UBotBrainComponent::BrainOf(const AShooterCharacter* Who)
{
	const AShooterAIController* AI = Who && !Who->IsElimed() ? Cast<AShooterAIController>(Who->GetController()) : nullptr;
	return AI ? AI->GetBotBrain() : nullptr;
}

void UBotBrainComponent::DrawSide(AShooterCharacter* Pawn, float Now)
{
	// Left, right or through the middle: what the fewest of the team have, and not the same again
	float Best = 1.e9f, Drawn = 0.f;
	for (const float Each : { -0.67f, 0.f, 0.67f })
	{
		float Cost = FMath::FRand() * 0.9f + (Each == 0.f ? 0.4f : 0.f) + (bHasSide && Each == Side ? 1.5f : 0.f);
		for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetSoldiers(GetWorld(), Now))
		{
			const UBotBrainComponent* Other = Weak.Get() != Pawn ? BrainOf(Weak.Get()) : nullptr;
			if (Other && Other->bHasSide && Other->Side == Each && (!bTeamsMatch || Weak->GetTeam() == Pawn->GetTeam())) Cost += bTeamsMatch ? 1.f : 0.4f;
		}
		if (Cost < Best) { Best = Cost; Drawn = Each; }
	}
	Side = Drawn;
	bHasSide = true;
	SideUntil = Now + FMath::FRandRange(35.f, 60.f);
}

void UBotBrainComponent::NoteGround(AShooterCharacter* Pawn, float Now)
{
	if (Now < NextGroundLook) return;
	NextGroundLook = Now + 0.5f;
	FBotGround& Ground = FBotGround::Get(GetWorld(), Pawn->GetActorLocation());
	const int32 Here = Ground.Find(Pawn->GetActorLocation());
	if (Here == INDEX_NONE) return;
	BeenAt.FindOrAdd(Here) = Now;
	if (const int32 Team = (int32)Pawn->GetTeam(); Team < 2) Ground.Areas[Here].Seen[Team] = Now;
}

bool UBotBrainComponent::LeaveLedge(AShooterCharacter* Pawn, AShooterAIController* AI, bool bVisible, const FBotTargetMemory& Target, float Now)
{
	if (Now >= NextLedgeLook)
	{
		NextLedgeLook = Now + 0.5f;
		const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
		const UCharacterMovementComponent* Move = Pawn->GetCharacterMovement();
		FNavLocation On;
		// Every move from here fails, so a bot stood there for minutes. Some went on top of a ladder's rail this way
		const bool bOff = Nav && Move && Move->IsMovingOnGround() && Pawn->GetVelocity().SizeSquared2D() < FMath::Square(60.f) && !Nav->ProjectPointToNavigation(AI->GetNavAgentLocation(), On, INVALID_NAVEXTENT);
		LedgeCount = bOff ? LedgeCount + 1 : 0;
		if (LedgeCount >= 3)
		{
			FVector Spot;
			if (Nav->ProjectPointToNavigation(AI->GetNavAgentLocation(), On, FVector(400.f, 400.f, 500.f)))
			{
				// Another way each time, in case something stands in this one
				if (LedgeCount == 3 || !RandomNavPoint(On.Location, 350.f, Spot)) Spot = On.Location;
				UE_LOG(LogTemp, Log, TEXT("[BotStuck] %s off the ground to walk on at %s: straight to %s"), *Pawn->GetName(), *Pawn->GetActorLocation().ToCompactString(), *Spot.ToCompactString());
				if (bBotCrouching) { bBotCrouching = false; Pawn->UnCrouch(); }
				AI->MoveToLocation(Spot, 20.f, false, false, false, false);
				if (LedgeCount > 4) static_cast<ACharacter*>(Pawn)->Jump();
				LedgeUntil = Now + 1.4f;
				NextLedgeLook = Now + 1.5f;
			}
		}
	}
	if (Now >= LedgeUntil) return false;
	bHasMoveGoal = false;
	Pawn->SetBotSprint(false);
	if (bVisible && GrenadePhase == EGrenadePhase::None) UpdateFiring(Pawn, AI, Target.Actor->GetActorLocation() + FVector(0.f, 0.f, 40.f), Now);
	else StopFiring(Pawn);
	return true;
}

bool UBotBrainComponent::PickArea(AShooterCharacter* Pawn, FVector& OutGoal, FVector& OutLookDir)
{
	UWorld* World = GetWorld();
	const float Now = World->GetTimeSeconds();
	const FVector My = Pawn->GetActorLocation();
	const FBotGround& Ground = FBotGround::Get(World, My);
	if (Ground.Areas.Num() < 6) return false;   // a room: nothing to divide
	if (!bHasSide || Now > SideUntil) DrawSide(Pawn, Now);

	const int32 Team = (int32)Pawn->GetTeam();
	const bool bTeam = bTeamsMatch && Team < 2;
	const AShooterGameMode* Mode = World->GetAuthGameMode<AShooterGameMode>();
	const bool bFromGreen = !bTeam || (Mode ? Mode->GetBaseOf(Pawn->GetTeam()) : Pawn->GetTeam()) == ETeam::ET_GreenTeam;
	const int32 Here = Ground.Find(My);
	int32 Best = INDEX_NONE;
	float Most = -1.e9f;
	for (int32 i = 0; i < Ground.Areas.Num(); ++i)
	{
		const FBotArea& Area = Ground.Areas[i];
		const float Far = FVector::Dist2D(My, Area.At);
		if (i == Here || Far < 900.f) continue;
		// Where nobody has looked for a while, own memory and the team's
		const float* Mine = BeenAt.Find(i);
		float Score = FMath::Min(Now - (Mine ? *Mine : -100.f), 60.f) / 60.f * 0.8f + (bTeam ? FMath::Min(Now - Area.Seen[Team], 40.f) / 40.f * 0.7f : 0.f);
		// One stretch at a time and on the own side: long ways lead through the middle again
		Score -= FMath::Abs(Far - 2800.f) / 4500.f + 0.65f * FMath::Abs(Area.Aside - Side);
		Score -= (Side == 0.f ? 0.f : 0.5f) * (1.f - FMath::SmoothStep(0.1f, 0.4f, Area.Middle));
		Score += (Area.bHigh ? 0.3f : 0.f) + (Area.Hints.Num() ? 0.15f : 0.f) + FMath::FRand() * 0.6f;
		// Towards the last fight there was
		if (Now - HeardTime < 40.f) Score += (1.2f - 0.02f * (Now - HeardTime)) * FMath::Clamp(1.f - (FVector::Dist2D(Area.At, HeardAt) - 1500.f) / 3000.f, 0.f, 1.f);
		// Spread over a big map two teams pass each other by: a little towards where the bots of the other side came through not long ago (never a player)
		if (bTeam && !bCtfMatch && !bSearchMatch) Score += (0.6f + 0.7f * FMath::SmoothStep(0.1f, 0.4f, Area.Middle)) * FMath::Clamp(1.f - (Now - Area.Seen[1 - Team]) / 25.f, 0.f, 1.f);
		if (bTeam) Score += 0.45f * FMath::Min(bFromGreen ? Area.Along : 1.f - Area.Along, 0.75f);
		for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetSoldiers(World, Now))
		{
			const AShooterCharacter* Mate = Weak.Get();
			if (Mate == nullptr || Mate == Pawn || Mate->IsElimed() || (bTeam && const_cast<AShooterCharacter*>(Mate)->GetTeam() != Pawn->GetTeam())) continue;
			const UBotBrainComponent* Other = BrainOf(Mate);
			const float Weight = bTeam ? 1.f : 0.4f;   // everybody for himself: they still have to meet
			if (Other && Other->bHasMoveGoal && FVector::DistSquared2D(Other->MoveGoal, Area.At) < FMath::Square(1500.f)) Score -= 0.7f * Weight;
			else if (FVector::DistSquared2D(Mate->GetActorLocation(), Area.At) < FMath::Square(1500.f)) Score -= 0.5f * Weight;
		}
		if (Score > Most) { Most = Score; Best = i; }
	}
	if (Best == INDEX_NONE) return false;

	const FBotArea& Area = Ground.Areas[Best];
	FVector Wanted = Area.Spots[FMath::RandHelper(Area.Spots.Num())];
	if (Area.Hints.Num() && FMath::FRand() < 0.6f)
	{
		const ABotHintPoint* Hint = Area.Hints[FMath::RandHelper(Area.Hints.Num())].Get();
		if (Hint && Hint->IsUsableBy(Pawn->GetTeam()) && Hint->HintType != EBotHintType::FlagDefense) { Wanted = Hint->GetActorLocation(); OutLookDir = Hint->GetFacingDirection(); }
	}
	BeenAt.FindOrAdd(Best) = Now - 30.f;   // not straight away again when it cannot be reached
	return ProjectToNav(Wanted, OutGoal);
}

bool UBotBrainComponent::IsWorthGoing(AShooterCharacter* Pawn, const FVector& Place, int32 Enough, bool bAlsoNear) const
{
	if (!BotSplit::IsOn()) return true;
	const FVector My = Pawn->GetActorLocation();
	if (!bAlsoNear && FVector::Dist(My, Place) < 1500.f) return true;   // next to it: that is one's own business
	int32 Others = 0;
	for (const TWeakObjectPtr<AShooterCharacter>& Weak : GetSoldiers(GetWorld(), GetWorld()->GetTimeSeconds()))
	{
		const UBotBrainComponent* Other = Weak.Get() != Pawn ? BrainOf(Weak.Get()) : nullptr;
		if (Other == nullptr || (bTeamsMatch && Weak->GetTeam() != Pawn->GetTeam())) continue;
		const bool bThere = FVector::DistSquared2D(Weak->GetActorLocation(), Place) < FMath::Square(1500.f);
		const bool bOnTheWay = Other->State == EBotBrainState::Chase && FVector::DistSquared2D(Other->ChaseGoal, Place) < FMath::Square(1500.f);
		if (bThere || bOnTheWay) ++Others;
	}
	return Others < Enough;
}

FVector UBotBrainComponent::NextOnWay(AShooterCharacter* Pawn, const FVector& Goal)
{
	if (!bLongWay || !BotSplit::IsOn()) return Goal;
	const FVector My = Pawn->GetActorLocation();
	if (FVector::DistSquared2D(WayTo, Goal) > FMath::Square(1200.f))
	{
		WayTo = Goal;
		const float Now = GetWorld()->GetTimeSeconds();
		if (!bHasSide) DrawSide(Pawn, Now);
		const float Round = Side == 0.f && bChaseRound ? (FMath::RandBool() ? 1.f : -1.f) : Side;
		const FBotGround& Ground = FBotGround::Get(GetWorld(), My);
		bWayRound = FVector::Dist2D(My, Goal) > (bChaseRound ? 2500.f : 3000.f) && (Ground.FindWayRound(GetWorld(), My, Goal, Round, WayVia, bChaseRound ? 1.3f : 1.6f) || (bChaseRound && Ground.FindWayRound(GetWorld(), My, Goal, -Round, WayVia, 1.3f)));
	}
	if (bWayRound && (FVector::Dist2D(My, WayVia) < 450.f || FVector::Dist2D(My, Goal) < FVector::Dist2D(WayVia, Goal) * 0.8f)) bWayRound = false;
	return bWayRound ? WayVia : Goal;
}
