#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DeathFallComponent.generated.h"

/** A fallen soldier: the body goes limp in the pose it had, and physics takes it down. Every machine does this on its own, only the push is sent. */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class SHOOTER_API UDeathFallComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDeathFallComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Push: the speed the deadly hit gives the chest (cm/s). Moving: how fast the soldier was going. False: no physics here, play the animation instead */
	bool Begin(const FVector& Push, const FVector& Moving, bool bHead);
	bool IsFalling() const { return Age >= 0.f; }

	/** Server: the push of a deadly hit. By: who shot (none for the bomb), Causer: the gun, the bullet or what blew up */
	static FVector PushOf(const class AShooterCharacter& Victim, const AController* By, const AActor* Causer, uint8 Cause);

	/** The joints of all soldiers (they share one skeleton), used from the moment of death only: hits on the living still use the bodies of the mesh itself */
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	TObjectPtr<class UPhysicsAsset> Joints;
	/** How firmly the muscles hold the last pose at first, and for how long they let go */
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	float Grip = 2400.f;
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	float GripSeconds = 0.4f;
	/** What is left of it afterwards: keeps arms and legs from swinging like rope */
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	float Drag = 12.f;
	/** The knees give way, one before the other: how fast they go forward, cm/s */
	UPROPERTY(EditDefaultsOnly, Category = "Death")
	float Knees = 190.f;

	/** From this speed on the whole body is thrown, turning over in the air: only the big bomb pushes that hard */
	static constexpr float Flung = 650.f;

private:
	void Fling(const FVector& Push, const FVector& Moving);
	void Hold(float Share);
	class USkeletalMeshComponent* GetBody() const;
	float Age = -1.f;
	float DownSpeed = 0.f;   // how fast the hips went down so far, until the ground was heard
	static constexpr float HearSeconds = 3.f;
};
