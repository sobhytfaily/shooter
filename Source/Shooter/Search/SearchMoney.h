// The shopkeeper of Search and Destroy, on the server only: who has how much, what it is paid for, what everybody carries into the next round.
// Made and called by ASearchGameMode; the numbers are in SearchShop.h, what a player gets to see in PlayerPurse.h.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/Search/PlayerPurse.h"
#include "Shooter/Search/SearchHands.h"
#include "SearchMoney.generated.h"

class AShooterCharacter;
class AShooterPlayerState;
class ASearchGameMode;

/** Bought since the round began, so it can be given back */
struct FBought
{
	int32 Item = 0;
	int32 Price = 0;
	TWeakObjectPtr<AWeapon> Gun;
};

USTRUCT()
struct FAccount
{
	GENERATED_BODY()
	TWeakObjectPtr<AShooterPlayerState> Who;
	ETeam Team = ETeam::ET_NoTeam;
	int32 Money = 0;
	bool bKit = false;
	UPROPERTY() FKeptThings Kept;
	bool bKeptKit = false;

	// This round
	TWeakObjectPtr<AShooterCharacter> Body;   // who was armed for it
	int32 Round = 0;                          // ... and when
	float ArmedAt = 0.f;
	FVector Home = FVector::ZeroVector;
	TArray<FBought> Bought;
	int32 Pending = -1;                       // an order whose hands are not free yet
	bool bPendingBack = false;
	float PendingUntil = 0.f;
	TArray<TPair<float, int32>> Wishes;       // of a bot: when and what
	bool bPlanned = false;
	int32 Spent = 0, Won = 0;                 // for the log
	FString List;
};

UCLASS()
class SHOOTER_API USearchMoney : public UObject
{
	GENERATED_BODY()
public:
	static USearchMoney* Make(ASearchGameMode* Game);

	// ---- the course of a round ----
	/** Before the field is cleared: what everybody who lives takes along */
	void Remember();
	/** The sides change: everybody begins again */
	void Reset();
	/** Six all: the round that decides is played with everything money can buy */
	void FillAll();
	void Arm(AShooterCharacter* Who);
	void GoLive();
	void EndRound(ETeam Winner, ERoundEnd How);
	void Tick();

	// ---- events ----
	void OnKill(AController* By, const AShooterCharacter* Victim, AController* VictimMind);
	void OnBombUsed(AShooterCharacter* By, bool bDefused);
	void Order(UPlayerPurse* From, int32 Item, bool bBack);

	bool HasKit(const AShooterCharacter* Who) const;
	const FAccount* Look(const AShooterPlayerState* Who) const;
#if !UE_BUILD_SHIPPING
	void TestSet(AShooterPlayerState* Who, int32 Money);
#endif

private:
	ASearchGameMode* Game() const;
	AShooterGameState* State() const;
	float Now() const;
	FString NameFor(const AShooterPlayerState* Who) const;
	FAccount* Of(const AShooterPlayerState* Who);
	FAccount& Open(AShooterPlayerState* Who);
	UPlayerPurse* PurseOf(const FAccount& Account) const;
	void Pay(FAccount& Account, int32 Amount, EMoneyWhy Why);
	/** A soldier who was taken out of the round before it began: the money for what they had bought comes back */
	void TakeBack(FAccount& Account);
	void Clear(FAccount& Account);

	EBuyAnswer CanShop(const FAccount& Account) const;
	EBuyAnswer Buy(FAccount& Account, int32 Item);
	EBuyAnswer Return(FAccount& Account, int32 Item);
	/** What of the shopping could go back now, or null */
	int32 FindReturn(const FAccount& Account, int32 Item) const;
	void Show();

	// ---- bots ----
	enum class EPlan : uint8 { Pistols, Save, Half, Full };
	EPlan PlanOf(ETeam Team);
	void Plan(FAccount& Account);
	void ShopFor(FAccount& Account);

	UPROPERTY() TMap<FString, FAccount> Accounts;
	int32 Losses[2] = { 0, 0 };                // in a row: attackers, defenders
	bool bFirstRound = true;                   // of a half
	float BuyEnds = 0.f;
	float NextShow = 0.f;
	int32 PlannedRound[2] = { -1, -1 };
	EPlan Plans[2] = { EPlan::Pistols, EPlan::Pistols };
	int32 Snipers[2] = { 0, 0 };
};
