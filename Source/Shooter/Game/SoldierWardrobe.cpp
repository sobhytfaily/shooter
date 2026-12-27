#include "SoldierWardrobe.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

#if !UE_BUILD_SHIPPING
static TAutoConsoleVariable<int32> CVarOldSoldiers(TEXT("soldier.Old"), 0, TEXT("1: soldiers come on in the old clothes"));
#endif

bool USoldierWardrobe::Wanted()
{
#if !UE_BUILD_SHIPPING
	return CVarOldSoldiers.GetValueOnGameThread() == 0;
#else
	return true;
#endif
}

const FTeamLook* USoldierWardrobe::Find(const USkeletalMesh* Body, const UStaticMesh* Headwear, const UMaterialInterface* Clothes) const
{
	for (const FNewClothes& Each : Soldiers)
	{
		if (Each.Body == Body && Each.Headwear == Headwear && (Each.Clothes == nullptr || Each.Clothes == Clothes) && Each.New.Body) return &Each.New;
	}
	return nullptr;
}

UMaterialInterface* USoldierWardrobe::EffectFor(UMaterialInterface* Effect, const UMaterialInterface* Clothes)
{
	const USoldierWardrobe* List = GetDefault<AShooterCharacter>()->Wardrobe;
	UTexture* Relief = nullptr;
	if (List == nullptr || Effect == nullptr || Clothes == nullptr || !Clothes->GetTextureParameterValue(FHashedMaterialParameterInfo(TEXT("NormalMap")), Relief)) return Effect;
	const TObjectPtr<UMaterialInterface>* Fine = List->Effects.Find(Effect);
	return Fine && *Fine ? Fine->Get() : Effect;
}
