#include "GunLight.h"
#include "LaserBeam.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/PlayerState/ShooterPlayerState.h"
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

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> White(TEXT("/Game/BluePrints/Weapon/Attachments/M_Light_Dazzle"));
	Veil = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Veil"));
	Veil->SetupAttachment(GetRootComponent());
	Veil->SetStaticMesh(Sheet.Object);
	Veil->SetMaterial(0, White.Object);
	Veil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Veil->SetGenerateOverlapEvents(false);
	Veil->SetCanEverAffectNavigation(false);
	Veil->SetCastShadow(false);
	Veil->SetReceivesDecals(false);
	Veil->SetTranslucentSortPriority(50);
	Veil->SetVisibility(false);
}

namespace
{
	/** How strong somebody else's light looks from there: all of it up to seven metres, a tenth from twenty on */
	double FromAfar(double Away) { return FMath::Lerp(1., 0.1, FMath::SmoothStep(700., 2000., Away)); }
	/** The same for the lamp itself and what it lights up, which must stay to be seen */
	double LampFromAfar(double Away) { return FMath::Lerp(0.7, 0.3, FMath::SmoothStep(700., 1800., Away)); }
}

float AGunLight::Blinds(const FVector& From, const FVector& Way, const FVector& Eye)
{
	const double Away = FVector::Dist(From, Eye), Facing = Way | (Eye - From).GetSafeNormal();
	// All of it up to six degrees beside the eyes (a gun is aimed at the chest), nothing from fifteen on
	return FMath::SmoothStep(0.9659, 0.9945, Facing) * FromAfar(Away);
}

float AGunLight::Blinds(const AShooterCharacter& Holder, const APawn& Looking)
{
	const AWeapon* Gun = const_cast<AShooterCharacter&>(Holder).GetEqiuppedWeapon();
	if (Gun == nullptr || !Gun->bHasLight || !ALaserBeam::IsLit(*Gun)) return 0.f;
	const FVector From = Holder.GetPawnViewLocation(), Eye = Looking.GetPawnViewLocation();
	return Blinds(From, Holder.GetBaseAimRotation().Vector(), Eye) * ASmokeCloud::ClearView(Holder.GetWorld(), Eye, From);
}

void AGunLight::ShowVeil(const APlayerController& Viewer, const FVector& Eye, const FVector& From, float Want, float DeltaTime)
{
	// There at once, gone a little slower: eyes need a moment
	Dazzle = FMath::FInterpTo(Dazzle, Want, DeltaTime, Want > Dazzle ? 16.f : 4.5f);
	const bool bVeil = Dazzle > 0.02f;
	if (Veil->IsVisible() != bVeil) Veil->SetVisibility(bVeil);
	if (!bVeil) return;
	// Measured on the screen, not in the world: just as wide from near and far, and through a sight
	const FVector ToEye = (Eye - From).GetSafeNormal();
	const double Half = FMath::Max(FVector::Dist(Eye, From), 20.) * FMath::Tan(FMath::DegreesToRadians(Viewer.PlayerCameraManager->GetFOVAngle() * 0.5));
	Veil->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(ToEye).ToQuat(), From, FVector(Half * (0.35 + 0.4 * Dazzle) / 50.)));
	Veil->SetCustomPrimitiveDataFloat(0, Dazzle);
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
	if (!bShow)
	{
		if (Glare->IsVisible()) Glare->SetVisibility(false);
		if (Veil->IsVisible() && Viewer && Viewer->PlayerCameraManager) ShowVeil(*Viewer, Viewer->PlayerCameraManager->GetCameraLocation(), Veil->GetComponentLocation(), 0.f, DeltaTime);
		return;
	}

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
	Light->SetIntensity(Shown * Glow * (bMine ? 1. : LampFromAfar(FVector::Dist(Eye, From))));
	Light->SetCastShadows(bMine);   // one light with shadows at most

	// Whoever is on the other side and has it in the face sees little else
	float Blind = 0.f;
	const AShooterCharacter* Me = Cast<AShooterCharacter>(Viewer->GetViewTarget());
	if (!bMine && Me && Me != Holder && !Me->IsElimed())
	{
		const AShooterPlayerState* Mine = Me->GetPlayerState<AShooterPlayerState>();
		if (Mine && !Mine->IsMateOf(Holder->GetPlayerState<AShooterPlayerState>())) Blind = Blinds(From, Barrel, Eye);
		if (Blind > 0.01f)
		{
			FCollisionQueryParams Between(SCENE_QUERY_STAT(GunLightEye), false, Gun);
			Between.AddIgnoredActor(Holder);
			Between.AddIgnoredActor(Me);
			Blind *= GetWorld()->LineTraceTestByChannel(Eye, From, ECC_Visibility, Between) ? 0.f : ASmokeCloud::ClearView(GetWorld(), Eye, From);
		}
	}
	ShowVeil(*Viewer, Eye, From, Blind * Glow, DeltaTime);

	const double Facing = Barrel | (Eye - From).GetSafeNormal(), Away = FVector::Dist(Eye, From);
	const bool bGlare = !bOwnEyes && Facing > 0.1 && !ASmokeCloud::Hides(GetWorld(), Eye, From);
	if (Glare->IsVisible() != bGlare) Glare->SetVisibility(bGlare);
	if (!bGlare) return;
	const FVector ToEye = (Eye - From).GetSafeNormal();
	const double Size = 2.2 + FMath::Clamp(Away * 0.012, 0., 16.) * FMath::SmoothStep(0.86, 0.995, Facing);
	Glare->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(ToEye).ToQuat(), From + ToEye * 1.5, FVector(Size / 50.)));
	Glare->SetCustomPrimitiveDataFloat(0, Glow * LampFromAfar(Away) * (0.25f + 0.75f * FMath::SmoothStep(0.5, 0.98, Facing)));
}
