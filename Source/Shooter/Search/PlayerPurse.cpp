#include "PlayerPurse.h"
#include "Net/UnrealNetwork.h"
#include "SearchGameMode.h"
#include "SearchHands.h"
#include "SearchMoney.h"
#include "Shooter/Input/ShooterBindings.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/HUD/BuyMenu.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

UPlayerPurse::UPlayerPurse()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UPlayerPurse* UPlayerPurse::Of(const APlayerController* Who) { return Who ? Who->FindComponentByClass<UPlayerPurse>() : nullptr; }
UPlayerPurse* UPlayerPurse::Here(const UObject* World)
{
	const UWorld* In = World ? World->GetWorld() : nullptr;
	return In ? Of(In->GetFirstPlayerController()) : nullptr;
}
AShooterPlayerController* UPlayerPurse::Player() const { return Cast<AShooterPlayerController>(GetOwner()); }

void UPlayerPurse::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(UPlayerPurse, Money, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPlayerPurse, bKit, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPlayerPurse, Returns, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPlayerPurse, BuyEnds, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPlayerPurse, Home, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(UPlayerPurse, Mates, COND_OwnerOnly);
}

void UPlayerPurse::TickComponent(float DeltaTime, ELevelTick Type, FActorComponentTickFunction* Function)
{
	Super::TickComponent(DeltaTime, Type, Function);
	AShooterPlayerController* PC = Player();
	if (PC == nullptr || !PC->IsLocalController() || PC->GetLocalPlayer() == nullptr || !SearchShop::IsHere(GetWorld())) return;
	if (Menu == nullptr)
	{
		Menu = CreateWidget<UBuyMenu>(PC, UBuyMenu::StaticClass());
		if (Menu) Menu->AddToViewport(30);   // over the HUD, under chat and menus
	}
	if (Menu) Menu->Watch();
}

void UPlayerPurse::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Menu) { Menu->Close(); Menu->RemoveFromParent(); }
	Menu = nullptr;
	Super::EndPlay(Reason);
}

// ---- on the player's machine ----

void UPlayerPurse::SetMoney(int32 New)
{
	const int32 Old = Money;
	if (Old == New) return;
	Money = New;
	OnRep_Money(Old);   // the host's own screen
}

void UPlayerPurse::OnRep_Money(int32 Old)
{
	LastChange = Money - Old;
	MoneyChanged = FPlatformTime::Seconds();
}

float UPlayerPurse::GetTimeLeft() const
{
	AShooterPlayerController* PC = Player();
	return PC ? BuyEnds - PC->GetServerTime() : 0.f;
}

bool UPlayerPurse::CanBuyNow() const
{
	const AShooterPlayerController* PC = Player();
	const AShooterGameState* State = GetWorld() ? GetWorld()->GetGameState<AShooterGameState>() : nullptr;
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	if (State == nullptr || Me == nullptr || Me->IsElimed() || GetTimeLeft() <= 0.f) return false;
	const ESearchPhase Phase = State->Search.Phase;
	if (Phase == ESearchPhase::Prepare) return true;
	return (Phase == ESearchPhase::Live || Phase == ESearchPhase::Planted) && FVector::Dist2D(Me->GetActorLocation(), Home) < SearchShop::BuyReach;
}

const FMatesPurse* UPlayerPurse::Find(const AShooterPlayerState* Who) const
{
	return Mates.FindByPredicate([Who](const FMatesPurse& Each) { return Each.Who == Who; });
}

int32 UPlayerPurse::CountOf(const FShopItem& Item) const
{
	const AShooterPlayerController* PC = Player();
	const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
	const UCombatComponent* Hands = Me ? Me->GetCombat() : nullptr;
	if (Hands == nullptr) return 0;
	switch (Item.Kind)
	{
	case EShopKind::Gun:   return FSearchHands::Find(Hands, Item.GetClass()) ? 1 : 0;
	case EShopKind::Frag:  return FSearchHands::GetFrags(Hands);
	case EShopKind::Smoke: return FSearchHands::Count(Hands, false);
	case EShopKind::Flash: return FSearchHands::Count(Hands, true);
	default:               return bKit ? 1 : 0;
	}
}

bool UPlayerPurse::IsAsking() const { return FPlatformTime::Seconds() - AskedAt < 2.0; }

void UPlayerPurse::Ask(int32 Item, bool bBack)
{
	if (!SearchShop::All().IsValidIndex(Item) || IsAsking() || !CanBuyNow()) return;
	AskedAt = FPlatformTime::Seconds();
	ServerAsk((uint8)Item, bBack);
}

void UPlayerPurse::ClientAnswer_Implementation(uint8 Item, bool bBack, EBuyAnswer What)
{
	AskedAt = -100.0;
	LastAnswer.Item = Item;
	LastAnswer.bBack = bBack;
	LastAnswer.What = What;
	LastAnswer.At = FPlatformTime::Seconds();
	UE_LOG(LogTemp, Log, TEXT("[Money] answer: %s %s: %s, %d left"), bBack ? TEXT("back") : TEXT("buy"), SearchShop::All().IsValidIndex(Item) ? *SearchShop::All()[Item].GetName() : TEXT("?"), *UEnum::GetValueAsString(What), Money);
}

void UPlayerPurse::ClientEarned_Implementation(EMoneyWhy Why, int32 Amount, uint8 Round)
{
	Earned.RemoveAll([Round](const FEarned& Each) { return Each.Round != Round; });
	Earned.Add({ Why, Amount, Round, FPlatformTime::Seconds() });
}

void UPlayerPurse::ServerAsk_Implementation(uint8 Item, bool bBack)
{
	const ASearchGameMode* Game = GetWorld()->GetAuthGameMode<ASearchGameMode>();
	if (USearchMoney* Shop = Game ? Game->GetMoney() : nullptr) Shop->Order(this, Item, bBack);
	else Answer(Item, bBack, EBuyAnswer::Closed);
}

bool UPlayerPurse::TakesKey(const APlayerController* Who, FName Action, bool bPad)
{
	const UPlayerPurse* Purse = Of(Who);
	if (Purse == nullptr || !Purse->CanBuyNow()) return false;
	const FKey Key = ShooterBindings::KeyFor(TEXT("Buy"), bPad);
	return Key.IsValid() && Key == ShooterBindings::KeyFor(Action, bPad);
}

bool UPlayerPurse::IsMenuOpen() const { return Menu && Menu->IsOpen(); }
void UPlayerPurse::CloseMenu() { if (Menu) Menu->Close(); }
void UPlayerPurse::ToggleMenu()
{
	if (Menu == nullptr) return;
	if (Menu->IsOpen()) Menu->Close(); else if (CanBuyNow()) Menu->Open();
}
