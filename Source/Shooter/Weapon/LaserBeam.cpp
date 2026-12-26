#include "LaserBeam.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"
#include "Shooter/Weapon/SmokeCloud.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "HAL/IConsoleManager.h"

namespace LaserBeam
{
	constexpr double Range = 12000.;
	// A small lamp on a gun, not a beam without an end: the beam is gone after Reach (the same number is in make_laser.py), the dot gets weak
	// between DotFull and DotGone (cm from the lens). Beyond that the crosshair's own dot is back
	constexpr double Reach = 3000., DotFull = 2500., DotGone = 6000.;
	// Share of the distance to the eye: never thinner than about a pixel, never fatter than a finger
	constexpr double Thin = 0.0019, Dot = 0.0105;
	// Seen from outside (over the shoulder, on somebody else) the whole beam lies across the picture: only a hint of it
	constexpr float FaintBeam = 0.28f, FaintDot = 0.6f, FaintLens = 0.5f;
	// Pointed at the viewer's own eyes: the last of the way is not drawn (cm), for a beam that passes this close (all of it, none of it)
	constexpr double Blank = 420., BlankNear = 70., BlankFar = 170.;
	// Custom primitive data of the materials: 0 = strength, 1 = length of the beam in cm, 2 to 4 = colour
	enum { Strength, Length, Tone };
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Log(TEXT("laser.Log"), 0, TEXT("1 = logs how other people's lasers and guns point, a few times a second."));
#endif
}

ALaserBeam::ALaserBeam()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_LastDemotable;   // after the camera and after the first-person gun is placed
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Tube(TEXT("/Engine/BasicShapes/Cylinder")), Sheet(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BeamLook(TEXT("/Game/BluePrints/Weapon/Meshes/M_Laser_Beam")), DotLook(TEXT("/Game/BluePrints/Weapon/Meshes/M_Laser_Dot"));
	auto Make = [this](const TCHAR* Name, UStaticMesh* Mesh, UMaterialInterface* Look)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(GetRootComponent());
		Part->SetStaticMesh(Mesh);
		Part->SetMaterial(0, Look);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCastShadow(false);
		Part->SetReceivesDecals(false);
		Part->SetVisibility(false);
		return Part;
	};
	Beam = Make(TEXT("Beam"), Tube.Object, BeamLook.Object);
	Dot = Make(TEXT("Dot"), Sheet.Object, DotLook.Object);
	Lens = Make(TEXT("Lens"), Sheet.Object, DotLook.Object);
}

ALaserBeam* ALaserBeam::Attach(AWeapon* Weapon)
{
	UWorld* World = Weapon ? Weapon->GetWorld() : nullptr;
	if (World == nullptr || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer) return nullptr;
	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALaserBeam* New = World->SpawnActor<ALaserBeam>(Params);
	if (New) New->For = Weapon;
	return New;
}

void ALaserBeam::Show(UStaticMeshComponent* Part, bool bShow)
{
	if (Part->IsVisible() != bShow) Part->SetVisibility(bShow);
}

bool ALaserBeam::IsLit(const AWeapon& Gun)
{
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun.GetOwner());
	const UCombatComponent* Combat = Holder ? Holder->GetCombat() : nullptr;
	if (Combat == nullptr || Combat->KnifeOut() || Holder->IsElimed() || Holder->IsHidden() || Gun.IsHidden() || Gun.GetWeaponState() != EWeaponState::EWS_Equipped) return false;
	if (const USkeletalMeshComponent* Mesh = Gun.GetWeaponMesh(); Mesh == nullptr || !Mesh->IsVisible() || Mesh->bHiddenInGame) return false;
	// Bots switch it on for a fight
	if (const APlayerState* State = Holder->GetPlayerState(); State && State->IsABot()) return Holder->IsAimingConst() || Gun.GetWorld()->GetTimeSeconds() - Gun.FiredAt < 1.5f;
	return Combat->IsLaserOn();
}

