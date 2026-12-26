#include "GunStats.h"
#include "WeaponAttachment.h"
#include "shotgun.h"
#include "Animation/AnimMontage.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

void FAttachSum::Add(const UWeaponAttachment& What)
{
	Recoil *= What.Recoil;
	SideRecoil *= What.SideRecoil;
	CrouchRecoil *= What.CrouchRecoil;
	Spread *= What.Spread;
	Hip *= What.Hip;
	Aim *= What.Aim;
	Move *= What.Move;
	Reach *= What.Reach;
	Reload *= What.Reload;
	Rounds *= What.Rounds;
	bLaser |= What.bLaser;
}

void FAttachSum::Close()
{
	Recoil = FMath::Clamp(Recoil, 0.72f, 1.3f);
	SideRecoil = FMath::Clamp(SideRecoil, 0.72f, 1.3f);
	Spread = FMath::Clamp(Spread, 0.75f, 1.25f);
	Hip = FMath::Clamp(Hip, 0.7f, 1.3f);
	Aim = FMath::Clamp(Aim, 0.65f, 1.25f);
	Move = FMath::Clamp(Move, 0.9f, 1.06f);
	Reach = FMath::Clamp(Reach, 0.7f, 1.2f);
	Reload = FMath::Clamp(Reload, 0.65f, 1.2f);
}

const TCHAR* FGunStats::Name(int32 Stat)
{
	static const TCHAR* Names[Num] = { TEXT("DAMAGE"), TEXT("FIRE RATE"), TEXT("RANGE"), TEXT("ACCURACY"), TEXT("HIP FIRE"), TEXT("RECOIL CONTROL"), TEXT("AIM SPEED"), TEXT("MOBILITY"), TEXT("MAGAZINE"), TEXT("RELOAD SPEED") };
	return Names[Stat];
}

FGunStats FGunStats::Of(const AWeapon* Gun, const TArray<UWeaponAttachment*>& Things)
{
	FGunStats Out;
	if (Gun == nullptr) return Out;
	AWeapon* Plain = Gun->GetClass()->GetDefaultObject<AWeapon>();
	FAttachSum Sum;
	for (const UWeaponAttachment* What : Things) if (What) Sum.Add(*What);
	Sum.Close();

	// Square roots, so the small differences between the small guns show as well
	auto Root = [](float V) { return FMath::Clamp(FMath::Sqrt(FMath::Max(V, 0.f)), 0.06f, 1.f); };
	const Ashotgun* Shotgun = Cast<Ashotgun>(Plain);
	Out.Bar[Damage] = Root(Plain->GetDamage() * (Shotgun ? Shotgun->GetNumberOfPellets() : 1) / 150.f);
	Out.Bar[Rate] = Root(1.f / FMath::Max(Plain->FireDelay, 0.03f) / 15.f);

	const bool bThrown = Plain->GetWeaponType() == EWeaponType::EWT_GranadeLuncher || Plain->GetWeaponType() == EWeaponType::EWT_RocketLuncher;
	const float Reaches = Plain->GetWeaponType() == EWeaponType::EWT_GranadeLuncher ? 3000.f : Plain->GetFalloffEnd() > 0.f ? Plain->GetFalloffEnd() : 10000.f;
	Out.Change[Range] = Plain->GetFalloffEnd() > 0.f ? Sum.Reach - 1.f : 0.f;   // without a falloff there is nothing to win or lose
	Out.Bar[Range] = Root(Reaches * (1.f + Out.Change[Range]) / 10000.f);

	// How wide a burst goes: from the hip at a slow walk, and aimed standing still, which counts more
	const AWeapon::FBloomTuning Bloom = Plain->GetBloomTuning();
	const float Stays = FMath::Max(0.f, Bloom.PerShot - Bloom.Recovery * FMath::Max(0.f, Plain->FireDelay - Bloom.Delay));   // a slow gun is steady again before its next shot
	const float Burst = FMath::Min(4.f * Stays, Bloom.Max);
	const float Hip = Plain->GetBaseSpreadDeg(false) + Burst + 0.4f * Plain->MoveSpreadDeg, Aimed = Plain->GetBaseSpreadDeg(true) + Burst * Plain->AimedPenaltyScale;
	const float OwnHip = Hip * (Plain->bHasLaser ? Plain->LaserSpread : 1.f), NowHip = Hip * Sum.Hip * (Plain->bHasLaser || Sum.bLaser ? Plain->LaserSpread : 1.f);
	Out.Bar[Accuracy] = FMath::Clamp(1.f - 0.6f * FMath::Sqrt(Aimed * Sum.Spread), 0.08f, 1.f);
	Out.Change[Accuracy] = Aimed + Plain->MoveSpreadDeg * Plain->AimedPenaltyScale > 0.01f ? 1.f - Sum.Spread : 0.f;   // the sniper's only spreads on the move
	Out.Bar[HipFire] = FMath::Clamp(1.f - 0.36f * FMath::Sqrt(NowHip), 0.08f, 1.f);
	Out.Change[HipFire] = 1.f - NowHip / FMath::Max(OwnHip, 0.01f);

	// How far a second of shooting takes the sights away
	const FVector Kick = Plain->GetRecoilTuning();
	const float Settles = (1.f - 0.6f * Kick.Z) * FMath::Min(1.f / FMath::Max(Plain->FireDelay, 0.03f), 12.f);
	const float Own = Kick.X + Kick.Y * 0.8f, Now = Kick.X * Sum.Recoil + Kick.Y * 0.8f * Sum.SideRecoil;
	Out.Bar[Control] = FMath::Clamp(1.12f - 0.24f * FMath::Sqrt(Now * Settles), 0.06f, 1.f);
	Out.Change[Control] = Own > 0.f ? 1.f - Now / Own : 0.f;

	Out.Bar[Handling] = FMath::Clamp(0.74f * FMath::Pow(Plain->CarrySpeed, 2.5f) * FMath::Pow(Sum.Aim, 1.4f), 0.06f, 1.f);
	Out.Change[Handling] = Sum.Aim - 1.f;
	Out.Bar[Mobility] = FMath::Clamp(0.86f + (Plain->CarrySpeed * Sum.Move - 1.f) * 2.6f, 0.06f, 1.f);
	Out.Change[Mobility] = Sum.Move - 1.f;

	Out.Rounds = Sum.Magazine(Plain->GetMagCapacity());
	Out.Bar[Magazine] = Root(Out.Rounds / 100.f);
	Out.Change[Magazine] = Plain->GetMagCapacity() > 0 ? float(Out.Rounds) / Plain->GetMagCapacity() - 1.f : 0.f;
	// How long the soldier's own clip takes for this gun
	static TWeakObjectPtr<UClass> Soldier;
	if (!Soldier.IsValid()) Soldier = LoadClass<AShooterCharacter>(nullptr, TEXT("/Game/BluePrints/Characters/BP_ShooterCharacter.BP_ShooterCharacter_C"));
	const UAnimMontage* Clip = Soldier.IsValid() ? Soldier->GetDefaultObject<AShooterCharacter>()->GetReloadMontage() : nullptr;
	Out.ReloadTime = Clip ? UCombatComponent::ReloadTime(*Clip, *Plain) / FMath::Max(Plain->ReloadSpeed * Sum.Reload, 0.1f) : 0.f;
	Out.Bar[Reload] = Out.ReloadTime > 0.f ? Root(1.1f / Out.ReloadTime) : 0.06f;
	Out.Change[Reload] = Sum.Reload - 1.f;
	if (bThrown) Out.Change[Accuracy] = Out.Change[HipFire] = 0.f;
	return Out;
}

