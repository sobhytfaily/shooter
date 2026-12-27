// The serious soldiers: which new one stands in for which old one. Everything that says who wears what (the character's blueprint,
// Black Ice, the range, the menu) keeps naming the old ones; this list is asked in one place, AShooterCharacter::GetWornLook.
// Without /Game/BluePrints/Characters/Renovated/DA_Wardrobe everybody looks as before. Made by MapTools/soldiers/make_soldier.py

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Shooter/ShooterCharacter.h"
#include "SoldierWardrobe.generated.h"

USTRUCT(BlueprintType)
struct FNewClothes
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Old")
	TObjectPtr<class USkeletalMesh> Body;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Old")
	TObjectPtr<class UStaticMesh> Headwear;
	/** Empty: whatever the colours are */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Old")
	TObjectPtr<class UMaterialInterface> Clothes;
	/** Arms: the hands and sleeves of first person, the same shapes as ever in his clothes. Empty: the old ones */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "New")
	FTeamLook New;
};

UCLASS(BlueprintType)
class SHOOTER_API USoldierWardrobe : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TArray<FNewClothes> Soldiers;
	/** Effects that cover the clothes (arriving, fading away): the plain one and the one that knows relief and shine */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Soldiers")
	TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInterface>> Effects;

	/** Null when there is no new one for it */
	const FTeamLook* Find(const USkeletalMesh* Body, const UStaticMesh* Headwear, const UMaterialInterface* Clothes) const;
	/** The effect that suits these clothes */
	static UMaterialInterface* EffectFor(UMaterialInterface* Effect, const UMaterialInterface* Clothes);
	/** soldier.Old 1: everybody in the old clothes, for comparing (not in the released game) */
	static bool Wanted();
};
