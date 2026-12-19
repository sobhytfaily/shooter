// Where the rungs of a ladder are, so hands and feet can really take them. Worked out on every machine from the ladder itself.

#pragma once

#include "CoreMinimal.h"

struct FLadder
{
	bool bValid = false;
	FVector Rung = FVector::ZeroVector;        // middle of the lowest rung
	FVector Out = FVector::ForwardVector;      // level, from the ladder to the climber
	float Step = 40.f;                         // from rung to rung
	float Top = 0.f;                           // height of the last rung
	float Edge = 20.f;                         // above that: what stands in the way at the top, a railing for example

	/** The ladder this soldier touches */
	static bool Find(const class AShooterCharacter* Who, FLadder& Found);
	/** The nearest one within an arm's length of a place at its foot or top */
	static bool FindNear(const UWorld* World, const FVector& At, FLadder& Found);
	static void Check(const class AActor* Actor, const FVector& At, float& Nearest, FLadder& Found);
	/** Where a climber's middle is, level only */
	FVector Stand() const { return Rung + Out * 50.f; }
};
