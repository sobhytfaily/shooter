// Levels and XP. The game counts nothing itself: at the end of a match every player's game tells the levels server the numbers of everybody,
// and the server gives XP only when they agree (docs/levels/README.md). Without a server address in the settings nothing of this happens.

#pragma once

#include "CoreMinimal.h"
#include "Styling/SlateBrush.h"
#include "Containers/Ticker.h"
#include "GameFramework/Info.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "LevelSubsystem.generated.h"

/** The number the levels server gave this match. The host puts it into the world, so everybody speaks of the same one */
UCLASS(NotBlueprintable)
class SHOOTER_API AMatchTicket : public AInfo
{
	GENERATED_BODY()
public:
	AMatchTicket();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	UPROPERTY(Replicated)
	FString Id;
};

/** Something a gun has opened: an attachment (Id as in DA_<Id>) or a camo */
struct FOpened
{
	FString Id;
	FString Name;
	bool bCamo = false;
	int32 Rarity = INDEX_NONE;       // of what only comes out of packs: 0 common, 1 rare, 2 epic, 3 legendary, 4 a knife or gloves
};

/** What there is to open on a gun */
struct FUnlock : FOpened
{
	enum EBy : uint8 { Kills, Heads, Damage, All, Pack };   // All: the last camo, for having all the others. Pack: luck
	EBy By = Kills;
	int32 Need = 0;                   // this many of it with this gun. 0: open from the start
};

/** What one gun has, as the server said last */
struct FGunState
{
	int32 Xp = 0;
	double Kills = 0., Heads = 0., Damage = 0.;   // a bot counts less than one
	TSet<FString> Won;                            // its camos out of packs
	double Done(FUnlock::EBy By) const { return By == FUnlock::Kills ? Kills : By == FUnlock::Heads ? Heads : By == FUnlock::Damage ? Damage : 0.; }
};

/** Kills and headshots with one gun in this match, by whom: 0 players, 1 to 4 bots from recruit to elite */
struct FGunTally
{
	int32 Kills[5] = {}, Heads[5] = {};
};

/** What one gun got out of a match */
struct FGunNews
{
	FString Key;
	FString Gun;
	int32 Xp = 0;
	int32 From = 1;
	int32 Level = 1;
	TArray<FOpened> Opened;
};

/** What the server last said about this player */
struct FMyLevel
{
	bool bKnown = false;
	int32 Level = 1;
	int32 Into = 0;     // XP inside this level
	int32 Need = 0;     // XP it takes; 0 at the top
};

/** Something to do today. All of them done: a pack */
struct FDayTask
{
	FString Kind, Name;
	double Done = 0.;
	int32 Need = 0, Xp = 0, Coins = 0;
};

/** How a player got their kills in this match (KillHow), and the longest run without dying */
struct FKillsHow
{
	int32 Times[12] = {}, Streak = 0;
};

/** A kind of pack that brass buys. Which there are and what they cost comes from the server */
struct FCrate
{
	FString Id, Name;
	int32 Price = 0, Have = 0;
	int32 Unseen = 1;         // camos it can still bring, besides those in the packs that wait
	static constexpr int32 Most = 6;   // common, rare, epic, legendary, a knife, gloves
	float Odds[Most] = {};    // per cent
	int32 Until = 0;          // opened that many more, an epic or better is certain
	bool bPick = false;       // the player says for which gun
	int32 Kinds = 4;          // so many of these the server gives out
	int32 Back = 0;           // brass, where it lands on a rarity they have all of
	uint8 Full = 0;           // those rarities, a bit for each
	TMap<FString, uint8> GunsFull;
	TMap<FString, TStaticArray<float, Most>> Guns;   // then these are its odds for each of them. Not there: nothing left for that gun
};

/** Brass for money, paid in Steam's own window */
struct FOffer
{
	int32 Id = 0, Brass = 0, Cents = 0;
	FString Currency;
};

