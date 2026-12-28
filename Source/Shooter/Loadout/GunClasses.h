// Five weapon classes of one's own: a big gun, a pistol, smoke or flash and a knife, each gun with its own things and camo. Made on the
// CLASSES page, kept on this machine; the host arms every new life with the one that is chosen (UPlayerGuns). Not in Search and Destroy,
// where guns are bought, and not on the range. Shooter.Classes 0 on the host is a match without them. docs/systems/classes.md

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GunClasses.generated.h"

namespace GunClasses
{
	constexpr int32 Num = 5, LongestName = 14;
	/** The whole system, menus and all. In a match the host's word counts (UPlayerGuns::HasClasses) */
	SHOOTER_API bool IsOn();
	/** The keys of the guns that can be in a class. Rocket and grenade launcher are not among them: they are found on the map */
	const TArray<FString>& Big();
	const TArray<FString>& Small();
}

USTRUCT()
struct FGunClass
{
	GENERATED_BODY()
	UPROPERTY() FString Name;
	UPROPERTY() FString Big;
	UPROPERTY() FString Small;
	UPROPERTY() bool bFlash = false;
	/** What is on a gun and its camo, as in UGunSetupSave. A gun without an entry is as on the WEAPONS page */
	UPROPERTY() TMap<FString, FString> Guns;
	UPROPERTY() TMap<FString, FString> Camos;
};

UCLASS()
class SHOOTER_API UGunClassSave : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Version = 1;
	UPROPERTY() int32 Chosen = 0;
	UPROPERTY() TArray<FGunClass> All;
};

UCLASS()
class SHOOTER_API UGunClasses : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	static UGunClasses* Get(const UObject* World);
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	int32 GetChosen() const { return Mine->Chosen; }
	const FGunClass& At(int32 Which) const { return Mine->All[FMath::Clamp(Which, 0, Mine->All.Num() - 1)]; }
	/** To change it; Save afterwards */
	FGunClass& Change(int32 Which) { return Mine->All[FMath::Clamp(Which, 0, Mine->All.Num() - 1)]; }
	void Save();
	void Choose(int32 Which);
	/** The next gun of the same kind */
	void Turn(int32 Which, bool bBig, int32 Step);

private:
	UPROPERTY(Transient) TObjectPtr<UGunClassSave> Mine;
};
