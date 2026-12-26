// The ground of a map as bots divide it among themselves: read from the navigation, so every map has it without anything placed by hand.

#pragma once

#include "CoreMinimal.h"

/** A piece of ground of about 18 x 18 m. Another floor above it is an area of its own */
struct FBotArea
{
	FVector At = FVector::ZeroVector;      // a place in it to stand
	TArray<FVector> Spots;
	TArray<TWeakObjectPtr<class ABotHintPoint>> Hints;
	bool bHigh = false;                    // a roof, a deck: other ground lies below
	// Where it lies, as a share of the whole ground, so it means the same on every map
	float Middle = 0.f;                    // 0 = the middle of the map, 1 = its edge
	float Aside = 0.f;                     // -1 .. 1: across the line between the bases (or the long side of the map)
	float Along = 0.f;                     // 0 = the green base, 1 = the grey one
	float Seen[2] = { -100.f, -100.f };    // when somebody of the green / grey team was last there
};

/** Server only, made when the first bot asks */
class FBotGround
{
public:
	/** Near: where somebody stands, only what can be walked to from there counts */
	static FBotGround& Get(UWorld* World, const FVector& Near);
	TArray<FBotArea> Areas;
	/** The area somebody is in, INDEX_NONE for a place without one */
	int32 Find(const FVector& At) const;
	/** A place to pass on the way, so that the way leads round one side (Side -1 or 1). False: there is only the straight way */
	bool FindWayRound(UWorld* World, const FVector& From, const FVector& To, float Side, FVector& Out, float MostDetour = 1.6f) const;

private:
	void Build(UWorld* World, const FVector& Near);
	TWeakObjectPtr<UWorld> Of;
	float TriedAt = -100.f;
	TMultiMap<FIntPoint, int32> Cells;
};

namespace BotSplit
{
	/** Bots divide the map among themselves. Test: bot.Split 0 = everybody for himself, as before */
	bool IsOn();
}
