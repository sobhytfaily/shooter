#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FallenBody.generated.h"

/** What stays on the ground after a soldier is gone from the game (AShooterCharacter::ElimDelay after the death): the body, lying as physics left it. It fades after a while.
 *  Looks only: every machine makes its own, nothing is replicated and nothing can touch it. */
UCLASS()
class SHOOTER_API AFallenBody : public AActor
{
	GENERATED_BODY()
public:
	AFallenBody();
	static AFallenBody* Leave(class AShooterCharacter* Soldier);
	virtual void Tick(float DeltaTime) override;

private:
	static constexpr float LieSeconds = 7.f;    // on top of the three seconds before
	static constexpr float FadeSeconds = 1.4f;

	void CopyPose(const class USkeletalMeshComponent& From);

	UPROPERTY()
	TObjectPtr<class UPoseableMeshComponent> Body;
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Headwear;
	TWeakObjectPtr<class UBodyGlove> Gloves;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> FadeLook;
	UPROPERTY()
	TArray<TObjectPtr<class UMaterialInstanceDynamic>> Fading;
	float Age = 0.f;
};
