#include "GunClasses.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace GunClasses
{
	static TAutoConsoleVariable<int32> Switch(TEXT("Shooter.Classes"), 1, TEXT("1: weapon classes, made in the menu and worn from the next life on. The host decides for a match."));

	bool IsOn()
	{
#if !UE_BUILD_SHIPPING
		static const bool bAsked = FParse::Param(FCommandLine::Get(), TEXT("Classes"));
		if (bAsked) return true;
#endif
		return Switch.GetValueOnGameThread() != 0;
	}

	const TArray<FString>& Big() { static const TArray<FString> Keys = { TEXT("ar"), TEXT("ak"), TEXT("smg"), TEXT("shotgun"), TEXT("lmg"), TEXT("marksman"), TEXT("sniper") }; return Keys; }
	const TArray<FString>& Small() { static const TArray<FString> Keys = { TEXT("pistol"), TEXT("glock"), TEXT("deagle") }; return Keys; }

	/** A script's tries stay out of the player's own */
	const TCHAR* Slot()
	{
		static const bool bScript = FCString::Stristr(FCommandLine::Get(), TEXT("-Playtest=")) != nullptr;
		return bScript ? TEXT("GunClassesTest") : TEXT("GunClasses");
	}
}

UGunClasses* UGunClasses::Get(const UObject* World)
{
	const UWorld* Here = World ? World->GetWorld() : nullptr;
	return Here && Here->GetGameInstance() ? Here->GetGameInstance()->GetSubsystem<UGunClasses>() : nullptr;
}

void UGunClasses::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Mine = Cast<UGunClassSave>(UGameplayStatics::LoadGameFromSlot(GunClasses::Slot(), 0));
	if (Mine == nullptr) Mine = NewObject<UGunClassSave>(this);
	struct FFirst { const TCHAR* Name; const TCHAR* Big; const TCHAR* Small; bool bFlash; };
	static const FFirst First[] = { { TEXT("ASSAULT"), TEXT("ar"), TEXT("pistol"), false }, { TEXT("RUSH"), TEXT("smg"), TEXT("glock"), true }, { TEXT("BREACH"), TEXT("shotgun"), TEXT("pistol"), true },
		{ TEXT("SNIPER"), TEXT("sniper"), TEXT("glock"), false }, { TEXT("SUPPORT"), TEXT("lmg"), TEXT("pistol"), false } };
	Mine->All.SetNum(GunClasses::Num);
	for (int32 i = 0; i < GunClasses::Num; ++i)
	{
		FGunClass& Each = Mine->All[i];
		// Also what a later version of the game no longer knows
		if (!GunClasses::Big().Contains(Each.Big)) Each.Big = First[i].Big;
		if (!GunClasses::Small().Contains(Each.Small)) { Each.Small = First[i].Small; Each.bFlash = First[i].bFlash; }
		if (Each.Name.IsEmpty()) Each.Name = First[i].Name;
	}
	Mine->Chosen = FMath::Clamp(Mine->Chosen, 0, GunClasses::Num - 1);
}

void UGunClasses::Save() { UGameplayStatics::AsyncSaveGameToSlot(Mine, GunClasses::Slot(), 0); }

void UGunClasses::Choose(int32 Which)
{
	Which = FMath::Clamp(Which, 0, GunClasses::Num - 1);
	if (Which == Mine->Chosen) return;
	Mine->Chosen = Which;
	Save();
}

void UGunClasses::Turn(int32 Which, bool bBig, int32 Step)
{
	const TArray<FString>& Keys = bBig ? GunClasses::Big() : GunClasses::Small();
	FString& Has = bBig ? Change(Which).Big : Change(Which).Small;
	Has = Keys[(FMath::Max(0, Keys.IndexOfByKey(Has)) + Step + Keys.Num()) % Keys.Num()];
	Save();
}
