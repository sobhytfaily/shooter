// Ladder nav link for bots (T-0019).

#include "ShooterNavLinkProxy.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "NavLinkCustomComponent.h"
#include "Engine/World.h"

AShooterNavLinkProxy::AShooterNavLinkProxy()
{
	// Ladders are the smart link; the simple (straight-line) links stay only as the editor's helper for placing ends
	bSmartLinkIsRelevant = true;
}

void AShooterNavLinkProxy::SetLadderEndpoints(const FVector& WorldBottom, const FVector& WorldTop)
{
	const FTransform& T = GetActorTransform();
	const FVector Left = T.InverseTransformPosition(WorldBottom);
	const FVector Right = T.InverseTransformPosition(WorldTop);
	PointLinks.Reset();
	if (UNavLinkCustomComponent* Smart = GetSmartLinkComp())
	{
		Smart->SetLinkData(Left, Right, ENavLinkDirection::BothWays);
	}
	bSmartLinkIsRelevant = true;
	Modify();
}

void AShooterNavLinkProxy::BeginPlay()
{
	Super::BeginPlay();
	OnSmartLinkReached.AddDynamic(this, &AShooterNavLinkProxy::HandleSmartLinkReached);
}

void AShooterNavLinkProxy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ClimbTimer);
	}
	Climbers.Empty();
	Super::EndPlay(EndPlayReason);
}

void AShooterNavLinkProxy::HandleSmartLinkReached(AActor* MovingActor, const FVector& DestinationPoint)
{
	AShooterCharacter* Character = Cast<AShooterCharacter>(MovingActor);
	if (Character == nullptr || !Character->HasAuthority() || GetWorld() == nullptr)
	{
		// Not ours to drive: let it carry on so it never gets stuck on the link
		ResumePathFollowing(MovingActor);
		return;
	}

	FClimb Climb;
	Climb.Destination = DestinationPoint;
	Climb.StartTime = GetWorld()->GetTimeSeconds();
	Climb.bGoingUp = DestinationPoint.Z > Character->GetActorLocation().Z;
	Climbers.Add(Character, Climb);

	// Same entry point BP_Ladder's overlap uses (idempotent if the overlap already fired)
	Character->SetIsOnLadder(true);

	if (!GetWorld()->GetTimerManager().IsTimerActive(ClimbTimer))
	{
		GetWorld()->GetTimerManager().SetTimer(ClimbTimer, this, &AShooterNavLinkProxy::UpdateClimbers, UpdateInterval, true);
	}
}

void AShooterNavLinkProxy::UpdateClimbers()
{
	UWorld* World = GetWorld();
	if (World == nullptr) return;
	const double Now = World->GetTimeSeconds();

	TArray<TWeakObjectPtr<AShooterCharacter>> Done;
	for (TPair<TWeakObjectPtr<AShooterCharacter>, FClimb>& Pair : Climbers)
	{
		AShooterCharacter* Character = Pair.Key.Get();
		FClimb& Climb = Pair.Value;
		if (Character == nullptr || Character->IsElimed())
		{
			Done.Add(Pair.Key);
			continue;
		}
		if (Now - Climb.StartTime > MaxClimbTime)
		{
			FinishClimb(Character); // blocked: give the bot back so path following can repath
			Done.Add(Pair.Key);
			continue;
		}

		const float HalfHeight = Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		const FVector Location = Character->GetActorLocation();
		const float FeetZ = Location.Z - HalfHeight;
		FVector ToDestFlat = Climb.Destination - Location;
		ToDestFlat.Z = 0.f;
		const float FlatDistance = ToDestFlat.Size();

		if (!Climb.bAtHeight)
		{
			// Destination is a navmesh point (floor level), so compare it with the feet
			Climb.bAtHeight = Climb.bGoingUp
				? FeetZ >= Climb.Destination.Z + TopOvershoot
				: FeetZ <= Climb.Destination.Z + 5.f;
		}

		// Keep the ladder state on: a ladder volume's end-overlap could switch it off mid-climb (no-op if already on)
		Character->SetIsOnLadder(true);
		if (!Climb.bAtHeight)
		{
			Character->AddMovementInput(Climb.bGoingUp ? FVector::UpVector : FVector::DownVector, 1.f);
		}
		else if (Climb.bGoingUp && FlatDistance > ArriveRadius)
		{
			// Still flying (no gravity): glide over the top edge onto the ledge
			Character->AddMovementInput(ToDestFlat.GetSafeNormal(), 1.f);
		}
		else
		{
			FinishClimb(Character);
			Done.Add(Pair.Key);
		}
	}

	for (const TWeakObjectPtr<AShooterCharacter>& Key : Done)
	{
		Climbers.Remove(Key);
	}
	if (Climbers.Num() == 0)
	{
		World->GetTimerManager().ClearTimer(ClimbTimer);
	}
}

void AShooterNavLinkProxy::FinishClimb(AShooterCharacter* Character)
{
	if (Character == nullptr) return;
	Character->SetIsOnLadder(false); // back to walking; BP_Ladder's end-overlap then finds nothing to change
	ResumePathFollowing(Character);
}
