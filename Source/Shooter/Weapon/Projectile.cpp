

#include "Projectile.h"
#include "Perception/AISense_Hearing.h"
#include "Components/BoxComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Particles/ParticleSystemComponent.h"
#include "Particles/ParticleSystem.h"
#include "Sound/SoundCue.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Shooter.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
AProjectile::AProjectile()
{
	PrimaryActorTick.bCanEverTick = true;   // only while the visuals slide onto the path
	PrimaryActorTick.bStartWithTickEnabled = false;
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(40000.f));   // whole map, not just 150 m
	CollisionBox = CreateDefaultSubobject<UBoxComponent>(TEXT("Collision Box"));
	SetRootComponent(CollisionBox);
	CollisionBox->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionBox->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	CollisionBox->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldStatic,  ECollisionResponse::ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn,         ECollisionResponse::ECR_Block);
	CollisionBox->SetCollisionResponseToChannel(ECC_SkeletalMesh,                    ECollisionResponse::ECR_Block);


}

void AProjectile::BeginPlay()
{
	Super::BeginPlay();

	// Something in flight is neither a wall for the camera arm (the view shook while firing on the move) nor a thing to aim at
	TInlineComponentArray<UPrimitiveComponent*> Parts(this);
	for (UPrimitiveComponent* Part : Parts)
	{
		Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		Part->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	}

	if (Tracer)
	{
		TracerComponent = UGameplayStatics::SpawnEmitterAttached(
			Tracer,
			CollisionBox,
			FName(),
			GetActorLocation(),
			GetActorRotation(),
			EAttachLocation::KeepWorldPosition
		);
	}

	// The shooter's own movement must never be blocked by its projectiles (spawned at the muzzle, right in the path of
	// a player running/jumping forward while firing → "pulled back"). Applies on every machine, including the owner's
	// cosmetic SSR bullet. Removed again in Destroyed.
	if (APawn* ShooterPawn = GetInstigator())
	{
		ShooterPawn->MoveIgnoreActorAdd(this);
	}

	if (HasAuthority())
	{
		CollisionBox->OnComponentHit.AddDynamic(this, &AProjectile::OnHit);

		if (GetInstigator())
		{
			CachedInstigatorController = GetInstigator()->GetController();
		}

		// Ignore the instigator (shooter) for a brief period to prevent self-collision jitter
		if (GetInstigator())
		{
			CollisionBox->IgnoreActorWhenMoving(GetInstigator(), true);

			// Re-enable collision with instigator after 0.5 seconds (for grenades/rockets that can damage owner later)
			GetWorldTimerManager().SetTimer(
				InstigatorIgnoreTimerHandle,
				this,
				&AProjectile::ReEnableInstigatorCollision,
				0.5f,
				false
			);
		}
	}

}

void AProjectile::StartVisualsAt(const FVector& From)
{
	if (GetNetMode() == NM_DedicatedServer || GetRootComponent() == nullptr) return;
	VisualOffset = From - GetActorLocation();
	if (VisualOffset.SizeSquared() < 1.f || VisualOffset.SizeSquared() > FMath::Square(250.f)) return;
	Visuals.Reset();
	for (USceneComponent* Child : GetRootComponent()->GetAttachChildren())
	{
		if (Child == nullptr) continue;
		Visuals.Add({ Child, Child->GetRelativeLocation() });
		Child->AddWorldOffset(VisualOffset);
	}
	VisualAge = 0.f;
	SetActorTickEnabled(true);
}

void AProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	constexpr float SlideTime = 0.12f;
	VisualAge += DeltaTime;
	const float Left = FMath::Max(0.f, 1.f - VisualAge / SlideTime);
	for (const FVisual& Visual : Visuals)
	{
		USceneComponent* Component = Visual.Component.Get();
		if (Component == nullptr) continue;
		Component->SetRelativeLocation(Visual.Home);
		if (Left > 0.f) Component->AddWorldOffset(VisualOffset * Left);
	}
	if (Left <= 0.f) SetActorTickEnabled(false);
}

void AProjectile::ReEnableInstigatorCollision()
{
	if (GetInstigator() && CollisionBox)
	{
		CollisionBox->IgnoreActorWhenMoving(GetInstigator(), false);
	}
}

void AProjectile::OnHit(UPrimitiveComponent* HitCom, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{	
	AShooterCharacter* ShooterCharacter = Cast<AShooterCharacter>(OtherActor);

	// Allow subclasses to handle hit events before destruction
	// Subclasses may override this method to add custom behavior (damage, explosions, etc.)
	// Call Destroy() in subclass implementation if they want immediate destruction
}
void AProjectile::DestroyTimerFinshed()
{
	Destroy();
}

AController* AProjectile::GetFiringController() const
{
	if (APawn* FiringPawn = GetInstigator())
	{
		if (AController* LiveController = FiringPawn->GetController())
		{
			return LiveController;
		}
	}
	return CachedInstigatorController.Get();
}

void AProjectile::ExplodeDamage()
{
	if (HasAuthority())
	{
		// Bots hear explosions from far away (T-0021)
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 3.f, GetInstigator(), 0.f, FName("Explosion"));
		AController* FiringController = GetFiringController();
		if (FiringController)
		{
			UGameplayStatics::ApplyRadialDamageWithFalloff(
				this, // WOrld context object
				damage, // Base Damage
				10.f, // MinimumDamage
				GetActorLocation(), //Origin
				DamageInnerRadius, // Damage inner radius
				DamageOuterRadius, // damage outer radius
				1.f, // Damage Fall off
				UDamageType::StaticClass(), // DamageTypeClass
				TArray<AActor*>(), // Actors to ignore - grenades/rockets CAN damage owner
				this,	// Damage Causer	
				FiringController // InsitigaorController
			);
		}
	}
}


void AProjectile::SpawnTrailSystem()
{
	if (TrailSystem)
	{

		TrailComponent = UNiagaraFunctionLibrary::SpawnSystemAttached(
			TrailSystem,
			GetRootComponent(),
			FName(),
			GetActorLocation(),
			GetActorRotation(),
			EAttachLocation::KeepWorldPosition,
			false
		);

	}
}

void AProjectile::StartDestroyTimer()
{
	GetWorldTimerManager().SetTimer(
		DestroyTimerHandle,
		this,
		&AProjectile::DestroyTimerFinshed,
		DestroyTime);
}

void AProjectile::Destroyed()
{
	Super::Destroyed();

	// Only spawn cosmetic effects on machines that can actually render them
	if (GetNetMode() != NM_DedicatedServer)
	{
		if (ImpactParticles)
		{
			UGameplayStatics::SpawnEmitterAtLocation(GetWorld(), ImpactParticles, GetActorTransform());
		}
		if (ImpactSound)
		{
			UGameplayStatics::PlaySoundAtLocation(this, ImpactSound, GetActorLocation());
		}
	}
}




bool AProjectile::IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const
{
	if (bUseServerSideRewind)
	{
		const APawn* ShooterPawn = GetInstigator();
		if (ShooterPawn && (ViewTarget == ShooterPawn || (RealViewer && RealViewer == ShooterPawn->GetController())))
		{
			return false;
		}
	}
	return Super::IsNetRelevantFor(RealViewer, ViewTarget, SrcLocation);
}

void AProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Undo the shooter's move-ignore added in BeginPlay (runs for every subclass, even those that skip Destroyed)
	if (APawn* ShooterPawn = GetInstigator())
	{
		ShooterPawn->MoveIgnoreActorRemove(this);
	}
	Super::EndPlay(EndPlayReason);
}
