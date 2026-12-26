// Where a hit came from: the bullet cuts through a ring round the aim point. A tracer comes in from that side and splits the ring
// into two curved blades with a slit at the exact direction; they flash hot, cool to red and close again. An explosion has no slit:
// a wide soft swell with waves running off it. It keeps pointing at the place the shot came from while the player turns.

#pragma once

#include "CoreMinimal.h"

struct FHudPaint;

/** One side somebody is being hit from. Lives on the character (AShooterCharacter::HitsFrom), times are world time */
struct FHitFrom
{
	FVector At = FVector::ZeroVector;
	float Weight = 0.f;     // 0 a scratch .. 1 nearly deadly
	float Born = -100.f;    // the ring opened
	float Last = -100.f;    // the newest hit from there
	int32 Seed = 0;
	bool bBlast = false;

	float Lasts() const { return 1.25f + 0.5f * Weight; }
	/** Adds a hit, to a mark that already shows this side or as a new one */
	static void Add(TArray<FHitFrom>& Marks, const FVector& Me, const FVector& From, float Damage, bool bBlast, float Now);
	static void Paint(const FHudPaint& P, int32 Layer, FVector2f Middle, float Height, const TArray<FHitFrom>& Marks, const FVector& Me, float ViewYaw, float Now);
};