TArray<TPair<FString, bool>> FGunStats::Effects(const UWeaponAttachment& What, const AWeapon* Gun)
{
	TArray<TPair<FString, bool>> Good, Bad;
	auto Say = [&](float Better, const TCHAR* Name)   // Better: 0.1 = a tenth better
	{
		const int32 Percent = FMath::RoundToInt(Better * 100.f);
		if (Percent) (Percent > 0 ? Good : Bad).Emplace(FString::Printf(TEXT("%+d%% %s"), Percent, Name), Percent > 0);
	};
	if (Gun && What.Rounds != 1.f)
	{
		FAttachSum Sum;
		Sum.Add(What);
		Good.Emplace(FString::Printf(TEXT("%d rounds"), Sum.Magazine(Gun->GetClass()->GetDefaultObject<AWeapon>()->GetMagCapacity())), true);
	}
	if (What.SilentShots.Num()) Good.Emplace(TEXT("Silent"), true);
	if (What.SilentShots.Num() || What.Flash < 0.9f) Good.Emplace(TEXT("Hides muzzle flash"), true);
	const bool bBoth = FMath::IsNearlyEqual(What.Recoil, What.SideRecoil, 0.004f);
	if (bBoth) Say(1.f - What.Recoil, TEXT("recoil control"));
	else { Say(1.f - What.Recoil, TEXT("upward recoil control")); Say(1.f - What.SideRecoil, TEXT("sideways recoil control")); }
	Say(1.f - What.CrouchRecoil, TEXT("recoil control crouched"));
	Say(1.f - What.Spread, TEXT("accuracy"));
	Say(1.f - What.Hip * (What.bLaser && Gun && !Gun->GetClass()->GetDefaultObject<AWeapon>()->bHasLaser ? Gun->LaserSpread : 1.f), TEXT("hip fire"));
	Say(What.Aim - 1.f, TEXT("aim speed"));
	Say(What.Move - 1.f, TEXT("move speed"));
	if (Gun == nullptr || Gun->GetClass()->GetDefaultObject<AWeapon>()->GetFalloffEnd() > 0.f) Say(What.Reach - 1.f, TEXT("range"));   // the sniper hits as hard at any distance
	Say(What.Reload - 1.f, TEXT("reload speed"));
	Good.Append(Bad);
	return Good;
}
