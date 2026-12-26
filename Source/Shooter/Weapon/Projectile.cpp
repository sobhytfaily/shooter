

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
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "Shooter/Props/SmashProps.h"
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
	CollisionBox->bTraceComplexOnMove = true;   // hits what is drawn, not the rough box around it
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

void AProjectile::StartVisualsAt(const FVector& From, float DarkFor)
{
	if (GetNetMode() == NM_DedicatedServer || GetRootComponent() == nullptr) return;
	if (DarkFor > 0.f)
	{
		DarkUntil = DarkFor;
		DarkFrom = GetActorLocation();
		for (USceneComponent* Child : GetRootComponent()->GetAttachChildren()) if (Child) Child->SetHiddenInGame(true, true);
		SetActorTickEnabled(true);
	}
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
	VisualFrom = GetActorLocation();
	SetActorTickEnabled(true);
}

void AProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	constexpr float SlideTime = 0.12f, SlideWay = 1800.f;
	VisualAge += DeltaTime;
	// By the way flown as well: a rifle bullet is there long before the time is up, and its trail would end beside the hole
	const float Left = FMath::Max(0.f, 1.f - FMath::Max(VisualAge / SlideTime, (float)FVector::Dist(VisualFrom, GetActorLocation()) / SlideWay));
	for (const FVisual& Visual : Visuals)
	{
		USceneComponent* Component = Visual.Component.Get();
		if (Component == nullptr) continue;
		Component->SetRelativeLocation(Visual.Home);
		if (Left > 0.f) Component->AddWorldOffset(VisualOffset * Left);
	}
	if (DarkUntil > 0.f && FVector::DistSquared(DarkFrom, GetActorLocation()) > FMath::Square(DarkUntil))
	{
		DarkUntil = 0.f;
		for (USceneComponent* Child : GetRootComponent()->GetAttachChildren()) if (Child) Child->SetHiddenInGame(false, true);
	}
	if (Left <= 0.f && DarkUntil <= 0.f) SetActorTickEnabled(false);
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
	ASmashProps::Blast(this, GetActorLocation(), DamageOuterRadius);
	if (HasAuthority())
	{
		// Bots hear explosions from far away (T-0021)
		UAISense_Hearing::ReportNoiseEvent(this, GetActorLocation(), 3.f, GetInstigator(), 0.f, FName("Explosion"));
		AController* FiringController = GetFiringController();
		if (FiringController == nullptr) return;
		// Off the surface it lies on, so a pebble or a kerb does not swallow the whole blast
		const FVector Origin = GetActorLocation() + FVector(0.f, 0.f, 15.f);
		TArray<TPair<AShooterCharacter*, float>> Hits;
		for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
		{
			AShooterCharacter* Target = *It;
			const UCapsuleComponent* Capsule = Target ? Target->GetCapsuleComponent() : nullptr;
			if (Capsule == nullptr || Target->IsElimed()) continue;
			// To the nearest part of the body, not to its middle: standing over a grenade is as bad as it looks
			const float Radius = Capsule->GetScaledCapsuleRadius(), Half = Capsule->GetScaledCapsuleHalfHeight() - Radius;
			const FVector Middle = Target->GetActorLocation();
			const FVector Nearest = FMath::ClosestPointOnSegment(Origin, Middle - FVector(0.f, 0.f, Half), Middle + FVector(0.f, 0.f, Half));
			const float Distance = FMath::Max(0.f, FVector::Dist(Origin, Nearest) - Radius);
			if (Distance >= DamageOuterRadius) continue;
			const float Exposure = GetExposure(Origin, Target);
			if (Exposure <= 0.f) continue;
			const float Away = FMath::GetMappedRangeValueClamped(FVector2D(DamageInnerRadius, FMath::Max(DamageOuterRadius, DamageInnerRadius + 1.f)), FVector2D(0.f, 1.f), Distance);
			float Dealt = FMath::Lerp(damage, FMath::Min(MinExplosionDamage, damage), Away) * FMath::Lerp(0.5f, 1.f, Exposure);
			if (Target == GetInstigator()) Dealt *= SelfDamageScale;
			Hits.Emplace(Target, Dealt);
		}
		for (const TPair<AShooterCharacter*, float>& Hit : Hits)
		{
			if (IsValid(Hit.Key)) UGameplayStatics::ApplyDamage(Hit.Key, Hit.Value, FiringController, this, UDamageType::StaticClass());
		}
	}
}

float AProjectile::GetExposure(const FVector& Origin, const AShooterCharacter* Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BlastCover), true, this);
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);   // bodies and guns are no cover
		TArray<AActor*> Carried;
		It->GetAttachedActors(Carried);
		Params.AddIgnoredActors(Carried);
	}
	const float Half = Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Middle = Target->GetActorLocation();
	int32 Seen = 0;
	for (const float Height : { 0.8f, 0.35f, -0.2f, -0.75f })
	{
		if (!GetWorld()->LineTraceTestByChannel(Origin, Middle + FVector(0.f, 0.f, Half * Height), ECC_Visibility, Params)) ++Seen;
	}
	return Seen / 4.f;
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
		if (ImpactSound && !bBlastHeard)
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
