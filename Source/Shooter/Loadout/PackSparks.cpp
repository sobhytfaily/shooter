#include "PackSparks.h"
#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace PackSparks
{
	constexpr int32 Most = 11000, Numbers = 5;          // red, green, blue, shape, one more for the shape
	constexpr double HalfLong = 33., HalfDeep = 12.;   // of the case; the camera looks along X, right is Y
	constexpr float Aperture = 1.7f;                   // of the lens, cm: how quickly things nearer and further away go soft
	constexpr float Shutter = 1.f / 45.f;

	/** What a bit goes through while it cools: at first nearly white, its colour, a deep one. First the warm light of the case, then by rarity */
	static const FLinearColor Ramp[6][3] = {
		{ { 1.f, 0.80f, 0.52f }, { 1.f, 0.46f, 0.12f }, { 0.75f, 0.12f, 0.01f } },
		{ { 1.f, 0.97f, 0.92f }, { 0.62f, 0.72f, 0.86f }, { 0.22f, 0.28f, 0.38f } },
		{ { 0.62f, 0.90f, 1.f }, { 0.08f, 0.42f, 1.f }, { 0.01f, 0.08f, 0.62f } },
		{ { 1.f, 0.72f, 1.f }, { 0.56f, 0.14f, 1.f }, { 0.20f, 0.02f, 0.62f } },
		{ { 1.f, 0.86f, 0.56f }, { 1.f, 0.52f, 0.09f }, { 0.80f, 0.16f, 0.01f } },
		{ { 1.f, 0.035f, 0.03f }, { 0.85f, 0.010f, 0.018f }, { 0.40f, 0.f, 0.010f } } };
	FLinearColor Tone(int32 Hue, float Cool)
	{
		const FLinearColor* Mine = Ramp[FMath::Clamp(Hue + 1, 0, 5)];
		return Cool < 0.4f ? FMath::Lerp(Mine[0], Mine[1], Cool / 0.4f) : FMath::Lerp(Mine[1], Mine[2], FMath::Min(1.f, (Cool - 0.4f) / 0.6f));
	}
	float R(float A, float B) { return FMath::FRandRange(A, B); }
	/** Many small ones, few big ones, like in nature */
	float Few(float Least, float Most_) { return FMath::Min(Most_, Least * FMath::Pow(FMath::Max(FMath::FRand(), 0.002f), -0.62f)); }
	/** 0..1: when it faces the lamp. Most of the time it does not */
	float Glance(float Phase) { const float C = FMath::Abs(FMath::Cos(Phase)); const float C4 = C * C * C * C, C16 = C4 * C4 * C4 * C4; return C16 * C16 * C4; }
}