/** The packs and the brass of this player. All of it is only shown here: what they have, what a pack costs and what is in it is decided on the server */
struct FPacks
{
	int32 Coins = 0, Bought = 0;
	TArray<FCrate> Crates;
	TArray<FOffer> Shop;      // empty: nothing is sold for money
	/** So many at once at most: the brass, what is left to find, and ten */
	int32 MostOf(const FCrate& What) const { return FMath::Clamp(FMath::Min(Coins / FMath::Max(1, What.Price), What.Unseen), 0, 10); }
	bool CanBuy(const FCrate& What) const { return MostOf(What) > 0; }
	bool CanBuyAny() const { return Crates.ContainsByPredicate([this](const FCrate& Each) { return CanBuy(Each); }); }
	int32 Have = 0, Opened = 0;
	FString Theme, Line;      // what today is about
	TArray<FDayTask> Tasks;
	int32 Days = 0, DaysForSure = 7;   // finished so far; every so many the next pack is a good one
	double DayEnds = 0.;      // FPlatformTime::Seconds
};

/** What was in one */
struct FPrize
{
	FString Gun, Id, Name;
	int32 Rarity = 0;
	int32 Brass = 0;          // above 0: they have every camo of that rarity, and this much came back instead
};

UCLASS(Config = Game)
class SHOOTER_API ULevelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const FMyLevel& GetLevel() const { return Now; }
	/** Every machine counts what it is told of each kill, so nobody has to believe the host's sums */
	void CountKill(UWorld* World, const class AShooterPlayerState* By, bool bHead, uint8 Gun, uint8 Worth, uint16 How, uint8 Streak);

	/** How far this player's gun is, with what the running match has added so far. Gun: its name on the server */
	struct FGunLevel { int32 Level = 1, Into = 0, Need = 0; FGunState Has; };
	FGunLevel GetGun(const FString& Gun) const;
	/** Everything this gun can open, in the order it opens. Empty: never heard from the server */
	const TArray<FUnlock>& GetTable(const FString& Gun) const;
	bool IsOpen(const FString& Gun, const FString& Id) const;
	/** Whether a player of this match has really opened something, by the server's word: every game asks for itself and believes nobody else.
	    Unknown: not heard yet. Whoever asks and does not get a yes is answered again later, through AWeapon::CamoAnswered or by asking again */
	enum class EOwns : uint8 { Unknown, No, Yes };
	EOwns Owns(const FString& Player, const FString& Gun, const FString& Id);
	/** The server has spoken about the players of this match */
	bool HasOwners() const { return Others.Num() > 0; }
	/** A player's name on the server */
	static FString IdOf(const class APlayerState* State);
	/** Earned in the match that is being played: the server gives it when the match is over */
	bool IsComing(const FString& Gun, const FString& Id) const { return Told.Contains(Gun + TEXT("/") + Id) && !IsOpen(Gun, Id); }
	/** What this gun has opened from the start */
	bool IsFree(const FString& Gun, const FString& Id) const;

	const FPacks& GetPacks() const { return Packs; }
	/** A page of the menu fills the screen: no level in the corner */
	bool bPageOpen = false;
	/** The server knows this player */
	bool IsOnline() const { return !Token.IsEmpty(); }
	/** Asks what this player has now */
	void Refresh();
	/** Asks the server to open one. The answer: what was in it, or nothing when it could not be reached (the pack is still there then) */
	void OpenPack(const FString& Crate, const FString& Gun, TFunction<void(const FPrize*)> Then);
	/** Asks the server for a pack in exchange for brass. False: it said no, or nothing */
	void BuyPack(const FString& Crate, int32 Many, TFunction<void(bool)> Then);
	/** Brass for money: the server has Steam ask the player in its own window. Gives the number of the order, empty if there is none */
	void OrderBrass(const FOffer& What, TFunction<void(const FString&)> Then);
	/** open: Steam still waits for the player; paid; failed. Empty: no answer */
	void AskOrder(const FString& Order, TFunction<void(const FString&)> Then);
	/** The sign of the brass (docs/levels/brass) */
	const FSlateBrush& BrassSign();

	/** The silhouette at the left edge. Gun: its name on the server */
	void ShowUnlock(const FString& Gun, const FOpened& What);
	/** The same place, for a task of the day. NewPacks: it was the last one */
	void ShowTask(const FDayTask& Task);

	/** Where the levels are kept, https://... Empty: no levels at all */
	UPROPERTY(Config)
	FString ServerUrl;

