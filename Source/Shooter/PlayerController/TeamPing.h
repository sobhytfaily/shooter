// A ping: a player marks the place, the enemy or the gun under the crosshair, and the team sees it for a few seconds.
// Found and sent in TeamPing.cpp, drawn in HUD/MatchHudMarks.cpp.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "TeamPing.generated.h"

UENUM()
enum class EPingKind : uint8 { Place, Enemy, Thing };

USTRUCT()
struct FTeamPing
{
	GENERATED_BODY()

	UPROPERTY() FVector_NetQuantize At = FVector::ZeroVector;
	UPROPERTY() EPingKind Kind = EPingKind::Place;
	UPROPERTY() uint8 Id = 0;                                  // counts the pings of one player
	UPROPERTY() TObjectPtr<class AShooterPlayerState> By;
	/** The gun or pickup. On the way to the server also the enemy; the team is not told who it was, the mark stays where it is */
	UPROPERTY() TObjectPtr<AActor> Thing;
	UPROPERTY() FString Word;                                  // what it is, empty for a place

	// Not sent
	float Since = -100.f;      // world time it came in here
	bool bOnThing = false;     // goes away once that has been taken

	static constexpr float Seconds = 5.f;
	static constexpr float Fade = 0.7f;
	float Age(float Time) const { return Time - Since; }
	float Strength(float Time) const { return FMath::Clamp(Age(Time) / 0.1f, 0.f, 1.f) * (1.f - FMath::SmoothStep(Seconds - Fade, Seconds, Age(Time))); }
};
