#include "SearchMoney.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "SearchGameMode.h"
#include "Shooter/PlayerController/ShooterPlayerController.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace
{
	int32 Side(ETeam Team) { return Team == AShooterGameState::Attackers ? 0 : 1; }
	int32 ItemOf(ELevelGun Gun) { return SearchShop::All().IndexOfByPredicate([Gun](const FShopItem& Each) { return Each.IsGun() && Each.Gun == Gun; }); }
	int32 ItemOf(EShopKind Kind) { return SearchShop::All().IndexOfByPredicate([Kind](const FShopItem& Each) { return Each.Kind == Kind; }); }
	ELevelGun GunOf(const UClass* Class)
	{
		const FShopItem* Found = Class ? SearchShop::All().FindByPredicate([Class](const FShopItem& Each) { return Each.IsGun() && Each.GetClass() == Class; }) : nullptr;
		return Found ? Found->Gun : ELevelGun::Other;
	}
	AWeapon* BigGun(const UCombatComponent* Hands)
	{
		if (Hands) for (AWeapon* Each : { Hands->GetHudEquippedWeapon(), Hands->GetHudSecondaryWeapon() }) if (IsValid(Each) && !FSearchHands::IsPistol(Each)) return Each;
		return nullptr;
	}
	AWeapon* Pistol(const UCombatComponent* Hands)
	{
		if (Hands) for (AWeapon* Each : { Hands->GetHudEquippedWeapon(), Hands->GetHudSecondaryWeapon() }) if (FSearchHands::IsPistol(Each)) return Each;
		return nullptr;
	}
	constexpr float Patience = 1.5f;   // an order waits this long for a throw or a swap to end
	constexpr float Late = 0.35f;      // it was sent in time and arrived a little after
}

USearchMoney* USearchMoney::Make(ASearchGameMode* Game) { return NewObject<USearchMoney>(Game); }
ASearchGameMode* USearchMoney::Game() const { return Cast<ASearchGameMode>(GetOuter()); }
AShooterGameState* USearchMoney::State() const { return Game() ? Game()->GetGameState<AShooterGameState>() : nullptr; }
float USearchMoney::Now() const { return Game()->GetWorld()->GetTimeSeconds(); }

// ---- accounts ----

FString USearchMoney::NameFor(const AShooterPlayerState* Who) const
{
	if (Who == nullptr) return FString();
	const FString ById = TEXT("#") + Who->GetName();   // bots all have the player id 0
	if (Who->IsABot() || !Who->GetUniqueId().IsValid()) return ById;
	const FString Name = Who->GetUniqueId().ToString();
	// The same account twice, as in a test on one machine
	const FAccount* Taken = Accounts.Find(Name);
	return Taken && Taken->Who.IsValid() && Taken->Who != Who && !Taken->Who->IsInactive() ? ById : Name;
}

FAccount* USearchMoney::Of(const AShooterPlayerState* Who)
{
	FAccount* Found = Who ? Accounts.Find(NameFor(Who)) : nullptr;
	return Found && Found->Who == Who ? Found : nullptr;
}
const FAccount* USearchMoney::Look(const AShooterPlayerState* Who) const { return const_cast<USearchMoney*>(this)->Of(Who); }

FAccount& USearchMoney::Open(AShooterPlayerState* Who)
{
	if (FAccount* Known = Of(Who)) return *Known;
	const FString Name = NameFor(Who);
	if (FAccount* Back = Accounts.Find(Name))   // somebody who had left: with the money they had, and nothing else
	{
		const int32 Money = Back->Money;
		*Back = FAccount();
		Back->Who = Who;
		Back->Money = Money;
		return *Back;
	}
	// New in the match: as much as the poorest of the team, nobody gains by coming in
	int32 Least = SearchShop::MostMoney;
	bool bAny = false;
	for (const TPair<FString, FAccount>& Each : Accounts)
	{
		if (!Each.Value.Who.IsValid() || Each.Value.Who->GetTeam() != Who->GetTeam()) continue;
		int32 Whole = Each.Value.Money;
		for (const FBought& Thing : Each.Value.Bought) Whole += Thing.Price;
		Least = FMath::Min(Least, Whole);
		bAny = true;
	}
	FAccount& New = Accounts.Add(Name);
	New.Who = Who;
	New.Money = bAny && !bFirstRound ? FMath::Max(Least, SearchShop::StartMoney) : SearchShop::StartMoney;
	return New;
}

