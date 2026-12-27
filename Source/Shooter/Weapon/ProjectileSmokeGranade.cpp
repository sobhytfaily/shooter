#include "ProjectileSmokeGranade.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Sound/SoundCue.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogSmokeThrow, Log, All);

AProjectileSmokeGranade::AProjectileSmokeGranade()
{
	damage = 0.f;
	DamageInnerRadius = 0.f;
	DamageOuterRadius = 0.f;
	FuseOnGround = 0.5f;
}

void AProjectileSmokeGranade::BeginPlay()
{
	DestroyTime = 15.f;   // only for one that never lands; whatever the blueprint says
	Super::BeginPlay();
}

void AProjectileSmokeGranade::Destroyed()
{
	UWorld* World = GetWorld();
	if (World && !World->bIsTearingDown)
	{
#if !UE_BUILD_SHIPPING
		UE_LOG(LogSmokeThrow, Display, TEXT("[Smoke] goes off %.2f s after the throw at %s, touched %d"), GetGameTimeSinceCreation(), *GetActorLocation().ToCompactString(), bBounced);
#endif
		if (HasAuthority() && bBounced) ASmokeCloud::Deploy(World, GetActorLocation(), GetInstigator());
		UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
		if (Audio && Audio->HasSet(TEXT("Smoke_Pop"))) Audio->PlayWorld(TEXT("Smoke_Pop"), GetActorLocation() + FVector(0.f, 0.f, 20.f), 0.9f, ECarry::Voice);
		else if (SmokeDeploySound) UGameplayStatics::SpawnSoundAtLocation(this, SmokeDeploySound, GetActorLocation());
	}
	AActor::Destroyed();   // no explosion
}
