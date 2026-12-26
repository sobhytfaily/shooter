#include "BombBlast.h"
#include "Bomb.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Scalability.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "UObject/ConstructorHelpers.h"

DECLARE_CYCLE_STAT(TEXT("BombBlast"), STAT_BombBlast, STATGROUP_Game);

namespace BombBlast
{
	constexpr int32 MostPuffs = 900, MostBits = 1100, MostChunks = 12, PuffNumbers = 10, BitNumbers = 4;
	constexpr int32 Ways = 48, Rings = 17;               // where the ground is felt for
	constexpr float RingStep = 240.f;
	constexpr float MarkReach = 4000.f;
	float R(float A, float B) { return FMath::FRandRange(A, B); }
	/** Many small ones, few big ones */
	float Few(float Least, float Most) { return FMath::Min(Most, Least * FMath::Pow(FMath::Max(FMath::FRand(), 0.002f), -0.6f)); }
	FVector Up(float Share) { FVector V = FMath::VRand(); V.Z = FMath::Abs(V.Z) * Share; return V.GetSafeNormal(); }
	float Fades(float T, float At, float Long) { return T < At ? 0.f : FMath::Exp(-(T - At) / Long); }

	UInstancedStaticMeshComponent* Cards(AActor* Owner, const TCHAR* Name, UStaticMesh* Mesh, int32 Numbers)
	{
		UInstancedStaticMeshComponent* Made = Owner->CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Made->SetupAttachment(Owner->GetRootComponent());
		Made->SetStaticMesh(Mesh);
		Made->SetNumCustomDataFloats(Numbers);
		Made->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Made->bDisableCollision = true;
		Made->SetCastShadow(false);
		Made->SetReceivesDecals(false);
		Made->SetCanEverAffectNavigation(false);
		Made->bAffectDynamicIndirectLighting = false;
		Made->bAffectDistanceFieldLighting = false;
		Made->bVisibleInRayTracing = false;
		return Made;
	}
}

