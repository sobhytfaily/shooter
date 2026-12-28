// The guns somebody carries in Search and Destroy: one pistol and one bigger gun, each in its own place. Server only, besides SameKind

#pragma once

#include "CoreMinimal.h"
#include "SearchHands.generated.h"

class AShooterCharacter;
class AWeapon;
class UCombatComponent;
class UWeaponAttachment;

/** A gun without the gun: enough to make the same one again for the next round */
USTRUCT()
struct FKeptGun
{
	GENERATED_BODY()
	UPROPERTY() TSubclassOf<AWeapon> Class;
	UPROPERTY() TArray<TObjectPtr<UWeaponAttachment>> Things;
	UPROPERTY() FName Camo;
	UPROPERTY() FString CamoOf;
	UPROPERTY() bool bOwn = false;   // its holder's own build: then it is dressed as every other gun of theirs
};

/** What somebody takes along into the next round */
USTRUCT()
struct FKeptThings
{
	GENERATED_BODY()
	UPROPERTY() FKeptGun Big;
	UPROPERTY() FKeptGun Pistol;
	UPROPERTY() int32 Frags = 0;
	UPROPERTY() int32 Smokes = 0;
	UPROPERTY() int32 Flashes = 0;
};

struct FSearchHands
{
	static bool IsPistol(const AWeapon* Gun);
	/** The gun that has to go when this one comes */
	static AWeapon* SameKind(const UCombatComponent* Hands, const AWeapon* As);
	static AWeapon* Find(const UCombatComponent* Hands, const UClass* Class);
	static bool Has(const UCombatComponent* Hands, const AWeapon* Gun);
	/** Nothing going on that a new gun would break */
	static bool AreFree(const AShooterCharacter* Who);

	/** It takes the place of its kind, the old one falls. bUp: into the hand whatever is there now */
	static void Take(UCombatComponent* Hands, AWeapon* Gun, bool bUp);
	/** A new one as the shop sells it, with its buyer's own things on it */
	static AWeapon* Give(AShooterCharacter* Who, TSubclassOf<AWeapon> Class, bool bUp);
	/** Gone without a trace; the other gun comes up. A pistol leaves the one everybody starts with behind */
	static void Remove(AShooterCharacter* Who, AWeapon* Gun);

	/** A soldier with a weapon class at the start of a life: the pistol they began with makes room for these two */
	static void Start(AShooterCharacter* Who, TSubclassOf<AWeapon> Small, TSubclassOf<AWeapon> Big, bool bFlash);

	static void Keep(const AShooterCharacter* Who, FKeptThings& Out);
	/** A soldier for a new round: full pockets and what was kept */
	static void Arm(AShooterCharacter* Who, const FKeptThings& Kept);

	// Smokes and flashes are counted apart here. In every other mode there is one count, and a switch what they are
	static int32 Count(const UCombatComponent* Hands, bool bFlash);
	static int32 GetFrags(const UCombatComponent* Hands);
	/** Smokes and flashes together */
	static void AddFrag(UCombatComponent* Hands, int32 Amount);
	static void AddTactical(UCombatComponent* Hands, bool bFlash, int32 Amount);
	/** The last smoke is thrown: the flashes come forward */
	static void Tidy(UCombatComponent* Hands);

private:
	static void Release(UCombatComponent* Hands, AWeapon* Gun);
};
