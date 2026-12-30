// The guns as the levels know them. The names are those of the server (docs/levels/server/levels.py); new ones go before Grenade: what is before it is a gun.

#pragma once

#include "CoreMinimal.h"

class AWeapon;

enum class ELevelGun : uint8 { Rifle, AK, LMG, SMG, Shotgun, Sniper, Pistol, Glock, Rocket, Launcher, Deagle, Marksman, Grenade, Other, Num };

namespace LevelGuns
{
	constexpr uint8 NotCounted = 255;
	/** bShot: it came from something thrown or fired, and no gun means a grenade then */
	ELevelGun Of(const AWeapon* Gun, bool bShot);
	const TCHAR* Key(ELevelGun Gun);
	/** Its white picture in /Game/BluePrints/HUD/WeaponIcons */
	FString Icon(const FString& Key);
	/** As the player reads it */
	FString Label(const FString& Key);
	/** What sort of gun it is, in words */
	FString Kind(const FString& Key);
}
