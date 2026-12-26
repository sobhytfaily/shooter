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
		Ladder.FindWay(Character);
	}
	FClimb Climb;
	Climb.Destination = DestinationPoint;
	Climb.StartTime = GetWorld()->GetTimeSeconds();
	Climb.bGoingUp = DestinationPoint.Z > Character->GetActorLocation().Z;
	const float Half = Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
	Climb.TopFeet = FMath::Max(Character->GetActorLocation().Z - Half, DestinationPoint.Z);
	Climb.LastLocation = Character->GetActorLocation();
	Climb.LastTime = Climb.MarkTime = Climb.StartTime;
	Climb.MarkLocation = Climb.LastLocation;
	Climbers.Add(Character, Climb);
	UE_LOG(LogTemp, Log, TEXT("[Climb] %s starts %s on %s"), *GetNameSafe(Character->GetPlayerState()), Climb.bGoingUp ? TEXT("up") : TEXT("down"), *GetName());

	// Two soldiers on one ladder, one going up and one down, held each other there until both gave up
	if (UCapsuleComponent* Capsule = Character->GetCapsuleComponent()) Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);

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
			if (Character)
			{
				Character->bLinkClimb = Character->bLinkOver = false;
				if (UCharacterMovementComponent* Move = Character->GetCharacterMovement()) Move->SetComponentTickEnabled(true);
			}
			Done.Add(Pair.Key);
			continue;
		}
		if (Now - Climb.StartTime > MaxClimbTime * (Climb.bLed ? 2.f : 1.f))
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
		// The ladder found nearby may be another one (the tower has two): this link's own top end is the limit.
		// Without it a bot kept rising for the whole MaxClimbTime and was seen flying 70 m over the map.
		const float Ceiling = Climb.TopFeet + TopOvershoot + CeilingMargin;
		if (FeetZ > Ceiling + 350.f)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Climb] %s far over %s (feet %.0f, top %.0f): called off"), *GetNameSafe(Character->GetPlayerState()), *GetName(), FeetZ, Climb.TopFeet);
			FinishClimb(Character);
			Done.Add(Pair.Key);
			continue;
		}
		// Not moving although pushed: a brace of the tower, a railing or the floor of the deck above holds the capsule
		const float Step = float(Now - Climb.LastTime);
		// (measured over a while: held under the deck edge a soldier trembles, which from one update to the next looks like moving)
		if (Now - Climb.MarkTime > 0.45)
		{
			Climb.bStalled = FVector::DistSquared(Location, Climb.MarkLocation) < FMath::Square(30.f);
			Climb.MarkLocation = Location;
			Climb.MarkTime = Now;
		}
		Climb.LastLocation = Location;
		Climb.LastTime = Now;
		// Going down, the rungs are two seconds away: longer than that and something holds it, whatever it looks like
		const bool bStuck = Climb.bStalled || (!Climb.bGoingUp && !Climb.bAtLadder && Now - Climb.StartTime > 3.);
		float Over = FMath::Min(Ladder.bValid ? FMath::Max(Climb.bGoingUp ? Climb.Destination.Z + TopOvershoot : 0.f, Ladder.Top + Ladder.Edge) : Climb.Destination.Z + TopOvershoot, Ceiling);
		// Where the way was tried out, that height is the one that fits (a little less: a climber comes to rest some cm higher)
		if (Ladder.bValid && Ladder.bWay && FMath::Abs(Ladder.Floor - Climb.TopFeet) < 100.f) Over = FMath::Min(Ladder.Over - 5.f, Ceiling);
		Character->SetIsOnLadder(true);
		bool bDone = false;
		if (Climb.bGoingUp)
		{
			Climb.bAtHeight = Climb.bAtHeight || FeetZ >= Over;
			Character->bLinkOver = Climb.bAtHeight;
			// Held on the way up (beside the rungs, under the deck edge): the link moves the soldier itself, to the rungs, up and over
			if (bStuck && !Climb.bLed && !Climb.bAtHeight && Ladder.bValid)
			{
				Climb.bLed = true;
				StartLeading(Character);
			}
			if (Climb.bLed)
			{
				const float Reach = ClimbSpeed * Step;
				const FVector ToLadder = (Ladder.Stand() - Location) * FVector(1., 1., 0.);
				const float Far = ToLadder.Size();
				if (FeetZ < Over - 2.f && Far > 2.f && FeetZ < Ladder.Top) LeadTo(Character, Location + ToLadder / Far * FMath::Min(Far, Reach));
				else if (FeetZ < Over - 2.f) LeadTo(Character, Location + FVector(0.f, 0.f, FMath::Min(Over - FeetZ, Reach)));
				else if (FlatDistance > ArriveRadius) LeadTo(Character, Location + ToDestFlat / FlatDistance * FMath::Min(FlatDistance, Reach));
				else
				{
					UE_LOG(LogTemp, Log, TEXT("[Climb] %s arrived up (led) in %.1f s"), *GetNameSafe(Character->GetPlayerState()), Now - Climb.StartTime);
					FinishClimb(Character);
					Done.Add(Pair.Key);
				}
				continue;
			}
			if (!Climb.bAtHeight)
			{
				// Onto the rungs first: who rose beside them (a bot came round the ladder's side) was held under the deck of the watch tower
				const FVector Aside = Ladder.bValid && FeetZ < Ladder.Top ? (Ladder.Stand() - Location) * FVector(1., 1., 0.) : FVector::ZeroVector;
				const float Off = Aside.Size();
				Character->AddMovementInput(Off > 8.f ? (Aside / Off + FVector::UpVector * (Off > 25.f ? 0.4f : 2.f)).GetSafeNormal() : FVector::UpVector, 1.f);
			}
			// Over the top with floor under the feet: walk the rest with gravity, never float across the deck
			else if (HasFloor(Character, Location, HalfHeight)) bDone = true;
			else if (FlatDistance > ArriveRadius) Character->AddMovementInput(ToDestFlat.GetSafeNormal(), 1.f);
			else bDone = true;
		}
		else
		{
			const FVector ToLadder = Ladder.bValid ? (Ladder.Stand() - Location) * FVector(1., 1., 0.) : FVector::ZeroVector;
			const float Far = ToLadder.Size();
			// Over the edge first, then to the rungs, then down
			// Rising first to step over a railing; with no room above, straight across
			// Held anywhere on the way (the deck above, a railing, a brace): the link moves the soldier itself.
			// Pushing through with physics on only got it pushed back out, and bots gave up on the tower top over and over.
			if (bStuck && !Climb.bLed && Ladder.bValid)
			{
				Climb.bLed = true;
				StartLeading(Character);
			}
			if (Climb.bLed)
			{
				const float Reach = ClimbSpeed * Step;
				if (Far > 2.f) LeadTo(Character, Location + ToLadder / Far * FMath::Min(Far, Reach));
				else LeadTo(Character, Location - FVector(0.f, 0.f, FMath::Min(FMath::Max(FeetZ - Climb.Destination.Z - 8.f, 0.f), Reach)));
				Character->bLinkOver = Far > 2.f;
				if (Far <= 2.f && FeetZ <= Climb.Destination.Z + 12.f)
				{
					UE_LOG(LogTemp, Log, TEXT("[Climb] %s arrived down (led) in %.1f s"), *GetNameSafe(Character->GetPlayerState()), Now - Climb.StartTime);
					FinishClimb(Character);
					Done.Add(Pair.Key);
				}
				continue;
			}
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

void AShooterNavLinkProxy::StartLeading(AShooterCharacter* Character) const
{
	// Its own movement rests, but the mode stays the one of a ladder (flying). Switched off altogether (MOVE_None) the soldier counted as
	// no climber on any machine: it slid down the whole tower standing, gun in hand
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement())
	{
		Move->StopMovementImmediately();
		Move->SetComponentTickEnabled(false);
	}
}

