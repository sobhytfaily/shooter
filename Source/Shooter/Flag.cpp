// Fill out your copyright notice in the Description page of Project Settings.


#include "Flag.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h" 
#include "Shooter/ShooterCharacter.h"

AFlag::AFlag()
{
	FlagMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Flag Mesh"));
	SetRootComponent(FlagMesh);
	GetAreaSphere()->SetupAttachment(FlagMesh);
	GetPickUpWidget()->SetupAttachment(FlagMesh);
	FlagMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	FlagMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void AFlag::BeginPlay()
{
	Super::BeginPlay();
	IntialTransform = GetActorTransform();
}

void AFlag::Dropped()
{
	ReleaseCarrier();
	SetWeaponState(EWeaponState::EWS_Dropped);
	FDetachmentTransformRules DetachRules(EDetachmentRule::KeepWorld, true);
	FlagMesh->DetachFromComponent(DetachRules);
	SetOwner(nullptr);
	PlayerCharacter = nullptr;
	PlayerController = nullptr;

	if (HasAuthority())
	{
		bFlagDropped = true;
		if (FlagReturnTime > 0.f)
		{
			GetWorldTimerManager().SetTimer(FlagReturnTimer, this, &AFlag::ReturnToBaseIfDropped, FlagReturnTime, false);
		}

		// Owner-team player already standing on the flag: re-evaluate overlaps so the owner-touch return fires
		GetAreaSphere()->UpdateOverlaps();
	}
}

void AFlag::ReleaseCarrier()
{
	bCarried = false;
	GetWorldTimerManager().ClearTimer(CarrierCheckTimer);
	if (AActor* Carrier = BoundCarrier.Get())
	{
		Carrier->OnDestroyed.RemoveDynamic(this, &AFlag::OnCarrierDestroyed);
	}
	BoundCarrier.Reset();
}

void AFlag::CheckCarrier()
{
	if (!HasAuthority() || !bCarried)
	{
		GetWorldTimerManager().ClearTimer(CarrierCheckTimer);
		return;
	}
	AShooterCharacter* Carrier = Cast<AShooterCharacter>(GetOwner());
	if (Carrier == nullptr)
	{
		// Owner is assigned right after the equipped state is set, so by the first tick (0.25 s) a missing owner means
		// the carrier was destroyed before we could bind to it: send the flag home instead of stranding it.
		ResetFlag();
		return;
	}

	if (!BoundCarrier.IsValid())
	{
		BoundCarrier = Carrier;
		Carrier->OnDestroyed.AddUniqueDynamic(this, &AFlag::OnCarrierDestroyed);
	}
	if (Carrier->IsElimed())
	{
		// Eliminated carrier: the flag is not the combat component's EquippedWeapon, so DropOrDestroyWeapons skips it
		Carrier->SetHoldingTheFlag(false);
		Dropped();
	}
}

void AFlag::OnCarrierDestroyed(AActor* DestroyedActor)
{
	if (!HasAuthority() || !bCarried || DestroyedActor == nullptr || GetOwner() != DestroyedActor) return;
	Dropped();
}

void AFlag::ReturnToBaseIfDropped()
{
	if (!HasAuthority() || !bFlagDropped) return;
	ResetFlag();
}

void AFlag::OnWeaponStateSet()
{
	bStateHandled = false;
	Super::OnWeaponStateSet();
	if (!bStateHandled)
	{
		ApplyAtBaseState();
	}
}

void AFlag::ApplyAtBaseState()
{
	FlagMesh->SetSimulatePhysics(false);
	FlagMesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
	FlagMesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	FlagMesh->SetEnableGravity(false);
	FlagMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlagMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Ignore);
	ShowPickUpWidget(false);
	EnableCustomDepth(false);
}

void AFlag::OnWeaponEquipped()
{
	bStateHandled = true;
	bFlagDropped = false;
	GetWorldTimerManager().ClearTimer(FlagReturnTimer);
	if (HasAuthority())
	{
		bCarried = true;
		GetWorldTimerManager().SetTimer(CarrierCheckTimer, this, &AFlag::CheckCarrier, 0.25f, true);
	}
	ShowPickUpWidget(false);
	GetAreaSphere()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlagMesh->SetSimulatePhysics(false);
	FlagMesh->SetEnableGravity(false);
	FlagMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	FlagMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_WorldDynamic, ECollisionResponse::ECR_Overlap);
	EnableCustomDepth(false);
}

void AFlag::OnWeaponDropped()
{
	bStateHandled = true;
	if (HasAuthority())
	{
		GetAreaSphere()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	FlagMesh->SetSimulatePhysics(true);
	FlagMesh->SetEnableGravity(true);
	FlagMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FlagMesh->SetCollisionResponseToAllChannels(ECollisionResponse::ECR_Block);
	FlagMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Ignore);
	FlagMesh->SetCollisionResponseToChannel(ECollisionChannel::ECC_Camera, ECollisionResponse::ECR_Ignore);
	FlagMesh->SetCustomDepthStencilValue(CUSTOM_DEPTH_BLUE);
	FlagMesh->MarkRenderStateDirty();
	EnableCustomDepth(true);
}

void AFlag::ResetFlag()
{
	AShooterCharacter* FlagBearer = Cast<AShooterCharacter>(GetOwner());
	if (FlagBearer)
	{
		FlagBearer->SetHoldingTheFlag(false);
		FlagBearer->SetOverlappingWeapon(nullptr);
		FlagBearer->UnCrouch();
	}

	if (!HasAuthority()) return;

	bFlagDropped = false;
	GetWorldTimerManager().ClearTimer(FlagReturnTimer);
	ReleaseCarrier();

	FDetachmentTransformRules DetachRules(EDetachmentRule::KeepWorld, true);
	FlagMesh->DetachFromComponent(DetachRules);
	// Goes through OnWeaponStateSet -> ApplyAtBaseState (same path clients take via OnRep_WeaponState)
	SetWeaponState(EWeaponState::EWS_intial);
	GetAreaSphere()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GetAreaSphere()->SetCollisionResponseToChannel(ECollisionChannel::ECC_Pawn, ECollisionResponse::ECR_Overlap);

	SetOwner(nullptr);
	PlayerCharacter = nullptr;
	PlayerController= nullptr;

	SetActorTransform(IntialTransform);
}

