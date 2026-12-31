#include "LevelGuns.h"
#include "Shooter/Weapon.h"

namespace LevelGuns
{
	static const TCHAR* const Keys[] = { TEXT("ar"), TEXT("ak"), TEXT("lmg"), TEXT("smg"), TEXT("shotgun"), TEXT("sniper"), TEXT("pistol"), TEXT("glock"), TEXT("rocket"), TEXT("launcher"), TEXT("deagle"), TEXT("marksman"), TEXT("grenade"), TEXT("other") };
	static const TCHAR* const Labels[] = { TEXT("M4A1"), TEXT("AK-47"), TEXT("M249"), TEXT("MAC-10"), TEXT("M1014"), TEXT("L96A1"), TEXT("M1911"), TEXT("G17"), TEXT("SMAW"), TEXT("XM25"), TEXT("DESERT EAGLE"), TEXT("DRAGUNOV"), TEXT("GRENADES"), TEXT("OTHER") };
	static const TCHAR* const Kinds[] = { TEXT("ASSAULT RIFLE"), TEXT("ASSAULT RIFLE"), TEXT("LIGHT MACHINE GUN"), TEXT("SUBMACHINE GUN"), TEXT("SHOTGUN"), TEXT("SNIPER RIFLE"), TEXT("PISTOL"), TEXT("PISTOL"), TEXT("ROCKET LAUNCHER"), TEXT("GRENADE LAUNCHER"), TEXT("HEAVY PISTOL"), TEXT("MARKSMAN RIFLE"), TEXT(""), TEXT("") };
	static_assert(UE_ARRAY_COUNT(Keys) == (int32)ELevelGun::Num && UE_ARRAY_COUNT(Labels) == (int32)ELevelGun::Num && UE_ARRAY_COUNT(Kinds) == (int32)ELevelGun::Num);

	ELevelGun Of(const AWeapon* Gun, bool bShot)
	{
		if (Gun == nullptr) return bShot ? ELevelGun::Grenade : ELevelGun::Other;
		const FString Class = Gun->GetClass()->GetName();
		switch (Gun->GetWeaponTypeConst())
		{
		case EWeaponType::EWT_AssualtRifle: return Class.StartsWith(TEXT("BP_AK")) ? ELevelGun::AK : ELevelGun::Rifle;
		case EWeaponType::EWT_Pistol: return Class.StartsWith(TEXT("BP_Glock")) ? ELevelGun::Glock : Class.StartsWith(TEXT("BP_DesertEagle")) ? ELevelGun::Deagle : ELevelGun::Pistol;
		case EWeaponType::EWT_LMG: return ELevelGun::LMG;
		case EWeaponType::EWT_Marksman: return ELevelGun::Marksman;
		case EWeaponType::EWT_SMG: return ELevelGun::SMG;
		case EWeaponType::EWT_ShotGun: return ELevelGun::Shotgun;
		case EWeaponType::EWT_SniperRifle: return ELevelGun::Sniper;
		case EWeaponType::EWT_RocketLuncher: return ELevelGun::Rocket;
		case EWeaponType::EWT_GranadeLuncher: return ELevelGun::Launcher;
		default: return ELevelGun::Other;
		}
	}

	const TCHAR* Key(ELevelGun Gun) { return Keys[FMath::Min((int32)Gun, (int32)ELevelGun::Other)]; }

	FString Icon(const FString& Name)
	{
		static const TCHAR* const Icons[] = { TEXT("AR"), TEXT("AK"), TEXT("LMG"), TEXT("SMG"), TEXT("M4"), TEXT("Sniper"), TEXT("Pistol"), TEXT("Glock"), TEXT("Rocket"), TEXT("GrenadeLauncher"), TEXT("DesertEagle"), TEXT("Dragunov") };
		for (int32 i = 0; i < (int32)UE_ARRAY_COUNT(Icons); ++i) if (Name == Keys[i]) return FString(TEXT("T_WeaponIcon_")) + Icons[i];
		return FString();
	}

	FString Label(const FString& Name)
	{
		for (int32 i = 0; i < (int32)ELevelGun::Num; ++i) if (Name == Keys[i]) return Labels[i];
		return Name.ToUpper();
	}

	FString Kind(const FString& Name)
	{
		for (int32 i = 0; i < (int32)ELevelGun::Num; ++i) if (Name == Keys[i]) return Kinds[i];
		if (Name == TEXT("knife")) return TEXT("MELEE");
		if (Name == TEXT("gloves")) return TEXT("HANDS");
		return FString();
	}
}