APackSparks::APackSparks()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;   // the cards look at where the camera is now
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sheet(TEXT("/Engine/BasicShapes/Plane"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Look(TEXT("/Game/BluePrints/Weapon/Camos/Pack/M_Pack_Spark"));
	Cards = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Cards"));
	Cards->SetupAttachment(RootComponent);
	Cards->SetStaticMesh(Sheet.Object);
	Cards->SetMaterial(0, Look.Object);
	Cards->SetNumCustomDataFloats(PackSparks::Numbers);
	Cards->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Cards->bDisableCollision = true;
	Cards->SetCastShadow(false);
	Cards->SetCanEverAffectNavigation(false);
}

void APackSparks::BeginPlay()
{
	Super::BeginPlay();
	using namespace PackSparks;
	TArray<FTransform> None;
	None.Init(FTransform(FQuat::Identity, GetActorLocation(), FVector::ZeroVector), Most);
	Cards->AddInstances(None, false, true);
	Bits.Reserve(Most);
	// Dust is always in the air. Nobody sees it until there is light
	for (int32 i = 0; i < 260; ++i) Motes.Add({ FVector(R(-170.f, 110.f), R(-115.f, 115.f), R(-62.f, 62.f)), Few(0.5f, 7.f), FMath::FRand(), R(0.5f, 2.2f) });
}

// ---------------------------------------------------------------- what comes into the air

APackSparks::FBit& APackSparks::Add(EKind Kind, const FVector& At, const FVector& Speed, int32 Hue, float Peak, float Size, float Life)
{
	FBit& Bit = Bits.AddDefaulted_GetRef();
	Bit.Kind = Kind;
	Bit.At = At;
	Bit.Speed = Speed;
	Bit.Hue = Hue;
	Bit.Peak = Peak;
	Bit.Size = Size;
	Bit.Life = Life;
	Bit.Seed = FMath::FRand();
	return Bit;
}

APackSparks::FBit& APackSparks::Dust(const FVector& At, const FVector& Speed, int32 Hue, float Life, float Wild)
{
	using namespace PackSparks;
	FBit& Bit = Add(EKind::Grain, At, Speed, Hue, Few(1.6f, 26.f), R(0.07f, 0.17f), Life);
	Bit.Glitter = FMath::FRand() < 0.16f ? 0.f : 1.f;   // a few just glow
	if (Bit.Glitter == 0.f) Bit.Peak *= 0.45f;
	Bit.Spin = R(1.5f, 9.f);
	Bit.Drag = 3.2f;
	Bit.Fall = 5.f;
	Bit.Wild = Wild;
	return Bit;
}

FVector APackSparks::Seam(FVector& Way) const
{
	using namespace PackSparks;
	const double Side = FMath::FRand() < 0.6f ? -1. : 1.;
	FVector At;
	if (FMath::FRand() < 0.8f) { Way = FVector(Side, R(-0.5f, 0.5f), 0.); At = FVector(Side * HalfDeep, R(-HalfLong, HalfLong), 1.); }
	else { Way = FVector(R(-0.5f, 0.5f), Side, 0.); At = FVector(R(-HalfDeep, HalfDeep), Side * HalfLong, 1.); }
	if (!Case.IsValid()) return At;
	Way = Case->GetActorQuat().RotateVector(Way);
	return Case->GetActorTransform().TransformPositionNoScale(At) - GetActorLocation();
}

void APackSparks::Latch(float Side)
{
	using namespace PackSparks;
	const FVector At = FVector(-HalfDeep - 3., Side * 22., -1.);
	// Metal on metal: very many, very short, a few that fly far
	for (int32 i = 0; i < 220; ++i)
	{
		FBit& Bit = Add(EKind::Streak, At + FMath::VRand() * 0.6, FVector(R(-0.9f, 0.1f), R(-0.8f, 0.8f) + Side * 0.4f, R(-0.25f, 0.9f)).GetSafeNormal() * Few(28.f, 330.f), -1, Few(5.f, 50.f), R(0.022f, 0.045f), R(0.14f, 0.55f));
		Bit.Drag = R(1.6f, 3.4f);
		Bit.Fall = 420.f;
		Bit.Age = -R(0.f, 0.045f);
	}
	for (int32 i = 0; i < 60; ++i) Dust(At + FMath::VRand(), FMath::VRand() * R(8.f, 70.f), -1, R(0.6f, 1.6f), 5.f);
	Add(EKind::Flare, At + FVector(-3., 0., 0.), FVector::ZeroVector, -1, 2.6f, 26.f, 0.20f);
	Add(EKind::Haze, At, FVector(-5., Side * 5., 9.), -1, 0.10f, 9.f, 1.0f).Grow = 26.f;
}

void APackSparks::Beat(int32 Rarity, float Much)
{
	using namespace PackSparks;
	Leak += 0.35f + 0.65f * Much;
	// A thin breath of dust out of the gap, and it is pulled back in at once
	for (int32 i = 0; i < 70 + int32(170.f * Much); ++i)
	{
		FVector Way;
		const FVector At = Seam(Way);
		FBit& Bit = Dust(At, (Way + FVector(0., 0., R(-0.06f, 0.16f))) * (70.f + 95.f * Much) * R(0.25f, 1.f), Rarity, R(0.25f, 0.65f), 9.f);
		Bit.Drag = 5.f;
		Bit.Age = -R(0.f, 0.03f);
	}
	for (int32 i = 0; i < int32(34.f * Much); ++i)
	{
		FVector Way;
		const FVector At = Seam(Way);
		FBit& Bit = Add(EKind::Streak, At, (Way + FVector(0., 0., R(-0.05f, 0.4f))) * Few(30.f, 260.f), Rarity, Few(4.f, 26.f), R(0.018f, 0.036f), R(0.12f, 0.38f));
		Bit.Drag = 3.2f;
		Bit.Fall = 170.f;
	}
	Add(EKind::Flare, FVector(-14., 0., 0.), FVector::ZeroVector, Rarity, 0.25f + 0.45f * Much, 46.f + 18.f * Much, 0.22f);
}

void APackSparks::Rung(int32 Rarity)
{
	using namespace PackSparks;
	bBreath = false;
	WantLeak = 0.55f + 0.28f * Rarity;
	Leak = WantLeak + 0.9f;   // flares up with every step
	for (FBit& Bit : Bits) Bit.Life = FMath::Min(Bit.Life, FMath::Max(Bit.Age, 0.f) + R(0.10f, 0.32f));   // the colour before it goes
	// Dust leaves the gap all the way round as one front, slows down and drifts apart
	for (int32 i = 0; i < 420 + 260 * Rarity; ++i)
	{
		FVector Way;
		const FVector At = Seam(Way);
		FBit& Bit = Dust(At, (Way + FVector(0., 0., R(-0.10f, 0.26f))) * (165.f + 30.f * Rarity) * (1.08f - 0.85f * FMath::Square(FMath::FRand())), Rarity, R(0.45f, 1.3f), 13.f);
		Bit.Drag = 3.6f;
		Bit.Age = -R(0.f, 0.03f);
	}
	for (int32 i = 0; i < 90 + 60 * Rarity; ++i)
	{
		FVector Way;
		const FVector At = Seam(Way);
		FBit& Bit = Add(EKind::Streak, At, (Way + FVector(0., 0., R(-0.05f, 0.55f))) * Few(34.f, 420.f), Rarity, Few(5.f, 44.f), R(0.022f, 0.045f), R(0.16f, 0.6f));
		Bit.Drag = 2.8f;
		Bit.Fall = 170.f;
		Bit.Age = -R(0.f, 0.07f);
	}
	Add(EKind::Flare, FVector(-14., 0., 0.), FVector::ZeroVector, Rarity, 0.8f + 0.35f * Rarity, 62.f + 10.f * Rarity, 0.30f);
	for (int32 i = 0; i < 2; ++i) Add(EKind::Haze, FVector(R(10.f, 26.f), R(-26.f, 26.f), R(-4.f, 10.f)), FVector(0., R(-4.f, 4.f), 7.), Rarity, 0.05f + 0.02f * Rarity, R(24.f, 36.f), R(0.9f, 1.4f)).Grow = 30.f;
}

void APackSparks::Burst(int32 Rarity)
{
	using namespace PackSparks;
	Rarity = FMath::Clamp(Rarity, 0, 4);
	bBreath = false;
	bOpen = true;
	SinceBurst = 0.f;
	Bits.Reset();   // all of it was drawn in
	Leak = 3.2f;
	WantLeak = 0.f;
	static const int32 Grains[] = { 420, 900, 1800, 3000, 4200 }, Sparks[] = { 140, 260, 420, 700, 1000 }, Fogs[] = { 3, 4, 6, 8, 9 };
	auto Out = [](float Up) { FVector Way = FMath::VRand() * FVector(0.75, 1.25, 0.95); Way.Z += Up; return Way.GetSafeNormal(); };
	auto Mouth = [] { return FVector(R(-HalfDeep, HalfDeep) * 0.6, R(-HalfLong, HalfLong) * 0.8, R(0.f, 4.f)); };
	struct FPlume { FVector Way; float Wide, Far; };
	TArray<FPlume> Plumes;
	for (int32 i = 0; i < 9 + 5 * Rarity; ++i) Plumes.Add({ Out(0.35f), R(0.10f, 0.42f), R(150.f, 330.f + 90.f * Rarity) });
	for (int32 i = 0; i < Grains[Rarity]; ++i)
	{
		// Thrown out hard, stopped by the air, then carried by it. Most of it in plumes, as powder flies
		const FPlume& Plume = Plumes[FMath::RandRange(0, Plumes.Num() - 1)];
		const bool bLoose = FMath::FRand() < 0.28f;
		const float Along = FMath::Pow(FMath::FRand(), 0.75f);
		const FVector Way = bLoose ? Out(0.30f) : (Plume.Way + FMath::VRand() * (Plume.Wide * (0.25f + Along) * FMath::FRand())).GetSafeNormal();
		FBit& Bit = Dust(Mouth(), Way * (bLoose ? 30.f + 260.f * Along : 24.f + Plume.Far * Along), Rarity, R(0.9f, 2.0f) + 0.95f * Rarity * FMath::FRand(), R(9.f, 15.f));
		Bit.Drag = bLoose ? R(3.0f, 4.4f) : 3.3f;
		if (!bLoose) Bit.Peak *= Rarity > 3 ? 0.6f : 1.25f;   // so much red on one spot turns pink
	}
	for (int32 i = 0; i < Sparks[Rarity]; ++i)
	{
		FBit& Bit = Add(EKind::Streak, Mouth(), Out(0.42f) * FMath::Min(720.f, Few(120.f, 720.f)), Rarity, Rarity > 3 ? Few(4.f, 30.f) : Few(7.f, 60.f), R(0.024f, 0.055f), R(0.35f, 1.0f) + 0.14f * Rarity);
		Bit.Drag = R(2.0f, 3.6f);
		Bit.Fall = R(120.f, 240.f);
	}
	for (int32 i = 0; i < Fogs[Rarity]; ++i)
	{
		FBit& Bit = Add(EKind::Haze, Mouth() + FVector(20., 0., 0.), Out(0.3f) * R(14.f, 60.f), Rarity, (R(0.10f, 0.16f) + 0.03f * Rarity) * (Rarity > 3 ? 0.18f : 1.f), R(24.f, 40.f), R(1.2f, 2.2f) + 0.3f * Rarity);
		Bit.Grow = R(26.f, 46.f);
		Bit.Drag = 1.6f;
	}
	Add(EKind::Flare, FVector(-70., 0., 4.), FVector::ZeroVector, Rarity, Rarity > 3 ? 0.55f : 6.f + 2.4f * Rarity, 118.f + 14.f * Rarity, 0.62f + 0.06f * Rarity);
	// From both sides of the picture, winding round the gun, a trail of dust behind them
	const int32 Winding = Rarity >= 3 ? 4 : Rarity == 2 ? 2 : 0;
	for (int32 i = 0; i < Winding; ++i)
	{
		const float Side = i % 2 ? 1.f : -1.f;
		Comets.Add({ -0.16f - 0.13f * (i / 2), 1.25f + 0.2f * (i / 2), UE_PI * (i % 2) + 1.4f * (i / 2), 1.7f, Side * 112.f, -Side * 66.f, 27.f - 7.f * (i / 2), 15.f - 3.f * (i / 2), 0.f, Rarity, FVector::ZeroVector });
	}
}

void APackSparks::Rest(int32 Rarity)
{
	using namespace PackSparks;
	Resting = Rarity;
	WantLeak = Draws = 0.f;
	bBreath = false;
	Band.Reset();
	BandLit = 0.f;
	const int32 Many = Rarity >= 3 ? 2300 : Rarity == 2 ? 1100 : 0;
	for (int32 i = 0; i < Many; ++i)
	{
		// Thickest in the middle of the band, a little of it far out
		const float Off = (FMath::FRand() + FMath::FRand() + FMath::FRand() - 1.5f) / 1.5f;
		Band.Add({ R(0.f, UE_TWO_PI), 72.f + (Rarity >= 3 ? 17.f : 9.f) * Off, R(-1.f, 1.f) * R(0.f, 2.8f), Few(1.7f, 26.f), FMath::FRand(), R(1.2f, 5.f) });
	}
}

void APackSparks::Clear()
{
	Resting = INDEX_NONE;
	bBreath = bOpen = false;
	Draws = WantLeak = 0.f;
	Comets.Reset();
	for (FBit& Bit : Bits) if (Bit.Age < 0.f) Bit.Life = 0.f; else Bit.Life = FMath::Min(Bit.Life, Bit.Age + 0.35f);
}

// ---------------------------------------------------------------- how it moves

/** A stream without a source: what is carried by it is drawn out into threads and curls */
FVector APackSparks::Flow(const FVector& At) const
{
	const float T = Clock;
	const FVector P = At * 0.050, Q = FVector(At.Y, At.Z, At.X) * 0.13;
	const FVector Big(FMath::Sin(P.Z + 0.50f * T) + FMath::Cos(1.1 * P.Y - 0.30f * T), FMath::Sin(0.9 * P.X - 0.40f * T) + FMath::Cos(1.05 * P.Z + 0.25f * T), FMath::Sin(P.Y + 0.45f * T) + FMath::Cos(1.1 * P.X - 0.35f * T));
	const FVector Small(FMath::Sin(Q.Z - 0.8f * T) + FMath::Cos(Q.Y + 0.6f * T), FMath::Sin(Q.X + 0.7f * T) + FMath::Cos(Q.Z - 0.5f * T), FMath::Sin(Q.Y - 0.6f * T) + FMath::Cos(Q.X + 0.9f * T));
	return Big + Small * 0.45;
}

void APackSparks::Move(FBit& Bit, float Dt) const
{
	const bool bWaits = Bit.Age < 0.f;
	Bit.Age += Dt;
	if (bWaits) return;
	if (Bit.bIn || (bBreath && Bit.Kind <= EKind::Streak))
	{
		// Round and in, faster and faster, gone where the light is
		const FVector To = FVector(0., 0., 1.) - Bit.At;
		const double Far = FMath::Max(To.Size(), 1.);
		const float Pull = Bit.bIn ? 110.f + 430.f * Draws : 1900.f;
		Bit.Speed += (To / Far + FVector(-To.Z * 0.2, -To.Z, To.Y).GetSafeNormal() * 0.42) * (Pull * Dt);
		Bit.Speed *= FMath::Exp(-Dt * (Bit.bIn ? 1.2f : 4.f));
		if (Far < 11. && (Bit.Speed | To) > 0.) Bit.Life = 0.f;
	}
	else
	{
		Bit.Speed.Z -= Bit.Fall * Dt;
		Bit.Speed *= FMath::Exp(-Dt * Bit.Drag);
	}
	Bit.At += (Bit.Wild > 0.f ? Bit.Speed + Flow(Bit.At) * (Bit.Wild * FMath::Min(1.f, Bit.Age * 1.6f)) : Bit.Speed) * Dt;
	Bit.Size += Bit.Grow * Dt * FMath::Exp(-1.6f * Bit.Age / Bit.Life);
}

void APackSparks::Fly(FComet& Comet, float Dt)
{
	using namespace PackSparks;
	auto Where = [&](float S)
	{
		const float Angle = Comet.Phase + Comet.Turns * UE_TWO_PI * S, Wide = 1.f - 0.30f * S;
		return FVector(FMath::Cos(Angle) * Comet.Wide * Wide, FMath::Lerp(Comet.From, Comet.To, S), FMath::Sin(Angle) * Comet.High * Wide + 2.f);
	};
	const bool bFirst = Comet.Age <= 0.f;
	Comet.Age += Dt;
	if (Comet.Age <= 0.f) return;
	const float S = FMath::Min(1.f, Comet.Age / Comet.Life), Strong = FMath::Min(1.f, 2.4f * FMath::Sin(S * UE_PI));
	const FVector Now = Where(S);
	if (bFirst) Comet.Was = Now;
	const FVector Went = Now - Comet.Was, Speed = Went / FMath::Max(Dt, 0.001f);
	Comet.Owed += (Comet.Hue == 3 ? 1150.f : 1500.f) * Strong * Dt;
	const int32 Many = FMath::FloorToInt(Comet.Owed);
	Comet.Owed -= Many;
	for (int32 i = 0; i < Many; ++i)
	{
		const float Share = FMath::FRand();
		FBit& Bit = Dust(Comet.Was + Went * Share + FMath::VRand() * 0.7, Speed * R(0.03f, 0.22f) + FMath::VRand() * Few(1.2f, 16.f), Comet.Hue, R(0.5f, 1.3f) + (FMath::FRand() < 0.25f ? 1.4f : 0.f), 7.f);
		Bit.Drag = 2.2f;
		Bit.Peak *= 1.9f;
		Bit.Age = Dt * (1.f - Share);
	}
	Comet.Was = Now;
}

void APackSparks::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace PackSparks;
	const float Real = FMath::Min(DeltaTime, 0.033f);
	// After the bang time nearly stands still: everything hangs there, and then it goes on
	SinceBurst += Real;
	const float Dt = Real * (1.f - 0.80f * FMath::SmoothStep(0.07f, 0.17f, SinceBurst) * (1.f - FMath::SmoothStep(0.46f, 1.05f, SinceBurst)));
	Clock += Dt;
	Leak += (WantLeak - Leak) * (1.f - FMath::Exp(-Real * (bOpen ? 5.5f : bBreath ? 16.f : 6.f)));
	Lit += (LitPower - Lit) * (1.f - FMath::Exp(-Real * 8.f));

	if (Draws > 0.02f)
	{
		OwedIn += (90.f + 1100.f * Draws * Draws) * Dt;
		for (; OwedIn >= 1.f; OwedIn -= 1.f)
		{
			const FVector Way = (FMath::VRand() * FVector(0.9, 1.35, 0.95)).GetSafeNormal();
			FBit& Bit = Add(FMath::FRand() < 0.25f ? EKind::Streak : EKind::Grain, Way * R(40.f, 100.f), FVector(0., -Way.Z, Way.Y) * R(8.f, 46.f), DrawHue, Few(1.6f + 2.2f * Draws, 24.f), R(0.022f, 0.06f), 1.5f);
			Bit.Glitter = FMath::FRand() < 0.5f ? 1.f : 0.f;
			Bit.Spin = R(2.f, 9.f);
			Bit.bIn = true;
		}
	}
	if (Resting >= 0)
	{
		// Fine dust comes down through the light
		static const float Air[] = { 5.f, 16.f, 34.f, 70.f, 90.f }, Fog[] = { 0.f, 0.35f, 0.6f, 0.9f, 0.9f };
		OwedAir += Air[Resting] * Dt;
		for (; OwedAir >= 1.f; OwedAir -= 1.f)
		{
			FBit& Bit = Dust(FVector(R(-150.f, 95.f), R(-112.f, 112.f), R(-10.f, 66.f)), FVector(0., 0., -R(3.f, 11.f)), Resting, R(3.f, 6.5f), 3.6f);
			Bit.Drag = 0.f;
			Bit.Fall = 0.f;
			Bit.Peak *= 0.8f;
		}
		OwedFog += Fog[Resting] * Dt;
		for (; OwedFog >= 1.f; OwedFog -= 1.f) Add(EKind::Haze, FVector(R(30.f, 70.f), R(-60.f, 60.f), R(-26.f, 22.f)), FVector(0., R(-3.f, 3.f), R(0.f, 3.f)), Resting, 0.035f + 0.008f * Resting, R(34.f, 52.f), R(3.5f, 5.5f)).Grow = 5.f;
	}
	BandLit = Resting >= 0 ? FMath::Min(1.f, BandLit + Real * (SinceBurst > 0.9f ? 0.55f : 0.f)) : FMath::Max(0.f, BandLit - Real * 3.f);

	for (int32 i = Comets.Num() - 1; i >= 0; --i)
	{
		Fly(Comets[i], Dt);
		if (Comets[i].Age >= Comets[i].Life) Comets.RemoveAtSwap(i, EAllowShrinking::No);
	}
	ParallelFor(TEXT("PackSparks"), Bits.Num(), 256, [&](int32 i) { Move(Bits[i], Dt); });
	Bits.RemoveAllSwap([](const FBit& Bit) { return Bit.Age >= Bit.Life; }, EAllowShrinking::No);
	const FVector Suck = bBreath || Draws > 0.02f ? FVector(1.) : FVector::ZeroVector;
	for (FMote& Mote : Motes)
	{
		Mote.At += (Flow(Mote.At) * 1.6 - Mote.At * Suck * (bBreath ? 0.8 : 0.25 * Draws)) * Dt;
		// Out on one side, in on the other
		static const FVector Low(-170., -115., -62.), High(110., 115., 62.);
		for (int32 k = 0; k < 3; ++k) if (Mote.At[k] < Low[k]) Mote.At[k] += High[k] - Low[k]; else if (Mote.At[k] > High[k]) Mote.At[k] -= High[k] - Low[k];
	}
	Show();
}

