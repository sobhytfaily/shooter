// What there is to buy in Search and Destroy, what it costs, and how money is earned: every number of the economy stands here. docs/systems/search-economy.md

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Levels/LevelGuns.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "SearchShop.generated.h"

class AWeapon;

enum class EShopKind : uint8 { Gun, Frag, Smoke, Flash, Kit };
enum class EShopShelf : uint8 { Pistols, MidRange, Rifles, Equipment, Num };

struct FShopItem
{
	EShopKind Kind;
	EShopShelf Shelf;
	int32 Price;
	ELevelGun Gun;        // of a gun
	const TCHAR* Name;    // of everything else

	bool IsGun() const { return Kind == EShopKind::Gun; }
	bool IsPistol() const { return Gun == ELevelGun::Pistol || Gun == ELevelGun::Glock || Gun == ELevelGun::Deagle; }
	FString GetName() const { return IsGun() ? LevelGuns::Label(LevelGuns::Key(Gun)) : FString(Name); }
	TSubclassOf<AWeapon> GetClass() const;
};

/** Why money came or went */
UENUM()
enum class EMoneyWhy : uint8 { Won, Lost, PlantedLost, Kill, Mate, Plant, Defuse };

namespace SearchShop
{
	constexpr int32 StartMoney = 800, MostMoney = 16000;
	constexpr int32 WonRound = 3250, WonByBomb = 3500;                  // the second one also for a defuse
	constexpr int32 LostRound = 1400, LostMore = 500, LostSteps = 4;    // more for every loss in a row, one step back after a win
	constexpr int32 PlantedAndLost = 800, Planted = 300, Defused = 300;
	constexpr int32 KilledMate = -300;
	constexpr float BuySeconds = 20.f;     // of the round itself, after the countdown
	constexpr float BuyReach = 1100.f;     // from the place where one began the round

	const TArray<FShopItem>& All();
	/** The numbers in All() of what stands on one shelf, in their order */
	const TArray<int32>& On(EShopShelf Shelf);
	const TCHAR* NameOf(EShopShelf Shelf);

	/** How many of it one can carry */
	constexpr int32 MostOf(EShopKind Kind) { return Kind == EShopKind::Gun || Kind == EShopKind::Kit ? 1 : 2; }
	/** Smokes and flashes share their places: two of the one, two of the other, or one of each */
	constexpr int32 MostTactical = 2;

	int32 ForKill(ELevelGun Gun, bool bKnife);
	/** Losses in a row before this one */
	int32 ForLoss(int32 Losses);
	/** Rounds in the pockets when a round begins */
	int32 ReserveOf(EWeaponType Type);
	/** 3,250 */
	FString Write(int32 Money);

	/** Guns are bought in this match and not found. True on every machine once the rounds run */
	bool IsHere(const UWorld* World);
	/** Takes the racks, their guns, the ammo cases and grenade boxes out of the map. Server and clients each do it for themselves */
	void ClearMap(UWorld* World);
}
