#include "SmokeCloud.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "UObject/UObjectIterator.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	/** As much gas as a dome of about 3.9 m in the open; in a corridor the same amount reaches further */
	constexpr int32 GasCells = 1350;
	constexpr float Rise = 1.3f;          // upwards costs more than sideways: a flat dome
	constexpr float Soft = 110.f;         // thin rim in the open
	constexpr float PerMetre = 4.2f;      // weakening of light per metre of full smoke (the material uses the same)

	/** Walls, not people or guns */
	bool Blocked(const UWorld* World, const FVector& A, const FVector& B)
	{
		static const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
		FCollisionQueryParams Params(SCENE_QUERY_STAT(Smoke), false);
		return World->LineTraceTestByObjectType(A, B, Solid, Params);
	}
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
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SmokeFloor), false);
	FVector Ground = At;
	if (World->LineTraceSingleByObjectType(Floor, At + FVector(0.f, 0.f, 20.f), At - FVector(0.f, 0.f, 900.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) Ground = Floor.ImpactPoint;
	FActorSpawnParameters Spawn;
	Spawn.Instigator = Thrower;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	World->SpawnActor<ASmokeCloud>(ASmokeCloud::StaticClass(), FTransform(Ground), Spawn);
}

float ASmokeCloud::Age() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, (State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - Popped);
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
		Origin = GetActorLocation();
		Popped = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
		SetLifeSpan(StandSeconds + FadeSeconds + 0.5f);
	}
	constexpr int32 Count = SizeXY * SizeXY * SizeZ;
	Way.Init(-1.f, Count);
	From.Init(INDEX_NONE, Count);
	Done.Init(0, Count);
	Wall.Init(0, Count);
	Sun.Init(255, Count);
	Sky.Init(255, Count);
	Lit.Init(0.f, Count);
	// The origin sits in the middle of a cell, half a cell above the ground; some room below for stairs and slopes
	const FVector Middle = FVector(Origin) + FVector(0.f, 0.f, 24.f);
	constexpr int32 Below = 5, Half = SizeXY / 2;
	Corner = Middle - FVector(Half + 0.5f, Half + 0.5f, Below + 0.5f) * Cell;
	const int32 Start = Index(Half, Half, Below);
	Way[Start] = 0.f;
	From[Start] = Start;
	Front.HeapPush(TPair<float, int32>(0.f, Start), FNearest());
	FindLight();
	if (GetNetMode() != NM_DedicatedServer && Look)
	{
		Cells = UTexture2D::CreateTransient(SizeXY * SizeZ, SizeXY, PF_B8G8R8A8);
		Cells->SRGB = false;
		Cells->Filter = TF_Bilinear;
		Cells->AddressX = Cells->AddressY = TA_Clamp;
		Cells->UpdateResource();
		Copy = Box->CreateDynamicMaterialInstance(0, Look);
		Copy->SetTextureParameterValue(TEXT("Cells"), Cells);
		Copy->SetVectorParameterValue(TEXT("Corner"), FLinearColor(Corner));
		const FVector Size = FVector(SizeXY, SizeXY, SizeZ) * Cell;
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
	static const FIntVector Steps[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
	auto Length = [this](int32 A, int32 B) { FVector D = CellAt(B) - CellAt(A); D.Z *= D.Z > 0.f ? Rise : 0.8f; return static_cast<float>(D.Size()); };
	while (TraceBudget > 0 && Front.Num() > 0 && Order.Num() < GasCells)
	{
		TPair<float, int32> Next;
		Front.HeapPop(Next, FNearest());
		const int32 I = Next.Value;
		if (Done[I]) continue;
		Done[I] = 1;
		Order.Add(I);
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
		for (const FIntVector& Step : Steps)
		{
			const int32 NX = X + Step.X, NY = Y + Step.Y, NZ = Z + Step.Z;
			if (NX < 1 || NY < 1 || NZ < 1 || NX >= SizeXY - 1 || NY >= SizeXY - 1 || NZ >= SizeZ - 1) continue;   // the rim stays empty
			const int32 N = Index(NX, NY, NZ);
			if (Done[N]) continue;
			--TraceBudget;
			const FVector There = CellAt(N);
			if (Blocked(World, Here, There)) { Wall[N] = 1; continue; }
			// Straight from the last corner when that one sees the cell: round clouds instead of diamonds
			int32 Via = From[I];
			if (Via != I)
			{
				--TraceBudget;
				if (Blocked(World, CellAt(Via), There)) Via = I;
			}
			const float Cost = Way[Via] + Length(Via, N);
			if (Way[N] >= 0.f && Way[N] <= Cost) continue;
			Way[N] = Cost;
			From[N] = Via;
			Front.HeapPush(TPair<float, int32>(Cost, N), FNearest());
		}
	}
	if (!bSpread && (Front.Num() == 0 || Order.Num() >= GasCells)) bSpread = true;
}

float ASmokeCloud::FillAt(int32 I) const
{
	return Done[I] ? FMath::Clamp((Edge - Way[I]) / Soft, 0.f, 1.f) : 0.f;
}

float ASmokeCloud::GapLeft(const FGap& Gap) const
{
	const float T = (GetWorld()->GetTimeSeconds() - Gap.Born) / Gap.Life;
	return T >= 1.f || Gap.Radius <= 0.f ? 0.f : 1.f - FMath::SmoothStep(0.35f, 1.f, T);
}

float ASmokeCloud::ThicknessAt(const FVector& Where) const
{
	const FVector P = (Where - Corner) / Cell;
	const int32 X = FMath::FloorToInt(P.X), Y = FMath::FloorToInt(P.Y), Z = FMath::FloorToInt(P.Z);
	if (X < 0 || Y < 0 || Z < 0 || X >= SizeXY || Y >= SizeXY || Z >= SizeZ) return 0.f;
	float Fill = FMath::SmoothStep(0.2f, 0.75f, FillAt(Index(X, Y, Z)));
	if (Fill <= 0.f) return 0.f;
	for (const FGap& Gap : Gaps)
	{
		const float Left = GapLeft(Gap);
		if (Left > 0.f) Fill *= 1.f - Left * (1.f - FMath::SmoothStep(Gap.Radius * 0.55f, Gap.Radius, static_cast<float>(FMath::PointDistToSegment(Where, Gap.A, Gap.B))));
	}
	return Fill * (1.f - FMath::SmoothStep(StandSeconds, StandSeconds + FadeSeconds, Age()));
}

float ASmokeCloud::ClearView(const UWorld* World, const FVector& From, const FVector& To)
{
	if (World == nullptr) return 1.f;
	float Depth = 0.f;
	for (TActorIterator<ASmokeCloud> It(World); It; ++It)
	{
		if (It->Way.Num() == 0) continue;
		const FBox Room(It->Corner, It->Corner + FVector(SizeXY, SizeXY, SizeZ) * Cell);
		const FVector Line = To - From;
		if (!Room.IsInsideOrOn(From) && !FMath::LineBoxIntersection(Room, From, To, Line)) continue;
		const float Length = Line.Size();
		const FVector Dir = Line.GetSafeNormal();
		constexpr float Step = 25.f;
		for (float S = Step * 0.5f; S < Length && Depth < 8.f; S += Step)
		{
			const FVector P = From + Dir * S;
			if (Room.IsInside(P)) Depth += It->ThicknessAt(P) * PerMetre * Step / 100.f;
		}
	}
	return FMath::Exp(-Depth);
}

void ASmokeCloud::AddGap(const FVector& A, const FVector& B, float Radius, float Life)
{
	int32 Oldest = 0;
	float Least = MAX_flt;
	for (int32 i = 0; i < MaxGaps; ++i)
	{
		const float Worth = GapLeft(Gaps[i]) * (Gaps[i].Radius > 60.f ? 10.f : 1.f);   // small holes make room first
		if (Worth < Least) { Least = Worth; Oldest = i; }
	}
	FGap& Gap = Gaps[Oldest];
	Gap.A = A; Gap.B = B; Gap.Radius = Radius; Gap.Life = Life;
	Gap.Born = GetWorld()->GetTimeSeconds();
}

void ASmokeCloud::Pierce(const UWorld* World, const FVector& From, const FVector& To, float Radius)
{
	if (World == nullptr) return;
	for (TActorIterator<ASmokeCloud> It(World); It; ++It)
	{
		const FBox Room(It->Corner, It->Corner + FVector(SizeXY, SizeXY, SizeZ) * Cell);
		if (!Room.IsInsideOrOn(From) && !FMath::LineBoxIntersection(Room, From, To, To - From)) continue;
		It->AddGap(From, To, Radius, 0.9f);
		if (FVector::Dist(From, Room.GetCenter()) < 700.f) { It->GlowAt = From; It->GlowUntil = World->GetTimeSeconds() + 0.05f; }
	}
}

void ASmokeCloud::Blast(const UWorld* World, const FVector& At, float Radius)
{
	if (World == nullptr) return;
	for (TActorIterator<ASmokeCloud> It(World); It; ++It)
	{
		const FBox Room(It->Corner, It->Corner + FVector(SizeXY, SizeXY, SizeZ) * Cell);
		if (Room.ComputeSquaredDistanceToPoint(At) > FMath::Square(Radius)) continue;
		It->AddGap(At, At + FVector(0.f, 0.f, 60.f), Radius, 3.2f);
		It->GlowAt = At;
		It->GlowUntil = World->GetTimeSeconds() + 0.25f;
	}
}

void ASmokeCloud::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Old = Age();
	if (!bSpread) Spread(Old > GrowSeconds ? 4000 : 900);
	// The same amount of gas at every moment: fast at first, then slower and slower
	const float Grown = 1.f - FMath::Pow(1.f - FMath::Clamp(Old / GrowSeconds, 0.f, 1.f), 2.6f);
	const int32 Last = FMath::Min(Order.Num(), FMath::CeilToInt(Grown * GasCells)) - 1;
	if (Last >= 0) Edge = FMath::Max(Edge, Way[Order[Last]] + Soft * 0.4f * Grown);
	if (Copy) Show();
	if (Old > StandSeconds + FadeSeconds) { if (HasAuthority()) Destroy(); else SetActorHiddenInGame(true); }
}

