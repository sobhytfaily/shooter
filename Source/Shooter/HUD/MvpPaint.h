// How the MVP of Search and Destroy is shown: a card with the soldier's face under ROUND WON and on the end screen, the line above the
// leaderboard, and the small star in its rows.

#pragma once

#include "CoreMinimal.h"

struct FHudPaint;
struct FSearchMvp;
struct FSlateBrush;

/** Where the soldier of a team has the head in the picture of the choice screen */
struct FTeamFace
{
	const FSlateBrush* Picture = nullptr;
	FVector2f At = FVector2f(0.5f);
	float Reach = 0.15f;
};

namespace MvpPaint
{
	/** Face, title, name and deeds round Mid. K: 1 on the end screen, smaller after a round. Age: seconds since it came */
	void Card(FHudPaint& P, int32 L, const FVector2f& Mid, const FSearchMvp& Mvp, const FTeamFace& Face, bool bMe, bool bMatch, float K, float Age, float Shown);
	/** The one line above the leaderboard */
	void Line(const FHudPaint& P, int32 L, const FVector2f& Mid, const FSearchMvp& Mvp, bool bMe);
	/** A star and how many, from Left on */
	void Stars(const FHudPaint& P, int32 L, const FVector2f& Left, int32 Count);
	/** So much room it takes in a row */
	constexpr float StarsRoom = 30.f;
}
