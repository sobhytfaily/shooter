// Aim assist for players on a controller, with the three parts console shooters use: the stick slows down over an enemy,
// the view follows a share of the enemy's movement while a stick is being used, and starting to aim pulls a little towards
// an enemy who is already close to the middle. Nothing moves without a stick, and the mouse never gets any of it.

#pragma once

#include "CoreMinimal.h"

class AShooterCharacter;
class APlayerController;

class SHOOTER_API FAimAssist
{
public:
	/** Once per frame, before the look input is used */
	void Update(AShooterCharacter& Me, APlayerController& PC, bool bPadLooks, float DeltaTime);
	/** 0 = off, 1 = full */
	void SetStrength(float New) { Strength = New; }
	/** What is left of the stick speed */
	float GetSlowdown() const { return Slowdown; }
	/** How far the aim is over the enemy: 1 on the body, 0 outside its surroundings */
	float GetWeight() const { return Weight; }
	const AShooterCharacter* GetTarget() const { return Target.Get(); }

private:
	struct FView { FVector At; FRotator Aim; float Zoom = 1.f; };
	struct FSeen { float Weight = 0.f; float Yaw = 0.f; float Pitch = 0.f; };   // angles still to turn until on the body
	static FSeen Look(const AShooterCharacter& Enemy, const FView& View, float Range);
	static FRotator Bearing(const AShooterCharacter& Me, const AShooterCharacter& Enemy);
	void Reset();

	TWeakObjectPtr<const AShooterCharacter> Target;
	FRotator LastBearing = FRotator::ZeroRotator;
	float Strength = 1.f;
	float Slowdown = 1.f;
	float Weight = 0.f;
	float PullLeft = 0.f;
	bool bWasAiming = false;
};
