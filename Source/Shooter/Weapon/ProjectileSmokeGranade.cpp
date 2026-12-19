#include "ProjectileSmokeGranade.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Sound/SoundCue.h"

AProjectileSmokeGranade::AProjectileSmokeGranade()
{
	damage = 0.f;
	DamageInnerRadius = 0.f;
	DamageOuterRadius = 0.f;
	DestroyTime = 2.f;
}

void AProjectileSmokeGranade::Destroyed()
{
	UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
		if (HasAuthority()) ASmokeCloud::Deploy(World, GetActorLocation(), GetInstigator());
		if (SmokeDeploySound) UGameplayStatics::SpawnSoundAtLocation(this, SmokeDeploySound, GetActorLocation());
	}
	AActor::Destroyed();   // no explosion
}