private:
	using FReply = TFunction<void(int32 Code, const TSharedPtr<class FJsonObject>& Body)>;
	void Ask(const TCHAR* Verb, const FString& Path, const TSharedPtr<FJsonObject>& Body, FReply Then);
	bool Tick(float DeltaTime);
	void Login();
	void SendTicket(const FString& Ticket);
	void WatchMatch(UWorld* World);
	void Begin(UWorld* World);
	void SendReport(const class AShooterGameState* State);
	void PostReport();
	void AskResult();
	void Learn(const TSharedPtr<FJsonObject>& Body);
	static TMap<FString, FGunState> ReadGuns(const TSharedPtr<FJsonObject>& Guns);
	TSharedPtr<FJsonObject> Last;   // kept on this machine, for the weapons page without a connection
	void ShowWidget(UWorld* World);
	void LookForUnlocks(UWorld* World);
	void LookForTasks(UWorld* World);
	/** ffa, tdm, sd or ctf, as the server calls them */
	static const TCHAR* ModeOf(UWorld* World);
	/** The matches and minutes of a task come at the end; the rest is counted here as the server does it (quests.py) */
	double GainedFor(const FString& Kind, const class AShooterPlayerState* Me, const FString& Mode) const;
	int32 GunLevel(int32 Xp) const;
	TArray<FOpened> OpenedBy(const FString& Gun, const FGunState& Has) const;
	void AskOthers();
	TArray<TSharedPtr<class FJsonValue>> Here(UWorld* World) const;

	FTSTicker::FDelegateHandle Ticker;
	FString Token;
	FMyLevel Now;
	TMap<FString, FGunState> Guns;
	TMap<FString, TArray<FUnlock>> Table;
	UPROPERTY(Transient) FSlateBrush Sign;
	FPacks Packs;
	bool bOpening = false;
	int32 LeftToday = 0, LeftBots = 0;
	int32 PerKill = 100, PerHead = 50, FirstGunLevel = 500, GunLevelStep = 100, TopGunLevel = 30;
	double Worth[5] = { 1., 0.30, 0.50, 0.70, 0.80 };   // what counts how much, by whom
	bool bLoggingIn = false;
	int32 Failures = 0;
	double NextLogin = 0.;

	// The match in progress
	TWeakObjectPtr<UWorld> Watched;
	FString Match;
	bool bAsking = false;
	bool bIn = false;
	bool bReported = false;
	TMap<TWeakObjectPtr<const APlayerState>, TMap<uint8, FGunTally>> Tally;
	TMap<TWeakObjectPtr<const APlayerState>, FKillsHow> Ways;
	TMap<FString, FGunState> Gained;   // by this player in this match, by gun: not on the server yet
	bool bSettled = false;             // now it is
	double Looked = 0.;         // kills and damage of this player already looked at for something new
	double NextLook = 0., NextTaskLook = 0.;
	TSet<int32> TasksTold;
	TSet<FString> Told;         // shown in this match
	double NextAsk = 0.;
	double NextHere = 0.;
	int32 Named = 0;            // host: so many players the server has been told of
	TMap<FString, TMap<FString, FGunState>> Others;   // what the players of this match have done, this one too
	TSet<FString> Wanted;       // what has been asked for: player|gun|thing
	bool bWantOthers = false, bAskingOthers = false;
	double NextOthers = 0., OthersWait = 2., LastOthers = 0.;
	float OverAt = -1.f;

	// The match that is being settled. It goes on while the next one loads
	FString Settling;
	TSharedPtr<FJsonObject> Report;
	bool bReportSent = false;
	double SettleUntil = 0.;
	double NextPoll = 0.;

	UPROPERTY(Transient)
	TObjectPtr<class ULevelWidget> Widget;
	UPROPERTY(Transient)
	TObjectPtr<class UUnlockNote> Note;
	bool bTest = false;

	friend struct FSteamTicket;
	TSharedPtr<struct FSteamTicket> Steam;
};
