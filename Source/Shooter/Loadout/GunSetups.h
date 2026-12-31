// What this player has put on each of their guns, made on the WEAPONS page of the menu and kept on this machine. docs/systems/weapons-page.md

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Shooter/Weapon/WeaponAttachment.h"
#include "Styling/SlateBrush.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GunSetups.generated.h"

class AWeapon;
class UWeaponAttachment;
using FThings = TArray<UWeaponAttachment*>;

/** The guns of the game, as the page lists them */
struct FGunOnPage
{
	const TCHAR* Key;         // its name on the levels server
	const TCHAR* Blueprint;
};

namespace GunSetup
{
	/** Not one of the guns, but it has its row on the page and its camo is the knife itself with its finish: karambit.opal. None: the plain one everybody has */
	const TCHAR* const Knife = TEXT("knife");
	/** The same for the gloves: the camo is the pair (ShooterComponent/Gloves.h) */
	const TCHAR* const Gloves = TEXT("gloves");
	TArrayView<const FGunOnPage> All();
	TSubclassOf<AWeapon> ClassOf(const FString& Key);
	/** Its name on the levels server; empty: not one of these guns */
	FString KeyOf(const AWeapon* Gun);
	/** Reddot_01 for DA_Reddot_01, and back */
	FString IdOf(const UWeaponAttachment* What);
	UWeaponAttachment* Find(const FString& Id);
	/** Two things that cannot be on the gun at once: they would be in the same place, or a magnifier behind a scope */
	bool Clash(const AWeapon& Plain, const UWeaponAttachment* A, const UWeaponAttachment* B);
	/** Only to be looked at, on this machine only, far away from everything */
	AWeapon* SpawnForShow(UWorld* World, TSubclassOf<AWeapon> Class, const FVector& At);
}

UCLASS()
class SHOOTER_API UGunSetupSave : public USaveGame
{
	GENERATED_BODY()
public:
	/** Gun: what is on it, with commas */
	UPROPERTY() TMap<FString, FString> Guns;
	/** Gun: its camo */
	UPROPERTY() TMap<FString, FString> Camos;
};

UCLASS()
class SHOOTER_API UGunSetups : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static UGunSetups* Get(const UObject* World);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// Class: one of the player's weapon classes (GunClasses.h). A gun that has nothing of its own there is as in general
	enum : int32 { General = -1, Open = -2 };   // Open: the one the page is at right now
	int32 AtClass = General;
	/** What is on this gun and has been opened by its level */
	FThings On(const FString& Gun, int32 Class = Open) const;
	void Put(const FString& Gun, const FThings& Things);
	/** The paint it has, if that has been opened. None: as it was made */
	FName CamoOf(const FString& Gun, int32 Class = Open) const;
	void PutCamo(const FString& Gun, FName Camo);

	/** The gun from the side in white with what is on it in amber. Drawn once, then kept. Null: not ready */
	const FSlateBrush* Picture(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things);
	/** The same from the side in its real look, camo and all, lit the same on every map. For the shop */
	const FSlateBrush* Painted(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things, FName Camo);
	/** And of something without a trigger, a grenade */
	const FSlateBrush* Painted(UWorld* World, const class UStaticMeshComponent* Thing);

private:
	/** The entry that counts; null: nothing */
	const FString* Entry(const FString& Gun, int32 Class, bool bCamo) const;
	UPROPERTY(Transient) TObjectPtr<UGunSetupSave> Mine;
	const FSlateBrush* Film(UWorld* World, TSubclassOf<AWeapon> Class, const FThings& Things, const FName* Camo, const class UStaticMeshComponent* Thing = nullptr);
	struct FPicture { TSharedPtr<FSlateBrush> Brush; double Used = 0., Made = 0.; int32 Tries = 1; bool bSure = false; TArray<TSharedPtr<struct FFilmCheck, ESPMode::ThreadSafe>> Checks; };
	TMap<FString, FPicture> Pictures;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UObject>> Kept;   // their materials
};