// ---------------------------------------------------------------- the picture

APackSparks::FCard APackSparks::Point(const FVector& Place, const FLinearColor& Tone, float Size, const FView& View)
{
	const FVector At = Place * View.Near;
	Size *= View.Near;
	const FVector ToEye = View.Eye - At;
	const float Depth = FMath::Max(1.f, float(-(ToEye | View.Front)));
	const float Blur = PackSparks::Aperture * View.Near * FMath::Abs(Depth - View.Focus) / View.Focus, Least = 0.75f * View.Pixel * Depth;
	const float Wide = FMath::Sqrt(Size * Size + Blur * Blur + Least * Least);
	// The same light on a bigger disc. Right before the lens there is nothing
	const FLinearColor Now = Tone * (FMath::Pow(Size / Wide, 1.35f) * FMath::Clamp((Depth / View.Focus - 0.5f) * 5.f, 0.f, 1.f));
	FCard Card;
	Card.At = FTransform(FRotationMatrix::MakeFromZX(ToEye, View.Up).ToQuat(), At, FVector(Wide * 2.2 * 0.02));
	const float Soft = FMath::Clamp((Blur / Wide - 0.55f) * 2.6f, 0.f, 1.f);
	Card.Numbers[0] = Now.R; Card.Numbers[1] = Now.G; Card.Numbers[2] = Now.B; Card.Numbers[3] = 0.f; Card.Numbers[4] = Soft;
	return Card;
}