UPlayerPurse* USearchMoney::PurseOf(const FAccount& Account) const
{
	return Account.Who.IsValid() ? UPlayerPurse::Of(Cast<APlayerController>(Account.Who->GetOwningController())) : nullptr;
}

void USearchMoney::Pay(FAccount& Account, int32 Amount, EMoneyWhy Why)
{
	const int32 New = FMath::Clamp(Account.Money + Amount, 0, SearchShop::MostMoney), Real = New - Account.Money;
	Account.Money = New;
	Account.Won += Real;
	UPlayerPurse* Purse = PurseOf(Account);
	if (Purse == nullptr) return;
	Purse->SetMoney(New);
	if (Real != 0) Purse->Tell(Why, Real, State()->Search.Round);
}

void USearchMoney::Clear(FAccount& Account)
{
	Account.Kept = FKeptThings();
	Account.bKeptKit = Account.bKit = false;
	Account.Bought.Reset();
	Account.Pending = -1;
}

// ---- the course of a round ----

void USearchMoney::Remember()
{
	for (auto It = Accounts.CreateIterator(); It; ++It)
	{
		FAccount& Each = It->Value;
		if (!Each.Who.IsValid() && It->Key.StartsWith(TEXT("#"))) { It.RemoveCurrent(); continue; }
		const bool bKit = Each.bKit;
		Clear(Each);
		Each.bKit = bKit;   // looked at below: only who still stands keeps it
	}
	for (TActorIterator<AShooterCharacter> It(Game()->GetWorld()); It; ++It)
	{
		if (It->IsElimed()) continue;
		FAccount* Account = Of(It->GetPlayerState<AShooterPlayerState>());
		if (Account == nullptr || Account->Body != *It) continue;
		FSearchHands::Keep(*It, Account->Kept);
		Account->bKeptKit = HasKit(*It);
	}
}

void USearchMoney::Reset()
{
	for (TPair<FString, FAccount>& Each : Accounts)
	{
		Clear(Each.Value);
		Each.Value.Money = SearchShop::StartMoney;
		Each.Value.Team = ETeam::ET_NoTeam;
	}
	Losses[0] = Losses[1] = 0;
	bFirstRound = true;
}

void USearchMoney::FillAll()
{
	for (TPair<FString, FAccount>& Each : Accounts) Each.Value.Money = SearchShop::MostMoney;
	NextShow = 0.f;
}

void USearchMoney::TakeBack(FAccount& Account)
{
	for (const FBought& Each : Account.Bought)
	{
		if (Each.Gun.IsValid())
		{
			const AActor* Holder = Each.Gun->GetOwner();
			if (Holder && Holder != Account.Body.Get()) continue;   // a mate has it already
			Each.Gun->Destroy();
		}
		else if (SearchShop::All()[Each.Item].IsGun()) continue;
		Account.Money += Each.Price;
	}
	Account.Bought.Reset();
	Account.bKit = Account.bKeptKit;
	Account.Money = FMath::Min(Account.Money, SearchShop::MostMoney);
}