ABombBlast::ABombBlast()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // the cards look at where the camera is now
	SetReplicates(false);
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> P(TEXT("/Game/BluePrints/Search/Blast/M_BlastPuff"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> B(TEXT("/Game/BluePrints/Search/Blast/M_BlastSpark"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> C(TEXT("/Game/BluePrints/Search/Blast/M_BlastChunk"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> W(TEXT("/Game/BluePrints/Search/Blast/M_BlastWave"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> M(TEXT("/Game/BluePrints/Search/Blast/M_BlastGround"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Pieces[] = { TEXT("/Game/MilitaryPolygon/Models/SM_Prop_Vehicle_Debris_02_SM_Prop_Vehicle_Debris_02"), TEXT("/Game/MilitaryPolygon/Models/SM_Prop_Vehicle_Debris_05_SM_Prop_Vehicle_Debris_05"), TEXT("/Game/MilitaryPolygon/Models/SM_Prop_Brick_Half_01_SM_Prop_Brick_Half_01"), TEXT("/Game/MilitaryPolygon/Models/SM_Env_Rock_03_SM_Env_Rock_03") };
	PuffLook = P.Object; WaveLook = W.Object; MarkLook = M.Object;
	Puffs = BombBlast::Cards(this, TEXT("Puffs"), Sheet.Object, BombBlast::PuffNumbers);
	Bits = BombBlast::Cards(this, TEXT("Bits"), Sheet.Object, BombBlast::BitNumbers);
	Bits->SetMaterial(0, B.Object);
	Bits->SetTranslucentSortPriority(1);
	for (int32 i = 0; i < UE_ARRAY_COUNT(Pieces); ++i)
	{
		UInstancedStaticMeshComponent* Each = BombBlast::Cards(this, *FString::Printf(TEXT("Chunks%d"), i), Pieces[i].Object, 1);
		if (Pieces[i].Object) for (int32 k = 0; k < Pieces[i].Object->GetStaticMaterials().Num(); ++k) Each->SetMaterial(k, C.Object);
		Chunks.Add(Each);
	}
	Wave = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wave"));
	Wave->SetupAttachment(RootComponent);
	Wave->SetStaticMesh(Sheet.Object);
	Wave->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Wave->SetCastShadow(false);
	Wave->SetCanEverAffectNavigation(false);
	Wave->SetVisibility(false);
	Mark = CreateDefaultSubobject<UDecalComponent>(TEXT("Mark"));
	Mark->SetupAttachment(RootComponent);
	Mark->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	Mark->SetVisibility(false);
	Mark->SortOrder = 5;
	Flash = CreateDefaultSubobject<UPointLightComponent>(TEXT("Flash"));
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	for (UPointLightComponent* Lamp : { Flash.Get(), Glow.Get() })
	{
		Lamp->SetupAttachment(RootComponent);
		Lamp->bUseInverseSquaredFalloff = false;   // the kind that does not burn out what is close
		Lamp->SetIntensity(0.f);
		Lamp->SetVisibility(false);
		Lamp->SetSpecularScale(0.3f);
	}
	Flash->SetAttenuationRadius(9500.f);
	Flash->SetLightFalloffExponent(2.2f);
	Glow->SetAttenuationRadius(2600.f);
	Glow->SetLightFalloffExponent(3.f);
	Glow->SetCastShadows(false);
	Glow->SetLightColor(FLinearColor(1.f, 0.34f, 0.07f));
}

void ABombBlast::BeginPlay()
{
	Super::BeginPlay();
	using namespace BombBlast;
	const int32 Quality = Scalability::GetQualityLevels().EffectsQuality;
	Much = Quality <= 0 ? 0.5f : Quality == 1 ? 0.7f : 1.f;
	Flash->SetCastShadows(Scalability::GetQualityLevels().ShadowQuality >= 2);
	// All there from now on, with no size: the shaders are made ready before the bang, not in it
	const FTransform Nothing(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
	auto Fill = [&Nothing](UInstancedStaticMeshComponent* Which, int32 Num) { TArray<FTransform> All; All.Init(Nothing, Num); Which->AddInstances(All, false, false); };
	Fill(Puffs, MostPuffs);
	Fill(Bits, MostBits);
	for (UInstancedStaticMeshComponent* Each : Chunks) Fill(Each, MostChunks);
	if (PuffLook) PuffCopy = Puffs->CreateDynamicMaterialInstance(0, PuffLook);
	if (WaveLook) WaveCopy = Wave->CreateDynamicMaterialInstance(0, WaveLook);
	if (MarkLook) { Mark->SetDecalMaterial(MarkLook); MarkCopy = Mark->CreateDynamicMaterialInstance(); }
	Air.Reserve(MostPuffs);
	Sparks.Reserve(MostBits);
	Floor.Init(0.f, Ways * Rings);
	Felt = Floor.Num();
	FindSun();
}

void ABombBlast::EndPlay(const EEndPlayReason::Type Reason)
{
	for (UAudioComponent* Each : { Heard.Get(), Burning.Get() }) if (IsValid(Each)) Each->Stop();
	Super::EndPlay(Reason);
}

void ABombBlast::FindSun()
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		const UDirectionalLightComponent* Lamp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Lamp == nullptr || !Lamp->IsVisible()) continue;
		ToSun = -Lamp->GetDirection();
		Sun = Lamp->GetLightColor() * Lamp->Intensity;
		if (Lamp->bUseTemperature) Sun *= FLinearColor::MakeFromColorTemperature(Lamp->Temperature);
		break;
	}
	SunPower = FMath::Clamp(Sun.GetLuminance(), 0.3f, 12.f);
	Wind = FRotator(0.f, 40.f, 0.f).Vector();   // the same everywhere, so all see the smoke lean the same way
	if (PuffCopy == nullptr) return;
	PuffCopy->SetVectorParameterValue(TEXT("ToSun"), FLinearColor(ToSun));
	PuffCopy->SetVectorParameterValue(TEXT("SunLight"), Sun);
}

void ABombBlast::Arm(const FVector& Where)
{
	if (Age >= 0.f || (bArmed && Ground.Equals(Where, 20.f))) return;
	bArmed = true;
	Ground = Where;
	Felt = 0;
	SetActorLocation(Ground);
	Puffs->PrestreamTextures(60.f, true);
	Warm();
}

void ABombBlast::Warm()
{
	const TArray<FTransform> Speck = { FTransform(FQuat::Identity, FVector(0.f, 0.f, 12.f), FVector(0.01f)) };
	const float Faint[BombBlast::PuffNumbers] = { 0.f, 0.f, 0.f, 0.f, 0.f, 0.02f, 0.5f, 0.f, 0.01f, 10.f };
	Puffs->SetCustomData(0, MakeArrayView(Faint, BombBlast::PuffNumbers), false);
	Bits->SetCustomData(0, MakeArrayView(Faint, BombBlast::BitNumbers), false);
	for (UInstancedStaticMeshComponent* Each : { Puffs.Get(), Bits.Get() }) Each->BatchUpdateInstancesTransforms(0, Speck, false, true, true);
	PuffsShown = BitsShown = 1;
	// The wave and the lights for half a second, too faint to see: drawn for the first time at the bang they cost it a long frame
	if (WaveCopy) WaveCopy->SetScalarParameterValue(TEXT("Strength"), 0.f);
	Wave->SetRelativeTransform(FTransform(FQuat::Identity, FVector(0.f, 0.f, 12.f), FVector(1.f)));
	Wave->SetVisibility(true);
	for (UPointLightComponent* Lamp : { Flash.Get(), Glow.Get() })
	{
		Lamp->SetIntensity(0.0005f);
		Lamp->SetVisibility(true);
	}
	WarmFor = 0.5f;
	Mark->DecalSize = FVector(20.f);
	Mark->SetFadeScreenSize(0.f);   // drawn however small, or its shader is only made ready at the bang
	Mark->SetVisibility(true);
	Mark->MarkRenderStateDirty();
}

/** Ring by ring outwards: each looks down from a little above the one before, so it keeps to the street and not to the roofs */
void ABombBlast::FeelGround(int32 Places)
{
	using namespace BombBlast;
	for (; Places > 0 && Felt < Floor.Num(); --Places, ++Felt)
	{
		const int32 Ring = Felt / Ways, Way = Felt % Ways;
		const float Before = Ring == 0 ? 0.f : Floor[Way * Rings + Ring - 1], Angle = Way * UE_TWO_PI / Ways;
		const FVector At = Ground + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * (Ring * RingStep);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0.f, 0.f, Before + 130.f), At + FVector(0.f, 0.f, Before - 420.f), FCollisionObjectQueryParams(ECC_WorldStatic));
		Floor[Way * Rings + Ring] = bHit && !Hit.bStartPenetrating ? float(Hit.ImpactPoint.Z - Ground.Z) : Before;
	}
}

float ABombBlast::FloorAt(float Angle, float Far) const
{
	using namespace BombBlast;
	const float A = FMath::Frac(Angle / UE_TWO_PI) * Ways, F = FMath::Clamp(Far / RingStep, 0.f, Rings - 1.001f);
	const int32 A0 = FMath::FloorToInt(A) % Ways, A1 = (A0 + 1) % Ways, F0 = FMath::FloorToInt(F);
	return FMath::BiLerp(Floor[A0 * Rings + F0], Floor[A0 * Rings + F0 + 1], Floor[A1 * Rings + F0], Floor[A1 * Rings + F0 + 1], F - F0, FMath::Frac(A));
}

float ABombBlast::FloorAt(const FVector& At) const
{
	return FloorAt(float(FMath::Atan2(At.Y, At.X)), float(At.Size2D()));
}

float ABombBlast::FrontAt(float Seconds)
{
	const float Full = ABomb::KillReach / ABomb::WaveSpeed;
	return Seconds <= Full ? Seconds * ABomb::WaveSpeed : ABomb::KillReach + 1000.f * (1.f - FMath::Exp(-(Seconds - Full) * ABomb::WaveSpeed / 1000.f));
}

void ABombBlast::Hush(bool bOn)
{
	if (!bOn) { if (IsValid(Heard)) Heard->FadeOut(0.12f, 0.f); Heard = nullptr; return; }
	if (Heard) return;
	UAudioComponent* Made = nullptr;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayWorld(TEXT("Bomb_Hush"), Ground + FVector(0.f, 0.f, 80.f), 0.9f, ECarry::Bomb, 1.f, &Made);
	Heard = Made;
}

// ---------------------------------------------------------------- the bang

ABombBlast::FPuff& ABombBlast::Puff(EPuff Kind, const FVector& At, float Life)
{
	if (Air.Num() >= BombBlast::MostPuffs) Air.RemoveAtSwap(FMath::RandHelper(Air.Num()), EAllowShrinking::No);
	FPuff& New = Air.AddDefaulted_GetRef();
	New.Kind = Kind;
	New.At = At;
	New.Life = Life;
	New.Roll = FMath::FRand() * 360.f;
	New.Spin = BombBlast::R(-16.f, 16.f);
	New.Frame = FMath::FRand() * 64.f;
	return New;
}

void ABombBlast::Burst(const FVector& At, int32 Num, float Fast, float Big, float Delay, const FVector& Lean, float Hot)
{
	using namespace BombBlast;
	Num = FMath::Max(3, FMath::RoundToInt(Num * Much));
	for (int32 i = 0; i < Num; ++i)
	{
		const FVector Way = (Up(0.95f) + Lean).GetSafeNormal();
		FPuff& P = Puff(EPuff::Fire, At + Way * 60.f, R(2.4f, 3.8f));
		P.Speed = Way * Fast * (0.25f + 0.8f * FMath::Sqrt((i + 0.5f) / Num));
		P.Drag = R(4.6f, 6.f);
		P.Rise = R(190.f, 420.f) * (0.6f + 0.6f * Way.Z);
		P.Size = Big * 0.28f;
		P.Grown = Big * R(0.75f, 1.2f);
		P.Grow = R(6.f, 9.f);
		P.HeatLife = Hot * R(0.75f, 1.3f);
		P.Age = -Delay - R(0.f, 0.03f);
		P.Rate = R(18.f, 30.f);
		P.Glow = R(0.85f, 1.2f);
	}
}

void ABombBlast::Dust()
{
	using namespace BombBlast;
	// A wall of it all round at the front, and what it stirs up behind it
	const int32 Front = FMath::RoundToInt(66 * Much), Back = FMath::RoundToInt(54 * Much);
	for (int32 i = 0; i < Front + Back; ++i)
	{
		const bool bFront = i < Front;
		FPuff& P = Puff(EPuff::Dust, FVector::ZeroVector, bFront ? R(1.7f, 2.6f) : R(2.2f, 4.2f));
		P.Way = (bFront ? (i + R(-0.35f, 0.35f)) / Front : FMath::FRand()) * UE_TWO_PI;
		P.Behind = bFront ? R(-60.f, 150.f) : R(900.f, 2900.f);
		P.Size = bFront ? R(60.f, 110.f) : R(80.f, 140.f);
		P.Grown = bFront ? R(210.f, 330.f) : R(240.f, 420.f);
		P.Grow = 2.4f;
		P.High = bFront ? R(0.3f, 0.75f) : R(0.15f, 0.4f);
		P.Peak = bFront ? R(0.62f, 0.9f) : R(0.18f, 0.36f);
		P.Tint = FMath::Lerp(FLinearColor(0.42f, 0.33f, 0.24f), FLinearColor(0.30f, 0.25f, 0.20f), FMath::FRand());
		P.Rate = R(12.f, 20.f);
		P.Rise = R(20.f, 90.f);
	}
}

void ABombBlast::Throw()
{
	using namespace BombBlast;
	const int32 Num = FMath::RoundToInt(34 * Much);
	for (int32 i = 0; i < Num; ++i)
	{
		FChunk& C = Flying.AddDefaulted_GetRef();
		C.Mesh = i % Chunks.Num();
		C.bBurns = i % 5 != 4 && i < 15;
		C.At = Up(0.6f) * 70.f + FVector(0.f, 0.f, 40.f);
		const float Climb = FMath::DegreesToRadians(C.bBurns ? R(28.f, 72.f) : R(12.f, 60.f)), Turn = (i + R(-0.4f, 0.4f)) * 2.39996f;
		C.Speed = FVector(FMath::Cos(Turn) * FMath::Cos(Climb), FMath::Sin(Turn) * FMath::Cos(Climb), FMath::Sin(Climb)) * (C.bBurns ? R(1150.f, 2300.f) : R(900.f, 2600.f));
		C.Axis = FMath::VRand();
		C.Turn = FQuat(FMath::VRand(), FMath::FRand() * 6.f);
		C.Spin = R(4.f, 16.f);
		// From as big as a hand to as long as an arm, whatever the mesh
		const UStaticMesh* Mesh = Chunks[C.Mesh]->GetStaticMesh();
		C.Scale = Few(16.f, 46.f) / FMath::Max(1.f, Mesh ? float(Mesh->GetBounds().SphereRadius) : 50.f);
		C.Owed = 0.f; C.Hits = 0; C.bLies = false;
	}
	const int32 Streaks = FMath::RoundToInt(420 * Much);
	for (int32 i = 0; i < Streaks; ++i)
	{
		const FVector Way = Up(R(0.4f, 1.6f));
		const bool bFast = i % 3 != 0;
		Sparks.Add(FBit{ Way * 90.f + FVector(0.f, 0.f, 60.f), Way * Few(bFast ? 1100.f : 420.f, 5200.f), i % 4 == 0 ? -R(0.f, 0.32f) : 0.f, R(0.5f, 2.3f), R(1.3f, 3.4f), Few(2.f, 14.f), R(0.8f, 2.2f), 700.f, bFast ? 0.f : 260.f, true });
	}
}

void ABombBlast::Go(const FVector& Where, float Late)
{
	if (Age >= 0.f) return;
	using namespace BombBlast;
	Arm(Where);
	FeelGround(Floor.Num());
	Age = 0.f;
	Heard = nullptr;
	Mark->DecalSize = FVector(1200.f, MarkReach, MarkReach);
	Mark->SetVisibility(true);
	Mark->MarkRenderStateDirty();
	Flash->SetVisibility(true);
	Glow->SetVisibility(true);
	const float Turn = FMath::FRand() * 360.f;
	auto Side = [Turn](float Yaw, float Far, float High) { return FRotator(0.f, Turn + Yaw, 0.f).RotateVector(FVector(Far, 0.f, High)); };
	// The heart of it, then one after another around it, the last one lifts the lid
	Burst(FVector(0.f, 0.f, 110.f), 17, 5400.f, 560.f, 0.f, FVector(0.f, 0.f, 0.25f), 1.4f);
	Burst(Side(0.f, 330.f, 170.f), 6, 3000.f, 380.f, 0.15f, Side(0.f, 0.7f, 0.5f), 1.2f);
	Burst(Side(140.f, 360.f, 150.f), 6, 3000.f, 360.f, 0.28f, Side(140.f, 0.7f, 0.5f), 1.25f);
	Burst(Side(250.f, 260.f, 420.f), 6, 2500.f, 420.f, 0.43f, Side(250.f, 0.4f, 0.9f), 1.4f);
	Burst(FVector(0.f, 0.f, 640.f), 14, 3700.f, 640.f, 0.55f, FVector(0.f, 0.f, 0.9f), 2.f);
	// Fire over the ground, under the dust
	for (int32 i = 0, Num = FMath::RoundToInt(20 * Much); i < Num; ++i)
	{
		const float Way = (i + R(-0.3f, 0.3f)) / Num * UE_TWO_PI;
		FPuff& P = Puff(EPuff::Fire, FVector(FMath::Cos(Way), FMath::Sin(Way), 0.5f) * 90.f, R(1.4f, 2.2f));
		P.Speed = FVector(FMath::Cos(Way), FMath::Sin(Way), 0.06f) * R(4200.f, 6800.f);
		P.Drag = R(4.4f, 5.6f); P.Rise = 160.f; P.Size = 90.f; P.Grown = R(200.f, 310.f); P.Grow = 7.f; P.HeatLife = R(0.55f, 0.9f); P.Rate = 30.f;
	}
	Dust();
	Throw();
	for (int32 i = 0; i < 4; ++i)
	{
		FVector At = Side(i * 95.f + 20.f, i == 0 ? 60.f : R(190.f, 420.f), 0.f);
		At.Z = FloorAt(At);
		Fires.Add(FFire{ At, i == 0 ? 150.f : R(60.f, 105.f), 0.f, false });
	}

	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this))
	{
		if (Late < 1.f) Audio->PlayBlast(Ground, TEXT("Bomb"));
		UAudioComponent* Made = nullptr;
		Audio->PlayWorld(TEXT("Bomb_Fire"), Ground + FVector(0.f, 0.f, 60.f), 0.55f, ECarry::Close, 1.f, &Made);
		Burning = Made;
	}
	if (Late < 1.f) UBlastFeel::Begin(GetWorld()->GetFirstPlayerController(), Ground);
	// Somebody who comes afterwards finds it as it is by now
	for (float Missed = FMath::Min(Late, 6.f); Missed > 0.05f; Missed -= 0.05f) { Age += 0.05f; Step(0.05f); }
}

// ---------------------------------------------------------------- what becomes of it

void ABombBlast::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	SCOPE_CYCLE_COUNTER(STAT_BombBlast);
	if (Age < 0.f)
	{
		FeelGround(24);
		if (WarmFor > 0.f && (WarmFor -= DeltaTime) <= 0.f) for (USceneComponent* Each : { (USceneComponent*)Flash, (USceneComponent*)Glow, (USceneComponent*)Wave }) Each->SetVisibility(false);
		return;
	}
	const float Dt = FMath::Min(DeltaTime, 0.1f);
	Age += Dt;
	Step(Dt);
	Lights();
	Show();
}

void ABombBlast::Step(float Dt)
{
	using namespace BombBlast;
	const float Front = FrontAt(Age);
	for (int32 i = Air.Num() - 1; i >= 0; --i)
	{
		FPuff& P = Air[i];
		if (P.Kind == EPuff::Dust && Front - P.Behind < 60.f) continue;   // the front has not come by yet
		P.Age += Dt;
		if (P.Age > P.Life) { Air.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		if (P.Age < 0.f) continue;
		if (P.Kind == EPuff::Flame) { P.Frame += Dt; continue; }
		P.Frame += P.Rate * Dt * (0.35f + 0.65f * FMath::Exp(-P.Age * 1.3f));
		P.Roll += P.Spin * Dt;
		if (P.Kind == EPuff::Dust)
		{
			// Those of the front run with it, the others stay about where it left them
			const float Out = P.Behind > 200.f ? P.Behind + 300.f * (1.f - FMath::Exp(-P.Age * 1.5f)) : Front - P.Behind;
			P.At = FVector(FMath::Cos(P.Way) * Out, FMath::Sin(P.Way) * Out, FloorAt(P.Way, Out) + P.High * P.Grown * (1.f - FMath::Exp(-P.Age * 3.f)) + 40.f + P.Rise * P.Age);
			continue;
		}
		P.Speed *= FMath::Exp(-P.Drag * Dt);
		P.At += P.Speed * Dt;
		P.At.Z += P.Rise * Dt * (1.f - FMath::Exp(-P.Age * 3.f));
		P.At += Wind * (Dt * FMath::Clamp(float(P.At.Z) * 0.13f, 0.f, 230.f) * FMath::Min(1.f, P.Age));
	}

	// The column: thick at first, then as long as the fire burns
	if (Age > 0.5f) OwedSmoke += Dt * Much * (Age < 2.5f ? 14.f : 10.f);
	for (; OwedSmoke > 1.f; OwedSmoke -= 1.f)
	{
		FPuff& P = Puff(EPuff::Smoke, FVector(R(-130.f, 130.f), R(-130.f, 130.f), R(60.f, 220.f)), R(6.5f, 9.f));
		P.Speed = FVector(R(-60.f, 60.f), R(-60.f, 60.f), FMath::GetMappedRangeValueClamped(FVector2f(1.f, 4.f), FVector2f(750.f, 330.f), Age));
		P.Drag = 0.7f; P.Rise = R(330.f, 460.f); P.Size = R(90.f, 150.f); P.Grown = R(620.f, 950.f); P.Grow = 0.28f;
		P.HeatLife = Age < 2.5f ? 0.9f : 0.5f; P.Glow = 0.7f; P.Peak = R(0.75f, 0.95f); P.Rate = R(7.f, 11.f);
		P.Tint = FLinearColor(0.034f, 0.031f, 0.031f) * R(0.8f, 1.4f);
	}
	if (Age > 0.55f) for (FFire& Fire : Fires)
	{
		for (int32 i = 0; i < 3 && !Fire.bLit; ++i)   // three tongues, one behind the other
		{
			const float Size = Fire.Size * R(0.6f, 1.f);
			FPuff& P = Puff(EPuff::Flame, Fire.At + FVector(R(-0.45f, 0.45f) * Fire.Size, R(-0.45f, 0.45f) * Fire.Size, Size * 1.15f), 1000.f);
			P.Size = 0.f; P.Grown = Size * 0.72f; P.Grow = 3.f; P.Glow = FMath::FRand(); P.Roll = P.Spin = P.Drag = 0.f;
		}
		Fire.bLit = true;
		for (Fire.Owed += Dt * 3.f * Much; Fire.Owed > 1.f; Fire.Owed -= 1.f)
		{
			FPuff& P = Puff(EPuff::Trail, Fire.At + FVector(R(-0.2f, 0.2f), R(-0.2f, 0.2f), 1.7f) * Fire.Size, R(1.6f, 2.4f));
			P.Speed = FVector(0.f, 0.f, 90.f); P.Drag = 0.5f; P.Rise = R(90.f, 150.f); P.Size = Fire.Size * 0.3f; P.Grown = Fire.Size * R(1.1f, 1.7f); P.Grow = 0.9f; P.Peak = 0.4f;
		}
	}
	// Embers that go up with the smoke, ash that comes down around whoever looks
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() - Ground : FVector::ZeroVector;
	for (OwedAsh += Dt * Much * (Age < 3.f ? 60.f : 26.f); OwedAsh > 1.f; OwedAsh -= 1.f)
	{
		if (Sparks.Num() >= MostBits - 1) continue;
		if (Age > 1.2f && Eye.Size2D() < 6000.f && FMath::FRand() < 0.4f)
			Sparks.Add(FBit{ Eye + FVector(R(-900.f, 900.f), R(-900.f, 900.f), R(100.f, 500.f)), FVector::ZeroVector, 0.f, R(3.f, 5.f), R(0.5f, 1.1f), R(0.10f, 0.35f), 0.6f, 60.f, 55.f, false });
		else Sparks.Add(FBit{ FVector(R(-260.f, 260.f), R(-260.f, 260.f), R(20.f, 300.f)), FVector(R(-120.f, 120.f), R(-120.f, 120.f), R(250.f, 800.f)), 0.f, R(1.6f, 4.2f), R(1.2f, 2.6f), Few(1.2f, 6.f), 0.5f, -230.f, 330.f, false });
	}
	for (int32 i = Sparks.Num() - 1; i >= 0; --i)
	{
		FBit& S = Sparks[i];
		S.Age += Dt;
		if (S.Age > S.Life) { Sparks.RemoveAtSwap(i, EAllowShrinking::No); continue; }
		if (S.Age < 0.f) continue;
		S.Speed *= FMath::Exp(-S.Drag * Dt);
		S.Speed.Z -= S.Fall * Dt;
		if (S.Wild > 0.f)
		{
			const FVector Q = S.At * 0.004 + FVector(0., 0., Age * 0.4);
			S.Speed += FVector(FMath::PerlinNoise3D(Q), FMath::PerlinNoise3D(Q + FVector(17.3)), FMath::PerlinNoise3D(Q + FVector(41.7)) * 0.5) * (S.Wild * 4.f * Dt) + Wind * (S.Wild * 0.5f * Dt);
		}
		S.At += S.Speed * Dt;
		if (S.bStreak && S.Speed.Z < 0.f && S.At.Z < FloorAt(S.At) + 3.f) { S.Speed *= FVector(0.4, 0.4, -0.35); S.Life -= 0.25f; }
	}
	StepChunks(Dt);
}

void ABombBlast::StepChunks(float Dt)
{
	using namespace BombBlast;
	for (FChunk& C : Flying)
	{
		if (C.bLies) continue;
		C.Speed.Z -= 980.f * Dt;
		C.Speed *= FMath::Exp(-0.12f * Dt);
		const FVector To = C.At + C.Speed * Dt;
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Ground + C.At, Ground + To, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			C.At = Hit.ImpactPoint + Hit.ImpactNormal * 6.f - Ground;
			C.Speed = C.Speed.MirrorByVector(Hit.ImpactNormal) * 0.34f;
			C.Spin *= 0.5f;
			if (++C.Hits > 2 || (Hit.ImpactNormal.Z > 0.6f && C.Speed.SizeSquared() < FMath::Square(170.f)))
			{
				C.bLies = true;
				if (C.bBurns && Fires.Num() < 4 + FMath::RoundToInt(7 * Much)) Fires.Add(FFire{ C.At - FVector(0.f, 0.f, 6.f), R(32.f, 60.f), 0.f, false });
			}
		}
		else C.At = To;
		C.Turn = FQuat(C.Axis, C.Spin * Dt) * C.Turn;
		if (C.At.Z < -3000.f) C.bLies = true;
		if (!C.bBurns || C.bLies || Age > 3.2f) continue;
		// A trail, evenly along its way however long the frame was
		const float Gap = 44.f / Much;
		for (C.Owed += float(C.Speed.Size()) * Dt; C.Owed > Gap; C.Owed -= Gap)
		{
			FPuff& P = Puff(EPuff::Trail, C.At - C.Speed.GetSafeNormal() * C.Owed + FMath::VRand() * 9.f, R(0.9f, 1.6f));
			P.Speed = C.Speed * 0.06f; P.Drag = 2.f; P.Rise = R(20.f, 60.f); P.Size = R(20.f, 32.f); P.Grown = R(75.f, 125.f); P.Grow = 2.2f;
			P.HeatLife = R(0.22f, 0.40f); P.Peak = 0.55f; P.Rate = 14.f; P.Tint = FLinearColor(0.06f, 0.055f, 0.052f);
		}
	}
}

void ABombBlast::Lights()
{
	using namespace BombBlast;
	// As bright as each burst makes it, measured against the light of the map
	const float Blink = FMath::Exp(-Age / 0.09f), Body = 0.55f * Fades(Age, 0.f, 0.42f) + 0.22f * Fades(Age, 0.15f, 0.20f) + 0.22f * Fades(Age, 0.28f, 0.20f) + 0.25f * Fades(Age, 0.43f, 0.24f) + 0.34f * Fades(Age, 0.60f, 0.55f);
	const float Now = Blink * 1.2f + Body * (0.88f + 0.12f * FMath::Sin(Age * 57.f)), High = FMath::Min(1.f, Age);
	const bool bOn = Now > 0.004f;
	if (Flash->IsVisible() != bOn) Flash->SetVisibility(bOn);
	if (bOn)
	{
		Flash->SetRelativeLocation(FVector(0.f, 0.f, 260.f + 620.f * High));
		Flash->SetIntensity(Now * 16.f * SunPower);
		Flash->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.42f, 0.12f), FLinearColor(1.f, 0.84f, 0.68f), FMath::Min(1.f, Blink + 0.25f * Body)));
	}
	const float Lick = 0.75f + 0.25f * FMath::PerlinNoise1D(Age * 5.3f) + 0.14f * FMath::PerlinNoise1D(Age * 13.f), Burns = FMath::Clamp(Age - 0.3f, 0.f, 1.f) * Lick;
	Glow->SetRelativeLocation(FVector(20.f * FMath::PerlinNoise1D(Age * 4.f), 20.f * FMath::PerlinNoise1D(Age * 4.f + 9.f), 170.f));
	Glow->SetIntensity(Burns * 1.5f * SunPower);
	if (PuffCopy)   // the same light on the smoke
	{
		PuffCopy->SetVectorParameterValue(TEXT("FireAt"), FLinearColor(Ground + FVector(0.f, 0.f, 220.f + 500.f * High)));
		PuffCopy->SetScalarParameterValue(TEXT("FirePower"), (Now * 9.f + Burns * 1.1f) * SunPower);
	}
	if (MarkCopy)
	{
		MarkCopy->SetVectorParameterValue(TEXT("Middle"), FLinearColor(Ground));
		MarkCopy->SetScalarParameterValue(TEXT("Scorch"), FMath::Clamp(Age * 5.f, 0.f, 1.f));
		MarkCopy->SetScalarParameterValue(TEXT("Front"), FrontAt(Age));
		MarkCopy->SetScalarParameterValue(TEXT("Band"), FMath::Clamp(1.6f - Age * 1.25f, 0.f, 1.f));
		MarkCopy->SetScalarParameterValue(TEXT("Embers"), Fades(Age, 0.f, 5.f) + 0.16f);
	}
	// The air itself, ahead of the dust: seen from outside only
	const float Far = Age * 9000.f, Left = 1.f - Far / 5200.f;
	const APlayerController* PC = GetWorld()->GetFirstPlayerController();
	const FVector ToEye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() - Ground : FVector::ForwardVector;
	const bool bSeen = Left > 0.f && WaveCopy && ToEye.Size() > FMath::Max(Far * 0.95f, 300.f);
	if (Wave->IsVisible() != bSeen) Wave->SetVisibility(bSeen);
	if (Age > 2.f && Mark->DecalSize.Y > 1300.f)   // only the burnt patch is left
	{
		Mark->DecalSize = FVector(400.f, 1200.f, 1200.f);
		Mark->MarkRenderStateDirty();
	}
	if (bSeen)
	{
		Wave->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(ToEye.GetSafeNormal()).ToQuat(), Ground + FVector(0.f, 0.f, 80.f), FVector(FMath::Max(Far, 30.f) * 0.0225f)));
		WaveCopy->SetScalarParameterValue(TEXT("Strength"), FMath::Square(Left));
	}
}

