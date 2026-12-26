// A gun on the table of the range.

#include "RangeGunPlace.h"
#include "RangeGameMode.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"
#include "TimerManager.h"

ARangeGunPlace::ARangeGunPlace()
{
	PrimaryActorTick.bCanEverTick = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void ARangeGunPlace::BeginPlay()
{
	Super::BeginPlay();
	if (Gun == nullptr || !ARangeGameMode::Is(this)) return;
	Lay();
	GetWorldTimerManager().SetTimer(LookTimer, this, &ARangeGunPlace::Look, 0.25f, true);
}

void ARangeGunPlace::Look()
{
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsValid(Lying) && Lying->GetWeaponState() == EWeaponState::EWS_intial && Lying->GetOwner() == nullptr)
	{
		// Whoever has this gun already shoots from here, and needs no card in the way that offers it again
		const APlayerController* PC = GetWorld()->GetFirstPlayerController();
		const AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		const UCombatComponent* Combat = Me ? Me->GetCombat() : nullptr;
		const AWeapon *Hand = Combat ? Combat->GetHudEquippedWeapon() : nullptr, *Back = Combat ? Combat->GetHudSecondaryWeapon() : nullptr;
		const bool bHas = (Hand && Hand->GetClass() == Gun) || (Back && Back->GetClass() == Gun);
		USphereComponent* Area = Lying->GetAreaSphere();
		if (Area && (Area->GetCollisionEnabled() == ECollisionEnabled::NoCollision) != bHas) Area->SetCollisionEnabled(bHas ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
		return;
	}
	if (TakenAt < 0.f) TakenAt = Now;
	if (Now - TakenAt >= BackSeconds) Lay();
}

void ARangeGunPlace::Lay()
{
	TakenAt = -1.f;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Lying = GetWorld()->SpawnActor<AWeapon>(Gun, GetActorLocation(), GetActorRotation(), Params);
	USkeletalMeshComponent* Mesh = Lying ? Lying->GetWeaponMesh() : nullptr;
	if (Mesh == nullptr || Mesh->GetSkeletalMeshAsset() == nullptr) return;
	Lying->bRespawnAfterPickup = false;   // this place looks after it

	// The packs do not agree on which way a gun points: the longest side is the barrel, the thinnest one goes up
	const FBoxSphereBounds Box = Mesh->GetSkeletalMeshAsset()->GetBounds();
	int32 Long = 0, Thin = 0;
	for (int32 i = 1; i < 3; ++i)
	{
		if (Box.BoxExtent[i] > Box.BoxExtent[Long]) Long = i;
		if (Box.BoxExtent[i] < Box.BoxExtent[Thin]) Thin = i;
	}
	if (Long == Thin) return;
	FVector Barrel = FVector::ZeroVector, Flat = FVector::ZeroVector;
	Barrel[Long] = Flat[Thin] = 1.;
	static const FName Muzzle(TEXT("MuzzleFlash"));
	if (Mesh->DoesSocketExist(Muzzle) && Mesh->GetSocketTransform(Muzzle, RTS_Component).GetLocation()[Long] < Box.Origin[Long]) Barrel = -Barrel;
	if (Thin != 2 && Long != 2 && FVector::DotProduct(FVector::CrossProduct(Flat, Barrel), FVector::UpVector) > 0.) Flat = -Flat;   // its top away from the player
	const FQuat Turn = FRotationMatrix::MakeFromXZ(GetActorRightVector(), FVector::UpVector).ToQuat() * FRotationMatrix::MakeFromXZ(Barrel, Flat).ToQuat().Inverse();
	const FVector Size = Mesh->GetComponentScale(), Middle = GetActorLocation() + FVector(0., 0., Box.BoxExtent[Thin] * FMath::Abs(Size[Thin]));
	Lying->SetActorLocationAndRotation(Middle - Turn.RotateVector(Box.Origin * Size), Turn);

	if (UWidgetComponent* Card = Lying->GetPickUpWidget())
	{
		Card->SetWorldLocationAndRotation(Middle + FVector(0., 0., 45.), (-GetActorForwardVector()).Rotation());
	}
	if (USphereComponent* Area = Lying->GetAreaSphere())
	{
		// Off and on again: whoever stands here already is noticed too
		Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Area->SetWorldLocation(Middle);
		Area->SetWorldScale3D(FVector::OneVector);
		Area->SetSphereRadius(Reach, false);
		Area->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	Look();   // not offered to somebody who has one
}