void USearchMoney::Arm(AShooterCharacter* Who)
{
	AShooterPlayerState* Player = Who ? Who->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AShooterGameState* GS = State();
	if (Player == nullptr || Player->GetTeam() == ETeam::ET_NoTeam || Who->IsElimed() || GS->Search.Phase != ESearchPhase::Prepare) return;
	FAccount& Account = Open(Player);
	const int32 Round = GS->Search.Round;
	if (Account.Body == Who) return;
	if (Account.Round == Round && Account.Bought.Num()) TakeBack(Account);
	if (Account.Team != ETeam::ET_NoTeam && Account.Team != Player->GetTeam()) { Account.Kept = FKeptThings(); Account.bKeptKit = false; }   // went over to the others
	Account.Team = Player->GetTeam();
	Account.bKit = Account.bKeptKit && Account.Team == AShooterGameState::Defenders;
	Account.Body = Who;
	Account.Round = Round;
	Account.ArmedAt = Now();
	Account.Home = Who->GetActorLocation();
	Account.Bought.Reset();
	Account.Pending = -1;
	Account.Wishes.Reset();
	Account.bPlanned = false;
	Account.Spent = Account.Won = 0;
	Account.List.Reset();
	FSearchHands::Arm(Who, Account.Kept);
	NextShow = 0.f;
}

void USearchMoney::GoLive() { BuyEnds = Now() + SearchShop::BuySeconds; }

void USearchMoney::EndRound(ETeam Winner, ERoundEnd How)
{
	const int32 Round = State()->Search.Round;
	const bool bBomb = How == ERoundEnd::Exploded || How == ERoundEnd::Defused;
	UE_LOG(LogTemp, Log, TEXT("[Money] round %d to the %s, %s. losses in a row: attackers %d, defenders %d"), Round, Winner == AShooterGameState::Attackers ? TEXT("attackers") : TEXT("defenders"), *UEnum::GetValueAsString(How), Losses[0], Losses[1]);
	for (TPair<FString, FAccount>& Pair : Accounts)
	{
		FAccount& Each = Pair.Value;
		if (!Each.Who.IsValid() || Each.Who->IsInactive() || Each.Round != Round || Each.Team == ETeam::ET_NoTeam) continue;
		const int32 Before = Each.Money;
		const bool bAlive = Each.Body.IsValid() && !Each.Body->IsElimed();
		if (Each.Team == Winner) Pay(Each, bBomb ? SearchShop::WonByBomb : SearchShop::WonRound, EMoneyWhy::Won);
		// Out of time and still standing: they never tried
		else if (!(How == ERoundEnd::TimeUp && Each.Team == AShooterGameState::Attackers && bAlive))
		{
			Pay(Each, SearchShop::ForLoss(Losses[Side(Each.Team)]), EMoneyWhy::Lost);
			if (How == ERoundEnd::Defused) Pay(Each, SearchShop::PlantedAndLost, EMoneyWhy::PlantedLost);
		}
		const UCombatComponent* Hands = bAlive ? Each.Body->GetCombat() : nullptr;
		const AWeapon* Gun = BigGun(Hands) ? BigGun(Hands) : Pistol(Hands);
		UE_LOG(LogTemp, Log, TEXT("[Money] r%d %s %-14s begins %5d spent %5d earned %5d ends %5d %s %s | %s"), Round, Each.Team == AShooterGameState::Attackers ? TEXT("ATT") : TEXT("DEF"), *Each.Who->GetPlayerName().Left(14),
			Each.Money - Each.Won + Each.Spent, Each.Spent, Each.Won, Each.Money, bAlive ? TEXT("alive") : TEXT("dead "), Gun ? *LevelGuns::Label(LevelGuns::Key(GunOf(Gun->GetClass()))) : TEXT("-"), *Each.List);
		ensure(Before >= 0);
	}
	const int32 Won = Side(Winner), Lost = 1 - Won;
	Losses[Lost] = FMath::Min(Losses[Lost] + 1, SearchShop::LostSteps);
	Losses[Won] = FMath::Max(Losses[Won] - 1, 0);
	bFirstRound = false;
	NextShow = 0.f;
}