void AShooterNavLinkProxy::LeadTo(AShooterCharacter* Character, const FVector& To) const
{
	const FVector From = Character->GetActorLocation();
	Character->SetActorLocation(To, false);
	// The climbing animation follows the speed: without it a led soldier hung still while it moved
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement()) Move->Velocity = (To - From).GetSafeNormal() * ClimbSpeed;
}

bool AShooterNavLinkProxy::HasFloor(const AShooterCharacter* Character, const FVector& Location, float HalfHeight) const
{
	// What the soldier would stand on: the same channel its capsule uses, a little under the feet
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(LinkFloor), false, Character);
	const FVector Feet = Location - FVector(0.f, 0.f, HalfHeight - 20.f);
	return GetWorld()->SweepSingleByChannel(Hit, Feet, Feet - FVector(0.f, 0.f, 60.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(18.f), Params)
		&& Hit.ImpactNormal.Z > 0.7f;
}

void AShooterNavLinkProxy::FinishClimb(AShooterCharacter* Character)
{
	if (Character == nullptr) return;
	if (UCapsuleComponent* Capsule = Character->GetCapsuleComponent()) Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Character->bLinkClimb = Character->bLinkOver = false;
	// A soldier led by the link moves by itself again
	if (UCharacterMovementComponent* Move = Character->GetCharacterMovement(); Move && !Move->IsComponentTickEnabled())
	{
		Move->SetComponentTickEnabled(true);
		Move->StopMovementImmediately();
	}
	Character->SetIsOnLadder(false); // back to walking; BP_Ladder's end-overlap then finds nothing to change
	ResumePathFollowing(Character);
}
