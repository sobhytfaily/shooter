// Tests of the weapon classes, not in the finished game:
//   class.Set <1-5> <big> <small> [smoke|flash] [camo of the big one] [things on it, with commas]
//   class.Choose <1-5>          as in the menu: tells the host
//   class.State <word>          what every player holds, as this machine sees it

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/Loadout/GunClasses.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/Loadout/PlayerGuns.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace ClassTest
{
	void Tell(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (UPlayerGuns* Guns = PC ? PC->FindComponentByClass<UPlayerGuns>() : nullptr) Guns->TellClass();
	}

	FAutoConsoleCommandWithWorldAndArgs Set(TEXT("class.Set"), TEXT("n big small [smoke|flash] [camo] [things]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		UGunClasses* Classes = UGunClasses::Get(World);
		if (Classes == nullptr || A.Num() < 3) return;
		FGunClass& Class = Classes->Change(FCString::Atoi(*A[0]) - 1);
		Class.Big = A[1];
		Class.Small = A[2];
		Class.bFlash = A.Num() > 3 && A[3] == TEXT("flash");
		if (A.Num() > 4) Class.Camos.Add(Class.Big, A[4]);
		if (A.Num() > 5) Class.Guns.Add(Class.Big, A[5]);
		Classes->Save();
		Tell(World);
	}));

	FAutoConsoleCommandWithWorldAndArgs Choose(TEXT("class.Choose"), TEXT("n"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		if (UGunClasses* Classes = UGunClasses::Get(World); Classes && A.Num()) { Classes->Choose(FCString::Atoi(*A[0]) - 1); Tell(World); }
	}));

	FAutoConsoleCommandWithWorldAndArgs State(TEXT("class.State"), TEXT("word"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
	{
		const FString Word = A.Num() ? A[0] : FString();
		auto Say = [](AWeapon* Gun) { return Gun == nullptr ? FString(TEXT("-")) : FString::Printf(TEXT("%s/%s/%s %d"), *GunSetup::KeyOf(Gun), *Gun->GetCamo().ToString(), *FString::JoinBy(Gun->GetAttachedAll(), TEXT(","), [](const UWeaponAttachment* What) { return GunSetup::IdOf(What); }), Gun->GetAmmo()); };
		int32 Lying = 0;
		for (TActorIterator<AWeapon> It(World); It; ++It) Lying += It->bFromClass && It->GetWeaponState() == EWeaponState::EWS_Dropped;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			const UCombatComponent* Combat = It->GetCombat();
			if (Combat == nullptr || It->IsElimed() || !It->IsPlayerControlled()) continue;
			UE_LOG(LogTemp, Display, TEXT("[ClassState] %s | %s%s | hand %s | back %s | %s | lying %d"), *Word, *It->GetName(), It->IsLocallyControlled() ? TEXT(" own") : TEXT(""), *Say(Combat->GetHudEquippedWeapon()), *Say(Combat->GetHudSecondaryWeapon()), Combat->HasFlash() ? TEXT("flash") : TEXT("smoke"), Lying);
		}
		UE_LOG(LogTemp, Display, TEXT("[ClassState] %s | on %d, in this match %d"), *Word, GunClasses::IsOn(), UPlayerGuns::HasClasses(World->GetFirstPlayerController()));
	}));
}
#endif
