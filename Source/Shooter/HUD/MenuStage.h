// The fight behind the main menu: the soldiers of the game with their real guns, hands and movements, each going through
// a few beats over and over (duck, rise, aim, fire, load). Nobody can be hurt and none of it makes a sound.

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Shooter/Interfaces/BotAimInterface.h"
#include "MenuStage.generated.h"

UCLASS()
class SHOOTER_API AMenuActor : public AAIController, public IBotAimInterface
{
	GENERATED_BODY()
public:
	/** Brings everybody on. True once they stand there */
	static bool Raise(UWorld* World);

	AMenuActor();
	virtual FVector GetBotAimPoint() const override { return Aim; }
	virtual void Tick(float DeltaTime) override;
	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

private:
	struct FBeat { float Seconds; uint8 Does; };
	static TArrayView<const FBeat> Part(int32 Which);

	int32 Role = 0;
	int32 Beat = -1;
	float Left = 0.f;
	FVector At = FVector::ZeroVector;    // what this one shoots at
	FVector Aim = FVector::ZeroVector;
	float Seed = 0.f;
};

/** What the helicopter over the fight is missing: a pilot and a turning tail rotor */
UCLASS()
class SHOOTER_API AMenuHelicopter : public AActor
{
	GENERATED_BODY()
public:
	static void Crew(UWorld* World);

	AMenuHelicopter();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	void Point(FName Bone, FName Next, const FVector& Way);   // turns a bone so that the next one lies that way

	UPROPERTY()
	TObjectPtr<class UPoseableMeshComponent> Pilot;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Tail;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> Helmet;   // shell, visor, mask
	FQuat Head = FQuat::Identity;
	float Turned = 0.f;
};
