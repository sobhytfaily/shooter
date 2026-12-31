// Fill out your copyright notice in the Description page of Project Settings.


#include "ProjectileGranade.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Weapon/ShotMarks.h"
#include "Sound/SoundCue.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Shooter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

AProjectileGranade::AProjectileGranade()
{
	ProjectileMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Granade mesh"));
	Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Body"));
	Body->SetCollisionObjectType(ECollisionChannel::ECC_WorldDynamic);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	Body->bTraceComplexOnMove = true;   // what is drawn, not the rough shapes around it
	Body->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldStatic, ECollisionResponse::ECR_Block);
	Body->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_SkeletalMesh, ECollisionResponse::ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	SetRootComponent(Body);
	CollisionBox->SetupAttachment(Body);
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ProjectileMesh->SetupAttachment(Body);
	ProjectileMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	ProjectileMovementComponent = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Projectile Movement Component"));
	ProjectileMovementComponent->bRotationFollowsVelocity = true;
	ProjectileMovementComponent->SetIsReplicated(true);
	ProjectileMovementComponent->bShouldBounce = true;
	// Replicate actor position/rotation so all clients see the grenade bouncing correctly
	SetReplicateMovement(true);
	ProjectileMovementComponent->Bounciness = 0.15f;  // Very low bounce (barely bounces)
	ProjectileMovementComponent->Friction = 0.8f;     // High friction to stop quickly
}


void AProjectileGranade::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AProjectileGranade, Falls, COND_InitialOnly);
}

void AProjectileGranade::BeginPlay()
{
	if (!Falls.IsZero())
	{
		ProjectileMovementComponent->Velocity = Falls;
		ProjectileMovementComponent->UpdateComponentVelocity();
	}
	float Radius, Half;
	FVector Middle;
	FitBody(Radius, Half, Middle);
	Body->SetCapsuleSize(Radius, Half);
	ProjectileMesh->AddRelativeLocation(-Middle);
	CollisionBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	// A soldier's body, not the wide invisible capsule around it. The launcher's go off on a touch, so there the whole soldier counts
	if (!bExplodeOnCharacter) for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It) Body->IgnoreComponentWhenMoving(It->GetCapsuleComponent(), true);

	Super::BeginPlay();

	// Never off the own body
	if (GetInstigator())
	{
		Body->IgnoreActorWhenMoving(GetInstigator(), true);
		if (bExplodeOnCharacter)
		{
			FTimerHandle Cleared;
			GetWorldTimerManager().SetTimer(Cleared, FTimerDelegate::CreateWeakLambda(this, [this] { if (GetInstigator()) Body->IgnoreActorWhenMoving(GetInstigator(), false); }), 0.5f, false);
		}
	}

	StartDestroyTimer();
	SpawnTrailSystem();

	ProjectileMovementComponent->OnProjectileBounce.AddDynamic(this, &AProjectileGranade::OnBounce);

}

void AProjectileGranade::FitBody(float& OutRadius, float& OutHalf, FVector& OutMiddle) const
{
	OutRadius = 4.f;
	OutHalf = 4.f;
	OutMiddle = FVector::ZeroVector;
	const UStaticMesh* Look = ProjectileMesh ? ProjectileMesh->GetStaticMesh() : nullptr;
	if (Look == nullptr) return;
	const FBox Bounds = Look->GetBoundingBox().TransformBy(ProjectileMesh->GetRelativeTransform());
	const FVector Size = Bounds.GetExtent();
	OutMiddle = Bounds.GetCenter();
	OutRadius = FMath::Max(FMath::Min(Size.X, Size.Y), 1.f);   // the body; pin and lever stick out to one side only
	OutHalf = FMath::Max(Size.Z, OutRadius);
}

bool AProjectileGranade::PredictThrow(UWorld* World, TSubclassOf<AProjectile> Class, const FVector& Start, const FVector& Direction, const TArray<AActor*>& Ignore, TArray<FVector>& OutPath, FHitResult& OutHit)
{
	OutPath.Reset();
	const AProjectileGranade* Thrown = Class ? Cast<AProjectileGranade>(Class->GetDefaultObject()) : nullptr;
	if (World == nullptr || Thrown == nullptr) return false;
	float Radius, Half;
	FVector Middle;
	Thrown->FitBody(Radius, Half, Middle);
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, Half);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PredictThrow), true);
	Params.AddIgnoredActors(Ignore);
	for (TActorIterator<AShooterCharacter> It(World); It; ++It) Params.AddIgnoredComponent(It->GetCapsuleComponent());
	FCollisionResponseParams Answers(ECR_Ignore);
	Answers.CollisionResponse.SetResponse(ECC_WorldStatic, ECR_Block);
	Answers.CollisionResponse.SetResponse(ECC_Pawn, ECR_Block);
	Answers.CollisionResponse.SetResponse(ECC_SkeletalMesh, ECR_Block);

	// Its own speed and gravity, step by step like the movement component: that one also has a top speed
	const UProjectileMovementComponent* Move = Thrown->ProjectileMovementComponent;
	constexpr float Step = 1.f / 60.f, Longest = 4.f;
	const FVector Pull(0.f, 0.f, World->GetGravityZ() * Move->ProjectileGravityScale);
	FVector From = Start, Velocity = Direction * Move->InitialSpeed;
	OutPath.Add(From);
	for (float Time = Step; Time <= Longest; Time += Step)
	{
		FVector Next = Velocity + Pull * Step;
		if (Move->GetMaxSpeed() > 0.f) Next = Next.GetClampedToMaxSize(Move->GetMaxSpeed());
		const FVector To = From + (Velocity + Next) * 0.5f * Step;
		Velocity = Next;
		if (World->SweepSingleByChannel(OutHit, From, To, (To - From).ToOrientationQuat(), ECC_WorldDynamic, Shape, Params, Answers))
		{
			OutPath.Add(OutHit.Location);
			return true;
		}
		OutPath.Add(To);
		From = To;
	}
	return false;
}

