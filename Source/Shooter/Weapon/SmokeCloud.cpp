#include "SmokeCloud.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "UObject/UObjectIterator.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** As much gas as a cloud of about 3.6 m to each side in the open; in a corridor the same amount reaches further */
	constexpr int32 GasCells = 1800;
	/** What height costs the gas. Little up to a head's height, so the sides are steep and nobody looks out of the rim; then more and more */
	float SmokeRise(float Up) { return Up > 0.f ? Up * (0.2f + 0.07f * FMath::Square(Up * 0.01f)) : Up * (0.3f - 0.0035f * FMath::Cube(Up * 0.01f)); }
	// Down it goes easily: over an edge it pours to the ground and spreads there. Below 5 m it has thinned out, so without any ground it ends in lumps, not in a flat cut
	/** How fast that grows with the height */
	float SmokeRiseSlope(float Up) { return Up > 0.f ? 0.2f + 0.21f * FMath::Square(Up * 0.01f) : 0.3f - 0.014f * FMath::Cube(Up * 0.01f); }
	/** It does not get equally far to all sides: big soft bulges, others at every place, but the same on every machine. Hardly any change from feet to head */
	float SmokeBulge(const FVector& P) { return 1.f + FMath::Clamp(FMath::PerlinNoise3D(FVector(P.X / 230.0, P.Y / 230.0, P.Z / 420.0)) * 0.34f, -0.17f, 0.2f); }
	constexpr float Soft = 100.f;         // from the edge of the gas to where it is full
	constexpr float NoGas = -1.f;         // Field of a cell far from the gas
	constexpr float SmokeBefore = 4.2f;   // thickness in the look before 2026-12-22

	// Weakening of light per metre of full smoke, by the distance from the eye. A haze close by, so whoever stands in it sees his hands and
	// about a metre of ground, and evenly so; further on a wall, or people a hand's breadth inside the cloud show. The material gets these numbers
	constexpr float SmokeHaze = 0.8f, SmokeWall = 24.f, SmokeHazeEnd = 70.f, SmokeWallStart = 225.f;
	constexpr float SmokeHazeBody = 0.3f;      // the haze in the third person: there are three metres between the camera and the body
	float SmokePerCm(float FromEye) { return FMath::Lerp(SmokeHaze, SmokeWall, FMath::SmoothStep(SmokeHazeEnd, SmokeWallStart, FromEye)) * 0.01f; }

	// The solid core begins this far behind the edge: about half a metre behind the first thick smoke, so it never shows
	constexpr float SmokeCoreBehind = Soft * 0.95f;
	constexpr float SmokeCoreFree = 200.f;     // none of it closer to the eye than this: there the haze still lets something through
	constexpr int32 SmokeCoreNumbers = 4;      // for each block: way of the gas, middle x y z

	/** Walls, not people or guns */
	bool Blocked(const UWorld* World, const FVector& A, const FVector& B)
	{
		static const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Smoke), true);
		return World->LineTraceTestByObjectType(A, B, Solid, Params);
	}
	/** The same, and which share of the way the wall stands at */
	bool SmokeBlockedAt(const UWorld* World, const FVector& A, const FVector& B, float& Share)
	{
		static const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Smoke), true);
		FHitResult Hit;
		if (!World->LineTraceSingleByObjectType(Hit, A, B, Solid, Params)) return false;
		Share = Hit.Time;
		return true;
	}
	/** The six neighbours; side ^ 1 is the opposite one */
	const FIntVector SixWays[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
	struct FNearest { bool operator()(const TPair<float, int32>& A, const TPair<float, int32>& B) const { return A.Key < B.Key; } };
}

ASmokeCloud::ASmokeCloud()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	Box = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Box"));
	RootComponent = Box;
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Box->SetCanEverAffectNavigation(false);
	Box->SetCastShadow(false);
	Box->bReceivesDecals = false;
	Box->SetTranslucentSortPriority(5);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Mat(TEXT("/Game/FX/Granades/M_SmokeCloud"));
	if (Cube.Succeeded()) Box->SetStaticMesh(Cube.Object);
	Look = Mat.Object;
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> NewWall(TEXT("/Game/BluePrints/Weapon/Smoke/M_SmokeWall"), LOAD_Quiet | LOAD_NoWarn);
	static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> NewCore(TEXT("/Game/BluePrints/Weapon/Smoke/M_SmokeCore"), LOAD_Quiet | LOAD_NoWarn);
	WallLook = NewWall.Get();
	CoreLook = NewCore.Get();
	if (WallLook) Box->SetTranslucentSortPriority(0);   // by distance: over what is behind it, under what is in front

	Core = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Core"));
	Core->SetupAttachment(Box);
	Core->SetUsingAbsoluteLocation(true);   // the box is stretched
	Core->SetUsingAbsoluteRotation(true);
	Core->SetUsingAbsoluteScale(true);
	Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core->SetGenerateOverlapEvents(false);
	Core->SetCanEverAffectNavigation(false);
	Core->SetCastShadow(false);
	Core->SetReceivesDecals(false);
	Core->bAffectDynamicIndirectLighting = false;
	Core->bAffectDistanceFieldLighting = false;
	Core->bVisibleInRayTracing = false;
	Core->NumCustomDataFloats = SmokeCoreNumbers;
	if (Cube.Succeeded()) Core->SetStaticMesh(Cube.Object);
}

