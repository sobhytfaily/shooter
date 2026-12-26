// One controller button for two actions: a tap is one of them, holding it the other (reload / pick up, big map / leaderboard).
// Only while both really sit on the same button. Keys and buttons of their own work at once, as always.

#pragma once

#include "CoreMinimal.h"

class UInputComponent;
class AActor;

struct FTapHold
{
	FName TapAction;
	FName HoldAction;
	float HoldTime = 0.2f;
	TFunction<void()> Tap;
	TFunction<void()> Hold;
	TFunction<void()> HoldEnd;
	TFunction<bool()> CanHold;     // asked again and again while the button is down. Empty = always
	TFunction<bool()> TapAtOnce;   // nothing to hold for: the tap does not wait for the button to come up. Empty = it waits
	TFunction<void()> LateTap;     // the tap that waited, if it does something of its own. Empty = Tap

	/** Binds both actions. Owner is the soldier or the player controller the input belongs to */
	static void Bind(UInputComponent& Input, AActor& Owner, FTapHold&& Setup);
	/** A plain pressed binding for code without a function of its own */
	static void OnPressed(UInputComponent& Input, AActor& Owner, FName Action, TFunction<void()> Do);
	/** For a pressed binding: it was the action's controller button, not its key */
	static bool FromPad(const AActor& Owner, FName Action);
};