void ASmokeCloud::Paint()
{
	// Red = gas, green = sunlight that gets here, blue = open sky, alpha = lamps (square root)
	constexpr int32 Wide = SizeXY * SizeZ;
	FColor* Pixels = new FColor[Wide * SizeXY];
	FMemory::Memzero(Pixels, sizeof(FColor) * Wide * SizeXY);
	auto FillOf = [this](const FVector& P)
	{
		const FVector C = (P - Corner) / Cell;
		const int32 X = FMath::FloorToInt(C.X), Y = FMath::FloorToInt(C.Y), Z = FMath::FloorToInt(C.Z);
		return X < 0 || Y < 0 || Z < 0 || X >= SizeXY || Y >= SizeXY || Z >= SizeZ ? 0.f : FillAt(Index(X, Y, Z));
	};
	static const FIntVector Near[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
	for (int32 Z = 0; Z < SizeZ; ++Z) for (int32 Y = 0; Y < SizeXY; ++Y) for (int32 X = 0; X < SizeXY; ++X)
	{
		const int32 I = Index(X, Y, Z);
		const bool bGas = Done[I] != 0;
		float Fill = FillAt(I), SunHere = 0.f, SkyHere = 0.f, LampHere = 0.f, Weight = 0.f;
		if (bGas) { SunHere = Sun[I]; SkyHere = Sky[I]; LampHere = Lit[I]; Weight = 1.f; }
		if (X > 0 && Y > 0 && Z > 0 && X < SizeXY - 1 && Y < SizeXY - 1 && Z < SizeZ - 1)
		{
			float Beside = 0.f;
			for (const FIntVector& Step : Near)
			{
				const int32 N = Index(X + Step.X, Y + Step.Y, Z + Step.Z);
				if (!Done[N]) continue;
				SunHere += Sun[N]; SkyHere += Sky[N]; LampHere += Lit[N]; Weight += 1.f;
				Beside = FMath::Max(Beside, FillAt(N));
			}
			// Inside the wall half as thick: full right up to the surface, next to nothing on the far side
			if (!bGas && Wall[I]) Fill = Beside * 0.5f;
		}
		if (Fill <= 0.f && Weight <= 0.f) continue;
		SunHere /= FMath::Max(Weight, 1.f) * 255.f;
		SkyHere /= FMath::Max(Weight, 1.f) * 255.f;
		LampHere /= FMath::Max(Weight, 1.f) * LampTop;
		if (bGas && Fill > 0.f)
		{
			// Its own shadow
			const FVector Here = CellAt(I);
			float Over = 0.f, Above = 0.f;
			for (int32 k = 1; k <= 6; ++k) { Over += FillOf(Here + ToSun * Cell * k * 1.2f); Above += FillOf(Here + FVector(0.f, 0.f, Cell * k * 1.2f)); }
			SunHere *= FMath::Exp(-Over * 0.42f) * 0.86f + 0.14f;
			SkyHere *= FMath::Exp(-Above * 0.16f);
		}
		FColor& Pixel = Pixels[(Z * SizeXY + X) + Wide * Y];
		Pixel.R = static_cast<uint8>(FMath::Clamp(Fill, 0.f, 1.f) * 255.f);
		Pixel.G = static_cast<uint8>(FMath::Clamp(SunHere, 0.f, 1.f) * 255.f);
		Pixel.B = static_cast<uint8>(FMath::Clamp(SkyHere, 0.f, 1.f) * 255.f);
		Pixel.A = static_cast<uint8>(FMath::Sqrt(FMath::Clamp(LampHere, 0.f, 1.f)) * 255.f);
	}
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Wide, SizeXY);
	Cells->UpdateTextureRegions(0, 1, Region, Wide * sizeof(FColor), sizeof(FColor), reinterpret_cast<uint8*>(Pixels),
		[](uint8* Data, const FUpdateTextureRegion2D* Used) { delete[] reinterpret_cast<FColor*>(Data); delete Used; });
}