void ASmokeCloud::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ASmokeCloud, Popped, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ASmokeCloud, Origin, COND_InitialOnly);
}

void ASmokeCloud::Deploy(UWorld* World, const FVector& At, APawn* Thrower)
{
	if (World == nullptr || World->GetNetMode() == NM_Client) return;
	// Gas sinks: one that goes off in the air spreads over the ground below
	FHitResult Floor;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SmokeFloor), true);
	FVector Ground = At;
	if (World->LineTraceSingleByObjectType(Floor, At + FVector(0.f, 0.f, 20.f), At - FVector(0.f, 0.f, 900.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Ground = Floor.ImpactPoint;
	FActorSpawnParameters Spawn;
	Spawn.Instigator = Thrower;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<ASmokeCloud>(ASmokeCloud::StaticClass(), FTransform(Ground), Spawn);
}

float ASmokeCloud::Age() const
{
	// A joined player's idea of the server's time can lag for a while after a hitch: so also counted from the moment it got here
	const AGameStateBase* State = GetWorld()->GetGameState();
	const double Here = GetWorld()->GetTimeSeconds();
	return static_cast<float>(FMath::Max3(0.0, (State ? State->GetServerWorldTimeSeconds() : Here) - Popped, Here - PoppedHere));
}

FVector ASmokeCloud::CellAt(int32 I) const
{
	return Corner + FVector(I % SizeXY + 0.5f, I / SizeXY % SizeXY + 0.5f, I / (SizeXY * SizeXY) + 0.5f) * Cell;
}

void ASmokeCloud::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		const AGameStateBase* State = GetWorld()->GetGameState();
		// Whole numbers, as they are sent: then every machine lays the same grid
		const FVector Here = GetActorLocation();
		Origin = FVector(FMath::RoundToDouble(Here.X), FMath::RoundToDouble(Here.Y), FMath::RoundToDouble(Here.Z));
		Popped = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		SetLifeSpan(StandSeconds + FadeSeconds + 0.5f);
	}
	PoppedHere = GetWorld()->GetTimeSeconds() - Age();
	constexpr int32 Count = SizeXY * SizeXY * SizeZ;
	Way.Init(-1.f, Count);
	Steep.Init(1.f, Count);
	From.Init(INDEX_NONE, Count);
	Done.Init(0, Count);
	Wall.Init(0, Count);
	Shut.Init(0, Count);
	Rough.Init(255, Count);
	Nearest.Init(INDEX_NONE, Count);
	Field.Init(NoGas, Count);
	Sun.Init(255, Count);
	Sky.Init(255, Count);
	Lit.Init(0.f, Count);
	// The origin sits in the middle of a cell, half a cell above the ground
	const FVector Middle = FVector(Origin) + FVector(0.f, 0.f, 24.f);
	constexpr int32 Half = SizeXY / 2;
	Corner = Middle - FVector(Half + 0.5f, Half + 0.5f, Below + 0.5f) * Cell;
	const int32 Start = Index(Half, Half, Below);
	Way[Start] = 0.f;
	LowZ = HighZ = Below;
	From[Start] = Start;
	Front.HeapPush(TPair<float, int32>(0.f, Start), FNearest());
	FindLight();
	if (GetNetMode() != NM_DedicatedServer && (WallLook || Look))
	{
		Cells = UTexture2D::CreateTransient(SizeXY * SizeZ, SizeXY * (WallLook ? 2 : 1), PF_B8G8R8A8);
		Cells->SRGB = false;
		Cells->Filter = TF_Bilinear;
		Cells->AddressX = Cells->AddressY = TA_Clamp;
		Cells->UpdateResource();
		Copy = Box->CreateDynamicMaterialInstance(0, WallLook ? WallLook : Look);
		Copy->SetTextureParameterValue(TEXT("Cells"), Cells);
		Copy->SetVectorParameterValue(TEXT("Corner"), FLinearColor(Corner));
		Copy->SetVectorParameterValue(TEXT("ToSun"), FLinearColor(ToSun));
		Copy->SetVectorParameterValue(TEXT("SunLight"), SunColor);
		const FVector Size = FVector(SizeXY, SizeXY, SizeZ) * Cell;
		Copy->SetVectorParameterValue(TEXT("Least"), FLinearColor(Corner));
		Copy->SetVectorParameterValue(TEXT("Most"), FLinearColor(Corner + Size));
		if (WallLook && CoreLook)
		{
			Core->SetWorldLocationAndRotation(Corner, FQuat::Identity);
			CoreCopy = Core->CreateDynamicMaterialInstance(0, CoreLook);
			CoreCopy->SetVectorParameterValue(TEXT("Corner"), FLinearColor(Corner));
		}
		Box->SetWorldLocationAndRotation(Corner + Size * 0.5f, FQuat::Identity);
		Box->SetWorldScale3D(Size / 100.f);
	}
	else Box->SetVisibility(false);
}

void ASmokeCloud::EndPlay(const EEndPlayReason::Type Reason)
{
	Super::EndPlay(Reason);
}

