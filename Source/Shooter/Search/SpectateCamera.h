// Out for the round: the view moves on to a living teammate, through a camera on the right side of the helmet. Fire and aim go through the team.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraActor.h"
#include "SpectateCamera.generated.h"

/** Lives only on the machine of the player it belongs to */
UCLASS()
class SHOOTER_API ASpectateCamera : public ACameraActor
{
	GENERATED_BODY()
public:
	ASpectateCamera();
	static void Begin(class AShooterPlayerController* Player);
	/** A round is running and a teammate is alive in it */
	static bool AnybodyToWatch(const AShooterPlayerController* Player);
	virtual void Tick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Who is being watched. Null: the body, or nobody is left */
	class AShooterCharacter* GetWatched() const { return Watched.Get(); }
	/** Right after the death the view is still the soldier's own */
	bool IsWithBody() const { return Age < BodySeconds && !bFlung; }
	float GetAge() const { return Age; }

	static constexpr float BodySeconds = 1.9f;
	static constexpr float FlungSeconds = 2.9f;   // the body is taken away after 3

private:
	/** The bomb got the own soldier: seen from outside, flying, with the fire behind */
	bool Fly(float DeltaTime, const AShooterCharacter* Mine);
	bool bFlung = false;
	FVector Follow = FVector::ZeroVector;
	FVector Side = FVector::ZeroVector;           // where the camera is from there
	float Steep = -20.f, Off = -1.f;              // around a bomb that went off: how much from above, how far away
	void Step(int32 Way);
	bool CanWatch(const AShooterCharacter* Who) const;

	UPROPERTY()
	TObjectPtr<AShooterPlayerController> Player;
	TWeakObjectPtr<AShooterCharacter> Watched;
	float Age = 0.f;
	FVector Pivot = FVector::ZeroVector;
	FVector HeadFromBody = FVector::ZeroVector;   // the head, from the body, eased
	FRotator Look = FRotator::ZeroRotator;
	FQuat Pose = FQuat::Identity;
	float Glitch = 0.f;
	/** Where the camera sits from the middle of the head: forward, right, up (behind the head, a little to the right and up) */
	UPROPERTY()
	FVector Mount = FVector(-32.f, 26.f, 15.f);
	UPROPERTY()
	float LensFov = 104.f;
	UPROPERTY()
	float Tilt = -8.f;
	UPROPERTY()
	float ShakeShare = 0.4f;
	float LostFor = 0.f;
};
