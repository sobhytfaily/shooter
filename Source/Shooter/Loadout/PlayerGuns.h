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

private:
	void Send();
	UFUNCTION(Server, Reliable) void ServerGuns(const TArray<FSentGun>& Guns);
	void Check();
	void DressCarried();
	void Dress(AWeapon* Gun) const;

	struct FSet { TMap<FString, FThings> On; TMap<FString, FName> Camos; };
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