void ASmokeCloud::Show()
{
	const float Now = GetWorld()->GetTimeSeconds(), Old = Age();
	// The cells only change while it grows
	if (PaintedAt < GrowSeconds + 0.3f && Old - PaintedAt > 0.03f) { Paint(); PaintedAt = Old; }
	const float Thin = FMath::SmoothStep(StandSeconds, StandSeconds + FadeSeconds, Old);
	const float Glow = Now < GlowUntil ? 1.f : FMath::Max(0.f, 1.f - (Now - GlowUntil) * 9.f);
	Copy->SetVectorParameterValue(TEXT("State"), FLinearColor(Old, Thin, Glow, PerMetre));
	Copy->SetVectorParameterValue(TEXT("Glow"), FLinearColor(GlowAt));
	Copy->SetVectorParameterValue(TEXT("ToSun"), FLinearColor(ToSun));
	Copy->SetVectorParameterValue(TEXT("SunLight"), SunColor);
	Copy->SetVectorParameterValue(TEXT("Lamp"), LampColor * LampTop);
	static const TArray<FName> NamesA = [] { TArray<FName> N; for (int32 i = 0; i < MaxGaps; ++i) N.Add(*FString::Printf(TEXT("GapA%d"), i)); return N; }();
	static const TArray<FName> NamesB = [] { TArray<FName> N; for (int32 i = 0; i < MaxGaps; ++i) N.Add(*FString::Printf(TEXT("GapB%d"), i)); return N; }();
	for (int32 i = 0; i < MaxGaps; ++i)
	{
		FLinearColor A(Gaps[i].A), B(Gaps[i].B);
		A.A = Gaps[i].Radius;
		B.A = GapLeft(Gaps[i]);
		Copy->SetVectorParameterValue(NamesA[i], A);
		Copy->SetVectorParameterValue(NamesB[i], B);
	}
}
