// A gun on the table of the range.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RangeGunPlace.generated.h"

/** Lays a gun on its side here, the muzzle to the right of the actor's direction, and puts a fresh one there soon after it was taken. */
UCLASS()
class SHOOTER_API ARangeGunPlace : public AActor
{
	GENERATED_BODY()
public:
	ARangeGunPlace();

	UPROPERTY(EditAnywhere, Category = "Range")
	TSubclassOf<class AWeapon> Gun;
	/** How near one has to stand to take it */
	UPROPERTY(EditAnywhere, Category = "Range")
	float Reach = 110.f;

protected:
	virtual void BeginPlay() override;

private:
	static constexpr float BackSeconds = 2.f;

	void Look();
	void Lay();

	UPROPERTY(Transient)
	TObjectPtr<class AWeapon> Lying;
	float TakenAt = -1.f;
	FTimerHandle LookTimer;
};