void ASmokeCloud::FindLight()
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		const UDirectionalLightComponent* Lamp = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Lamp == nullptr || !Lamp->IsVisible()) continue;
		ToSun = -Lamp->GetDirection();
		SunColor = Lamp->GetLightColor() * Lamp->Intensity;
		if (Lamp->bUseTemperature) SunColor *= FLinearColor::MakeFromColorTemperature(Lamp->Temperature);
		break;
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	// The strongest few lamps in reach; the smoke takes their mixed colour and each cell its own brightness
	const FVector Here = FVector(Origin) + FVector(0.f, 0.f, 80.f);
	for (TObjectIterator<UPointLightComponent> It; It; ++It)
	{
		if (It->GetWorld() != GetWorld() || !It->IsVisible() || !It->bAffectsWorld || It->Intensity <= 0.f) continue;
		const float Far = FVector::Dist(It->GetComponentLocation(), Here);
		if (Far > It->AttenuationRadius + 500.f) continue;
		FLamp Lamp;
		Lamp.At = It->GetComponentLocation();
		Lamp.Way = It->GetForwardVector();
		Lamp.Color = It->GetLightColor();
		if (It->bUseTemperature) Lamp.Color *= FLinearColor::MakeFromColorTemperature(It->Temperature);
		Lamp.bSquare = It->bUseInverseSquaredFalloff;
		Lamp.Power = It->ComputeLightBrightness();
		Lamp.Reach = It->AttenuationRadius;
		Lamp.Exponent = It->LightFalloffExponent;
		Lamp.Inner = Lamp.Outer = -2.f;
		if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(*It))
		{
			Lamp.Outer = FMath::Cos(FMath::DegreesToRadians(Spot->OuterConeAngle));
			Lamp.Inner = FMath::Cos(FMath::DegreesToRadians(FMath::Min(Spot->InnerConeAngle, Spot->OuterConeAngle - 1.f)));
		}
		Lamps.Add(Lamp);
	}
	auto Near = [Here](const FLamp& L) { return L.Power / FMath::Square(FMath::Max(100.f, static_cast<float>(FVector::Dist(L.At, Here)))) * (L.bSquare ? 1.f : 10000.f); };
	Lamps.Sort([&](const FLamp& A, const FLamp& B) { return Near(A) > Near(B); });
	if (Lamps.Num() > 4) Lamps.SetNum(4);
	FLinearColor Mix(0.f, 0.f, 0.f);
	for (const FLamp& Lamp : Lamps) Mix += Lamp.Color * Near(Lamp);
	const float Bright = Mix.GetLuminance();
	if (Bright > 0.f) LampColor = Mix / Bright;
}

float ASmokeCloud::LampsAt(const FVector& Where, int32& Traces) const
{
	float Sum = 0.f;
	for (const FLamp& Lamp : Lamps)
	{
		const FVector To = Where - Lamp.At;
		const float Far = To.Size();
		if (Far >= Lamp.Reach) continue;
		float Here = Lamp.Power * Lamp.Color.GetLuminance();
		const float Share = Far / Lamp.Reach;
		Here *= Lamp.bSquare ? FMath::Square(FMath::Max(0.f, 1.f - FMath::Pow(Share, 4.f))) / FMath::Square(FMath::Max(Far, 70.f)) : FMath::Pow(1.f - Share * Share, Lamp.Exponent);
		if (Lamp.Outer > -1.5f) Here *= FMath::SmoothStep(Lamp.Outer, Lamp.Inner, static_cast<float>(FVector::DotProduct(To / FMath::Max(Far, 1.f), Lamp.Way)));
		if (Here <= 0.f) continue;
		--Traces;
		// Short of the lamp itself, which often sits inside its own shade
		const FVector End = Lamp.At + To.GetSafeNormal() * FMath::Min(45.f, Far);
		Sum += Blocked(GetWorld(), Where, End) ? Here * 0.12f : Here;   // some always comes round by the walls
	}
	return Sum;
}

