#include "SpentShells.h"
#include "ShotMarks.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/Loadout/GunSetups.h"
#include "Shooter/Weapon.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogShells, Log, All);

namespace SpentShells
{
	const TCHAR* const Names[] = { TEXT("9mm"), TEXT("45"), TEXT("556"), TEXT("762x39"), TEXT("308"), TEXT("12"), TEXT("Link"), TEXT("50"), TEXT("762x54") };
	constexpr float Thick[] = { 0.5f, 0.6f, 0.48f, 0.56f, 0.6f, 1.1f, 0.35f, 0.69f, 0.68f };   // cm from the middle to the side
	constexpr float Pitch[] = { 1.12f, 1.05f, 1.f, 0.96f, 0.86f, 0.74f, 1.35f, 0.9f, 0.83f }, Loud[] = { 0.62f, 0.68f, 0.72f, 0.76f, 0.9f, 0.55f, 0.22f, 0.78f, 0.92f };
	constexpr float Size = 1.12f;          // a little over their real size, or nobody would see what they are
	constexpr float Seen = 2600.f, LieFor = 14.f, Shrink = 0.6f;
}

// As the real ones do it: the rifles hard to the side, an AK also forward, an M4 a little back, a pistol in a low arc over the hand, a bolt by hand and slowly
const ASpentShells::FWay ASpentShells::Ways[] = {
	{ TEXT("ar"), Rifle, 310.f, 75.f, -80.f, 9.f },
	{ TEXT("ak"), Kalashnikov, 380.f, 95.f, 130.f, 10.f },
	{ TEXT("lmg"), Rifle, 340.f, 95.f, 70.f, 9.f },
	{ TEXT("smg"), FortyFive, 250.f, 70.f, 10.f, 11.f },
	{ TEXT("pistol"), FortyFive, 200.f, 105.f, -45.f, 9.f },
	{ TEXT("glock"), Nine, 215.f, 95.f, -35.f, 11.f },
	{ TEXT("shotgun"), Shotgun, 270.f, 85.f, -20.f, 6.f },
	{ TEXT("deagle"), Fifty, 215.f, 125.f, -30.f, 8.f },
	{ TEXT("marksman"), Rimmed, 330.f, 110.f, 120.f, 8.f },
	{ TEXT("sniper"), Sniper, 190.f, 165.f, -20.f, 5.f },
};

ASpentShells::ASpentShells()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (const TCHAR* Name : SpentShells::Names) Models.Add(ConstructorHelpers::FObjectFinder<UStaticMesh>(*FString::Printf(TEXT("/Game/BluePrints/Weapon/Shells/SM_Case_%s"), Name)).Object);
	Shells.SetNum(Most);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void ASpentShells::Throw(const AWeapon* Gun)
{
	UWorld* World = Gun ? Gun->GetWorld() : nullptr;
	const USkeletalMeshComponent* Mesh = Gun ? Gun->GetWeaponMesh() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer || Mesh == nullptr || !Mesh->DoesSocketExist(TEXT("AmmoEject"))) return;
	const FString Key = GunSetup::KeyOf(Gun);
	const FWay* Way = nullptr;
	for (const FWay& Each : Ways) if (Key == Each.Gun) Way = &Each;
	if (Way == nullptr) return;

	// The gun as it is seen: X to its left, Y along the barrel, Z up
	const FTransform Body = Gun->GetEffectTransform(Mesh->GetComponentTransform());
	const FVector Port = Gun->GetEffectTransform(Mesh->GetSocketTransform(TEXT("AmmoEject"))).GetLocation();
	const APlayerController* Viewer = World->GetFirstPlayerController();
	const FVector Eye = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation() : Port;
	const double Far = FVector::Dist(Eye, Port);
	if (Far > SpentShells::Seen) return;
	const FVector Aside = -Body.GetUnitAxis(EAxis::X), Ahead = Body.GetUnitAxis(EAxis::Y), Up = Body.GetUnitAxis(EAxis::Z);
	UE_LOG(LogShells, Verbose, TEXT("%s: port %s on the gun"), *Key, *Body.InverseTransformPosition(Port).ToCompactString());

	TActorIterator<ASpentShells> It(World);
	ASpentShells* Me = It ? *It : World->SpawnActor<ASpentShells>();
	if (Me == nullptr) return;
	const AActor* By = Gun->GetOwner();
	const FVector With = By ? By->GetVelocity() : FVector::ZeroVector;
	auto R = [](float Around, float Off) { return Around * FMath::FRandRange(1.f - Off, 1.f + Off); };
	const FVector Out = Aside * R(Way->Aside, 0.12f) + Up * (Way->Up + FMath::FRandRange(-22.f, 22.f)) + Ahead * (Way->Ahead + FMath::FRandRange(-28.f, 28.f));
	// It lies along the barrel, its mouth in front; the ejector hits it at the foot, so that end leads
	const FQuat Lying = FRotationMatrix::MakeFromZX(Ahead, Up).ToQuat();
	const FVector Spin = (Up + Ahead * FMath::FRandRange(-0.5f, 0.5f) + Aside * FMath::FRandRange(-0.25f, 0.25f)).GetSafeNormal() * R(Way->Turns, 0.25f) * UE_TWO_PI * (FMath::FRand() < 0.85f ? 1.f : -1.f);
	const bool bNear = Far < 300.;
	Me->Add(Way->Kind, Port, With + Out, Lying, Spin, By, bNear);
	if (Key == TEXT("lmg"))   // and the link of the belt that held it, further forward and lower
		Me->Add(Link, Port + Ahead * 2.f - Up * 1.5f, With + Aside * R(130.f, 0.25f) + Ahead * R(45.f, 0.5f) - Up * R(25.f, 0.6f), Lying, FMath::VRand() * R(7.f, 0.4f) * UE_TWO_PI, By, bNear);
	// The breath of gas that comes out behind it
	AShotMarks::Gas(Gun, Port + Aside * 1.5f, With + Aside * R(70.f, 0.3f) + Up * R(45.f, 0.3f), Way->Kind == Shotgun || Way->Kind == Sniper ? 1.4f : 1.f);
}

