// What a gun is worth in numbers, with or without attachments: the bars of the weapons page and of the pickup card. Taken from the values the
// gun really shoots with, so a bar moves only when the gun does. docs/systems/weapons-page.md

#pragma once

#include "CoreMinimal.h"

class AWeapon;
class UWeaponAttachment;

/** What everything on a gun does to it together. AWeapon shoots with the same sum */
struct SHOOTER_API FAttachSum
{
	float Recoil = 1.f, SideRecoil = 1.f, CrouchRecoil = 1.f, Spread = 1.f, Hip = 1.f, Aim = 1.f, Move = 1.f, Reach = 1.f, Reload = 1.f, Rounds = 1.f;
	bool bLaser = false;
	void Add(const UWeaponAttachment& What);
	void Close();   // no pile of parts takes a gun's character away
	int32 Magazine(int32 Own) const { return Rounds == 1.f ? Own : FMath::Max(1, FMath::RoundToInt(Own * Rounds)); }
};

struct SHOOTER_API FGunStats
{
	enum EStat { Damage, Rate, Range, Accuracy, HipFire, Control, Handling, Mobility, Magazine, Reload, Num };
	static const TCHAR* Name(int32 Stat);
	float Bar[Num] = {};      // 0..1
	float Change[Num] = {};   // against the bare gun: 0.1 = a tenth better
	int32 Rounds = 0;
	float ReloadTime = 0.f;   // seconds, with everything on

	static FGunStats Of(const AWeapon* Gun, const TArray<UWeaponAttachment*>& Things);
	/** What one attachment does, in words: "+10% aim speed" and whether that is good */
	static TArray<TPair<FString, bool>> Effects(const UWeaponAttachment& What, const AWeapon* Gun);
};
