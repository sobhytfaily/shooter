// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PickUpSpawnPoint.generated.h"

UCLASS()
class SHOOTER_API APickUpSpawnPoint : public AActor
{
	GENERATED_BODY()
	
public:	
	APickUpSpawnPoint();

protected:
	virtual void BeginPlay() override;
	virtual void OnConstruction(const FTransform& Transform) override;

	// What appears here; with several, one of them by chance each time
	UPROPERTY(EditAnywhere, Category = "Pick Up")
		TArray<TSubclassOf<class APickUp>> PickUpClasses;

	UPROPERTY()
	APickUp* SpawnedPickUp;
	void SpawnPickUpTimerFinished();
	UFUNCTION()
	void StartPickUpTimer(AActor* Destroyed);
	void SpawnPickUp();
private:
	FTimerHandle SpawnPickUpTimer;
	// Seconds until it is back after someone took it: between these two
	UPROPERTY(EditAnywhere, Category = "Pick Up")
		float SpawnPickUpTimeMin;
	UPROPERTY(EditAnywhere, Category = "Pick Up")
		float SpawnPickUpTimeMax;	
	// The first one lies there from the start instead of after a whole respawn time
	UPROPERTY(EditAnywhere, Category = "Pick Up")
	bool bReadyAtStart = false;


public:	

};
