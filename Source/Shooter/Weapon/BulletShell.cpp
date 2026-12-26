

#include "BulletShell.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Sound/SoundCue.h"

ABulletShell::ABulletShell()
{
	PrimaryActorTick.bCanEverTick = false;
	CasingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CasingMesh"));
	SetRootComponent(CasingMesh);
	CasingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	CasingMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	CasingMesh->SetSimulatePhysics(true);
	CasingMesh->SetEnableGravity(true);
	CasingMesh->SetNotifyRigidBodyCollision(true);
	ShellEjectionImpulse = 10.f;
}

void ABulletShell::BeginPlay()
{
	Super::BeginPlay();
	// The shell Blueprints bring their own collision settings: without this every ejected case shoves the third-person camera
	CasingMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CasingMesh->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	CasingMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
 	CasingMesh->OnComponentHit.AddDynamic(this, &ABulletShell::OnHit);
	CasingMesh->AddImpulse(GetActorForwardVector() * ShellEjectionImpulse);
}

void ABulletShell::OnHit(
	UPrimitiveComponent* HitCom,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (OtherActor == nullptr)
	{
		Destroy();
		return;
	}

	// Validate hit data - ensure we have a valid impact point
	if (!Hit.IsValidBlockingHit())
	{
		Destroy();
		return;
	}

	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	if (Audio && Audio->HasSet(TEXT("Shell_Stone")))
	{
		// Brass on what it falls on; the bigger the case, the deeper
		const FString Floor = AShotMarks::SoundOf(OtherComp);
		const TCHAR* Set = Floor == TEXT("Metal") || Floor == TEXT("Steel") ? TEXT("Shell_Metal") : Floor == TEXT("Wood") ? TEXT("Shell_Wood")
			: Floor == TEXT("Dirt") || Floor == TEXT("Grass") || Floor == TEXT("Cloth") ? TEXT("Shell_Soft") : TEXT("Shell_Stone");
		const float Long = CasingMesh->Bounds.BoxExtent.GetMax() * 2.f;
		Audio->PlayWorld(Set, GetActorLocation(), 0.8f, ECarry::Tiny, FMath::GetMappedRangeValueClamped(FVector2D(2.f, 7.f), FVector2D(1.12f, 0.82f), Long));
	}
	else if (ShellSound != nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(
			this,
			ShellSound,
			GetActorLocation()
		);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("No shell sound set for %s; unable to play sound on hit."), *GetName());
	}

	Destroy();
}