void ASmokeCloud::Spread(int32 TraceBudget)
{
	const UWorld* World = GetWorld();
	const float Ground = Origin.Z;
	auto Length = [this, Ground](int32 A, int32 B)
	{
		const FVector P = CellAt(A), Q = CellAt(B);
		return static_cast<float>(FVector(Q.X - P.X, Q.Y - P.Y, SmokeRise(Q.Z - Ground) - SmokeRise(P.Z - Ground)).Size());
	};
	while (TraceBudget > 0 && Front.Num() > 0 && Order.Num() < GasCells)
	{
		TPair<float, int32> Next;
		Front.HeapPop(Next, FNearest());
		const int32 I = Next.Value;
		if (Done[I]) continue;
		Done[I] = 1;
		Order.Add(I);
		bStale = true;
		const FVector Here = CellAt(I);
		if (Copy)
		{
			Sun[I] = Blocked(World, Here, Here + ToSun * 6000.f) ? 0 : 255;
			int32 Open = 0;
			for (const FVector& Up : { FVector(0.f, 0.f, 1.f), FVector(0.8f, 0.f, 0.6f), FVector(-0.4f, 0.69f, 0.6f), FVector(-0.4f, -0.69f, 0.6f) }) Open += !Blocked(World, Here, Here + Up * 2500.f);
			Sky[I] = static_cast<uint8>(Open * 255 / 4);
			TraceBudget -= 5;
			Lit[I] = LampsAt(Here, TraceBudget);
			LampTop = FMath::Max(LampTop, Lit[I]);
		}
		const int32 X = I % SizeXY, Y = I / SizeXY % SizeXY, Z = I / (SizeXY * SizeXY);
		for (int32 Side = 0; Side < 6; ++Side)
		{
			const int32 NX = X + SixWays[Side].X, NY = Y + SixWays[Side].Y, NZ = Z + SixWays[Side].Z;
			if (NX < 1 || NY < 1 || NZ < 1 || NX >= SizeXY - 1 || NY >= SizeXY - 1 || NZ >= SizeZ - 1) { bAtRim = true; continue; }   // the rim stays empty
			const int32 N = Index(NX, NY, NZ);
			if (Done[N]) continue;
			--TraceBudget;
			const FVector There = CellAt(N);
			float Share = 1.f;
			if (SmokeBlockedAt(World, Here, There, Share))
			{
				Wall[N] = 1;
				Rough[N] = FMath::Min<uint8>(Rough[N], Side == 5 ? 110 : 0);
				Shut[I] |= 1 << Side;
				Shut[N] |= 1 << (Side ^ 1);
				Walls.Add({ N, I, Side, Share });
				continue;
			}
			// Straight from the last corner when that one sees the cell: round clouds instead of diamonds
			int32 Via = From[I];
			if (Via != I)
			{
				--TraceBudget;
				if (Blocked(World, CellAt(Via), There)) Via = I;
			}
			// Heavy gas: it creeps along the ground, and where it has poured down it lies there instead of standing as a pillar
			--TraceBudget;
			float Floor = 1.f;
			const float Low = FMath::Clamp((Ground - 40.f - There.Z) / 120.f, 0.f, 1.f);
			const bool bFloor = SmokeBlockedAt(World, There, There - FVector(0.f, 0.f, 110.f), Floor);
			const float Creep = FMath::Lerp(FMath::Lerp(0.88f, 0.62f, Low), FMath::Lerp(1.f, 0.85f, Low), bFloor ? FMath::SmoothStep(0.25f, 1.f, Floor) : 1.f);
			const float Cost = Way[Via] + Length(Via, N) * SmokeBulge(There) * Creep;
			if (Way[N] >= 0.f && Way[N] <= Cost) continue;
			Way[N] = Cost;
			LowZ = FMath::Min(LowZ, NZ);
			HighZ = FMath::Max(HighZ, NZ);
			// Upwards the way grows faster than the distance: noted, so the rim is as deep on top as at the sides
			const FVector Leg = There - CellAt(Via);
			const float Up = SmokeRise(There.Z - Ground) - SmokeRise(There.Z - Leg.Z - Ground);
			Steep[N] = FMath::Clamp(FVector(Leg.X, Leg.Y, Up * SmokeRiseSlope(There.Z - Ground)).Size() / FMath::Max(Length(Via, N), 1.f), 1.f, 4.f) * Creep;
			From[N] = Via;
			Front.HeapPush(TPair<float, int32>(Cost, N), FNearest());
		}
	}
	if (!bSpread && (Front.Num() == 0 || Order.Num() >= GasCells))
	{
		bSpread = true;
		bPacked = Order.Num() < GasCells && !bAtRim;
		FindNooks();
		FitBox();
		BuildCore();
	}
}

void ASmokeCloud::FindNooks()
{
	// Where floor and wall meet, the solid cell across the corner touches no gas itself. Left empty, a slit of thin smoke would run along the corner
	for (const int32 I : Order)
	{
		const int32 Mask = Shut[I];
		if (Mask == 0) continue;
		const int32 X = I % SizeXY, Y = I / SizeXY % SizeXY, Z = I / (SizeXY * SizeXY);
		auto IsShut = [Mask](int32 Axis, int32 Step) { return Step == 0 || (Mask & (1 << (Axis * 2 + (Step > 0 ? 0 : 1)))) != 0; };
		for (int32 DZ = -1; DZ <= 1; ++DZ) for (int32 DY = -1; DY <= 1; ++DY) for (int32 DX = -1; DX <= 1; ++DX)
		{
			if ((DX != 0) + (DY != 0) + (DZ != 0) < 2 || !IsShut(0, DX) || !IsShut(1, DY) || !IsShut(2, DZ)) continue;
			const int32 N = Index(X + DX, Y + DY, Z + DZ);
			if (Way[N] >= 0.f || Wall[N] == 1) continue;
			Wall[N] = 2;
			Rough[N] = 0;
			Nooks.Add({ N, { DX ? Index(X + DX, Y, Z) : INDEX_NONE, DY ? Index(X, Y + DY, Z) : INDEX_NONE, DZ ? Index(X, Y, Z + DZ) : INDEX_NONE } });
		}
	}
	bStale = true;
}

