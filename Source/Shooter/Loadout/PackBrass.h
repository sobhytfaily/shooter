// Brass that can be seen in the round, on the PACKS page: fired cases that tumble into the open case of a pack when one is bought, that stand
// in heaps in the shop and fly up to the balance when they are paid. The page says when and where, the rest goes by itself.
// Mesh and material: docs/levels/brass/make_brass.py

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PackBrass.generated.h"

UCLASS(NotBlueprintable, Transient)
class SHOOTER_API APackBrass : public AActor
{
	GENERATED_BODY()
public:
	APackBrass();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	void SetCase(class APackCase* What);
	/** From there into the open case, one after the other */
	void Pay(int32 Many, const FVector& From);
	/** From a heap of the shop to there */
	void Gain(int32 Heap, const FVector& To);
	/** Out of the case that just burst: up in a fountain, it hangs there and turns for a moment, then it streams to there */
	void Back(int32 Many, const FVector& To);
	/** The heaps stand at these places, the picked one is nearer and turns */
	void Shop(bool bNow, const TArray<FVector>& Places, int32 Pick);
	/** Shares of what is on its way: already gone from where it was, already there */
	float GetGone() const { return Gone; }
	float GetThere() const { return There; }
	bool IsBusy() const { return Flying.Num() > 0; }
	/** What is in the case is not seen any more */
	void Clear();
	/** How many have touched down since the last question */
	int32 TakeHits() { const int32 Many = Hits; Hits = 0; return Many; }

private:
	struct FFlying
	{
		FVector From, Out, Over, To;    // into the case: Over and To as the case sees them
		FQuat Rest;
		FVector Axis;
		float Wait, Takes, Turns, Size, Age;
		bool bInto, bDown;
		bool bHangs = false;            // from the case: Out is where it hangs
	};
	struct FHeap { TArray<FVector> Places; TArray<float> Rolls; FTransform At; float Size = 1.f, Near = 0.f; int32 First = 0; };
	class UStaticMeshComponent* Piece(TArray<TObjectPtr<class UStaticMeshComponent>>& Of, int32 i);

	UPROPERTY() TObjectPtr<class UStaticMesh> Mesh;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Loose;
	UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Heaped;
	UPROPERTY() TObjectPtr<class APackCase> Case;
	TArray<FFlying> Flying;
	TArray<FHeap> Heaps;
	TArray<FVector> Spots;
	bool bShop = false;
	int32 Picked = INDEX_NONE, Hits = 0;
	float ShopAge = 0.f, ShopIn = 0.f, Gone = 0.f, There = 0.f;
};