void ASpentShells::Add(EKind Kind, const FVector& At, const FVector& Speed, const FQuat& Turn, const FVector& Spin, const AActor* By, bool bNear)
{
	if (!Models.IsValidIndex(Kind) || Models[Kind] == nullptr) return;
	const int32 Which = Next;   // the oldest is used again
	Next = (Next + 1) % Most;
	while (Parts.Num() <= Which)
	{
		UStaticMeshComponent* New = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		New->SetMobility(EComponentMobility::Movable);
		New->SetUsingAbsoluteLocation(true);
		New->SetUsingAbsoluteRotation(true);
		New->SetUsingAbsoluteScale(true);
		New->SetupAttachment(RootComponent);
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetGenerateOverlapEvents(false);
		New->SetCanEverAffectNavigation(false);
		New->SetReceivesDecals(false);
		New->bAffectDistanceFieldLighting = false;
		New->bAffectDynamicIndirectLighting = false;
		New->SetCachedMaxDrawDistance(SpentShells::Seen + 400.f);
		New->RegisterComponent();
		Parts.Add(New);
	}
	FShell& One = Shells[Which];
	One = FShell();
	One.At = At; One.Speed = Speed; One.Turn = Turn; One.Spin = Spin; One.Kind = Kind; One.By = By;
	One.Does = FShell::Flies;
	UStaticMeshComponent* Part = Parts[Which];
	if (Part->GetStaticMesh() != Models[Kind]) Part->SetStaticMesh(Models[Kind]);
	Part->SetForcedLodModel(bNear ? 1 : 0);
	Part->SetCastShadow(bNear && Kind != Link);
	Part->SetWorldTransform(FTransform(Turn, At, FVector(SpentShells::Size)), false, nullptr, ETeleportType::ResetPhysics);
	Part->SetVisibility(true);
	SetActorTickEnabled(true);
}

bool ASpentShells::Trace(const FShell& One, const FVector& To, FHitResult& Hit) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SpentShells), false);
	if (One.By.IsValid()) Params.AddIgnoredActor(One.By.Get());
	return GetWorld()->LineTraceSingleByChannel(Hit, One.At, To + (To - One.At).GetSafeNormal() * SpentShells::Thick[One.Kind], ECC_Visibility, Params) && !Hit.bStartPenetrating;
}

void ASpentShells::Ring(const FShell& One, const FHitResult& Hit, float Hard)
{
	UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this);
	if (Audio == nullptr || Hard < 0.08f) return;
	// Each one rings as it lands; its small jumps after that only when nothing else has just rung, or a burst would sound like a slot machine
	const double Now = GetWorld()->GetTimeSeconds();
	if (One.Jumps > 2 || Now - LastRing < (One.Jumps ? 0.11 : 0.03)) return;
	LastRing = Now;
	// Brass on what it falls on; the bigger the case, the deeper
	const FString Floor = AShotMarks::SoundOf(Hit.GetComponent());
	const TCHAR* Set = Floor == TEXT("Metal") || Floor == TEXT("Steel") ? TEXT("Shell_Metal") : Floor == TEXT("Wood") ? TEXT("Shell_Wood")
		: Floor == TEXT("Dirt") || Floor == TEXT("Grass") || Floor == TEXT("Cloth") ? TEXT("Shell_Soft") : TEXT("Shell_Stone");
	Audio->PlayWorld(Set, One.At, SpentShells::Loud[One.Kind] * Hard, ECarry::Tiny, SpentShells::Pitch[One.Kind] * FMath::FRandRange(0.96f, 1.05f) * (1.f + 0.05f * One.Jumps));
}