void ASmokeCloud::UpdateField()
{
	// As far as the gas and its rim go; the layers beyond stay empty
	constexpr int32 Layer = SizeXY * SizeXY;
	const int32 First = FMath::Max(LowZ - 5, 0), Last = FMath::Min(HighZ + 5, SizeZ - 1);
	for (int32 I = First * Layer; I < (Last + 1) * Layer; ++I)
	{
		const bool bReached = Way[I] >= 0.f;
		Field[I] = bReached ? FMath::Clamp((Edge - Way[I]) / (Soft * Steep[I]), NoGas, 1.f) : NoGas;
		Nearest[I] = bReached ? I : INDEX_NONE;
	}
	// So steep that it is still thick on the wall itself and gone soon after: nothing comes out on the other side of a thin one
	for (const FWallHit& W : Walls) if (Way[W.Cell] < 0.f) Field[W.Cell] = FMath::Max(Field[W.Cell], Field[W.Beside] - 0.4f / FMath::Max(W.Share, 0.2f));
	for (const FNook& Nook : Nooks)
	{
		float Least = 1.f;
		for (const int32 N : Nook.Walls) if (N != INDEX_NONE) Least = FMath::Min(Least, Field[N]);
		Field[Nook.Cell] = FMath::Max(Field[Nook.Cell], Least);
	}
	// Further out it goes on down, there and back once through the grid: so the lumps have air to grow into and the material knows how far a step may be
	auto Carry = [this](int32 I, int32 N)
	{
		const int32 Gas = Nearest[N];
		if (Way[I] >= 0.f || Wall[I] || Gas == INDEX_NONE || Field[Gas] <= Field[I]) return;
		const FIntVector Off(I % SizeXY - Gas % SizeXY, I / SizeXY % SizeXY - Gas / SizeXY % SizeXY, I / (SizeXY * SizeXY) - Gas / (SizeXY * SizeXY));
		const float Here = FMath::Max(NoGas, Field[Gas] - FMath::Sqrt(static_cast<float>(Off.X * Off.X + Off.Y * Off.Y + Off.Z * Off.Z)) * Cell / Soft);
		if (Here <= Field[I]) return;
		Field[I] = Here;
		Nearest[I] = Gas;
	};
	for (int32 Z = FMath::Max(First, 1); Z <= FMath::Min(Last, SizeZ - 2); ++Z) for (int32 Y = 1; Y < SizeXY - 1; ++Y) for (int32 X = 1; X < SizeXY - 1; ++X)
	{
		const int32 I = Index(X, Y, Z);
		Carry(I, I - 1); Carry(I, I - SizeXY); Carry(I, I - SizeXY * SizeXY);
	}
	for (int32 Z = FMath::Min(Last, SizeZ - 2); Z >= FMath::Max(First, 1); --Z) for (int32 Y = SizeXY - 2; Y > 0; --Y) for (int32 X = SizeXY - 2; X > 0; --X)
	{
		const int32 I = Index(X, Y, Z);
		Carry(I, I + 1); Carry(I, I + SizeXY); Carry(I, I + SizeXY * SizeXY);
	}
	bStale = false;
	bUnpainted = true;
}

float ASmokeCloud::FieldAt(const FVector& Where) const
{
	// Between the middles of the eight cells around, like the texture
	const FVector P = (Where - Corner) / Cell - FVector(0.5);
	const int32 X = FMath::FloorToInt32(P.X), Y = FMath::FloorToInt32(P.Y), Z = FMath::FloorToInt32(P.Z);
	if (X < 0 || Y < 0 || Z < 0 || X >= SizeXY - 1 || Y >= SizeXY - 1 || Z >= SizeZ - 1) return NoGas;
	const float U = P.X - X, V = P.Y - Y, W = P.Z - Z;
	auto Row = [&](int32 AtY, int32 AtZ) { const int32 I = Index(X, AtY, AtZ); return FMath::Lerp(Field[I], Field[I + 1], U); };
	return FMath::Lerp(FMath::Lerp(Row(Y, Z), Row(Y + 1, Z), V), FMath::Lerp(Row(Y, Z + 1), Row(Y + 1, Z + 1), V), W);
}

float ASmokeCloud::Left() const
{
	// A wall this thick has to lose nearly all of it before anything shows: quickly down at first, slowly while one sees it go
	const float Gone = FMath::Clamp((Age() - StandSeconds) / FadeSeconds, 0.f, 1.f);
	return (1.f - Gone) * FMath::Exp(-4.5f * FMath::Pow(Gone, 0.3f));
}

void ASmokeCloud::FitBox()
{
	if (Copy == nullptr || WallLook == nullptr) return;
	// Only as big as the gas: the material runs on every pixel the box covers
	FIntVector Low(SizeXY, SizeXY, SizeZ), High(0, 0, 0);
	for (int32 I = 0; I < Way.Num(); ++I)
	{
		if (Way[I] < 0.f) continue;
		const FIntVector At(I % SizeXY, I / SizeXY % SizeXY, I / (SizeXY * SizeXY));
		Low = FIntVector(FMath::Min(Low.X, At.X), FMath::Min(Low.Y, At.Y), FMath::Min(Low.Z, At.Z));
		High = FIntVector(FMath::Max(High.X, At.X), FMath::Max(High.Y, At.Y), FMath::Max(High.Z, At.Z));
	}
	// The lumps reach up to 80 cm beyond the middle of the last cell
	const FVector Least = Corner + FVector(FMath::Max(Low.X - 2, 0), FMath::Max(Low.Y - 2, 0), FMath::Max(Low.Z - 2, 0)) * Cell;
	const FVector Most = Corner + FVector(FMath::Min(High.X + 3, SizeXY), FMath::Min(High.Y + 3, SizeXY), FMath::Min(High.Z + 3, SizeZ)) * Cell;
	Copy->SetVectorParameterValue(TEXT("Least"), FLinearColor(Least));
	Copy->SetVectorParameterValue(TEXT("Most"), FLinearColor(Most));
	Box->SetWorldLocationAndRotation((Least + Most) * 0.5f, FQuat::Identity);
	Box->SetWorldScale3D((Most - Least) / 100.f);
}

