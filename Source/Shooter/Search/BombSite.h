// Where the bomb of Search and Destroy can be planted. Can be placed in a map; a map without any gets the two built-in ones.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BombSite.generated.h"

UCLASS()
class SHOOTER_API ABombSite : public AActor
{
	GENERATED_BODY()
public:
	ABombSite();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void OnConstruction(const FTransform& Transform) override;

	/** 0 is A, 1 is B */
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Look, Category = "Bomb Site", meta = (ClampMin = "0", ClampMax = "1"))
	int32 Index = 0;
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Look, Category = "Bomb Site")
	float Radius = 420.f;

	const TCHAR* GetLetter() const { return Index == 0 ? TEXT("A") : TEXT("B"); }
	bool Contains(const FVector& At) const;

private:
	UFUNCTION()
	void OnRep_Look();

	/** The letter sprayed on the ground */
	UPROPERTY(VisibleAnywhere, Category = "Bomb Site")
	TObjectPtr<class UDecalComponent> Paint;
	UPROPERTY()
	TObjectPtr<class UMaterialInterface> Letters[2];
};
