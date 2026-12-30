#include "SearchShop.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/PickUps/PickUp.h"
#include "Shooter/PickUps/PickUpSpawnPoint.h"
#include "Shooter/PickUps/ThrowablesBox.h"
#include "Shooter/Weapon.h"

TSubclassOf<AWeapon> FShopItem::GetClass() const { return IsGun() ? GunSetup::ClassOf(LevelGuns::Key(Gun)) : nullptr; }

namespace SearchShop
{
	const TArray<FShopItem>& All()
	{
		static const TArray<FShopItem> Items = {
			{ EShopKind::Gun, EShopShelf::Pistols, 200, ELevelGun::Glock, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Pistols, 300, ELevelGun::Pistol, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Pistols, 700, ELevelGun::Deagle, TEXT("") },
			{ EShopKind::Gun, EShopShelf::MidRange, 1050, ELevelGun::SMG, TEXT("") },
			{ EShopKind::Gun, EShopShelf::MidRange, 1050, ELevelGun::Shotgun, TEXT("") },
			{ EShopKind::Gun, EShopShelf::MidRange, 5200, ELevelGun::LMG, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Rifles, 2700, ELevelGun::AK, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Rifles, 2900, ELevelGun::Rifle, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Rifles, 3600, ELevelGun::Marksman, TEXT("") },
			{ EShopKind::Gun, EShopShelf::Rifles, 4750, ELevelGun::Sniper, TEXT("") },
			{ EShopKind::Frag, EShopShelf::Equipment, 300, ELevelGun::Other, TEXT("HE GRENADE") },
			{ EShopKind::Smoke, EShopShelf::Equipment, 300, ELevelGun::Other, TEXT("SMOKE") },
			{ EShopKind::Flash, EShopShelf::Equipment, 200, ELevelGun::Other, TEXT("FLASHBANG") },
			{ EShopKind::Kit, EShopShelf::Equipment, 400, ELevelGun::Other, TEXT("DEFUSE KIT") } };
		return Items;
	}

	const TArray<int32>& On(EShopShelf Shelf)
	{
		static const TArray<TArray<int32>> Shelves = []
		{
			TArray<TArray<int32>> Out;
			Out.SetNum((int32)EShopShelf::Num);
			for (int32 i = 0; i < All().Num(); ++i) Out[(int32)All()[i].Shelf].Add(i);
			return Out;
		}();
		return Shelves[(int32)Shelf];
	}

	const TCHAR* NameOf(EShopShelf Shelf)
	{
		static const TCHAR* const Names[] = { TEXT("PISTOLS"), TEXT("MID-RANGE"), TEXT("RIFLES"), TEXT("EQUIPMENT") };
		return Names[(int32)Shelf];
	}

	int32 ForKill(ELevelGun Gun, bool bKnife)
	{
		if (bKnife) return 1500;
		switch (Gun)
		{
		case ELevelGun::SMG:     return 600;
		case ELevelGun::Shotgun: return 900;
		case ELevelGun::Sniper:  return 100;
		default:                 return 300;
		}
	}

	int32 ForLoss(int32 Losses) { return LostRound + LostMore * FMath::Clamp(Losses, 0, LostSteps); }

	int32 ReserveOf(EWeaponType Type)
	{
		switch (Type)
		{
		case EWeaponType::EWT_AssualtRifle: return 90;
		case EWeaponType::EWT_LMG:          return 200;
		case EWeaponType::EWT_SMG:          return 100;
		case EWeaponType::EWT_ShotGun:      return 32;
		case EWeaponType::EWT_SniperRifle:  return 25;
		case EWeaponType::EWT_Marksman:     return 40;
		case EWeaponType::EWT_Pistol:       return 60;
		default:                            return 0;
		}
	}

	FString Write(int32 Money)
	{
		const int32 Whole = FMath::Abs(Money);
		const FString Digits = Whole >= 1000 ? FString::Printf(TEXT("%d,%03d"), Whole / 1000, Whole % 1000) : FString::FromInt(Whole);
		return Money < 0 ? TEXT("-") + Digits : Digits;
	}

	bool IsHere(const UWorld* World)
	{
		const AShooterGameState* State = World ? World->GetGameState<AShooterGameState>() : nullptr;
		return State && State->IsSearch();
	}

	void ClearMap(UWorld* World)
	{
		TArray<AActor*> Gone;
		int32 Racks = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (!It->HasAnyFlags(RF_WasLoaded) && !It->IsNetStartupActor()) continue;   // for who joins late there may be guns in hands already
			if (const AWeapon* Gun = Cast<AWeapon>(*It)) { if (Gun->GetWeaponTypeConst() != EWeaponType::EWT_Flag) Gone.Add(*It); continue; }
			if (It->IsA<APickUpSpawnPoint>() || It->IsA<APickUp>() || It->IsA<AThrowablesBox>()) { Gone.Add(*It); continue; }
			const AStaticMeshActor* Prop = Cast<AStaticMeshActor>(*It);
			const UStaticMesh* Mesh = Prop && Prop->GetStaticMeshComponent() ? Prop->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
			if (Mesh && Mesh->GetName().Contains(TEXT("Prop_Gunrack"))) { Gone.Add(*It); ++Racks; }
		}
		for (AActor* Each : Gone) World->DestroyActor(Each, true);   // by force, as with the things of other modes
		UE_LOG(LogTemp, Log, TEXT("[Money] taken out of the map: %d racks, %d guns, cases and boxes"), Racks, Gone.Num() - Racks);
	}
}