APackSparks::FCard APackSparks::Card(const FBit& Bit, const FView& View) const
{
	using namespace PackSparks;
	const float Share = FMath::Clamp(Bit.Age / Bit.Life, 0.f, 1.f);
	FLinearColor Colour = Tone(Bit.Hue, Bit.bIn ? 0.45f - 0.45f * FMath::Min(1.f, 26.f / float(Bit.At.Size() + 1.)) : Share) * Bit.Peak;
	if (Bit.Kind == EKind::Grain)
	{
		// The light that sweeps through the glitter now and then
		const float Sweep = Resting >= 2 ? FMath::Exp(-FMath::Square((float(Bit.At.Y + 0.5 * Bit.At.Z) - (FMath::Fmod(Clock * 62.f, 420.f) - 150.f)) / 13.f)) : 0.f;
		const float Shine = Bit.Glitter > 0.f ? 0.075f + 1.5f * Glance(Bit.Seed * 90.f + Bit.Age * Bit.Spin) + 0.45f * Sweep : 0.6f;
		return Point(Bit.At, Colour * (Shine * FMath::Min(1.f, Bit.Age * 9.f) * FMath::Min(1.f, (1.f - Share) * 2.6f)), Bit.Size, View);
	}
	const FVector At = Bit.At * View.Near, Speed = Bit.Speed * View.Near, ToEye = (View.Eye - At).GetSafeNormal();
	const float Big = Bit.Size * View.Near;
	FQuat Turn = FRotationMatrix::MakeFromZX(ToEye, FVector::CrossProduct(View.Front, View.Up)).ToQuat();   // X of the card across the screen
	FVector Size(Big * 0.02, Big * 0.02, 1.);
	float More = Bit.Seed;
	if (Bit.Kind == EKind::Streak)
	{
		// As long as it moves while the shutter is open
		const FVector Way = Speed.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), Seen = Way - ToEye * (Way | ToEye);
		const float Depth = float((At - View.Eye) | View.Front), Blur = Aperture * View.Near * FMath::Abs(Depth - View.Focus) / View.Focus, Least = 0.75f * View.Pixel * Depth;
		const float Wide = FMath::Sqrt(Big * Big + 0.5f * Blur * Blur + Least * Least), Long = float(Speed.Size() * Seen.Size()) * Shutter;
		Turn = FRotationMatrix::MakeFromXZ(Seen.GetSafeNormal(UE_SMALL_NUMBER, View.Up), ToEye).ToQuat();
		Size = FVector((Wide * 2.2f + Long * 0.5f) * 0.02, Wide * 2.2 * 0.02, 1.);
		Colour *= FMath::Pow(Big / Wide, 1.1f) / (1.f + Long / (Wide * 16.f)) * FMath::Min(1.f, (1.f - Share) * 1.6f) * (Bit.bIn || Bit.Age < 0.1f ? 1.f : FMath::Clamp(float(Bit.Speed.Size()) / 95.f - 0.25f, 0.f, 1.f)) * (Bit.bIn ? FMath::Min(1.f, Bit.Age * 5.f) : 1.f);
	}
	else if (Bit.Kind == EKind::Haze) Colour *= FMath::Min(1.f, Share * 5.f) * FMath::Square(1.f - Share);
	else   // Flare
	{
		Colour *= FMath::Exp(-4.2f * Share) * (1.f - Share);
		More = 1.f;   // with the long line of light
	}
	return { FTransform(Turn, At, Size), { Colour.R, Colour.G, Colour.B, float(Bit.Kind), More } };
}

