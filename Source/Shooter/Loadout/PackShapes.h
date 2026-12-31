// The shadows behind the case when it is sure to be a knife or gloves: one after the other, whichever, so nobody knows which it will be.
// Real knives, turned slowly far away from everything, caught as black and white by a small camera; the wall behind the case puts them in front of its light

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Shooter/Knife/KnifeLook.h"
#include "PackShapes.generated.h"

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API APackShapes : public AActor
{
	GENERATED_BODY()
public:
	APackShapes();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	void SetWall(class UMaterialInstanceDynamic* New);
	/** Another one takes the place of the last, over so many seconds */
	void Next(float Over);
	/** All of them go */
	void Off(float Over);

private:
	struct FSide { int32 Which = INDEX_NONE; float Much = 0.f, Age = 0.f, Way = 1.f, Tilt = 0.f; };
	UPROPERTY() TObjectPtr<class USceneCaptureComponent2D> Lens;
	UPROPERTY() TObjectPtr<class UTextureRenderTarget2D> Film;
	UPROPERTY() TObjectPtr<class UMaterialInterface> White;
	UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Wall;
	TArray<FKnifeParts> Knives;
	TArray<FBox> Boxes;
	TArray<int32> Bag;   // every one comes before any comes again
	FSide Sides[2];
	int32 Now = 0;
	float Pace = 1.f;
	bool bOn = false;
};
