#include "Gloves.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"

static TAutoConsoleVariable<FString> CVarGlove(TEXT("gun.Glove"), TEXT(""), TEXT("Gloves on the own hands: cognac, volt, redline ... Empty: the soldier's own"));

FName FGloves::Worn()
{
	return FName(*CVarGlove.GetValueOnGameThread());
}

USkeletalMesh* FGloves::Load(FName Key, UMaterialInterface*& Look)
{
	const FString Folder = TEXT("/Game/BluePrints/Characters/Gloves/"), Name = Key.ToString();
	Look = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("%sMI_Glove_%s"), *Folder, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (Look == nullptr) return nullptr;
	// A look belongs to one shape: its parent is named after it
	const UMaterialInterface* Parent = nullptr;
	if (const UMaterialInstance* Own = Cast<UMaterialInstance>(Look)) Parent = Own->Parent;
	return Parent ? LoadObject<USkeletalMesh>(nullptr, *(Folder + Parent->GetName().Replace(TEXT("MI_Shape_"), TEXT("SK_Glove_"))), nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
}
