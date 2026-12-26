// Ladder nav link for bots (T-0019).

#pragma once

#include "CoreMinimal.h"
#include "Navigation/NavLinkProxy.h"
#include "Shooter/ShooterComponent/Ladder.h"
#include "ShooterNavLinkProxy.generated.h"

/**
 * Smart nav link for ladders (BP_Ladder, the watch tower). Place one per ladder: one end on the floor in front of the
 * ladder, the other on the floor at the top. Set the smart link's end points (Smart Link > "Copy End Points from Simple
 * Link" in the details panel) and keep the direction Both Ways.
 *
 * When a bot's path reaches the link, path following pauses and this actor drives the climb on the server with the
 * character's existing ladder logic (SetIsOnLadder: flying mode, no gravity), moving up or down until the bot is past the
 * far end, then hands the bot back to path following. Players are unaffected (only path-following agents use links).
 * Jump-ups and drop-downs don't need this class: use a plain NavLinkProxy.
 */
UCLASS()
class SHOOTER_API AShooterNavLinkProxy : public ANavLinkProxy
{
	GENERATED_BODY()
public:
	AShooterNavLinkProxy();

	// Editor/script helper: place the ladder ends in world space (bottom = floor in front of the ladder, top = floor where
	// the climber steps off). Sets the smart link both ways and removes the simple links so only the climb is used.
	UFUNCTION(BlueprintCallable, CallInEditor, Category = "Ladder")
	void SetLadderEndpoints(const FVector& WorldBottom, const FVector& WorldTop);

	// Give up after this long (blocked ladder) and let path following repath
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "1.0"))
	float MaxClimbTime = 14.f;

	// Going up: climb until the feet are this far above the top point before stepping off
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "0.0"))
	float TopOvershoot = 25.f;

	// Horizontal distance to the far point that counts as arrived
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "10.0"))
	float ArriveRadius = 50.f;

	// Speed of a held climber that the link moves itself (cm/s), about what climbing does
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "50.0"))
	float ClimbSpeed = 220.f;

	// How often the climb is updated while a bot is on the link (seconds). No cost when nobody climbs.
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "0.01"))
	float UpdateInterval = 0.01f;

	// Never climb more than this above the link's higher end; much further and the climb is called off (gravity back on)
	UPROPERTY(EditAnywhere, Category = "Ladder", meta = (ClampMin = "0.0"))
	float CeilingMargin = 150.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION()
	void HandleSmartLinkReached(AActor* MovingActor, const FVector& DestinationPoint);

private:
	struct FClimb
	{
		FVector Destination = FVector::ZeroVector;
		double StartTime = 0.0;
		bool bGoingUp = true;
		bool bAtHeight = false;
		bool bAtLadder = false;   // going down: over the rungs
		float TopFeet = 0.f;      // the higher end of this link, feet height: no climb goes far above it
		FVector LastLocation = FVector::ZeroVector;
		double LastTime = 0.0;
		FVector MarkLocation = FVector::ZeroVector;   // where it was at MarkTime: trembling against an edge is not getting anywhere
		double MarkTime = 0.0;
		bool bStalled = false;
		bool bLed = false;        // going down and held: moved by the link itself, to the rungs and down them
	};
	TMap<TWeakObjectPtr<class AShooterCharacter>, FClimb> Climbers;
	FLadder Ladder;
	FTimerHandle ClimbTimer;

	void UpdateClimbers();
	void FinishClimb(class AShooterCharacter* Character);
	void StartLeading(class AShooterCharacter* Character) const;
	/** Moves a held climber itself, no sweep: the column it moves through is the one climbers use */
	void LeadTo(class AShooterCharacter* Character, const FVector& To) const;
	bool HasFloor(const class AShooterCharacter* Character, const FVector& Location, float HalfHeight) const;
};