void AProjectileGranade::OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity)
{
	UE_LOG(LogTemp, Verbose, TEXT("[Throw] %s bounces at %s off %s / %s"), *GetName(), *GetActorLocation().ToCompactString(), *GetNameSafe(ImpactResult.GetActor()), *GetNameSafe(ImpactResult.GetComponent()));
	if (HasAuthority() && bExplodeOnCharacter && Cast<AShooterCharacter>(ImpactResult.GetActor()))
	{
		Destroy();   // Destroyed deals the damage
		return;
	}
	if (HasAuthority() && FuseOnGround > 0.f && !bOnGround)
	{
		// A wall or a soldier only sends it down; should it stay hanging somewhere, it goes off there
		bOnGround = ImpactResult.ImpactNormal.Z > 0.6f;
		if (bOnGround || !bBounced) GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &AProjectileGranade::DestroyTimerFinshed, bOnGround ? FuseOnGround : 4.f);
	}
	if (!bBounced)
	{
		bBounced = true;
		if (bTumbleAfterBounce)
		{
			ProjectileMovementComponent->bRotationFollowsVelocity = false;
			SetActorTickEnabled(true);
		}
		if (HasAuthority() && FuseAfterBounce > 0.f)
		{
			GetWorldTimerManager().SetTimer(FuseTimerHandle, this, &AProjectileGranade::DestroyTimerFinshed, FuseAfterBounce);
		}
	}
	float CurrentTime = GetWorld()->GetTimeSeconds();
	float VelocityMagnitude = ImpactVelocity.Size();

	// Check if sound is set and velocity is sufficient before playing
	if (BounceSound != nullptr && 
		VelocityMagnitude >= MinBounceVelocity && 
		(CurrentTime - LastBounceSoundTime) >= BounceSoundCooldown)
	{
		LastBounceSoundTime = CurrentTime;
		const FString Floor = AShotMarks::SoundOf(ImpactResult.GetComponent());
		const FName Set = Floor == TEXT("Dirt") || Floor == TEXT("Grass") || Floor == TEXT("Flesh") ? TEXT("Bounce_Soft") : TEXT("Bounce_Hard");
		if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this); Audio && Audio->HasSet(Set))
		{
			Audio->PlayWorld(Set, GetActorLocation() + FVector(0.f, 0.f, 12.f), FMath::GetMappedRangeValueClamped(FVector2f(MinBounceVelocity, 900.f), FVector2f(0.35f, 1.f), VelocityMagnitude), ECarry::Close);
			return;
		}
		UGameplayStatics::SpawnSoundAtLocation(
			this,
			BounceSound,
			GetActorLocation(),
			FRotator::ZeroRotator
		);
		LastBounceSoundTime = CurrentTime;
	}
}

void AProjectileGranade::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bBounced || !bTumbleAfterBounce || ProjectileMesh == nullptr) return;
	SetActorTickEnabled(true);   // the base class stops ticking once its own work is done
	const FVector Velocity = ProjectileMovementComponent->Velocity;
	const FVector Axis = FVector::CrossProduct(FVector::UpVector, Velocity).GetSafeNormal();
	if (Axis.IsNearlyZero()) return;
	const float Spin = FMath::Min(Velocity.Size() / 12.f, 18.f);   // rolls with the ground when slow, flips when fast
	ProjectileMesh->AddWorldRotation(FQuat(Axis, Spin * DeltaTime));
}

void AProjectileGranade::Destroyed()
{
	ExplodeDamage();
	if (UShooterAudioSubsystem* Audio = GetWorld() && !GetWorld()->bIsTearingDown && GetNetMode() != NM_DedicatedServer ? UShooterAudioSubsystem::Get(this) : nullptr) bBlastHeard = Audio->PlayBlast(GetActorLocation(), TEXT("Grenade"));
	Super::Destroyed();
}