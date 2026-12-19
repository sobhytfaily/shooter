// Ladder nav link for bots (T-0019).

#include "ShooterNavLinkProxy.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"
#include "NavLinkCustomComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"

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

	// The ladder this link belongs to: near its lower end
	if (!Ladder.bValid)
	{
		const FVector Here = Character->GetActorLocation();
		FLadder::FindNear(GetWorld(), FVector(Here.Z < DestinationPoint.Z ? Here : DestinationPoint), Ladder);
	}
	FClimb Climb;
	Climb.Destination = DestinationPoint;
	Climb.StartTime = GetWorld()->GetTimeSeconds();
	Climb.bGoingUp = DestinationPoint.Z > Character->GetActorLocation().Z;
	Climbers.Add(Character, Climb);
	UE_LOG(LogTemp, Log, TEXT("[Climb] %s starts %s on %s"), *GetNameSafe(Character->GetPlayerState()), Climb.bGoingUp ? TEXT("up") : TEXT("down"), *GetName());

	// Same entry point BP_Ladder's overlap uses (idempotent if the overlap already fired)
	Character->bLinkClimb = true;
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
			if (Character) Character->bLinkClimb = false;
			Done.Add(Pair.Key);
			continue;
		}
		if (Now - Climb.StartTime > MaxClimbTime)
		{
			UE_LOG(LogTemp, Log, TEXT("[Climb] %s gave up on %s at %s, wanted %s"), *GetNameSafe(Character->GetPlayerState()), *GetName(), *Character->GetActorLocation().ToCompactString(), *Climb.Destination.ToCompactString());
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

		// The edge may stand higher than the floor behind it
		const float Over = Ladder.bValid ? FMath::Max(Climb.bGoingUp ? Climb.Destination.Z + TopOvershoot : 0.f, Ladder.Top + Ladder.Edge) : Climb.Destination.Z + TopOvershoot;
		Character->SetIsOnLadder(true);
		bool bDone = false;
		if (Climb.bGoingUp)
		{
			Climb.bAtHeight = Climb.bAtHeight || FeetZ >= Over;
			Character->bLinkOver = Climb.bAtHeight;
			if (!Climb.bAtHeight) Character->AddMovementInput(FVector::UpVector, 1.f);
			else if (FlatDistance > ArriveRadius) Character->AddMovementInput(ToDestFlat.GetSafeNormal(), 1.f);
			else bDone = true;
		}
		else
		{
			const FVector ToLadder = Ladder.bValid ? (Ladder.Stand() - Location) * FVector(1., 1., 0.) : FVector::ZeroVector;
			const float Far = ToLadder.Size();
			// Over the edge first, then to the rungs, then down
			Climb.bAtHeight = Climb.bAtHeight || FeetZ >= Over || Far < 90.f;
			Climb.bAtLadder = Climb.bAtLadder || (Climb.bAtHeight && Far < 25.f);
			Character->bLinkOver = !Climb.bAtLadder;
			if (!Climb.bAtHeight) Character->AddMovementInput(FVector::UpVector, 1.f);
			else if (!Climb.bAtLadder) Character->AddMovementInput(ToLadder / FMath::Max(Far, 1.f), 1.f);
			else if (FeetZ > Climb.Destination.Z + 12.f && Character->GetVelocity().Z < 1.f) Character->AddMovementInput(FVector::DownVector, 1.f);
			// Standing on the ground already, whatever the route says
			bDone = Climb.bAtLadder && (FeetZ <= Climb.Destination.Z + 12.f || (FeetZ < Climb.Destination.Z + 60.f && FMath::Abs(Character->GetVelocity().Z) < 5.f && Now - Climb.StartTime > 1.));
		}
		if (bDone)
		{
			UE_LOG(LogTemp, Log, TEXT("[Climb] %s arrived %s in %.1f s"), *GetNameSafe(Character->GetPlayerState()), Climb.bGoingUp ? TEXT("up") : TEXT("down"), Now - Climb.StartTime);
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
	Character->bLinkClimb = Character->bLinkOver = false;
	Character->SetIsOnLadder(false); // back to walking; BP_Ladder's end-overlap then finds nothing to change
	ResumePathFollowing(Character);
}