void USearchMoney::Tick()
{
	const AShooterGameState* GS = State();
	const bool bPrepare = GS->Search.Phase == ESearchPhase::Prepare;
	if (bPrepare) BuyEnds = GS->Search.PhaseEnd + SearchShop::BuySeconds;
	for (TActorIterator<AShooterCharacter> It(Game()->GetWorld()); It; ++It)
	{
		if (It->IsElimed()) continue;
		FSearchHands::Tidy(It->GetCombat());
		if (!bPrepare) continue;
		FAccount* Account = Of(It->GetPlayerState<AShooterPlayerState>());
		if (Account == nullptr || Account->Body != *It) { Arm(*It); Account = Of(It->GetPlayerState<AShooterPlayerState>()); }
		if (Account && Account->Body == *It) Account->Home = It->GetActorLocation();   // some are moved to their own side's place a moment later
	}
	for (TPair<FString, FAccount>& Pair : Accounts)
	{
		FAccount& Each = Pair.Value;
		if (!Each.Who.IsValid()) continue;
		if (Each.Pending >= 0)
		{
			const bool bOver = Now() > Each.PendingUntil;
			if (FSearchHands::AreFree(Each.Body.Get()) || bOver || CanShop(Each) != EBuyAnswer::Done)
			{
				const int32 Item = Each.Pending;
				Each.Pending = -1;
				const EBuyAnswer What = Each.bPendingBack ? Return(Each, Item) : Buy(Each, Item);
				if (UPlayerPurse* Purse = PurseOf(Each)) Purse->Answer(Item, Each.bPendingBack, What);
			}
		}
		if (Each.Who->IsABot() && Each.Round == GS->Search.Round) ShopFor(Each);
	}
	if (Now() >= NextShow) Show();
}

void USearchMoney::Show()
{
	NextShow = Now() + 0.2f;
	TArray<FMatesPurse> Teams[2];
	for (TPair<FString, FAccount>& Pair : Accounts)
	{
		FAccount& Each = Pair.Value;
		if (!Each.Who.IsValid() || Each.Who->IsInactive() || Each.Who->GetTeam() == ETeam::ET_NoTeam) continue;
		FMatesPurse Mate;
		Mate.Who = Each.Who.Get();
		Mate.Money = Each.Money;
		Mate.bKit = Each.bKit && Each.Body.IsValid() && !Each.Body->IsElimed();
		const UCombatComponent* Hands = Each.Body.IsValid() && !Each.Body->IsElimed() ? Each.Body->GetCombat() : nullptr;
		const AWeapon* Gun = BigGun(Hands) ? BigGun(Hands) : Pistol(Hands);
		if (Gun) Mate.Gun = (uint8)GunOf(Gun->GetClass());
		Teams[Side(Each.Who->GetTeam())].Add(Mate);
	}
	for (TArray<FMatesPurse>& Team : Teams) Team.Sort([](const FMatesPurse& A, const FMatesPurse& B) { return A.Who->GetUniqueID() < B.Who->GetUniqueID(); });
	for (TPair<FString, FAccount>& Pair : Accounts)
	{
		FAccount& Each = Pair.Value;
		UPlayerPurse* Purse = PurseOf(Each);
		if (Purse == nullptr) continue;
		Purse->SetMoney(Each.Money);
		Purse->bKit = Each.bKit && Each.Body.IsValid() && !Each.Body->IsElimed();
		Purse->BuyEnds = BuyEnds;
		Purse->Home = Each.Home;
		uint16 Returns = 0;
		if (CanShop(Each) == EBuyAnswer::Done) for (int32 i = 0; i < SearchShop::All().Num(); ++i) if (FindReturn(Each, i) != INDEX_NONE) Returns |= 1 << i;
		Purse->Returns = Returns;
		const TArray<FMatesPurse>& Mine = Teams[Side(Each.Who->GetTeam())];
		if (Purse->Mates != Mine) Purse->Mates = Mine;
	}
}

// ---- events ----

