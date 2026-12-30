// The empty cases: out of the port to the side, tumbling, down onto the floor, where they jump, ring, roll and lie for a while.
// Looks only: every machine throws its own. Moved here by hand and not by the physics: cheaper, and always the way it should look.
// The models: docs/weapons/make_shells.py

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SpentShells.generated.h"

class AWeapon;
class UStaticMesh;
class UStaticMeshComponent;

UCLASS(NotPlaceable, Transient)
class SHOOTER_API ASpentShells : public AActor
{
	GENERATED_BODY()
public:
	ASpentShells();
	virtual void Tick(float DeltaTime) override;
	/** This gun has just opened: its case comes out */
	static void Throw(const AWeapon* Gun);

private:
	enum EKind { Nine, FortyFive, Rifle, Kalashnikov, Sniper, Shotgun, Link, Fifty, Rimmed, NumKinds };
	/** How a gun throws them: to its right, up and forward in cm/s, turns a second */
	struct FWay { const TCHAR* Gun; EKind Kind; float Aside, Up, Ahead, Turns; };
	static const FWay Ways[];
	struct FShell
	{
		FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector, Floor = FVector::UpVector;
		FQuat Turn = FQuat::Identity;
		FVector Spin = FVector::ZeroVector;   // radians a second
		float Age = 0.f, Lain = 0.f;
		int32 Jumps = 0;
		EKind Kind = Nine;
		enum { Gone, Flies, Rolls, Lies } Does = Gone;
		TWeakObjectPtr<const AActor> By;
	};
	void Add(EKind Kind, const FVector& At, const FVector& Speed, const FQuat& Turn, const FVector& Spin, const AActor* By, bool bNear);
	void Fly(FShell& One, float Dt);
	void Roll(FShell& One, float Dt);
	bool Trace(const FShell& One, const FVector& To, FHitResult& Hit) const;
	void Ring(const FShell& One, const FHitResult& Hit, float Hard);

	enum { Most = 72 };
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Models;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	TArray<FShell> Shells;
	int32 Next = 0;
	double LastRing = -1.;
};
