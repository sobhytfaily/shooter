// Scripted playtests: presses real keys and takes pictures, so a fix can be checked on a host and on a client. Never in Shipping.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PlaytestSubsystem.generated.h"

/**
 * Runs the steps of a text file given with -Playtest=<file> in the first local player's world. One step per line:
 *   <seconds> <command> [arguments]     (# starts a comment; the clock starts with the player's first pawn)
 * Commands: press K, release K, tap K, look pitch yaw, turn degrees, tp x y z, face (nearest other player), shot name,
 *   cam forward right up | cam off (look at the player from outside), give BP_Name, con <console command>, log text,
 *   track seconds (one state line per frame), quit
 */
UCLASS()
class SHOOTER_API UPlaytestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	struct FStep { float Time = 0.f; FString Command; FString Args; };
	void Run(const FStep& Step, class APlayerController* PC, class AShooterCharacter* Me);
	void LogState(const TCHAR* Label, APlayerController* PC, AShooterCharacter* Me) const;

	TArray<FStep> Steps;
	int32 Next = 0;
	float Clock = -1.f;
	TMap<FKey, float> Sticks;              // stick KEY value: held until set to 0
	TWeakObjectPtr<class AShooterCharacter> Dummy;   // dummy x y z [walk]: one bot without a mind
	float DummyWalk = 0.f;
	float AimUntil = -1.f;
	float Thumb = 0.f;                     // thumb gain: a late and unsteady player follows the dummy with the right stick
	TArray<FVector2D> Seen;
	FName LockBone = TEXT("spine_03");
	float LockUntil = -1.f;                // lock secs: the aim stays on the dummy's chest
	float TrackUntil = -1.f;
	FString Tag;
	FVector CamOffset = FVector::ZeroVector;
	FVector CamLook = FVector::ZeroVector;     // cam x y z [lx ly lz]: what it looks at, also from the player
	TWeakObjectPtr<AActor> Cam;
};