void ABombBlast::Show()
{
	using namespace BombBlast;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (Camera == nullptr) return;
	const FVector Eye = Camera->GetCameraLocation() - Ground;
	const FQuat Looks = Camera->GetCameraRotation().Quaternion();
	const FVector Ahead = Looks.GetForwardVector(), Right = Looks.GetRightVector();
	const FTransform Nothing(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);

	struct FSeen { int32 Puff; float Depth, Size, Solid; FVector Way; };
	TArray<FSeen> Seen;
	Seen.Reserve(Air.Num());
	for (int32 i = 0; i < Air.Num(); ++i)
	{
		const FPuff& P = Air[i];
		if (P.Age <= 0.f) continue;
		const FVector To = P.At - Eye;
		const float Size = FMath::Lerp(P.Size, P.Grown, 1.f - FMath::Exp(-P.Age * P.Grow)), Depth = float(To.Size());
		if ((To | Ahead) < -Size) continue;
		Seen.Add(FSeen{ i, Depth, Size, P.Age < 0.6f * P.Life ? P.Peak : 0.f, To / FMath::Max(Depth, 1.f) });
	}
	Seen.Sort([](const FSeen& A, const FSeen& B) { return A.Depth < B.Depth; });
	// What two thick ones in front hide completely is not drawn: that saves most of the cost of standing close to it
	TArray<int32> Drawn, Thick;
	Drawn.Reserve(Seen.Num());
	for (int32 i = 0; i < Seen.Num(); ++i)
	{
		const FSeen& S = Seen[i];
		int32 Over = 0;
		for (const int32 k : Thick)
		{
			const FSeen& F = Seen[k];
			const float Room = 0.62f * F.Size / FMath::Max(F.Depth, 1.f) - S.Size / FMath::Max(S.Depth, 1.f);
			if (Room > 0.f && FVector::DistSquared(S.Way, F.Way) < FMath::Square(Room) && ++Over > 1) break;
		}
		if (Over > 1) continue;
		Drawn.Add(i);
		if (S.Solid > 0.85f && S.Size > 180.f && S.Depth > S.Size * 1.3f && Thick.Num() < 64) Thick.Add(i);
	}

	const int32 Now = Drawn.Num(), All = FMath::Max(Now, PuffsShown);
	TArray<FTransform> Places;
	Places.Init(Nothing, All);
	for (int32 n = 0; n < Now; ++n)
	{
		const FSeen& S = Seen[Drawn[Now - 1 - n]];   // from back to front
		const FPuff& P = Air[S.Puff];
		const bool bFlame = P.Kind == EPuff::Flame, bFire = P.Kind == EPuff::Fire, bSmoke = P.Kind == EPuff::Smoke;
		const float Share = P.Age / P.Life, Heat = P.HeatLife > 0.f ? FMath::Pow(FMath::Max(0.f, 1.f - P.Age / P.HeatLife), 0.75f) : 0.f;
		const FVector Across = bFlame ? FVector::CrossProduct(FVector::UpVector, S.Way) : Right.RotateAngleAxis(P.Roll, Ahead);
		Places[n] = FTransform(FRotationMatrix::MakeFromZX(-S.Way, Across).ToQuat(), P.At, FVector(S.Size * 0.02f, S.Size * (bFlame ? 0.04f : 0.02f), 1.f));
		const float In = FMath::Min(1.f, P.Age * (bFire ? 40.f : bSmoke ? 2.2f : 9.f));
		const float Gone = FMath::Clamp((Share - (bFire ? 0.30f : 0.22f)) / (bFire ? 0.70f : 0.78f), 0.f, 1.f);
		const float Numbers[PuffNumbers] = { P.Frame, bFlame ? 2.f : bSmoke || P.Kind == EPuff::Dust ? 1.f : 0.f, P.Tint.R, P.Tint.G, P.Tint.B, P.Peak * In * (bSmoke ? 1.f - 0.45f * Share : 1.f),
			Heat, Gone, P.Glow, FMath::Clamp(S.Size * 0.7f, 12.f, 260.f) };
		Puffs->SetCustomData(n, MakeArrayView(Numbers, PuffNumbers), false);
	}
	if (All > 0) Puffs->BatchUpdateInstancesTransforms(0, Places, false, true, true);
	PuffsShown = Now;

	// Sparks and embers, and first of all a glare that covers everything for a blink
	const float Blink = 30.f * FMath::Exp(-Age / 0.05f), After = 1.3f * FMath::Exp(-Age / 0.22f);
	const int32 Extra = After > 0.004f ? 1 : 0, Count = FMath::Min(Sparks.Num(), MostBits - 1) + Extra, AllBits = FMath::Max(Count, BitsShown);
	Places.Init(Nothing, AllBits);
	for (int32 n = 0; n < Count; ++n)
	{
		if (n < Extra)
		{
			const FVector At(0.f, 0.f, 160.f);
			Places[n] = FTransform(FRotationMatrix::MakeFromZX((Eye - At).GetSafeNormal(), Right).ToQuat(), At, FVector(4200.f * 0.02f));
			const float Numbers[BitNumbers] = { Blink + After, Blink * 0.68f + After * 0.36f, Blink * 0.36f + After * 0.07f, 2.f };
			Bits->SetCustomData(n, MakeArrayView(Numbers, BitNumbers), false);
			continue;
		}
		const FBit& S = Sparks[n - Extra];
		if (S.Age < 0.f) continue;
		const float Share = S.Age / S.Life;
		const FVector To = S.At - Eye, Way = To.GetSafeNormal();
		const float Wide = FMath::Max(S.Size, float(To.Size()) * 0.0009f), Twinkle = S.bStreak ? 1.f : 0.6f + 0.4f * FMath::Sin(S.Life * 40.f + Age * (5.f + S.Life * 3.f));
		// White hot, then orange, then a dull red
		const FLinearColor Colour = FMath::Lerp(FLinearColor(1.f, 0.62f, 0.26f), FLinearColor(1.f, 0.16f, 0.015f), FMath::Sqrt(Share)) * (S.Peak * (1.f - Share) * FMath::Min(1.f, S.Age * 12.f) * S.Size / Wide * Twinkle);
		const FVector Across = S.Speed - Way * (S.Speed | Way);
		const float Long = S.bStreak ? float(Across.Size()) * 0.024f : 0.f;
		Places[n] = FTransform(S.bStreak ? FRotationMatrix::MakeFromXZ(Across.GetSafeNormal(UE_SMALL_NUMBER, Right), -Way).ToQuat() : FRotationMatrix::MakeFromZX(-Way, Right).ToQuat(), S.At, FVector((Wide * 2.f + Long * 0.5f) * 0.02f, Wide * 0.04f, 1.f));
		const float Numbers[BitNumbers] = { Colour.R, Colour.G, Colour.B, S.bStreak ? 1.f : 0.f };
		Bits->SetCustomData(n, MakeArrayView(Numbers, BitNumbers), false);
	}
	if (AllBits > 0) Bits->BatchUpdateInstancesTransforms(0, Places, false, true, true);
	BitsShown = Count;

	if (Age > 9.f) return;   // the pieces lie there and are cold
	TArray<int32, TInlineAllocator<8>> Next;
	Next.Init(0, Chunks.Num());
	for (const FChunk& C : Flying)
	{
		const int32 n = Next[C.Mesh]++;
		if (n >= MostChunks) continue;
		Chunks[C.Mesh]->UpdateInstanceTransform(n, FTransform(C.Turn, C.At, FVector(C.Scale)), false, false, true);
		Chunks[C.Mesh]->SetCustomDataValue(n, 0, C.bBurns ? FMath::Exp(-Age * 0.45f) : 0.25f * FMath::Exp(-Age * 1.5f), false);
	}
	for (UInstancedStaticMeshComponent* Each : Chunks) Each->MarkRenderStateDirty();
}

