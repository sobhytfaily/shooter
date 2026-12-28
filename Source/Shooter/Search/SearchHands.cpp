#include "SearchHands.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "SearchShop.h"
#include "Shooter/Knife/KnifeComponent.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/WeaponAttachment.h"

bool FSearchHands::IsPistol(const AWeapon* Gun) { return Gun && Gun->GetWeaponTypeConst() == EWeaponType::EWT_Pistol; }

AWeapon* FSearchHands::SameKind(const UCombatComponent* Hands, const AWeapon* As)
{
	if (Hands == nullptr || As == nullptr) return nullptr;
	for (AWeapon* Each : { Hands->EquippedWeapon, Hands->SecondaryWeapon }) if (IsValid(Each) && IsPistol(Each) == IsPistol(As)) return Each;
	return nullptr;
}

AWeapon* FSearchHands::Find(const UCombatComponent* Hands, const UClass* Class)
{
	if (Hands) for (AWeapon* Each : { Hands->EquippedWeapon, Hands->SecondaryWeapon }) if (IsValid(Each) && Each->GetClass() == Class) return Each;
	return nullptr;
}

bool FSearchHands::Has(const UCombatComponent* Hands, const AWeapon* Gun) { return Hands && IsValid(Gun) && (Hands->EquippedWeapon == Gun || Hands->SecondaryWeapon == Gun); }

bool FSearchHands::AreFree(const AShooterCharacter* Who)
{
	const UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	if (Hands == nullptr || Who->IsUsingBomb() || Hands->bGrenadeHeld) return false;
	return Hands->CombatState == ECombatState::ECS_Unoccupied || Hands->CombatState == ECombatState::ECS_Reloading;
}

void FSearchHands::Release(UCombatComponent* Hands, AWeapon* Gun)
{
	if (Hands->EquippedWeapon == Gun) Hands->EquippedWeapon = nullptr;
	if (Hands->SecondaryWeapon == Gun) Hands->SecondaryWeapon = nullptr;
	// The free pistol is worth nothing to anybody
	if (Gun->bDestroyWeapon) Gun->Destroy(); else Gun->Dropped();
}

void FSearchHands::Take(UCombatComponent* Hands, AWeapon* Gun, bool bUp)
{
	if (Hands == nullptr || Hands->Character == nullptr || !IsValid(Gun) || Has(Hands, Gun)) return;
	Hands->SettleReload(false);
	if (Hands->CombatState == ECombatState::ECS_Reloading) Hands->CancelReload();
	if (AWeapon* Old = SameKind(Hands, Gun)) Release(Hands, Old);
	AWeapon* Hand = Hands->EquippedWeapon;
	if (Hand && !bUp) { Hands->EquipSecondayWeapon(Gun); return; }
	if (UKnifeComponent* Knife = Hands->Character->GetKnife()) Knife->Force(false);
	Hands->EquippedWeapon = nullptr;
	Hands->EquipPrimaryWeapon(Gun);
	if (Hand) Hands->EquipSecondayWeapon(Hand);
	Hands->UpdateCarriedAmmo();
	Hands->UpdateAmmoValues();
}

AWeapon* FSearchHands::Give(AShooterCharacter* Who, TSubclassOf<AWeapon> Class, bool bUp)
{
	UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AWeapon* Gun = Hands && Class ? Who->GetWorld()->SpawnActor<AWeapon>(Class, Who->GetActorLocation(), Who->GetActorRotation(), Params) : nullptr;
	if (Gun == nullptr) return nullptr;
	Gun->bRespawnAfterPickup = false;
	int32& Pocket = Hands->CarriedAmmoMap.FindOrAdd(Gun->GetWeaponType());
	Pocket = FMath::Max(Pocket, SearchShop::ReserveOf(Gun->GetWeaponType()));
	Take(Hands, Gun, bUp);
	return Gun;
}

void FSearchHands::Remove(AShooterCharacter* Who, AWeapon* Gun)
{
	UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	if (!Has(Hands, Gun)) return;
	Hands->SettleReload(false);
	if (Hands->CombatState == ECombatState::ECS_Reloading) Hands->CancelReload();
	const bool bPistol = IsPistol(Gun), bHand = Hands->EquippedWeapon == Gun;
	if (bHand) Hands->EquippedWeapon = nullptr; else Hands->SecondaryWeapon = nullptr;
	Gun->Destroy();
	if (bPistol)
	{
		if (AWeapon* First = Who->GetWorld()->SpawnActor<AWeapon>(Who->GetSidePistol(), Who->GetActorTransform()))
		{
			First->bDestroyWeapon = true;
			Take(Hands, First, bHand);
		}
		return;
	}
	if (!bHand) return;
	if (IsValid(Hands->SecondaryWeapon))
	{
		Hands->EquippedWeapon = Hands->SecondaryWeapon;
		Hands->SecondaryWeapon = nullptr;
		Hands->FinishSwapWeapons();
	}
	else if (UKnifeComponent* Knife = Who->GetKnife()) Knife->Force(true);
}

