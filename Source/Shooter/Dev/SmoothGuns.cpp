// Start with -SmoothGuns: every gun that has a smoother twin in Renovated/Smooth begins as that one, on the weapons page too. For looking at only, nothing is saved.
#if !UE_BUILD_SHIPPING
#include "CoreMinimal.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Shooter/Weapon.h"

namespace
{
	template<class T> T* SmoothTwin(const T* Now)
	{
		const FString Path = Now ? FString(TEXT("/Game/BluePrints/Weapon/Renovated/Smooth/")) + Now->GetName() : FString();
		return Now && Now->GetPathName() != Path + TEXT(".") + Now->GetName() && FPackageName::DoesPackageExist(Path) ? LoadObject<T>(nullptr, *(Path + TEXT(".") + Now->GetName())) : nullptr;
	}

	void MakeSmooth(UWorld* World, const UWorld::InitializationValues)
	{
		static bool bDone = false;
		if (bDone || World == nullptr || !World->IsGameWorld() || !FParse::Param(FCommandLine::Get(), TEXT("SmoothGuns"))) return;
		bDone = true;
		for (const TCHAR* Name : { TEXT("AK"), TEXT("AssualtRifle"), TEXT("Glock"), TEXT("GranadeLuncher"), TEXT("LMG"), TEXT("Pistol"), TEXT("RocketLuncher"), TEXT("shotgun"), TEXT("SMG"), TEXT("SniperRifle") })
		{
			UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/BP_%s.BP_%s_C"), Name, Name));
			if (Class == nullptr) continue;
			Class->AddToRoot();
			TArray<UObject*> Parts;
			Class->GetDefaultObject()->GetDefaultSubobjects(Parts);
			if (const UBlueprintGeneratedClass* Made = Cast<UBlueprintGeneratedClass>(Class); Made && Made->SimpleConstructionScript)
				for (const USCS_Node* Node : Made->SimpleConstructionScript->GetAllNodes()) if (Node && Node->ComponentTemplate) Parts.Add(Node->ComponentTemplate);
			for (UObject* Part : Parts)
			{
				UMeshComponent* Mesh = Cast<UMeshComponent>(Part);
				if (USkeletalMeshComponent* Boned = Cast<USkeletalMeshComponent>(Part)) { USkeletalMesh* To = SmoothTwin(Boned->GetSkeletalMeshAsset()); if (To == nullptr) continue; Boned->SetSkeletalMeshAsset(To); }
				else if (UStaticMeshComponent* Still = Cast<UStaticMeshComponent>(Part)) { UStaticMesh* To = SmoothTwin(Still->GetStaticMesh().Get()); if (To == nullptr) continue; Still->SetStaticMesh(To); }
				else continue;
				Mesh->OverrideMaterials.Empty();
				UE_LOG(LogTemp, Display, TEXT("[Smooth] %s: %s"), Name, *Part->GetName());
			}
		}
	}

	struct FSmoothGuns { FSmoothGuns() { FWorldDelegates::OnPostWorldInitialization.AddStatic(&MakeSmooth); } } SmoothGuns;
}
#endif