void USearchMoney::OnKill(AController* By, const AShooterCharacter* Victim, AController* VictimMind)
{
	const AShooterPlayerState* Killer = By ? By->GetPlayerState<AShooterPlayerState>() : nullptr;
	const AShooterPlayerState* Killed = VictimMind ? VictimMind->GetPlayerState<AShooterPlayerState>() : nullptr;
	const ESearchPhase Phase = State()->Search.Phase;
	if (Killer == nullptr || Killer == Killed || Victim == nullptr || (Phase != ESearchPhase::Live && Phase != ESearchPhase::Planted)) return;
	FAccount* Account = Of(Killer);
	if (Account == nullptr) return;
	if (Killer->IsMateOf(Killed)) Pay(*Account, SearchShop::KilledMate, EMoneyWhy::Mate);
	else Pay(*Account, SearchShop::ForKill((ELevelGun)Victim->LastDamageGun, Victim->LastDamageCause == AShooterCharacter::CauseKnife), EMoneyWhy::Kill);
}

void USearchMoney::OnBombUsed(AShooterCharacter* By, bool bDefused)
{
	if (FAccount* Account = Of(By ? By->GetPlayerState<AShooterPlayerState>() : nullptr)) Pay(*Account, bDefused ? SearchShop::Defused : SearchShop::Planted, bDefused ? EMoneyWhy::Defuse : EMoneyWhy::Plant);
}

bool USearchMoney::HasKit(const AShooterCharacter* Who) const
{
	const FAccount* Account = Look(Who ? Who->GetPlayerState<AShooterPlayerState>() : nullptr);
	return Account && Account->bKit && Account->Body == Who && Account->Team == AShooterGameState::Defenders;
}

// ---- the shop ----

EBuyAnswer USearchMoney::CanShop(const FAccount& Account) const
{
	const AShooterCharacter* Who = Account.Body.Get();
	const AShooterGameState* GS = State();
	const ESearchPhase Phase = GS->Search.Phase;
	if (Who == nullptr || Who->IsElimed() || Account.Round != GS->Search.Round) return EBuyAnswer::Closed;
	if (Phase == ESearchPhase::Prepare) return EBuyAnswer::Done;
	if ((Phase != ESearchPhase::Live && Phase != ESearchPhase::Planted) || Now() > BuyEnds + Late) return EBuyAnswer::Closed;
	return FVector::Dist2D(Who->GetActorLocation(), Account.Home) < SearchShop::BuyReach + 60.f ? EBuyAnswer::Done : EBuyAnswer::Closed;
}

EBuyAnswer USearchMoney::Buy(FAccount& Account, int32 Which)
{
	if (const EBuyAnswer Open = CanShop(Account); Open != EBuyAnswer::Done) return Open;
	const FShopItem& Item = SearchShop::All()[Which];
	AShooterCharacter* Who = Account.Body.Get();
	UCombatComponent* Hands = Who->GetCombat();
	if (Hands == nullptr || !FSearchHands::AreFree(Who)) return EBuyAnswer::Busy;
	switch (Item.Kind)
	{
	case EShopKind::Gun:   if (FSearchHands::Find(Hands, Item.GetClass())) return EBuyAnswer::Have; break;
	case EShopKind::Frag:  if (FSearchHands::GetFrags(Hands) >= SearchShop::MostOf(Item.Kind)) return EBuyAnswer::Full; break;
	case EShopKind::Smoke:
	case EShopKind::Flash: if (FSearchHands::Count(Hands, true) + FSearchHands::Count(Hands, false) >= SearchShop::MostTactical) return EBuyAnswer::Full; break;
	case EShopKind::Kit:
		if (Account.Team != AShooterGameState::Defenders) return EBuyAnswer::Closed;
		if (Account.bKit) return EBuyAnswer::Have;
		break;
	}
	if (Account.Money < Item.Price) return EBuyAnswer::NoMoney;

	FBought Thing;
	Thing.Item = Which;
	Thing.Price = Item.Price;
	switch (Item.Kind)
	{
	case EShopKind::Gun:
		Thing.Gun = FSearchHands::Give(Who, Item.GetClass(), !Item.IsPistol() || FSearchHands::IsPistol(Hands->GetHudEquippedWeapon()));
		if (!Thing.Gun.IsValid()) return EBuyAnswer::Busy;   // nothing given, nothing paid
		break;
	case EShopKind::Frag:  FSearchHands::AddFrag(Hands, 1); break;
	case EShopKind::Smoke: FSearchHands::AddTactical(Hands, false, 1); break;
	case EShopKind::Flash: FSearchHands::AddTactical(Hands, true, 1); break;
	case EShopKind::Kit:   Account.bKit = true; break;
	}
	Account.Money -= Item.Price;
	Account.Spent += Item.Price;
	Account.Bought.Add(Thing);
	Account.List += (Account.List.IsEmpty() ? TEXT("") : TEXT(", ")) + Item.GetName();
	Show();
	return EBuyAnswer::Done;
}