void ALaserBeam::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const AWeapon* Gun = For.Get();
	if (Gun == nullptr) { Destroy(); return; }
	For->bLaserDot = false;
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const bool bLit = Gun->bHasLaser && IsLit(*Gun) && Viewer && Viewer->PlayerCameraManager;
	Glow = bLit ? FMath::Min(Glow + DeltaTime * 7.f, 1.f) : 0.f;

	const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun->GetOwner());
	const bool bMine = bLit && Viewer->GetPawn() == Holder && Viewer->GetViewTarget() == Holder && Holder->IsPlayerControlled();
	const bool bOwnEyes = bMine && Holder->IsInFirstPersonView();
	// Climbing or at the bomb in first person: no gun on screen, no beam out of nowhere
	if (!bLit || (bOwnEyes && !(Holder->FirstPersonRig && Holder->FirstPersonRig->IsShowing())))
	{
		SmoothAim = FVector::ZeroVector;
		Held = Free = 0.f;
		Show(Beam, false); Show(Dot, false); Show(Lens, false);
		return;
	}
	const FVector Eye = Viewer->PlayerCameraManager->GetCameraLocation();
	const FVector View = Viewer->PlayerCameraManager->GetCameraRotation().Vector();

	// The lens as it is on screen, and where the barrel points there
	const USkeletalMeshComponent* Mesh = Gun->GetWeaponMesh();
	const FTransform Real(Mesh->GetComponentQuat(), Gun->GetLens());
	FVector From = Real.GetLocation(), Barrel = Real.GetRotation().GetAxisY();
	if (bOwnEyes)
	{
		const FVector Ahead = Gun->GetEffectTransform(FTransform(Real.GetRotation(), From + Barrel * 30.)).GetLocation();
		From = Gun->GetEffectTransform(Real).GetLocation();
		Barrel = (Ahead - From).GetSafeNormal();
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LaserBeam), true, Gun);
	Params.AddIgnoredActor(Holder);
	auto Trace = [&](const FVector& Start, const FVector& End, FHitResult& Hit) { return GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params); };

	// What the holder aims at
	FVector Look = View, Start = Eye;
	if (bMine)
	{
		// Over the shoulder: past whatever stands between the camera and the player, like the crosshair
		if (!bOwnEyes) Start += Look * ((Holder->GetActorLocation() - Eye).Size() + 100.);
	}
	else
	{
		// The line their shots take: from the eye, or from the camera over the shoulder
		Holder->GetSeenAimLine(Start, Look);
		if (Holder->IsLocallyControlled()) Look = SmoothAim = SmoothAim.IsZero() ? Look : FMath::VInterpTo(SmoothAim, Look, DeltaTime, 20.f).GetSafeNormal();
	}
	FHitResult Hit;
	FVector Target = Trace(Start, Start + Look * LaserBeam::Range, Hit) ? Hit.ImpactPoint : Start + Look * LaserBeam::Range;

	// Held up, it lights what the shot will hit. In a reload, a sprint or a throw it goes wherever the barrel happens to point
	const FVector ToTarget = (Target - From).GetSafeNormal();
	// Very close by, somebody else's gun points along the view and not at the point itself
	const double Along = bMine ? ToTarget | Barrel : FMath::Max(ToTarget | Barrel, Look | Barrel);
	const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Along, -1., 1.)));
	const bool bBusy = Holder->IsInspecting() || Holder->GetCombatState() != ECombatState::ECS_Unoccupied;
	Free = FMath::FInterpConstantTo(Free, bBusy ? 1.f : 0.f, DeltaTime, bBusy ? 12.f : 5.f);
	const double Loose = FMath::Max(FMath::SmoothStep(15., 32., Off), FMath::SmoothStep(0., 1., (double)Free));
	bool bHit;
	if (Loose <= 0.)
	{
		// The same way as the bullet: whatever stands in front of the muzzle gets the dot
		const FVector Muzzle = Gun->GetShotOrigin();
		bHit = Trace(Muzzle, Target + (Target - Muzzle).GetSafeNormal() * 5., Hit);
	}
	else
	{
		const FVector Way = FMath::Lerp(ToTarget, Barrel, Loose).GetSafeNormal();
		Target = From + Way * LaserBeam::Range;
		bHit = Trace(From, Target, Hit);
	}
	const FVector End = bHit ? Hit.ImpactPoint : Target;
	const double Long = FVector::Dist(From, End);

	// Comes on with a stutter, then never quite steady
	const float Time = GetWorld()->GetTimeSeconds();
	Held = bMine ? 1.f : FMath::FInterpTo(Held, 1.f - (float)Loose, DeltaTime, 12.f);
	const float Strength = Held * Glow * (Glow < 1.f && FMath::Frac(Glow * 3.f) < 0.35f ? 0.25f : 1.f) * (0.94f + 0.06f * FMath::PerlinNoise1D(Time * 9.f + GetUniqueID() % 97));

	// Pointed at the viewer, it ends on a chest the own eyes do not see: across the screen it ran from the gun down to the ground, as if they
	// aimed there. So it is drawn towards the eyes and comes straight at the viewer, without the last metres in front of them
	double Drawn = Long;
	FVector Shown = (End - From).GetSafeNormal();
	const AShooterCharacter* Watcher = Cast<AShooterCharacter>(Viewer->GetPawn());
	if (!bMine && Watcher && Viewer->GetViewTarget() == Watcher && Watcher->IsInFirstPersonView())
	{
		const FVector Forward = Shown;
		const double Passes = (Eye - From) | Forward;   // how far along it comes by the eyes
		const double Miss = FVector::Dist(Eye, From + Forward * FMath::Min(Passes, Long));
		const double Share = FMath::SmoothStep(LaserBeam::BlankNear, LaserBeam::BlankFar, Miss), Before = FMath::Min(Passes, Long);
		if (Passes > 0. && Share < 1.)
		{
			Drawn = FMath::Max(FMath::Lerp(FMath::Min(Passes - LaserBeam::Blank, Before), Before, Share), 0.3 * Before);
			Shown = FMath::Lerp((Eye - FVector(0., 0., 3.) - From).GetSafeNormal(), Forward, Share).GetSafeNormal();
		}
	}
	// A cloud is drawn over everything further off than its nearest edge, so also over the own beam in front of it. The own beam comes after the
	// cloud instead and ends where the smoke swallows it. Never for others: theirs would shine out of the cloud
	if (bMine && ASmokeCloud::ClearView(GetWorld(), Eye, End) < 0.5f)
	{
		double Seen = 0.;
		for (double Step = Long * 0.5; Step > 10.; Step *= 0.5) if (ASmokeCloud::ClearView(GetWorld(), Eye, From + Shown * (Seen + Step)) >= 0.5f) Seen += Step;
		Drawn = FMath::Max(Seen, 1.);
	}
	Drawn = FMath::Min(Drawn, LaserBeam::Reach);
	for (UStaticMeshComponent* Part : { Beam.Get(), Dot.Get(), Lens.Get() }) Part->SetCustomPrimitiveDataVector3(LaserBeam::Tone, FVector(Gun->LaserTone));
	Beam->SetTranslucentSortPriority(bMine ? 1 : 0);
	Lens->SetTranslucentSortPriority(bMine ? 1 : 0);
	const FVector DrawnEnd = From + Shown * Drawn;

	// As small through a scope as with the bare eye
	const double Zoom = FMath::Min(FMath::Tan(FMath::DegreesToRadians(Viewer->PlayerCameraManager->GetFOVAngle() * 0.5)) / 0.7, 1.);
	const double Near = FMath::PointDistToSegment(Eye, From, End);
	const double Radius = FMath::Clamp(FMath::Min(FVector::Dist(Eye, From), Near + 400.) * LaserBeam::Thin * Zoom, 0.07 * Zoom, 1.6);
	Show(Beam, Long > 1. && Held > 0.01f);
	Beam->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(Shown).ToQuat(), (From + DrawnEnd) * 0.5, FVector(Radius / 50., Radius / 50., Drawn / 100.)));
	Beam->SetCustomPrimitiveDataFloat(LaserBeam::Strength, Strength * (bOwnEyes ? 1.f : LaserBeam::FaintBeam));
	Beam->SetCustomPrimitiveDataFloat(LaserBeam::Length, Drawn);

	// Always a round spot, held out in front of what it is on, so neither a corner nor flat ground cuts it
	auto Place = [&](UStaticMeshComponent* Part, const FVector& At, double Size, float Bright, double Out)
	{
		const FVector ToEye = (Eye - At).GetSafeNormal();
		Part->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(ToEye).ToQuat(), At + ToEye * FVector::Dist(Eye, At) * Out, FVector(Size * (1. - Out) / 50.)));
		Part->SetCustomPrimitiveDataFloat(LaserBeam::Strength, Bright);
	};
	const double Away = FVector::Dist(Eye, End);
	FHitResult Between;
	const float Reaches = 1.f - (float)FMath::SmoothStep(LaserBeam::DotFull, LaserBeam::DotGone, Long);
	const bool bDot = bHit && Held > 0.01f && Reaches > 0.02f && !ASmokeCloud::Hides(GetWorld(), Eye, End) && ((bMine && Loose <= 0.) || !Trace(Eye, End + (Eye - End).GetSafeNormal() * 6., Between));
	Show(Dot, bDot);
	For->bLaserDot = bDot && bMine && Loose <= 0. && Reaches > 0.35f;
	if (bDot) Place(Dot, End, FMath::Clamp(Away * LaserBeam::Dot * Zoom, 0.8 * Zoom, 40.), Strength * Reaches * (bOwnEyes ? 1.f : LaserBeam::FaintDot), 0.35);

	// The lens glints, and dazzles a little when it points at you
	const FVector Way = Shown;
	const double Facing = Way | (Eye - From).GetSafeNormal();
	const bool bLens = Facing > -0.2 && Held > 0.01f && !ASmokeCloud::Hides(GetWorld(), Eye, From);
	Show(Lens, bLens);
	if (bLens) Place(Lens, From + Way * 0.3, 0.55 + FMath::Clamp(FVector::Dist(Eye, From) * 0.004, 0., 7.) * FMath::SmoothStep(0.93, 0.999, Facing), Strength * 0.8f * (bOwnEyes ? 1.f : LaserBeam::FaintLens), 0.);

#if !UE_BUILD_SHIPPING
	if (LaserBeam::Log.GetValueOnGameThread() > 0 && !bMine && FMath::Frac(Time * 4.f) < DeltaTime * 4.f)
	{
		auto Degrees = [](const FVector& A, const FVector& B) { return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(A.GetSafeNormal() | B.GetSafeNormal(), -1., 1.))); };
		UE_LOG(LogTemp, Display, TEXT("[Laser] %s %.0f cm away: barrel %.1f deg off its target (pitch %.1f, look %.1f), target %.1f deg off me, hits %s, aims=%d shoulder=%d held=%.2f drawn %.0f of %.0f"),
			*Holder->GetName(), FVector::Dist(Eye, From), Degrees(Target - From, Barrel), Barrel.Rotation().Pitch, Look.Rotation().Pitch, Degrees(End - From, Eye - FVector(0., 0., 25.) - From),
			bHit ? *GetNameSafe(Hit.GetActor()) : TEXT("nothing"), Holder->IsAimingConst(), Holder->bShoulderView, Held, Drawn, Long);
	}
#endif
}
