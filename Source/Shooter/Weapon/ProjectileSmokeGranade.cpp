#include "ProjectileSmokeGranade.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Sound/SoundCue.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"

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
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		if (Audio && Audio->HasSet(TEXT("Smoke_Pop"))) Audio->PlayWorld(TEXT("Smoke_Pop"), GetActorLocation() + FVector(0.f, 0.f, 20.f), 0.9f, ECarry::Voice);
		else if (SmokeDeploySound) UGameplayStatics::SpawnSoundAtLocation(this, SmokeDeploySound, GetActorLocation());
	}
	AActor::Destroyed();   // no explosion
}