void FSearchHands::Start(AShooterCharacter* Who, TSubclassOf<AWeapon> Small, TSubclassOf<AWeapon> Big, bool bFlash)
{
	UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	if (Hands == nullptr) return;
	Hands->bFlash = bFlash;
	for (const TSubclassOf<AWeapon>& Class : { Small, Big })
	{
		AWeapon* Gun = Class ? Who->GetWorld()->SpawnActor<AWeapon>(Class, Who->GetActorTransform()) : nullptr;
		if (Gun == nullptr) continue;
		Gun->bFromClass = true;
		Gun->bRespawnAfterPickup = false;
		Gun->bDestroyWeapon = IsPistol(Gun);   // like the one everybody starts with, it is worth nothing to anybody else
		int32& Pocket = Hands->CarriedAmmoMap.FindOrAdd(Gun->GetWeaponType());
		Pocket = FMath::Max(Pocket, SearchShop::ReserveOf(Gun->GetWeaponType()));
		// One sound for both: that of the gun that ends up in the hand
		USoundBase* Sound = Gun->EquipeSound;
		if (IsPistol(Gun)) Gun->EquipeSound = nullptr;
		Take(Hands, Gun, true);
		Gun->EquipeSound = Sound;
		if (Gun->GetPickUpWidget() && Gun->bDestroyWeapon) Gun->GetPickUpWidget()->DestroyComponent();
	}
	Hands->UpdateCarriedAmmo();
	Hands->UpdateHudSmokeGerandes();
}

void FSearchHands::Keep(const AShooterCharacter* Who, FKeptThings& Out)
{
	Out = FKeptThings();
	const UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	if (Hands == nullptr) return;
	for (const AWeapon* Each : { Hands->EquippedWeapon, Hands->SecondaryWeapon })
	{
		if (!IsValid(Each) || Each->bDestroyWeapon) continue;
		FKeptGun& Gun = IsPistol(Each) ? Out.Pistol : Out.Big;
		Gun.Class = Each->GetClass();
		Gun.Things = Each->GetAttachedAll();
		Gun.Camo = Each->GetCamo();
		Gun.CamoOf = Each->GetCamoOf();
		Gun.bOwn = Each->FreshFor == Who;
	}
	Out.Frags = Hands->Gerandes;
	Out.Smokes = Count(Hands, false);
	Out.Flashes = Count(Hands, true);
}

void FSearchHands::Arm(AShooterCharacter* Who, const FKeptThings& Kept)
{
	UCombatComponent* Hands = Who ? Who->GetCombat() : nullptr;
	if (Hands == nullptr) return;
	for (TPair<EWeaponType, int32>& Each : Hands->CarriedAmmoMap) Each.Value = SearchShop::ReserveOf(Each.Key);
	Hands->Gerandes = Kept.Frags;
	Hands->bFlash = Kept.Smokes == 0 && Kept.Flashes > 0;
	Hands->SmokeGerandes = Hands->bFlash ? Kept.Flashes : Kept.Smokes;
	Hands->OtherTactical = Hands->bFlash ? Kept.Smokes : Kept.Flashes;
	for (const FKeptGun* Each : { &Kept.Pistol, &Kept.Big })
	{
		if (Each->Class == nullptr) continue;
		AWeapon* Gun = Who->GetWorld()->SpawnActor<AWeapon>(Each->Class, Who->GetActorTransform());
		if (Gun == nullptr) continue;
		Gun->bRespawnAfterPickup = false;
		if (!Each->bOwn)
		{
			Gun->bKeepsLook = true;
			Gun->SetCamo(Each->Camo, Each->CamoOf);
			TArray<UWeaponAttachment*> Things;
			for (UWeaponAttachment* What : Each->Things) if (What) Things.Add(What);
			if (Things.Num() || Gun->GetAttachedAll().Num()) Gun->Dress(Things);
		}
		Take(Hands, Gun, true);
	}
	Hands->UpdateCarriedAmmo();
	Hands->UpdateHudGerandes();
	Hands->UpdateHudSmokeGerandes();
}

int32 FSearchHands::Count(const UCombatComponent* Hands, bool bFlash) { return Hands == nullptr ? 0 : Hands->bFlash == bFlash ? Hands->SmokeGerandes : Hands->OtherTactical; }
int32 FSearchHands::GetFrags(const UCombatComponent* Hands) { return Hands ? Hands->Gerandes : 0; }

void FSearchHands::AddFrag(UCombatComponent* Hands, int32 Amount)
{
	Hands->Gerandes = FMath::Clamp(Hands->Gerandes + Amount, 0, Hands->MaxGerandes);
	Hands->UpdateHudGerandes();
}

void FSearchHands::AddTactical(UCombatComponent* Hands, bool bFlash, int32 Amount)
{
	int32& Has = Hands->bFlash == bFlash ? Hands->SmokeGerandes : Hands->OtherTactical;
	Has = FMath::Clamp(Has + Amount, 0, Hands->MaxSmokeGerandes);
	Tidy(Hands);
	Hands->UpdateHudSmokeGerandes();
}

void FSearchHands::Tidy(UCombatComponent* Hands)
{
	if (Hands == nullptr || Hands->SmokeGerandes > 0 || Hands->OtherTactical <= 0 || Hands->bGrenadeHeld || Hands->CombatState == ECombatState::ECS_ThrowingGernade) return;
	Hands->bFlash = !Hands->bFlash;
	Swap(Hands->SmokeGerandes, Hands->OtherTactical);
	Hands->UpdateHudSmokeGerandes();
}
