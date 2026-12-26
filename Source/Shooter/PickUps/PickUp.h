// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PickUp.generated.h"

UCLASS()
class SHOOTER_API APickUp : public AActor
{
	GENERATED_BODY()
	
public:	
	APickUp();
	virtual void Destroyed() override;
	/** Server: a bot standing at the pickup collects it (same rules as walking into the sphere) */
	void BotTouch(AActor* Toucher);
	bool IsConsumed() const { return bConsumed; }
	UStaticMeshComponent* GetPickUpMesh() const { return PickUpMesh; }
protected:
	virtual void BeginPlay() override;
	UFUNCTION()
	virtual void OnSphereOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);
	/** SW_Pick_<this>_1 and so on in /Game/Sound/Pro */
	virtual const TCHAR* GetPickSound() const { return TEXT("Gear"); }
	/** The player's own machine: gone at the touch, without waiting for the server's word. It comes back should the server not give it */
	void TakeEarly(APawn* By);
	virtual void GiveBack();
private:
	UPROPERTY(EditAnywhere)
		class USphereComponent* OverlapSphere;
	UPROPERTY(EditAnywhere)
		class USoundCue* PickUpSound;
	UPROPERTY(EditAnywhere)
		UStaticMeshComponent* PickUpMesh;
	FTimerHandle BindOverlapTimer;
	float BindOverlapTime = 0.25f;
	void BindOverlapTimerFinished();
	void PlayPickSound();
	FTimerHandle GiveBackTimer;
	bool bTakenEarly = false;
protected:
	// Set once consumed so a second overlap can't use the pickup again
	bool bConsumed = false;
private:
public:	


};