int32 USearchMoney::FindReturn(const FAccount& Account, int32 Which) const
{
	const UCombatComponent* Hands = Account.Body.IsValid() ? Account.Body->GetCombat() : nullptr;
	if (Hands == nullptr) return INDEX_NONE;
	for (int32 i = Account.Bought.Num() - 1; i >= 0; --i)
	{
		const FBought& Each = Account.Bought[i];
		if (Each.Item != Which) continue;
		switch (SearchShop::All()[Which].Kind)
		{
		// Still carried, and not a shot fired
		case EShopKind::Gun:   if (Each.Gun.IsValid() && FSearchHands::Has(Hands, Each.Gun.Get()) && Each.Gun->IsFull()) return i; break;
		case EShopKind::Frag:  if (FSearchHands::GetFrags(Hands) > 0) return i; break;
		case EShopKind::Smoke: if (FSearchHands::Count(Hands, false) > 0) return i; break;
		case EShopKind::Flash: if (FSearchHands::Count(Hands, true) > 0) return i; break;
		case EShopKind::Kit:   if (Account.bKit) return i; break;
		}
	}
	return INDEX_NONE;
}

EBuyAnswer USearchMoney::Return(FAccount& Account, int32 Which)
{
	if (const EBuyAnswer Open = CanShop(Account); Open != EBuyAnswer::Done) return Open;
	AShooterCharacter* Who = Account.Body.Get();
	if (!FSearchHands::AreFree(Who)) return EBuyAnswer::Busy;
	const int32 Found = FindReturn(Account, Which);
	if (Found == INDEX_NONE) return EBuyAnswer::Closed;
	const FBought Thing = Account.Bought[Found];
	Account.Bought.RemoveAt(Found);
	UCombatComponent* Hands = Who->GetCombat();
	switch (SearchShop::All()[Which].Kind)
	{
	case EShopKind::Gun:   FSearchHands::Remove(Who, Thing.Gun.Get()); break;
	case EShopKind::Frag:  FSearchHands::AddFrag(Hands, -1); break;
	case EShopKind::Smoke: FSearchHands::AddTactical(Hands, false, -1); break;
	case EShopKind::Flash: FSearchHands::AddTactical(Hands, true, -1); break;
	case EShopKind::Kit:   Account.bKit = false; break;
	}
	Account.Money = FMath::Min(Account.Money + Thing.Price, SearchShop::MostMoney);
	Account.Spent -= Thing.Price;
	Account.List += TEXT(", back: ") + SearchShop::All()[Which].GetName();
	Show();
	return EBuyAnswer::Done;
}

void USearchMoney::Order(UPlayerPurse* From, int32 Item, bool bBack)
{
	const APlayerController* PC = From ? Cast<APlayerController>(From->GetOwner()) : nullptr;
	FAccount* Account = Of(PC ? PC->GetPlayerState<AShooterPlayerState>() : nullptr);
	if (Account == nullptr || !SearchShop::All().IsValidIndex(Item)) { if (From) From->Answer(Item, bBack, EBuyAnswer::Closed); return; }
	if (Account->Pending >= 0) { From->Answer(Item, bBack, EBuyAnswer::Busy); return; }
	const EBuyAnswer What = bBack ? Return(*Account, Item) : Buy(*Account, Item);
	if (What == EBuyAnswer::Busy)
	{
		Account->Pending = Item;
		Account->bPendingBack = bBack;
		Account->PendingUntil = Now() + Patience;
		return;
	}
	From->Answer(Item, bBack, What);
}

