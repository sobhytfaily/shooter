// A player's own guns in a match. Their game tells the host what is on each gun; the host asks the levels server what of it has been
// opened, and puts that on every gun this player takes from a rack or is given. A gun from the floor stays what it was. What they change
// during the match counts from their next life on, in Search and Destroy from the next match on. docs/systems/weapons-page.md

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GunSetups.h"
#include "PlayerGuns.generated.h"

/** One gun: its number among the guns of the page, and which of the things that fit it (counted through its mounts) are on */
USTRUCT()
struct FSentGun
{
	GENERATED_BODY()
	UPROPERTY() uint8 Gun = 0;
	UPROPERTY() TArray<uint8> On;
	UPROPERTY() FName Camo;
	bool operator==(const FSentGun& B) const { return Gun == B.Gun && On == B.On && Camo == B.Camo; }
};

/** A weapon class as the host has to know it */
USTRUCT()
struct FSentClass
{
	GENERATED_BODY()
	UPROPERTY() uint8 Big = 255;     // among the guns of the page; 255: none was told
	UPROPERTY() uint8 Small = 255;
	UPROPERTY() bool bFlash = false;
	UPROPERTY() TArray<FSentGun> Looks;   // of the two, and the knife
	bool operator==(const FSentClass& B) const { return Big == B.Big && Small == B.Small && bFlash == B.bFlash && Looks == B.Looks; }
};

UCLASS()
class SHOOTER_API UPlayerGuns : public UActorComponent
{
	GENERATED_BODY()
public:
	UPlayerGuns();
	virtual void BeginPlay() override;

	/** Server, before the gun is in somebody's hands: from a rack it becomes their own */
	static void Taken(AWeapon* Gun, class AShooterCharacter* By);
	/** Server: the player has got this body. What it was given before that is dressed now */
	static void Arrived(AShooterCharacter* Body);
	/** What this gun is or would be for the player at this machine: a rack's gun becomes their own */
	static FThings ForMe(const AWeapon* Gun);
	/** The player at this machine has been at their guns: tells the host if something is different now */
	void Tell();

	/** Weapon classes in this match: the host has them on, and it is neither Search and Destroy nor the range */
	bool HasClasses() const;
	static bool HasClasses(const APlayerController* PC);
	/** What the player at this machine starts a life with, smoke or flash. Otherwise: their last choice */
	static bool WantsFlash(const AController* Who, bool bOtherwise);
	/** The player at this machine has chosen or changed a class: the host arms them with it from the next life on */
	void TellClass();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
	void Send();
	UFUNCTION(Server, Reliable) void ServerGuns(const TArray<FSentGun>& Guns);
	void Check();
	void DressCarried();
	void Dress(AWeapon* Gun) const;

	struct FSet { TMap<FString, FThings> On; TMap<FString, FName> Camos; };
	static void Read(const TArray<FSentGun>& Guns, FSet& Out);
	/** What of it is really theirs is added to Theirs. How much is not (yet) */
	int32 Sort(const FSet& All, FSet& Theirs, bool bNobody, int32& Now) const;

	UPROPERTY(ReplicatedUsing = OnRep_Classes) bool bClasses = false;
	UFUNCTION() void OnRep_Classes() { TellClass(); }
	UFUNCTION(Server, Reliable) void ServerClass(const FSentClass& Class);
	void Arm(AShooterCharacter* Body);
	void CheckClass();
	FSentClass Wanted, Worn;      // server: the last that was told, and what this life has
	FSet WornSaid, WornMine;
	TWeakObjectPtr<AShooterCharacter> Armed;
	FTimerHandle ClassTimer;
	double ClassSince = 0.;
	FSentClass SentClass;         // this machine
	bool bClassSent = false;

	FSet Said, Mine;        // server: what their game says, and what of it is really theirs
	FSet Next;              // the same for a later change, until the next life begins
	bool bTold = false, bNext = false;
	double ToldAt = 0.;
	bool IsSearch() const;

	TArray<FSentGun> Sent;  // this machine: the last that was told, and when
	bool bSent = false;
	double SentAt = -100.;
	FTimerHandle Later;
	TMap<FString, FThings> InUse;   // what the guns from the racks come with in this life
	TWeakObjectPtr<APawn> InUseBy;
	FTimerHandle Timer;
	float Asked = 0.f;
};
