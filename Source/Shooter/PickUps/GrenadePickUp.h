#pragma once

#include "CoreMinimal.h"
#include "PickUp.h"
#include "GrenadePickUp.generated.h"

/** Tops up frag or smoke grenades (up to the carry limit). Left in place when the toucher is already full. */
UCLASS()
class SHOOTER_API AGrenadePickUp : public APickUp
{
	GENERATED_BODY()

public:
	bool IsSmoke() const { return bSmoke; }
	int32 GetAmount() const { return Amount; }
	void SetAmount(int32 New) { Amount = New; }

protected:
	virtual void OnSphereOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult) override;

private:
	UPROPERTY(EditAnywhere, Category = "Grenades")
	bool bSmoke = false;

	UPROPERTY(EditAnywhere, Category = "Grenades")
	int32 Amount = 2;
};