void ASpentShells::Fly(FShell& One, float Dt)
{
	One.Speed.Z += GetWorld()->GetGravityZ() * Dt;
	const FVector To = One.At + One.Speed * Dt;
	One.Turn = (FQuat::MakeFromRotationVector(One.Spin * Dt) * One.Turn).GetNormalized();
	FHitResult Hit;
	if (!Trace(One, To, Hit)) { One.At = To; return; }

	const FVector Out = Hit.ImpactNormal;
	One.At = Hit.ImpactPoint + Out * SpentShells::Thick[One.Kind];
	const double Into = -(One.Speed | Out);
	const FString Floor = AShotMarks::SoundOf(Hit.GetComponent());
	const bool bSoft = Floor == TEXT("Dirt") || Floor == TEXT("Grass") || Floor == TEXT("Cloth");
	const double Back = (bSoft ? 0.14 : Floor == TEXT("Wood") ? 0.34 : 0.42) * (One.Kind == Shotgun ? 0.75 : 1.) * FMath::FRandRange(0.8, 1.15);
	Ring(One, Hit, FMath::Min(1.f, float(Into) / 330.f) * (One.Jumps ? 0.75f : 1.f));
	++One.Jumps;
	// A case never lands flat: which end comes down first decides where it goes next
	const FVector Along = FVector::VectorPlaneProject(One.Speed, Out) * (bSoft ? 0.35 : 0.62) + FVector::VectorPlaneProject(FMath::VRand(), Out) * FMath::Min(Into * 0.16, 45.);
	One.Speed = Along + Out * Into * Back;
	const float Quick = FMath::Clamp(float(Into) / 300.f, 0.15f, 1.f);
	One.Spin = One.Spin * (bSoft ? 0.2 : 0.45) + FMath::VRand() * 26.f * Quick * (bSoft ? 0.3f : 1.f);
	if (Out.Z > 0.6 && (Into * Back < 42. || One.Jumps > 5))
	{
		One.Does = FShell::Rolls;
		One.Floor = Out;
		One.Speed = Along;
		One.Lain = 0.f;
	}
}

void ASpentShells::Roll(FShell& One, float Dt)
{
	One.Lain += Dt;
	One.Speed *= FMath::Exp(-Dt * 4.2f);
	const FVector To = One.At + One.Speed * Dt;
	FHitResult Hit;
	const float Radius = SpentShells::Thick[One.Kind];
	if (One.Speed.SizeSquared() > 4. && Trace(One, To, Hit)) One.Speed = One.Speed.MirrorByVector(Hit.ImpactNormal) * 0.3;
	else One.At = To;
	// Still a floor under it?
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SpentShells), false);
	if (GetWorld()->LineTraceSingleByChannel(Hit, One.At + One.Floor * 1., One.At - One.Floor * (Radius + 1.5), ECC_Visibility, Params) && !Hit.bStartPenetrating)
	{
		One.Floor = Hit.ImpactNormal;
		One.At = Hit.ImpactPoint + One.Floor * Radius;
	}
	else if (One.Lain > 0.02f) { One.Does = FShell::Flies; One.Jumps = FMath::Min(One.Jumps, 3); return; }
	// Down on its side, and it rolls round itself as far as it moves
	const FVector Axis = One.Turn.GetUpVector();
	FVector Flat = FVector::VectorPlaneProject(Axis, One.Floor);
	if (Flat.SizeSquared() < 0.01) Flat = FVector::VectorPlaneProject(One.Turn.GetForwardVector(), One.Floor);
	Flat.Normalize();
	One.Turn = FQuat::Slerp(One.Turn, FQuat::FindBetweenNormals(Axis, Flat) * One.Turn, 1.f - FMath::Exp(-Dt * 22.f));
	const double Over = (One.Floor ^ One.Speed) | Flat;
	One.Turn = (FQuat(Flat, Over / Radius * Dt) * FQuat(One.Floor, One.Spin.Z * 0.12 * FMath::Exp(-One.Lain * 5.) * Dt) * One.Turn).GetNormalized();
	if (One.Lain > 0.35f && One.Speed.SizeSquared() < 9.) { One.Does = FShell::Lies; One.Lain = 0.f; }
}

void ASpentShells::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	bool bAny = false;
	for (int32 i = 0; i < Parts.Num(); ++i)
	{
		FShell& One = Shells[i];
		if (One.Does == FShell::Gone) continue;
		bAny = true;
		One.Age += DeltaTime;
		float Large = SpentShells::Size;
		if (One.Does == FShell::Lies)
		{
			One.Lain += DeltaTime;
			if (One.Lain < SpentShells::LieFor) continue;
			Large *= 1.f - (One.Lain - SpentShells::LieFor) / SpentShells::Shrink;
		}
		else for (float Left = FMath::Min(DeltaTime, 0.1f); Left > 0.f; Left -= 1.f / 60.f)   // small steps, also when the picture stutters
		{
			const float Dt = FMath::Min(Left, 1.f / 60.f);
			if (One.Does == FShell::Flies) Fly(One, Dt); else if (One.Does == FShell::Rolls) Roll(One, Dt);
		}
		if (Large <= 0.f || One.Age > 25.f || One.At.Z < -100000.)
		{
			One.Does = FShell::Gone;
			Parts[i]->SetVisibility(false);
			continue;
		}
		Parts[i]->SetWorldTransform(FTransform(One.Turn, One.At, FVector(Large)));
	}
	if (!bAny) SetActorTickEnabled(false);
}
