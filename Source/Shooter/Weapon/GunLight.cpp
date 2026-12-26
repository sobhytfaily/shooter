#include "GunLight.h"
#include "LaserBeam.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AGunLight::AGunLight()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_LastDemotable;   // after the camera and after the first-person gun is placed
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Light = CreateDefaultSubobject<USpotLightComponent>(TEXT("Light"));
	Light->SetupAttachment(GetRootComponent());
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetInnerConeAngle(9.f);
	Light->SetOuterConeAngle(21.f);
	Light->SetLightColor(FLinearColor(1.f, 0.95f, 0.86f));
	Light->SetSourceRadius(1.5f);
	Light->SetVolumetricScatteringIntensity(0.25f);   // a hint of a beam, not a lighthouse in daylight
	Light->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Look(TEXT("/Game/BluePrints/Weapon/Attachments/M_Light_Glare"));
	Glare = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Glare"));
	Glare->SetupAttachment(GetRootComponent());
	Glare->SetStaticMesh(Sheet.Object);
	Glare->SetMaterial(0, Look.Object);
	Glare->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glare->SetGenerateOverlapEvents(false);
	Glare->SetCanEverAffectNavigation(false);
	Glare->SetCastShadow(false);
	Glare->SetReceivesDecals(false);
	Glare->SetVisibility(false);
}

AGunLight* AGunLight::Attach(AWeapon* Weapon)
{
	UWorld* World = Weapon ? Weapon->GetWorld() : nullptr;
	if (World == nullptr || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AGunLight* New = World->SpawnActor<AGunLight>(Params);
	if (New) New->For = Weapon;
	return New;
}

void AGunLight::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AWeapon* Gun = For.Get();
	if (Gun == nullptr) { Destroy(); return; }
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun->GetOwner());
	const bool bLit = Gun->bHasLight && Viewer && Viewer->PlayerCameraManager && ALaserBeam::IsLit(*Gun);
	const bool bMine = bLit && Viewer->GetPawn() == Holder && Viewer->GetViewTarget() == Holder && Holder->IsPlayerControlled();
	const bool bOwnEyes = bMine && Holder->IsInFirstPersonView();
	const bool bShow = bLit && (!bOwnEyes || (Holder->FirstPersonRig && Holder->FirstPersonRig->IsShowing()));
	Glow = bShow ? FMath::Min(Glow + DeltaTime * 14.f, 1.f) : 0.f;
	if (Light->IsVisible() != bShow) Light->SetVisibility(bShow);
	if (!bShow) { if (Glare->IsVisible()) Glare->SetVisibility(false); return; }

	const FVector Eye = Viewer->PlayerCameraManager->GetCameraLocation();
	FVector From = Gun->GetLens(), Barrel = Gun->GetWeaponMesh()->GetComponentQuat().GetAxisY();
	if (bOwnEyes)
	{
		const FQuat Turn = Gun->GetWeaponMesh()->GetComponentQuat();
		const FVector Ahead = Gun->GetEffectTransform(FTransform(Turn, From + Barrel * 30.)).GetLocation();
		From = Gun->GetEffectTransform(FTransform(Turn, From)).GetLocation();
		Barrel = (Ahead - From).GetSafeNormal();
	}
	// From just in front of the lens and past the muzzle, or the gun and its silencer stand in their own light. Not through a wall the barrel pokes into
	const double Muzzle = (Gun->GetMuzzleTip().GetLocation() - Gun->GetLens()) | Gun->GetWeaponMesh()->GetComponentQuat().GetAxisY();
	FVector At = From + Barrel * FMath::Max(Muzzle + 4., 12.);
	FHitResult Wall;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GunLight), false, Gun);
	Params.AddIgnoredActor(Holder);
	const FVector Chest = Holder->GetPawnViewLocation();
	if (GetWorld()->LineTraceSingleByChannel(Wall, Chest, At, ECC_Visibility, Params)) At = Wall.ImpactPoint + (Chest - Wall.ImpactPoint).GetSafeNormal() * 8.;
	Light->SetWorldLocationAndRotation(At, Barrel.Rotation());
	Light->SetAttenuationRadius(Reach);
	// As bright on a wall in front of it as on one ten metres away: real light would turn everything near white
	const double Ahead = GetWorld()->LineTraceSingleByChannel(Wall, At, At + Barrel * 1200., ECC_Visibility, Params) ? Wall.Distance / 100. : 12.;
	const float Want = FMath::Clamp(OnWall * FMath::Square(Ahead + 0.4), 1.5, double(Brightness));
	Shown = Shown <= 0.f ? Want : FMath::FInterpTo(Shown, Want, DeltaTime, 12.f);
	Light->SetIntensity(Shown * Glow);
	Light->SetCastShadows(bMine);   // one light with shadows at most

	const double Facing = Barrel | (Eye - From).GetSafeNormal(), Away = FVector::Dist(Eye, From);
	const bool bGlare = !bOwnEyes && Facing > 0.1 && !ASmokeCloud::Hides(GetWorld(), Eye, From);
	if (Glare->IsVisible() != bGlare) Glare->SetVisibility(bGlare);
	if (!bGlare) return;
	const FVector ToEye = (Eye - From).GetSafeNormal();
	const double Size = 2.2 + FMath::Clamp(Away * 0.012, 0., 16.) * FMath::SmoothStep(0.86, 0.995, Facing);
	Glare->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(ToEye).ToQuat(), From + ToEye * 1.5, FVector(Size / 50.)));
	Glare->SetCustomPrimitiveDataFloat(0, Glow * (0.25f + 0.75f * FMath::SmoothStep(0.5, 0.98, Facing)));
}