// ---------------------------------------------------------------- what the camera goes through

void UBlastFeel::Begin(APlayerController* Player, const FVector& At)
{
	APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
	if (Camera == nullptr) return;
	UBlastFeel* Feel = Cast<UBlastFeel>(Camera->FindCameraModifierByClass(StaticClass()));
	if (Feel == nullptr) Feel = Cast<UBlastFeel>(Camera->AddNewCameraModifier(StaticClass()));
	if (Feel == nullptr) return;
	Feel->EnableModifier();
	const FVector Eye = Camera->GetCameraLocation(), To = At + FVector(0.f, 0.f, 200.f) - Eye;
	const float Away = float(To.Size());
	Feel->Age = 0.f;
	Feel->Seed = FMath::FRand() * 100.f;
	Feel->Hard = FMath::Clamp(1.f - FMath::Loge(FMath::Max(Away, 600.f) / 600.f) * 0.30f, 0.10f, 1.f);   // 6 m: all of it, 30 m: half, 100 m: 0.16
	Feel->Near = FMath::Clamp(1.f - (Away - 1500.f) / 4500.f, 0.f, 1.f);
	Feel->Delay = Away / 34300.f;
	// White for whoever looks there; a wall in between keeps most of it off
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BlastSeen), false);
	for (TActorIterator<AShooterCharacter> It(Player->GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
	const bool bOpen = !Player->GetWorld()->LineTraceTestByChannel(Eye, At + FVector(0.f, 0.f, 300.f), ECC_Visibility, Params);
	const float Facing = float(Camera->GetCameraRotation().Vector() | (To / FMath::Max(Away, 1.f)));
	Feel->Seen = FMath::GetMappedRangeValueClamped(FVector2f(-0.2f, 0.6f), FVector2f(0.25f, 1.f), Facing) * (bOpen ? 1.f : 0.3f) * FMath::Clamp(1.15f - Away / 9000.f, 0.25f, 1.f);
}

void UBlastFeel::ModifyCamera(float DeltaTime, FVector ViewLocation, FRotator ViewRotation, float FOV, FVector& NewViewLocation, FRotator& NewViewRotation, float& NewFOV)
{
	Super::ModifyCamera(DeltaTime, ViewLocation, ViewRotation, FOV, NewViewLocation, NewViewRotation, NewFOV);
	Age += DeltaTime;
	if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(CameraOwner))
	{
		// The ears close just after the bang, not on it
		const float Dull = 0.62f * Near * FMath::Clamp((Age - 0.5f) * 3.f, 0.f, 1.f) * FMath::Clamp(1.f - (Age - 1.6f) / 2.4f, 0.f, 1.f);
		if (Dull > 0.05f && !bDeaf) { bDeaf = true; Audio->PlayInterface(TEXT("SW_Flash_Ring"), 0.10f + 0.22f * Near); }
		if (bDeaf) Audio->SetDeaf(Dull);
	}
	if (Age > 4.5f) { bDeaf = false; DisableModifier(true); return; }
	const float T = Age - Delay;
	if (T < 0.f) return;
	auto Noise = [this, T](float Fast, float Which) { return FMath::PerlinNoise1D(T * Fast + Seed + Which * 31.7f) * 1.7f; };
	// A blow that throws the head back, a hard rattle, then the ground rolls on
	const float Blow = Hard * FMath::Min(1.f, T * 28.f) * FMath::Exp(-T * 6.5f), Rattle = Hard * FMath::Exp(-T * 2.7f), Rolls = Hard * FMath::Min(1.f, T * 3.f) * FMath::Exp(-T * 1.15f);
	const FRotator Off(3.4f * Blow + 1.5f * Rattle * Noise(17.f, 0.f) + 0.7f * Rolls * Noise(5.f, 1.f),
		1.5f * Rattle * Noise(15.f, 2.f) + 0.6f * Rolls * Noise(4.4f, 3.f),
		2.2f * Rattle * Noise(12.f, 4.f) + 1.1f * Rolls * Noise(3.8f, 5.f));
	NewViewRotation = (ViewRotation.Quaternion() * Off.Quaternion()).Rotator();
	NewViewLocation = ViewLocation + ViewRotation.RotateVector(FVector(-5.f * Blow, 3.f * Rattle * Noise(14.f, 6.f), 4.f * Rattle * Noise(16.f, 7.f)));
	NewFOV = FOV + (FOV > 60.f ? 7.f : 2.f) * Blow;
}

void UBlastFeel::ModifyPostProcess(float DeltaTime, float& PostProcessBlendWeight, FPostProcessSettings& PP)
{
	const float White = Seen * (FMath::Exp(-Age / 0.05f) + 0.22f * FMath::Exp(-Age / 0.20f)), Dizzy = Near * FMath::Exp(-Age / 0.9f);
	if (White < 0.004f && Dizzy < 0.01f) return;
	PostProcessBlendWeight = 1.f;
	PP.bOverride_ColorGain = PP.bOverride_ColorOffset = PP.bOverride_SceneFringeIntensity = PP.bOverride_VignetteIntensity = true;
	PP.ColorGain = FVector4(1.f + 4.f * White, 1.f + 3.6f * White, 1.f + 3.4f * White, 1.f);
	PP.ColorOffset = FVector4(1.f, 0.86f, 0.66f, 0.f) * (0.42f * White);
	PP.SceneFringeIntensity = 1.6f * Dizzy;
	PP.VignetteIntensity = 0.4f + 0.45f * Dizzy;
}
