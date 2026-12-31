#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/NetSerialization.h"
#include "GameFramework/DamageType.h"
#include "Shooter/Weapon.h"
#include "KnifeComponent.generated.h"

class AShooterCharacter;
struct FStreamableHandle;

/** What the knife hand is doing. The pictures (first person: KnifeHands, third person: the anim instance) are played from this and the time since it began */
UENUM(BlueprintType)
enum class EKnifeMove : uint8
{
	None,
	Draw,         // comes up into the hand
	SlashLeft,    // right to left
	SlashRight,   // left to right, the one after it
	Stab,         // the heavy one
	Inspect,
	Away,         // goes back, the gun follows
	Backstab      // the stab, when somebody stands with their back to it. The last one: three bits are sent
};

/** Which gun comes back up when the knife goes away */
enum class EKnifeThen : uint8 { InHand, Primary, Secondary };

/** Every number of the knife, in seconds and cm */
namespace KnifeRules
{
	constexpr float DrawPace = 1.22f;                         // the pull-out runs this much faster than it is written in KnifeMoves.inl: hand, steel and clicks together
	constexpr float DrawTime = 0.55f, DrawReady = 0.28f;      // how long it rules, in its written time, and the real seconds until it can cut
	constexpr float AwayTime = 0.3f, GunReady = 0.45f;        // then the gun comes up, and shoots this much later
	constexpr float SlashHit = 0.13f, SlashNext = 0.42f, SlashReach = 115.f;   // from the eye to the body: an arm and the blade. At 190 cm it cut whoever was plainly out of reach
	constexpr float StabHit = 0.20f, StabNext = 0.85f, StabReach = 130.f;
	constexpr float Remember = 0.2f;                          // a press this much too early still counts
	constexpr float Sweep = 18.f;                             // how thick the blade's way is
	constexpr float SlashCone = 14.f, StabCone = 7.f;         // degrees beside the body that still count
	constexpr float InspectTime = 6.f;
	constexpr float Pace = 1.08f;                             // times that of the bare pistol
	constexpr float BackHit = 0.33f, BackNext = 1.05f;        // the special one from behind: the knife turns in the hand first
	constexpr float BackReach = 85.f;                         // and only right behind them, an arm's length: from further away it is a cut like any other
	constexpr float BackFollow = 60.f;                        // cm more until it lands: whoever runs on meanwhile does not get away
	constexpr float Kneels = 45.f;                            // degrees the blade comes down by itself on somebody low, over the bomb or crouched
	inline constexpr float LowSpare = 45.f;     // cm the server adds for a back that kneels: it measures straight from the eye down to it
	constexpr float Damage = 100000.f;                        // from behind: one hit, whatever they have
	constexpr int32 FrontHits = 3;                            // from the front it takes this many
	constexpr float BehindAngle = 60.f, BehindSpare = 78.f;   // degrees off their back that count, and once the special one has begun (they may turn a little)
	constexpr float WaitForHands = 1.2f;                      // asked for during a swap or a throw: it follows, this long at most
	// What the server allows for the trip
	constexpr float RateSpare = 0.3f, HitWait = 1.5f, ReachSpare = 12.f, EyeSpare = 260.f, PaceSpare = 0.8f;
}

/** Damage of a knife. Never a gun's: not for its attachments, not for its camos */
UCLASS()
class SHOOTER_API UKnifeDamage : public UDamageType
{
	GENERATED_BODY()
};

/** A knife is always carried and belongs to nobody's gun slots. This says whether it is in the hand, which one it is and what it does.
 *  The owner's machine leads, as with swaps and reloads: it acts at once and tells the server, which follows in the same order, tells the
 *  others, and has the last word on every hit */
UCLASS()
class SHOOTER_API UKnifeComponent : public UActorComponent
{
	GENERATED_BODY()
	friend struct FKnifeCheat;   // Dev/KnifeTest.cpp

public:
	UKnifeComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** In the hand, on every machine. Still true during Away, until the gun comes up */
	bool IsOut() const { return bOut; }
	/** Which knife and which finish on it. "field" and none: the one everybody has. Known on every machine */
	FName GetKnife() const { return SeenKnife; }
	FName GetFinish() const { return SeenFinish; }
	/** Server. NewOf: whose it is by the word of the levels server; every game asks for itself and shows the plain one until it hears a yes. Empty: put on by a test */
	void SetKnife(FName NewKnife, FName NewFinish, const FString& NewOf = FString());
	/** Which gloves are on these hands, known on every machine and asked for in the same way. None: the soldier's own */
	FName GetGloves() const { return SeenGloves; }
	void SetGloves(FName New, const FString& NewOf = FString());
	/** As it is written on the screen */
	FString GetTitle() const;

	EKnifeMove GetMove() const;
	/** Seconds since the move began on this machine */
	float GetMoveTime() const;
	float GetMoveLength(EKnifeMove Of) const;

	// ---------------- the player's own machine
	void Toggle();
	void TakeOut();
	void PutAway(EKnifeThen Then);
	void Press(bool bStab);
	void Release(bool bStab);
	void Inspect();
	/** One of this knife's sounds, for everybody near on this machine. 0 = not for others, or not for the player */
	void Hear(FName Set, float Volume, float OwnVolume);
	/** Every picture, from the hands' own tick */
	void OwnerTick(float DeltaTime);

	// ---------------- both, each for itself
	/** Gone at once, without a move: a grenade, the bomb, a ladder */
	void StowNow();
	/** Server: in or out of the hand because of something that happened here; the owner is told */
	void Force(bool bNew);
	void Died();

	/** Times the plain walking speed */
	float GetPace() const;
	/** Server: may a move of the owner go at the knife's pace? The moves and the word that it is out do not arrive together */
	bool AllowsPace(bool bWanted);