void ASmokeCloud::BuildCore()
{
	if (CoreCopy == nullptr || Order.Num() == 0) return;
	const float Reach = Way[Order.Last()] + Soft * (bPacked ? 1.2f : 0.4f) - SmokeCoreBehind;
	// Half the size of each block to its six sides: up to the neighbour, or short of the wall in between
	TArray<float> Half;
	Half.Init(Cell * 0.5f, Way.Num() * 6);
	for (const FWallHit& W : Walls)
	{
		float& Near = Half[W.Beside * 6 + W.Side];
		Near = FMath::Min(Near, FMath::Max(0.f, W.Share * Cell - 2.f));
		Half[W.Cell * 6 + (W.Side ^ 1)] = 0.f;
	}
	TArray<FTransform> Places;
	TArray<float> Numbers;
	for (const int32 I : Order)
	{
		const float Deep = Way[I] + SmokeCoreBehind * (FMath::Max(Steep[I], 1.f) - 1.f);
		if (Deep > Reach) continue;
		const float* H = &Half[I * 6];
		const FVector Size(H[0] + H[1], H[2] + H[3], H[4] + H[5]);
		if (Size.GetMin() < 4.f) continue;
		const FVector3f Middle(CellAt(I) - Corner + FVector(H[0] - H[1], H[2] - H[3], H[4] - H[5]) * 0.5f);
		Places.Emplace(FQuat::Identity, FVector(Middle), Size / 100.f);
		Numbers.Append({ Deep, Middle.X, Middle.Y, Middle.Z });
	}
	if (Places.Num() == 0) return;
	Core->AddInstances(Places, false, false, false);
	Core->SetCustomData(0, Places.Num() - 1, Numbers, true);
}

bool ASmokeCloud::IsAnyIn(const UWorld* World)
{
	return World && TActorIterator<ASmokeCloud>(World);
}

float ASmokeCloud::ClearView(const UWorld* World, const FVector& From, const FVector& To)
{
	if (World == nullptr) return 1.f;
	float Depth = 0.f;
	for (TActorIterator<ASmokeCloud> It(World); It; ++It)
	{
		if (It->Field.Num() == 0) continue;
		const FBox Room(It->Corner, It->Corner + FVector(SizeXY, SizeXY, SizeZ) * Cell);
		const FVector Line = To - From;
		if (!Room.IsInsideOrOn(From) && !FMath::LineBoxIntersection(Room, From, To, Line)) continue;
		const float Length = Line.Size();
		const FVector Dir = Line.GetSafeNormal();
		constexpr float Step = 25.f;
		const float Middle = FVector::DotProduct(Room.GetCenter() - From, Dir), Round = Room.GetExtent().Size(), Rest = It->Left();
		for (float S = FMath::Max(Middle - Round, Step * 0.5f); S < FMath::Min(Length, Middle + Round) && Depth < 8.f; S += Step)
		{
			// Half of the lumps in the rim reach further out than this, half less
			Depth += FMath::SmoothStep(-0.12f, 0.22f, It->FieldAt(From + Dir * S)) * Rest * SmokePerCm(S) * Step;
		}
	}
	return FMath::Exp(-Depth);
}

void ASmokeCloud::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Old = Age();
	if (!bSpread) Spread(Old > GrowSeconds ? 4000 : FMath::Clamp(FMath::RoundToInt32(DeltaTime * 60000.f), 900, 2400));
	// The same amount of gas at every moment: fast at first, then slower and slower
	const float Grown = 1.f - FMath::Pow(1.f - FMath::Clamp(Old / GrowSeconds, 0.f, 1.f), 2.6f);
	const int32 Last = FMath::Min(Order.Num(), FMath::CeilToInt(Grown * GasCells)) - 1;
	if (Last >= 0)
	{
		const float Ahead = Soft * (0.4f * Grown + (bPacked ? 0.8f * FMath::SmoothStep(0.4f, 1.f, Old / GrowSeconds) : 0.f));
		const float Next = FMath::Max(Edge, Way[Order[Last]] + Ahead);
		if (Next > Edge || bStale) { Edge = Next; UpdateField(); }
	}
	if (Copy) Show();
	if (Old > StandSeconds + FadeSeconds) { if (HasAuthority()) Destroy(); else SetActorHiddenInGame(true); }
}

