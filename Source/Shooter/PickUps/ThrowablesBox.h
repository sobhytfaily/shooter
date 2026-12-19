#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ThrowablesBox.generated.h"

class APickUp;
class UStaticMeshComponent;

/** An open crate with grenades in it, to stand beside the weapon racks. Each grenade is taken on its own and comes back after a while. */
UCLASS()
class SHOOTER_API AThrowablesBox : public AActor
{
	GENERATED_BODY()

public:
	AThrowablesBox();

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

private:
	// What lies in it, from left to right. Every one of them counts as a single grenade
	UPROPERTY(EditAnywhere, Category = "Throwables")
	TArray<TSubclassOf<APickUp>> Contents;

	// Seconds until a taken one is back
	UPROPERTY(EditAnywhere, Category = "Throwables")
	float RespawnSeconds = 25.f;

	// Room between two grenades, and how high above the crate's foot they stand
	UPROPERTY(EditAnywhere, Category = "Throwables")
	float Spacing = 18.f;

	UPROPERTY(EditAnywhere, Category = "Throwables")
	float Height = 17.f;

	UPROPERTY(VisibleAnywhere, Category = "Throwables")
	TObjectPtr<UStaticMeshComponent> Box;

	UPROPERTY(VisibleAnywhere, Category = "Throwables")
	TObjectPtr<UStaticMeshComponent> Lid;

	FTransform SlotPlace(int32 Slot) const;
	void Fill(int32 Slot);
	UFUNCTION()
	void OnTaken(AActor* PickUp);

	UPROPERTY()
	TArray<TObjectPtr<AActor>> Lying;
};
