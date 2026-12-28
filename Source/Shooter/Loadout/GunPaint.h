// The camo of a gun: lays one of the paints of /Game/BluePrints/Weapon/Camos over whatever the gun is made of, and tells the living ones what is
// going on (damage dealt, rounds, health). Every machine does this for itself, the gun only says which camo it has. docs/weapons/camos/README.md

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GunPaint.generated.h"

class AWeapon;

/** What a gun's own material looks like, so its parts can still be told apart under the paint */
USTRUCT(BlueprintType)
struct FGunBase
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TObjectPtr<class UMaterialInterface> Own;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TObjectPtr<class UTexture> Sheet;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TObjectPtr<class UTexture> Bumps;
	/** In place of a sheet; alpha 1 = used */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") FLinearColor Flat = FLinearColor(0.f, 0.f, 0.f, 0.f);
};

/** Made by docs/weapons/make_camos.py */
UCLASS(BlueprintType)
class SHOOTER_API UGunPaintTable : public UDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TArray<FGunBase> Bases;
	/** Parts that are never painted: glass, dots, cartridges */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TArray<FName> Bare;
	/** Those that change while playing */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camo") TArray<FName> Living;
};

UCLASS()
class SHOOTER_API UGunPaint : public UActorComponent
{
	GENERATED_BODY()
public:
	UGunPaint();
	static class UMaterialInterface* Find(FName Camo);
	static const UGunPaintTable* Table();
	/** Only for how many rounds are left on the guns of others: the living ones get hot from damage, not from noise */
	void Shot() { ++Fired; }
	/** After the camo or what is on the gun has changed. Makes itself when it is needed */
	static void Refresh(AWeapon* Gun);
	/** Whether this game shows the camo of this gun: only if the levels server says that it belongs to whose it is said to be. No host is believed */
	static bool MayShow(const AWeapon* Gun);
	bool IsOn() const { return Covered.Num() > 0; }

	/** On the weapons page: goes through all it can do by itself */
	bool bShowOff = false;
	float Shown = -1.f;
	void Restart(bool bHot = false) { Clock = bHot ? 4.6f : 0.f; Heat = bHot ? 0.6f : 0.f; Streak = bHot ? 4.f : 0.f; Kill = Head = Owed = 0.f; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Function) override;

private:
	void Undo();
	void Cover(class UMeshComponent* Part, const FVector4f& Frame, float Size);
	static FVector2f HeartOf(const AWeapon& Gun, const FVector4f& Frame);
	/** Whether the graphics card has what this camo needs. The first time on a computer it takes up to a second or more, and the engine would not draw the gun at all meanwhile */
	bool IsReady(AWeapon* Gun, class UMaterialInterface* Look);

	struct FCovered { TWeakObjectPtr<class UMeshComponent> Part; int32 Slot; TWeakObjectPtr<class UMaterialInterface> Own; };
	TArray<FCovered> Covered;
	UPROPERTY(Transient) TArray<TObjectPtr<class UMaterialInstanceDynamic>> Paints;
	/** Never drawn: they only have the camo made ready, while the gun still looks as it was made */
	UPROPERTY(Transient) TArray<TObjectPtr<class UMeshComponent>> Twins;
	TWeakObjectPtr<class UMaterialInterface> Trying;
	int32 TriedKinds = 0;
	double TryingSince = 0.;
	bool bWaiting = false;
	bool bLiving = false;
	float Heat = 0.f, Streak = 0.f, Rounds = 1.f, Health = 1.f, Head = 0.f, Kill = 0.f, Frost = 1.f, Beat = 0.f;
	float Clock = 0.f, Warm = 0.f;   // Warm: where Heat is going
	float Owed = 0.f;                // damage dealt since the last burst
	int32 Fired = 0, DamageSeen = 0;
	double LastHit = -100.;
};