// ---- bots ----

USearchMoney::EPlan USearchMoney::PlanOf(ETeam Team)
{
	const int32 T = Side(Team);
	const AShooterGameState* GS = State();
	if (PlannedRound[T] == GS->Search.Round) return Plans[T];
	PlannedRound[T] = GS->Search.Round;
	Snipers[T] = 0;
	int32 Heads = 0, Ready = 0, Sum = 0;
	for (const TPair<FString, FAccount>& Pair : Accounts)
	{
		const FAccount& Each = Pair.Value;
		if (!Each.Who.IsValid() || Each.Round != GS->Search.Round || Each.Team != Team) continue;
		const AWeapon* Big = BigGun(Each.Body.IsValid() ? Each.Body->GetCombat() : nullptr);
		++Heads;
		Sum += Each.Money;
		if (Big || Each.Money >= 3700) ++Ready;
		if (Big && GunOf(Big->GetClass()) == ELevelGun::Sniper) ++Snipers[T];
	}
	const int32 Mine = Team == ETeam::ET_GreenTeam ? GS->GreenTeamScore : GS->GreyTeamScore, Theirs = Team == ETeam::ET_GreenTeam ? GS->GreyTeamScore : GS->GreenTeamScore;
	const bool bNoTomorrow = Theirs >= GS->Search.RoundsToWin - 1 || GS->Search.Round == Game()->RoundsPerHalf || Mine + Theirs >= 2 * Game()->RoundsPerHalf;
	EPlan Plan = EPlan::Save;
	if (bFirstRound) Plan = EPlan::Pistols;
	else if (bNoTomorrow || Ready * 5 >= Heads * 3) Plan = EPlan::Full;   // money left over would be worth nothing, or most can
	else if (Losses[T] == 0 || (Heads && Sum / Heads > 2300 && FMath::FRand() < 0.4f)) Plan = EPlan::Half;   // after a win one goes on with what there is
	Plans[T] = Plan;
	static const TCHAR* const Names[] = { TEXT("pistols"), TEXT("save"), TEXT("half"), TEXT("full") };
	UE_LOG(LogTemp, Log, TEXT("[Money] the %s: %s, %d of %d ready, %d on average"), T == 0 ? TEXT("attackers") : TEXT("defenders"), Names[(int32)Plan], Ready, Heads, Heads ? Sum / Heads : 0);
	return Plan;
}

