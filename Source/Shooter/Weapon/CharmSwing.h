// A charm hangs from its ring like a small pendulum: it points down whatever way the gun is held, stays behind when the gun is pulled along,
// swings out and comes to rest, and never goes through the side of the gun. Only looks; every machine works it out for itself.
// docs/systems/attachments.md

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CharmSwing.generated.h"

class UStaticMeshComponent;

/** One hanging thing, in world space. The same charm is there twice: on the real gun, and on the gun its holder sees on the screen, which moves its own way */
struct FCharmSwing
{
	/** Rest: where the charm would be if it were fixed to the gun. Its own axes: X away from the gun's side, Y barrel, Z up. Returns how it is turned now */
	FQuat Step(const FTransform& Rest, const UStaticMeshComponent& Charm, float DeltaTime);
	void Reset() { bLive = false; }

private:
	bool bLive = false;
	FVector Way = FVector::DownVector, Speed = FVector::ZeroVector;   // from the ring to its middle, and how that turns (radians a second)
	FVector Face = FVector::ForwardVector;                            // where its outer side looks
	double Twist = 0.;
	FVector At = FVector::ZeroVector, Moving = FVector::ZeroVector, Pull = FVector::ZeroVector;
};

/** On the real gun, for everybody who looks at it */
UCLASS()
class SHOOTER_API UCharmSwing : public UActorComponent
{
	GENERATED_BODY()

public:
	UCharmSwing();
	/** Everything that has this tag hangs from its own origin */
	static const FName Tag;
	void Hang(UStaticMeshComponent* Charm);
	/** Where it would be if it did not swing (world) */
	static FTransform RestOf(const UStaticMeshComponent& Charm);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function) override;

private:
	TWeakObjectPtr<UStaticMeshComponent> Hung;
	FQuat Fixed = FQuat::Identity;   // how it is turned on the gun when it does not swing
	FCharmSwing Swing;
};
