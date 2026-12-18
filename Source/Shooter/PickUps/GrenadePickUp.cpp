#include "GrenadePickUp.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"

void AGrenadePickUp::OnSphereOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	Super::OnSphereOverlap(OverlappedComponent, OtherActor, OtherComp, OtherBodyIndex, bFromSweep, SweepResult);
	if (bConsumed || !HasAuthority())
	{
		return;
	}
	if (AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OtherActor))
	{
		UCombatComponent* Combat = ShooterCharacter->getCombatComponent();
		if (Combat && Combat->PickUpGrenades(bSmoke, Amount))
		{
			bConsumed = true;
			Destroy();
		}
	}
}