void ASmokeCloud::Paint()
{
	// Upper half: red = gas (from -1 to 1), green = sunlight that gets here, blue = open sky, alpha = lamps (square root)
	// Lower half: red, green, blue = the way out of the gas, alpha = room for the lumps
	constexpr int32 Wide = SizeXY * SizeZ;
	const int32 High = SizeXY * (WallLook ? 2 : 1);
	FColor* Pixels = new FColor[Wide * High];
	FMemory::Memzero(Pixels, sizeof(FColor) * Wide * High);
	auto FillOf = [this](const FVector& P)
	{
		const FVector C = (P - Corner) / Cell;
		const int32 X = FMath::FloorToInt(C.X), Y = FMath::FloorToInt(C.Y), Z = FMath::FloorToInt(C.Z);
		return X < 0 || Y < 0 || Z < 0 || X >= SizeXY || Y >= SizeXY || Z >= SizeZ ? 0.f : FMath::Max(Field[Index(X, Y, Z)], 0.f);
	};
	Mean = FLinearColor(0.f, 0.f, 0.f, 0.f);
	const int32 First = FMath::Max(LowZ - 5, 0), Last = FMath::Min(HighZ + 5, SizeZ - 1);
	for (int32 Z = First; Z <= Last; ++Z) for (int32 Y = 0; Y < SizeXY; ++Y) for (int32 X = 0; X < SizeXY; ++X)
	{
		const int32 I = Index(X, Y, Z);
		const bool bGas = Done[I] != 0;
		const float Fill = Field[I];
		float SunHere = 0.f, SkyHere = 0.f, LampHere = 0.f, Weight = 0.f;
		if (bGas) { SunHere = Sun[I]; SkyHere = Sky[I]; LampHere = Lit[I]; Weight = 1.f; }
		if (X > 0 && Y > 0 && Z > 0 && X < SizeXY - 1 && Y < SizeXY - 1 && Z < SizeZ - 1)
		{
			for (const FIntVector& Step : SixWays)
			{
				const int32 N = Index(X + Step.X, Y + Step.Y, Z + Step.Z);
				if (!Done[N]) continue;
				SunHere += Sun[N]; SkyHere += Sky[N]; LampHere += Lit[N]; Weight += 1.f;
			}
		}
		SunHere /= FMath::Max(Weight, 1.f) * 255.f;
		SkyHere /= FMath::Max(Weight, 1.f) * 255.f;
		LampHere /= FMath::Max(Weight, 1.f) * LampTop;
		if (Way[I] >= 0.f)
		{
			// Its own shadow
			const FVector Here = CellAt(I);
			float Over = 0.f, Above = 0.f;
			for (int32 k = 1; k <= 6; ++k) { Over += FillOf(Here + ToSun * Cell * k * 1.2f); Above += FillOf(Here + FVector(0.f, 0.f, Cell * k * 1.2f)); }
			SunHere *= FMath::Exp(-Over * 0.42f) * 0.86f + 0.14f;
			SkyHere *= FMath::Exp(-Above * 0.16f);
			Mean += FLinearColor(SunHere, SkyHere, LampHere, 1.f);
		}
		FColor& Pixel = Pixels[(Z * SizeXY + X) + Wide * Y];
		Pixel.R = static_cast<uint8>(FMath::RoundToInt32(FMath::Clamp(WallLook ? Fill * 0.5f + 0.5f : Fill, 0.f, 1.f) * 255.f));
		Pixel.G = static_cast<uint8>(FMath::Clamp(SunHere, 0.f, 1.f) * 255.f);
		Pixel.B = static_cast<uint8>(FMath::Clamp(SkyHere, 0.f, 1.f) * 255.f);
		Pixel.A = static_cast<uint8>(FMath::Sqrt(FMath::Clamp(LampHere, 0.f, 1.f)) * 255.f);
	}
	// The corners take the light of the wall beside them, the air outside that of the nearest gas, or they would be black
	auto PixelOf = [Pixels](int32 I) -> FColor& { return Pixels[I / (SizeXY * SizeXY) * SizeXY + I % SizeXY + Wide * (I / SizeXY % SizeXY)]; };
	for (const FNook& Nook : Nooks)
	{
		const FColor Beside = PixelOf(Nook.Walls[0] != INDEX_NONE ? Nook.Walls[0] : Nook.Walls[1]);
		FColor& Pixel = PixelOf(Nook.Cell);
		Pixel.G = Beside.G; Pixel.B = Beside.B; Pixel.A = Beside.A;
	}
	if (WallLook)
	{
		for (int32 I = First * SizeXY * SizeXY; I < (Last + 1) * SizeXY * SizeXY; ++I)
		{
			FColor& Pixel = PixelOf(I);
			const int32 N = Nearest[I];
			if (N != INDEX_NONE && N != I) { const FColor Beside = PixelOf(N); Pixel.G = Beside.G; Pixel.B = Beside.B; Pixel.A = Beside.A; }
			FVector3f Out = FVector3f::ZeroVector;
			if (N != INDEX_NONE && Field[I] > NoGas)
			{
				auto Slope = [&](int32 Step) { return (Wall[I - Step] && Way[I - Step] < 0.f ? Field[I] : Field[I - Step]) - (Wall[I + Step] && Way[I + Step] < 0.f ? Field[I] : Field[I + Step]); };
				Out = FVector3f(Slope(1), Slope(SizeXY), Slope(SizeXY * SizeXY)).GetSafeNormal();
			}
			(&Pixel)[Wide * SizeXY] = FColor(FMath::RoundToInt32(Out.X * 127.f + 128.f), FMath::RoundToInt32(Out.Y * 127.f + 128.f), FMath::RoundToInt32(Out.Z * 127.f + 128.f), Way[I] >= 0.f ? 255 : Rough[I]);
		}
	}
	Mean = Mean.A > 0.f ? Mean * (1.f / Mean.A) : Mean;
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Wide, High);
	Cells->UpdateTextureRegions(0, 1, Region, Wide * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		[](uint8* Data, const FUpdateTextureRegion2D* Used) { delete[] reinterpret_cast<FColor*>(Data); delete Used; });
}

