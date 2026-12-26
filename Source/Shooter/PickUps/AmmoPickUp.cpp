// Fill out your copyright notice in the Description page of Project Settings.


#include "AmmoPickUp.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"

void AAmmoPickUp::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	Super::OnSphereOverlap(OverlappedComponent, OtherActor, OtherComp, OtherBodyIndex, bFromSweep, SweepResult);
	if (bConsumed) return;
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OtherActor);
	if (!HasAuthority())
	{
		// The server decides, this only shows it at once to whoever walks into it
		UCombatComponent* Combat = ShooterCharacter && ShooterCharacter->IsLocallyControlled() ? ShooterCharacter->getCombatComponent() : nullptr;
		if (Combat == nullptr || !Combat->PredictAmmo(this, weaponType, AmmoAmount)) return;
		EarlyBy = ShooterCharacter;
		UE_LOG(LogTemp, Verbose, TEXT("[Ammo] %s taken early, now %d carried"), *GetName(), Combat->GetHudCarriedAmmo());
		TakeEarly(ShooterCharacter);
		return;
	}
	if (ShooterCharacter)
	{
		UCombatComponent* ShooterCombat = ShooterCharacter->getCombatComponent();
		// Only consume the pickup when it actually added ammo (full or untracked type: leave it for someone else)
		if (ShooterCombat && ShooterCombat->PickUpAmmo(weaponType, AmmoAmount))
		{
			bConsumed = true;
			Destroy();
		}
	}
}

void AAmmoPickUp::GiveBack()
{
	Super::GiveBack();
	if (UCombatComponent* Combat = EarlyBy.IsValid() ? EarlyBy->getCombatComponent() : nullptr) Combat->ForgetAmmo(this);
	UE_LOG(LogTemp, Verbose, TEXT("[Ammo] %s was not given, back again"), *GetName());
}