void APackSparks::Show()
{
	using namespace PackSparks;
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (Camera == nullptr) return;
	const FVector Middle = GetActorLocation();
	const FQuat Looks = Camera->GetCameraRotation().Quaternion();
	FView View{ Camera->GetCameraLocation() - Middle, Looks.GetForwardVector(), Looks.GetUpVector(), 400.f, 0.f, 1.f };
	View.Focus = FMath::Max(50.f, float(-(View.Eye | View.Front)));
	View.Near = FMath::Clamp(View.Focus / 435.f, 0.4f, 1.2f);   // the camera goes closer to a pistol: all of it gets as much smaller, and looks the same with every gun
	FVector2D Screen(1920., 1080.);
	if (const UGameViewportClient* Viewport = GetWorld()->GetGameViewport()) Viewport->GetViewportSize(Screen);
	View.Pixel = 2.f * FMath::Tan(FMath::DegreesToRadians(12.f)) / FMath::Max(1.f, float(Screen.Y));   // the lens of the stage: 24 degrees high

	// The light that comes through the gap
	Drawn.Reset();
	const FTransform Place = Case.IsValid() ? FTransform(Case->GetActorQuat(), Case->GetActorLocation() - Middle) : FTransform::Identity;
	if (Leak > 0.01f) for (int32 i = 0; i < 30; ++i)
	{
		const float Seed = FMath::Frac(i * 0.618034f + 0.13f), Other = FMath::Frac(i * 0.754878f + 0.41f);
		const float Alive = 0.35f + 0.65f * FMath::Square(0.5f + 0.5f * FMath::Sin(Clock * (0.7f + Seed) + i * 2.4f));
		FVector At, Way;
		if (bOpen) { At = FVector((Other - 0.5f) * 10., (Seed - 0.5f) * 58., 2.); Way = FVector(0.15, (Seed - 0.5f) * 1.5f, 1.); }
		else
		{
			const float Along = (Seed - 0.5f) * 1.96f;   // most of them out of the long side, some past the ends
			At = FVector(-HalfDeep, Along * HalfLong, 1.);
			Way = FVector(-0.25, Along * 0.95f + 0.16f * FMath::Sin(Clock * 0.31f + i), (i % 2 ? 1. : -1.) * (0.5f + 0.4f * Other));
		}
		At = Place.TransformPositionNoScale(At);
		const FVector ToEye = (View.Eye - At).GetSafeNormal();
		Way = Place.TransformVectorNoScale(Way);
		Way = (Way - ToEye * (Way | ToEye)).GetSafeNormal();
		const float Long = (26.f + 34.f * Other) * (0.55f + 0.45f * FMath::Min(Leak, 2.2f)), Wide = 2.4f + 5.f * FMath::Frac(i * 0.41f);
		const FLinearColor Colour = LitTone * (0.050f * Leak * Alive);
		Drawn.Add({ FTransform(FRotationMatrix::MakeFromXZ(Way, ToEye).ToQuat(), At + Way * (Long * 0.5), FVector(Long * 0.01, Wide * 0.02, 1.)), { Colour.R, Colour.G, Colour.B, float(EKind::Shaft), Seed } });
	}

	// The heads of what winds round the gun
	for (const FComet& Comet : Comets) if (Comet.Age > 0.f)
	{
		const FLinearColor Colour = Tone(Comet.Hue, 0.1f) * (0.75f * FMath::Min(1.f, 2.4f * FMath::Sin(FMath::Min(1.f, Comet.Age / Comet.Life) * UE_PI)));
		Drawn.Add({ FTransform(FRotationMatrix::MakeFromZX(View.Eye - Comet.Was * View.Near, View.Up).ToQuat(), Comet.Was * View.Near, FVector(8. * 0.02 * View.Near)), { Colour.R, Colour.G, Colour.B, float(EKind::Flare), 0.f } });
	}

	const int32 First = Drawn.Num();
	const int32 Rounds = BandLit > 0.f ? Band.Num() : 0;
	const int32 Loose = FMath::Min(Bits.Num(), Most - First - Motes.Num() - Rounds);
	Drawn.SetNum(First + Motes.Num() + Rounds + Loose, EAllowShrinking::No);
	// Dust in the room: as bright as the light that reaches it
	const float Reach = Resting >= 0 ? 0.030f : 0.040f * Lit;
	for (int32 i = 0; i < Motes.Num(); ++i)
	{
		const FMote& Mote = Motes[i];
		const float Close = 1.f / (1.f + float((Mote.At * FVector(0.7, 0.8, 1.)).SizeSquared()) / 900.f);
		Drawn[First + i] = Point(Mote.At, LitTone * (Mote.Peak * Reach * (0.25f + 0.75f * Close) * (0.5f + 2.f * Glance(Mote.Seed * 90.f + Clock * Mote.Spin * 0.5f))), 0.12f, View);
	}
	// The band: it leans, and a brighter stretch runs round in it
	const FQuat Lean = FQuat(FVector::XAxisVector, FMath::DegreesToRadians(-9.f + 2.f * FMath::Sin(Clock * 0.21f))) * FQuat(FVector::YAxisVector, FMath::DegreesToRadians(-11.f));
	const float Run = SinceBurst * 0.42f, Come = FMath::SmoothStep(0.f, 1.f, BandLit);
	ParallelFor(TEXT("PackBand"), Rounds, 256, [&](int32 i)
	{
		const FRound& Each = Band[i];
		const float Angle = Each.Angle + Run * FMath::Pow(72.f / Each.Far, 1.5f) + (1.f - Come) * 1.2f, Rise = Each.Off + 1.3f * FMath::Sin(Angle * 3.f + Clock * 0.6f);
		const FVector At = Lean.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * (Each.Far * (1.25f - 0.25f * Come)) + FVector(0., 0., Rise));
		const float Bright = 0.62f + 1.4f * FMath::Pow(0.5f + 0.5f * FMath::Cos(Angle - Run * 2.3f), 5.f);
		Drawn[First + Motes.Num() + i] = Point(At, Tone(FMath::Max(Resting, 2), 0.18f + 0.40f * Each.Seed) * (Each.Peak * Come * Bright * (0.12f + 1.0f * Glance(Each.Seed * 90.f + Clock * Each.Pace))), 0.17f, View);
	});
	const int32 Then = First + Motes.Num() + Rounds;
	ParallelFor(TEXT("PackBits"), Loose, 256, [&](int32 i)
	{
		if (Bits[i].Age < 0.f) Drawn[Then + i] = { FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), { 0.f, 0.f, 0.f, 0.f, 0.f } };
		else Drawn[Then + i] = Card(Bits[i], View);
	});

	const int32 Now = Drawn.Num(), All = FMath::Max(Now, Shown);
	if (All == 0) return;
	TArray<FTransform> Places;
	Places.SetNumUninitialized(All);
	for (int32 i = 0; i < All; ++i)
	{
		Places[i] = i < Now ? Drawn[i].At : FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
		Places[i].AddToTranslation(Middle);
		if (i < Now) Cards->SetCustomData(i, MakeArrayView(Drawn[i].Numbers, Numbers), false);
	}
	Cards->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	Shown = Now;
}