void USearchMoney::Plan(FAccount& Account)
{
	Account.bPlanned = true;
	const EPlan How = PlanOf(Account.Team);
	const int32 T = Side(Account.Team);
	const bool bDefends = T == 1;
	const UCombatComponent* Hands = Account.Body->GetCombat();
	const AWeapon* Has = BigGun(Hands);
	const ELevelGun Mine = Has ? GunOf(Has->GetClass()) : ELevelGun::Other;
	auto Chance = [](float Share) { return FMath::FRand() < Share; };
	int32 Left = Account.Money;
	TArray<int32> List;
	auto Want = [&](int32 Item) { if (Item != INDEX_NONE && Left >= SearchShop::All()[Item].Price) { Left -= SearchShop::All()[Item].Price; List.Add(Item); return true; } return false; };

	const bool bSmall = Mine == ELevelGun::Other || Mine == ELevelGun::SMG || Mine == ELevelGun::Shotgun;
	if (How == EPlan::Pistols)
	{
		// A better pistol, a kit, or something to throw
		if (bDefends && Chance(0.35f)) Want(ItemOf(EShopKind::Kit));
		if (Left >= 700 && Chance(0.2f)) Want(ItemOf(ELevelGun::Deagle));
		else if (Chance(0.4f)) { const bool bGlock = Pistol(Hands) && GunOf(Pistol(Hands)->GetClass()) == ELevelGun::Glock; Want(ItemOf(bGlock ? ELevelGun::Pistol : ELevelGun::Glock)); }
		if (Chance(0.5f)) Want(ItemOf(EShopKind::Flash));
		if (Chance(0.4f)) Want(ItemOf(EShopKind::Smoke));
	}
	else if (How == EPlan::Full)
	{
		if (bSmall && Snipers[T] == 0 && Left >= 5200 && Chance(0.45f)) { if (Want(ItemOf(ELevelGun::Sniper))) ++Snipers[T]; }
		else if (bSmall && Left >= 9000 && Chance(0.12f)) Want(ItemOf(ELevelGun::LMG));
		else if (bSmall && Left >= 4400 && Chance(0.14f)) Want(ItemOf(ELevelGun::Marksman));
		else if (bSmall)
		{
			const bool bAK = Chance(bDefends ? 0.2f : 0.85f);
			if (!Want(ItemOf(bAK ? ELevelGun::AK : ELevelGun::Rifle)) && !Want(ItemOf(ELevelGun::AK)) && Mine == ELevelGun::Other) Want(ItemOf(Chance(0.7f) ? ELevelGun::SMG : ELevelGun::Shotgun));
		}
	}
	else if (How == EPlan::Half && Mine == ELevelGun::Other)
	{
		if (Left < 2600 && Chance(0.3f)) Want(ItemOf(ELevelGun::Deagle));
		else if (Left >= 3600 && Chance(0.5f)) Want(ItemOf(ELevelGun::AK)); else Want(ItemOf(Chance(0.65f) ? ELevelGun::SMG : ELevelGun::Shotgun));
	}
	// Who saves holds on to what is needed for a rifle next time
	const int32 Keep = How == EPlan::Full || How == EPlan::Pistols ? 0 : How == EPlan::Half ? 400 : 2400;
	auto Extra = [&](EShopKind Kind, int32 Already, int32 Most, float Share) { if (Already < Most && Left - Keep >= SearchShop::All()[ItemOf(Kind)].Price && Chance(Share)) Want(ItemOf(Kind)); };
	if (How != EPlan::Pistols)
	{
		if (bDefends && !Account.bKit) Extra(EShopKind::Kit, 0, 1, 0.7f);
		Extra(EShopKind::Smoke, FSearchHands::Count(Hands, false), 1, 0.65f);
		Extra(EShopKind::Flash, FSearchHands::Count(Hands, true), 2, 0.6f);
		Extra(EShopKind::Frag, FSearchHands::GetFrags(Hands), 1, 0.7f);
	}
	// One after the other, and not the whole team at once
	float At = Now() + FMath::FRandRange(0.4f, 4.5f);
	for (const int32 Item : List) { Account.Wishes.Add({ At, Item }); At += FMath::FRandRange(0.35f, 1.1f); }
}

void USearchMoney::ShopFor(FAccount& Account)
{
	if (!Account.Body.IsValid() || Account.Body->IsElimed()) return;
	if (!Account.bPlanned) { if (Now() - Account.ArmedAt > 1.2f && CanShop(Account) == EBuyAnswer::Done) Plan(Account); return; }
	if (Account.Wishes.Num() == 0 || Now() < Account.Wishes[0].Key) return;
	const EBuyAnswer What = Buy(Account, Account.Wishes[0].Value);
	if (What == EBuyAnswer::Busy) { Account.Wishes[0].Key = Now() + 0.3f; return; }
	Account.Wishes.RemoveAt(0);
	// Whoever has both kinds begins with either
	if (Account.Wishes.Num() == 0) if (UCombatComponent* Hands = Account.Body->GetCombat()) if (FMath::RandBool()) Hands->SetFlash(!Hands->HasFlash());
}

#if !UE_BUILD_SHIPPING
void USearchMoney::TestSet(AShooterPlayerState* Who, int32 Money)
{
	if (FAccount* Account = Of(Who)) { Account->Money = FMath::Clamp(Money, 0, SearchShop::MostMoney); Show(); }
}
#endif
