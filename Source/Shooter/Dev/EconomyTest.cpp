// Console commands to try the shop of Search and Destroy in hidden runs: eco.Buy, eco.Back, eco.Money, eco.Look, eco.Menu, eco.Map

#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/BuyMenu.h"
#include "Shooter/PickUps/PickUp.h"
#include "Shooter/PickUps/PickUpSpawnPoint.h"
#include "Shooter/PickUps/ThrowablesBox.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/Search/SearchHands.h"
#include "Shooter/Search/SearchMoney.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponAttachment.h"

namespace
{
	int32 ItemFrom(const FString& Word)
	{
		return Word.IsNumeric() ? FCString::Atoi(*Word) : SearchShop::All().IndexOfByPredicate([&](const FShopItem& Each) { return (Each.IsGun() ? FString(LevelGuns::Key(Each.Gun)) : FString(Each.Name).Replace(TEXT(" "), TEXT(""))).StartsWith(Word, ESearchCase::IgnoreCase); });
	}

	// eco.Buy ak [raw] [times]: raw goes straight to the server, as often as wanted at once
	void Shop(const TArray<FString>& Args, UWorld* World, bool bBack)
	{
		UPlayerPurse* Purse = UPlayerPurse::Here(World);
		const int32 Item = Args.Num() ? ItemFrom(Args[0]) : INDEX_NONE;
		if (Purse == nullptr || Item == INDEX_NONE) return;
		UE_LOG(LogTemp, Display, TEXT("[Eco] asks to %s %s with %d, open %d for %.1f s"), bBack ? TEXT("return") : TEXT("buy"), *SearchShop::All()[Item].GetName(), Purse->Money, Purse->CanBuyNow(), Purse->GetTimeLeft());
		if (!Args.Contains(TEXT("raw"))) { Purse->Ask(Item, bBack); Purse->Ask(Item, bBack); return; }   // twice: the second one must go nowhere
		for (int32 i = 0; i < (Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 1); ++i) Purse->TestAsk(Item, bBack);
	}

	FString Describe(AWeapon* Gun)
	{
		if (Gun == nullptr) return TEXT("-");
		TArray<FString> Things;
		for (const UWeaponAttachment* Each : Gun->GetAttachedAll()) if (Each) Things.Add(Each->GetName());
		return FString::Printf(TEXT("%s%s %d/%d camo %s (%s) [%s]"), *Gun->GetName(), Gun->bDestroyWeapon ? TEXT(" free") : TEXT(""), Gun->GetAmmo(), Gun->GetMagCapacity(), *Gun->GetCamo().ToString(), *Gun->GetCamoOf(), *FString::Join(Things, TEXT(",")));
	}

	void Look(const TArray<FString>& Args, UWorld* World)
	{
		const AShooterGameState* GS = World->GetGameState<AShooterGameState>();
		const ASearchGameMode* Game = World->GetAuthGameMode<ASearchGameMode>();
		const UPlayerPurse* Mine = UPlayerPurse::Here(World);
		if (GS == nullptr || Mine == nullptr) return;
		UE_LOG(LogTemp, Display, TEXT("[Eco] %s round %d phase %d: purse %d kit %d returns %x open %d %.1f s, mates %d"), Game ? TEXT("server") : TEXT("client"), GS->Search.Round, (int32)GS->Search.Phase, Mine->Money, Mine->bKit, Mine->Returns, Mine->CanBuyNow(), Mine->GetTimeLeft(), Mine->Mates.Num());
		for (const FMatesPurse& Each : Mine->Mates) UE_LOG(LogTemp, Display, TEXT("[Eco]   mate %s %d %s kit %d"), Each.Who ? *Each.Who->GetPlayerName() : TEXT("?"), Each.Money, *LevelGuns::Label(LevelGuns::Key((ELevelGun)Each.Gun)), Each.bKit);
		for (TActorIterator<AShooterCharacter> It(World); It; ++It)
		{
			const UCombatComponent* Hands = It->GetCombat();
			const AShooterPlayerState* Who = It->GetPlayerState<AShooterPlayerState>();
			const FAccount* Account = Game && Game->GetMoney() ? Game->GetMoney()->Look(Who) : nullptr;
			if (Hands == nullptr || (Args.Contains(TEXT("me")) && !It->IsLocallyControlled())) continue;
			UE_LOG(LogTemp, Display, TEXT("[Eco]   %s team %d%s money %d | hand %s | back %s | frags %d smokes %d flashes %d"), Who ? *Who->GetPlayerName() : TEXT("?"), (int32)It->GetTeam(), It->IsElimed() ? TEXT(" dead") : TEXT(""), Account ? Account->Money : -1,
				*Describe(Hands->GetHudEquippedWeapon()), *Describe(Hands->GetHudSecondaryWeapon()), FSearchHands::GetFrags(Hands), FSearchHands::Count(Hands, false), FSearchHands::Count(Hands, true));
		}
	}

