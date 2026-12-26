#include "PackCase.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APackCase::APackCase()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(TEXT("/Game/BluePrints/Weapon/Camos/Pack/SM_Pack_Case"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LidMesh(TEXT("/Game/BluePrints/Weapon/Camos/Pack/SM_Pack_Lid"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> LatchMesh(TEXT("/Game/BluePrints/Weapon/Camos/Pack/SM_Pack_Latch"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Behind(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Wall"));
	WallLook = Behind.Object;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Dark(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Solid")), Metal(TEXT("/Game/BluePrints/Weapon/Camos/Pack/MI_Pack_Metal"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bronze(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Bronze")), Steel(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Damascus")), Brass(TEXT("/Game/BluePrints/Weapon/Camos/Pack/MI_Pack_Brass"));
	Looks = { Dark.Object, Metal.Object, Bronze.Object, Brass.Object, Steel.Object, Brass.Object };
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cloth(TEXT("/Game/BluePrints/Weapon/Camos/Pack/SM_Pack_Lining"));
	auto Add = [this](const TCHAR* Name, UStaticMesh* Mesh, const FVector& At)
	{
		UStaticMeshComponent* Each = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Each->SetupAttachment(RootComponent);
		Each->SetStaticMesh(Mesh);
		Each->SetRelativeLocation(At);
		Each->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Each->SetLightingChannels(false, true, false);
		return Each;
	};
	Body = Add(TEXT("Body"), BodyMesh.Object, FVector::ZeroVector);
	Lining = Add(TEXT("Lining"), Cloth.Object, FVector::ZeroVector);
	Lining->SetVisibility(false);
	Lid = Add(TEXT("Lid"), LidMesh.Object, FVector(13., 0., 1.1));
	for (int32 i = 0; i < 2; ++i) Latches.Add(Add(i ? TEXT("LatchRight") : TEXT("LatchLeft"), LatchMesh.Object, FVector(-13.4, i ? 22. : -22., -2.6)));
	Inside = CreateDefaultSubobject<UPointLightComponent>(TEXT("Inside"));
	Inside->SetupAttachment(RootComponent);
	Inside->SetRelativeLocation(FVector(-2., 0., 6.));
	Inside->SetIntensityUnits(ELightUnits::Candelas);
	Inside->SetAttenuationRadius(160.f);
	Inside->SetSourceRadius(6.f);
	Inside->SetCastShadows(false);
	Inside->SetIntensity(0.f);
	Inside->SetLightingChannels(false, true, false);
}

void APackCase::BeginPlay()
{
	Super::BeginPlay();
	Home = GetActorLocation();
	Wall = UMaterialInstanceDynamic::Create(WallLook, this);
	Shine = UMaterialInstanceDynamic::Create(Body->GetMaterial(2), this);
	for (UStaticMeshComponent* Each : { Body.Get(), Lid.Get(), Latches[0].Get(), Latches[1].Get() }) Each->SetMaterial(2, Shine);
}

void APackCase::SetGrade(int32 New, float Way)
{
	New = FMath::Clamp(New, 0, Looks.Num() / 2 - 1);
	if (New == Grade) return;
	Grade = New;
	SpinWay = Way;
	Spin = Way == 0.f ? 1.f : 0.f;
	if (Way == 0.f) Dress();
}

void APackCase::Dress()
{
	for (UStaticMeshComponent* Each : { Body.Get(), Lid.Get(), Latches[0].Get(), Latches[1].Get() }) for (int32 i = 0; i < 2; ++i) Each->SetMaterial(i, Looks[Grade * 2 + i]);
}

void APackCase::Close()
{
	bBurst = bDrop = bFeed = bShut = false;
	Tip = 0.f;
	Charge = Kicked = Sunk = 0.f;
	Lift = Flip[0] = Flip[1] = Hop = FSpring();
	Loose = 0;
	Power = 0.f;
	SetActorHiddenInGame(false);
}