	/** Who would be hit from there, and where. bMates: also those who cannot be hurt */
	AShooterCharacter* FindTarget(const FVector& Eye, const FVector& Way, bool bStab, FVector& Place, bool bMates = false, const FVector* Camera = nullptr) const;
	/** For the tests: hits the server took and refused */
	int32 Taken = 0, Refused = 0, Backstabs = 0;
	/** On the server: whose back is there when a backstab begins. Turning round while the knife is on its way does not save them */
	void NoteBacks();
	TArray<TWeakObjectPtr<AShooterCharacter>> Backs;
	TWeakObjectPtr<AShooterCharacter> Prey;   // whose back the special one goes for

	/** On the body as others see it: again after a change of clothes, on arrival and when it falls */
	void ShowGloves();
	FName GetSeenGloves() const { return SeenGloves; }
	bool bArriving = false;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(ReplicatedUsing = OnRep_Out)
	bool bOut = false;
	UPROPERTY(ReplicatedUsing = OnRep_Knife)
	FName Knife = TEXT("field");
	UPROPERTY(ReplicatedUsing = OnRep_Knife)
	FName Finish = NAME_None;
	UPROPERTY(ReplicatedUsing = OnRep_OwnerId)
	FString OwnerId;
	FName SeenKnife = TEXT("field"), SeenFinish;   // on this machine
	FTimerHandle AskTimer;
	bool MayShow() const;
	bool MayShow(const TCHAR* What, const FString& Id) const;
	UPROPERTY(ReplicatedUsing = OnRep_Gloves)
	FName Gloves = NAME_None;
	FName SeenGloves;
	TWeakObjectPtr<class UBodyGlove> BodyGloves;   // for the others
	FTimerHandle GlovesTimer;
	FName WarmFor;
	TWeakObjectPtr<const class USkeletalMesh> WarmBody;
	TSharedPtr<FStreamableHandle> Warm;
	UFUNCTION() void OnRep_Gloves();
	UFUNCTION() void OnRep_OwnerId() { OnRep_Knife(); OnRep_Gloves(); }
	TSharedPtr<FStreamableHandle> Loaded;
	/** For everybody else: the move in the low three bits, above them a number that counts up, or a second slash the same way would not arrive */
	UPROPERTY(ReplicatedUsing = OnRep_Seen)
	uint8 Seen = 0;
	UFUNCTION() void OnRep_Out();
	UFUNCTION() void OnRep_Knife();
	UFUNCTION() void OnRep_Seen();

	/** Order counts the owner's take / put away: an answer to an older one is no longer of interest */
	UFUNCTION(Server, Reliable) void ServerTake(uint8 Order);
	UFUNCTION(Server, Reliable) void ServerAway(uint8 Order, bool bOther);
	UFUNCTION(Server, Reliable) void ServerGone(uint8 Order);
	UFUNCTION(Server, Reliable) void ServerStow(uint8 Order);
	UFUNCTION(Server, Reliable) void ServerInspect();
	UFUNCTION(Server, Reliable) void ServerAttack(EKnifeMove What);
	UFUNCTION(Server, Reliable) void ServerCut(AShooterCharacter* Victim, FVector_NetQuantize Eye, FVector_NetQuantize Place, float Time);
	UFUNCTION(Server, Reliable) void ServerScrape(FVector_NetQuantize Eye, FVector_NetQuantize Place);
	UFUNCTION(Client, Reliable) void ClientIs(bool bNew, uint8 Order, class AWeapon* InHand);
	UFUNCTION(NetMulticast, Unreliable) void MulticastCut(AShooterCharacter* Victim, FVector_NetQuantize Place);

private:
	AShooterCharacter* Me() const;
	class UCombatComponent* Hands() const;
	double Now() const;
	bool IsOwn() const;
	bool HasGun() const;
	/** Alive and with both feet in the match, not at the bomb, a ladder or the flag */
	bool MayHold() const;
	bool HandsFree() const;
	void Begin(EKnifeMove What);
	void ComesOut();
	void Gone(bool bGunUp);
	void HangGun();
	void Tell();
	bool TryAttack(bool bStab);
	void Hit();
	/** Who the blade would meet now, over the shoulder as well */
	AShooterCharacter* Aimed(bool bStab, FVector& Place) const;
	/** A knife hurts a teammate where bullets do, in Search and Destroy. The same on every machine */
	bool HurtsMates() const;
	AShooterCharacter* Caught(const FVector& Eye, FVector& Place) const;   // the one the special one has begun on, even a step further on
	void Land(AShooterCharacter* Victim, const FVector& Eye, const FVector& Place, bool bRightBehind);
	void Scrape(const FVector& Eye, const FVector& Way, float Reach);
	/** Somebody else's knife, on this machine: its sound, and what it scratches */
	void Watch(EKnifeMove What);
	void WatchHit();
	void HearBlow(float OwnVolume);
	FTimerHandle BlowTimer;
	void HearHit(bool bStab, float Volume);
	FVector GetWay(const FVector& Eye) const;
	void Bleed(AShooterCharacter* Victim, const FVector& Eye, const FVector& Place) const;

	EKnifeMove Move = EKnifeMove::None;
	double MoveBegan = -100.0;
	uint8 Orders = 0, LastOrder = 0;
	// Owner
	double WantUntil = -1.0, NextAt = 0.0, HitAt = -1.0, AskedAt = -1.0;
	bool bAskedStab = false, bHeld = false, bLeftNext = true, bHadGun = false;
	float NoGunFor = 0.f;
	// Server
	FFirePace Rate;
	bool bHitOpen = false;
	double HitOpenUntil = 0.0, PaceSince = -1.0;
	FTimerHandle GoneTimer, WatchTimer;
};