void ASmokeCloud::SortFrom(const FVector& Eye, float InFront)
{
	// Translucent things are drawn in the order of their middles. Blood or a flash in the near half of the cloud would come after it and shine
	// through: so the cloud counts as being where its nearest edge is
	if (Edge < SortedEdge + 5.f && FVector::DistSquared(Eye, SortedFrom) < 225.0) return;
	double Near = UE_BIG_NUMBER;
	for (const int32 I : Order) if (Field[I] > 0.f) Near = FMath::Min(Near, FVector::DistSquared(Eye, CellAt(I)));
	if (Near == UE_BIG_NUMBER) return;
	SortedEdge = Edge;
	SortedFrom = Eye;
	const double Middle = FVector::Dist(Eye, Box->Bounds.Origin);
	const float Off = FMath::Max(FMath::Sqrt(Near) - Cell * 0.5, static_cast<double>(InFront)) - Middle;
	if (FMath::Abs(Off - Box->TranslucencySortDistanceOffset) > FMath::Max(15.0, Middle * 0.01)) Box->SetTranslucencySortDistanceOffset(Off);
}

void ASmokeCloud::Show()
{
	const float Old = Age();
	// The cells only change while it grows. Between two paintings the material moves the edge on by itself
	if (bUnpainted && Old - PaintedAt > 0.03f) { Paint(); PaintedAt = Old; PaintedEdge = Edge; bUnpainted = false; }
	Copy->SetVectorParameterValue(TEXT("Lamp"), LampColor * LampTop);
	if (WallLook == nullptr)
	{
		Copy->SetVectorParameterValue(TEXT("State"), FLinearColor(Old, FMath::SmoothStep(StandSeconds, StandSeconds + FadeSeconds, Old), 0.f, SmokeBefore));
		return;
	}
	// In the third person the haze reaches from the camera to the body and an arm's length around it, or nobody would find himself in there
	FLinearColor Own(0.f, 0.f, 0.f, 0.f);
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	FVector Eye = FVector::ZeroVector;
	FRotator Turn;
	if (Viewer) Viewer->GetPlayerViewPoint(Eye, Turn);
	float InFront = 100.f;   // what is nearer than this belongs to the player: his own flash and shells
	if (const APawn* Body = Viewer ? Cast<APawn>(Viewer->GetViewTarget()) : nullptr)
	{
		const FVector Chest = Body->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const float Far = FVector::Dist(Eye, Chest);
		Own = FLinearColor(Chest);
		Own.A = Far < 700.f ? FMath::SmoothStep(110.f, 200.f, Far) : 0.f;
		InFront += Far * Own.A;
	}
	if (Viewer) SortFrom(Eye, InFront);
	Copy->SetVectorParameterValue(TEXT("Own"), Own);
	Copy->SetVectorParameterValue(TEXT("Thick"), FLinearColor(FMath::Lerp(SmokeHaze, SmokeHazeBody, Own.A), SmokeWall, SmokeHazeEnd, SmokeWallStart));
	const float Gone = FMath::Clamp((Old - StandSeconds) / FadeSeconds, 0.f, 1.f);
	Copy->SetVectorParameterValue(TEXT("State"), FLinearColor(Old, Left(), Gone, (Edge - PaintedEdge) / Soft));
	if (CoreCopy == nullptr) return;
	// Not before there is smoke in front of it (the first of a session may still wait for its shader), and away before that gets thin
	const bool bSolid = Old > 0.7f && (Old > 2.f || !Box->IsPSOPrecaching()) && Gone <= 0.f;
	if (Core->IsVisible() != bSolid) Core->SetVisibility(bSolid);
	if (!bSolid) return;
	CoreCopy->SetVectorParameterValue(TEXT("Own"), Own);
	CoreCopy->SetVectorParameterValue(TEXT("Grow"), FLinearColor(Edge - SmokeCoreBehind, 0.f, SmokeCoreFree, 0.f));
	// About the colour the smoke in front has: the same sums as in the material
	const FLinearColor Raw = SunColor * (0.3183f * 0.8f * 0.5f);
	const float Grey = Raw.R * 0.3f + Raw.G * 0.59f + Raw.B * 0.11f;
	const FLinearColor Tint = FMath::Lerp(Raw, FLinearColor(Grey, Grey, Grey), 0.5f) * (Mean.R * 0.9f) + FLinearColor(0.8f, 0.83f, 0.95f) * (Grey * Mean.G * 0.45f)
		+ FLinearColor(1.f, 0.92f, 0.85f) * (Grey * 0.08f) + LampColor * (LampTop * 0.3183f * 0.18f * (Mean.B * 0.85f + 0.04f));
	CoreCopy->SetVectorParameterValue(TEXT("Tint"), Tint);
}
