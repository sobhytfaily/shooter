// Search and Destroy: what a player may know about money. Their own and their mates', what can be given back, and until when the shop is open.
// Asks the server to buy and to take back, never more than one thing at a time.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shooter/Search/SearchShop.h"
#include "PlayerPurse.generated.h"

class APlayerController;
class AShooterPlayerController;
class AShooterPlayerState;
class UBuyMenu;

USTRUCT()
struct FMatesPurse
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<AShooterPlayerState> Who;
	UPROPERTY() int32 Money = 0;
	UPROPERTY() uint8 Gun = (uint8)ELevelGun::Other;   // the best one they carry
	UPROPERTY() bool bKit = false;
	bool operator==(const FMatesPurse& O) const { return Who == O.Who && Money == O.Money && Gun == O.Gun && bKit == O.bKit; }
};

UENUM()
enum class EBuyAnswer : uint8 { Done, NoMoney, Full, Have, Closed, Busy };

UCLASS()
class SHOOTER_API UPlayerPurse : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerPurse();
	static UPlayerPurse* Of(const APlayerController* Who);
	/** Of the one who plays on this machine */
	static UPlayerPurse* Here(const UObject* World);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick Type, FActorComponentTickFunction* Function) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// ---- from the server ----
	UPROPERTY(ReplicatedUsing = OnRep_Money) int32 Money = 0;
	UPROPERTY(Replicated) bool bKit = false;
	UPROPERTY(Replicated) uint16 Returns = 0;          // a bit for everything in SearchShop::All that can be given back
	UPROPERTY(Replicated) float BuyEnds = 0.f;         // the server's clock
	UPROPERTY(Replicated) FVector_NetQuantize Home;
	UPROPERTY(Replicated) TArray<FMatesPurse> Mates;   // the whole team, oneself too
	/** Something came or went that the player should know why */
	void Tell(EMoneyWhy Why, int32 Amount, uint8 Round) { ClientEarned(Why, Amount, Round); }

	// ---- on the player's machine ----
	bool CanBuyNow() const;
	/** Seconds the shop is still open */
	float GetTimeLeft() const;
	const FMatesPurse* Find(const AShooterPlayerState* Who) const;
	/** Buys it, or gives it back */
	void Ask(int32 Item, bool bBack);
	bool IsAsking() const;
	/** The shop is open and this action sits on its key: that press is for the shop */
	static bool TakesKey(const APlayerController* Who, FName Action, bool bPad);
	void ToggleMenu();
	void CloseMenu();
	bool IsMenuOpen() const;
	UBuyMenu* GetMenu() const { return Menu; }
#if !UE_BUILD_SHIPPING
	/** Straight to the server, without the checks on this side */
	void TestAsk(int32 Item, bool bBack) { ServerAsk((uint8)Item, bBack); }
#endif
	/** How many of this somebody has: guns 0 or 1 */
	int32 CountOf(const FShopItem& Item) const;

	struct FEarned { EMoneyWhy Why; int32 Amount; uint8 Round; double At; };
	TArray<FEarned> Earned;    // of this round and the last
	double MoneyChanged = -100.0;
	int32 LastChange = 0;
	struct FAnswer { int32 Item = -1; bool bBack = false; EBuyAnswer What = EBuyAnswer::Done; double At = -100.0; };
	FAnswer LastAnswer;

private:
	UFUNCTION(Server, Reliable) void ServerAsk(uint8 Item, bool bBack);
	UFUNCTION(Client, Reliable) void ClientAnswer(uint8 Item, bool bBack, EBuyAnswer What);
	UFUNCTION(Client, Reliable) void ClientEarned(EMoneyWhy Why, int32 Amount, uint8 Round);
	UFUNCTION() void OnRep_Money(int32 Old);
	friend class USearchMoney;
	void Answer(int32 Item, bool bBack, EBuyAnswer What) { ClientAnswer((uint8)Item, bBack, What); }
	void SetMoney(int32 New);

	AShooterPlayerController* Player() const;
	double AskedAt = -100.0;
	UPROPERTY(Transient) TObjectPtr<UBuyMenu> Menu;
};