	void Map(const TArray<FString>& Args, UWorld* World)
	{
		int32 Racks = 0, Guns = 0, Left = 0, Points = 0, Cases = 0, Boxes = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (const AWeapon* Gun = Cast<AWeapon>(*It)) { if (Gun->GetOwner() == nullptr && Gun->GetWeaponTypeConst() != EWeaponType::EWT_Flag) ++(Gun->IsLeftBehind() ? Left : Guns); }
			else if (It->IsA<APickUpSpawnPoint>()) ++Points;
			else if (It->IsA<APickUp>()) ++Cases;
			else if (It->IsA<AThrowablesBox>()) ++Boxes;
			else if (const AStaticMeshActor* Prop = Cast<AStaticMeshActor>(*It); Prop && Prop->GetStaticMeshComponent()->GetStaticMesh() && Prop->GetStaticMeshComponent()->GetStaticMesh()->GetName().Contains(TEXT("Prop_Gunrack"))) ++Racks;
		}
		UE_LOG(LogTemp, Display, TEXT("[Eco] on the map: %d racks, %d guns waiting, %d guns dropped, %d spawn points, %d pick-ups, %d grenade boxes"), Racks, Guns, Left, Points, Cases, Boxes);
	}

	FAutoConsoleCommandWithWorldAndArgs GBuy(TEXT("eco.Buy"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Shop(Args, World, false); }));
	FAutoConsoleCommandWithWorldAndArgs GBack(TEXT("eco.Back"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Shop(Args, World, true); }));
	FAutoConsoleCommandWithWorldAndArgs GLook(TEXT("eco.Look"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Look));
	FAutoConsoleCommandWithWorldAndArgs GMap(TEXT("eco.Map"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Map));
	FAutoConsoleCommandWithWorldAndArgs GMenu(TEXT("eco.Menu"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (UPlayerPurse* Purse = UPlayerPurse::Here(World)) Purse->ToggleMenu(); }));
	// The bomb, planted before the first real defender
	FAutoConsoleCommandWithWorldAndArgs GPlant(TEXT("eco.Plant"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		ABomb* Bomb = ABomb::Get(World);
		for (TActorIterator<AShooterCharacter> It(World); It && Bomb; ++It) if (It->IsPlayerControlled() && !It->IsElimed() && It->GetTeam() == AShooterGameState::Defenders) { Bomb->TestPlant(It->GetActorLocation() + It->GetActorForwardVector() * 80.f); return; }
	}));
	// eco.Money 5000: for every real player of the match
	FAutoConsoleCommandWithWorldAndArgs GMoney(TEXT("eco.Money"), TEXT(""), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		const ASearchGameMode* Game = World->GetAuthGameMode<ASearchGameMode>();
		if (Game == nullptr || Game->GetMoney() == nullptr || Args.Num() == 0) return;
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It) if (AShooterPlayerState* Who = It->IsValid() ? It->Get()->GetPlayerState<AShooterPlayerState>() : nullptr) Game->GetMoney()->TestSet(Who, FCString::Atoi(*Args[0]));
	}));
}
#endif