void APackCase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Dt = FMath::Min(DeltaTime, 0.033f);
	Clock += Dt;
	Kicked *= FMath::Exp(-Dt * 7.f);
	Sunk = bDrop ? Sunk + Dt / 0.55f : 0.f;
	if (Sunk > 1.f) SetActorHiddenInGame(true);

	// The latches give way one after the other, the lid begins to rattle
	const float Give[2] = { 0.42f, 0.76f };
	int32 Now = 0;
	for (int32 i = 0; i < 2; ++i)
	{
		const bool bOpen = bBurst || bFeed || Lift.At > 5.f * (Charge <= 0.f) + 500.f * (Charge > 0.f) || Charge > Give[i];
		Now += bOpen;
		Flip[i].Go(bOpen ? 1.f : 0.f, 420.f, 17.f, Dt);
		Latches[i]->SetRelativeRotation(FRotator(118.f * FMath::Max(Flip[i].At, 0.f), 0.f, 0.f));
	}
	if (Now > Loose) Kicked = FMath::Max(Kicked, 0.45f);
	Loose = Now;
	const float Rattle = bBurst ? 0.f : FMath::Square(FMath::Clamp((Charge - 0.42f) / 0.58f, 0.f, 1.f));
	const float Before = Lift.At;
	if (!bBurst && Charge <= 0.f && (bFeed || Lift.At > 0.5f))
	{
		Lift.Go(bFeed ? 104.f : -14.f, bFeed ? 120.f : 95.f, bFeed ? 15.f : 7.f, Dt);
		if (!bFeed && Lift.At <= 0.5f && Before > 0.5f) { Lift = FSpring(); bShut = true; }
	}
	else Lift.Go(bBurst ? 112.f : Rattle * (3.2f + 4.2f * Strained + (2.4f + 2.2f * Strained) * FMath::PerlinNoise1D(Clock * (23.f + 9.f * Strained))) + Kicked * (3.f + 15.f * Strained) * (Loose == 2), bBurst ? 150.f : 700.f, bBurst ? 11.f : 34.f, Dt);
	Lid->SetRelativeRotation(FRotator(-FMath::Max(Lift.At, 0.f), 0.f, 0.f));

	Tone = FMath::Lerp(Tone, WantTone, 1.f - FMath::Exp(-Dt * 16.f));
	Power += (WantPower - Power) * (1.f - FMath::Exp(-Dt * 12.f));
	Tip = FMath::FInterpTo(Tip, bFeed ? 1.f : 0.f, Dt, bFeed ? 7.f : 5.f);
	Aside = FMath::FInterpTo(Aside, bAside ? 1.f : 0.f, Dt, bAside ? 9.f : 6.f);
	const float Lit = Power * (1.f + 1.4f * Kicked) * (1.f + 0.10f * FMath::PerlinNoise1D(Clock * 9.f) * Charge);
	Shine->SetVectorParameterValue(TEXT("Tone"), Tone);
	Shine->SetScalarParameterValue(TEXT("Power"), Lit);
	Wall->SetVectorParameterValue(TEXT("Tone"), Tone);
	Inside->SetLightColor(Tone);
	Lining->SetVisibility(!bBurst && Charge <= 0.f && (bFeed || Lift.At > 0.2f));
	Inside->SetIntensity((Lit * (bBurst ? 9.f : 0.5f) + 1.3f * Tip) * FMath::Max(0.f, 1.f - Sunk));

	Hop.Go(0.f, 190.f, 9.f, Dt);
	if (Spin < 1.f)   // the other one is there while it is turning fastest
	{
		const float Was = Spin;
		Spin = FMath::Min(1.f, Spin + Dt / 0.62f);
		if (Was < 0.5f && Spin >= 0.5f) { Dress(); Kicked = FMath::Max(Kicked, 0.35f); }
	}
	const float Round = Spin < 1.f ? 360.f * SpinWay * FMath::InterpEaseInOut(0.f, 1.f, Spin, 2.2f) : 0.f;

	// It hangs in the air and turns a little; pressed it stands still and trembles
	const float Free = (1.f - FMath::Clamp(Charge * 2.f, 0.f, 1.f)) * (1.f - Tip), Shiver = Charge * Charge * 0.55f + Kicked * (0.9f + 0.7f * Strained) + 0.5f * Strained;
	const FVector Off = FVector(0., FMath::PerlinNoise1D(Clock * 29.f), FMath::PerlinNoise1D(Clock * 33.f + 9.f)) * Shiver
		+ FVector(0., 0., FMath::Sin(Clock * 0.9f) * 0.7f * Free - 95.f * Sunk * Sunk - 85.f * Aside + 1.5f * Tip + Hop.At + 3.f * FMath::Sin(Spin * UE_PI));
	const float Yaw = 4.f * FMath::Sin(Clock * 0.45f) * Free + Round, Lean = 17.f + 15.f * Tip + 5.f * Charge + FMath::PerlinNoise1D(Clock * 25.f + 3.f) * Shiver * 1.6f;
	const FQuat Turn = FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Lean)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Yaw))
		* FQuat(FVector::XAxisVector, FMath::DegreesToRadians(FMath::PerlinNoise1D(Clock * 27.f + 71.f) * Shiver * 1.8f));
	SetActorLocationAndRotation(Home + Off, Turn);
}
