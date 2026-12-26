// The ground of a map as bots divide it among themselves.

#include "BotGround.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Shooter/AI/BotHintPoint.h"
#include "Shooter/PlayerStart/TeamPlayerStart.h"

namespace BotSplit
{
#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Switch(TEXT("bot.Split"), 1, TEXT("Test: 0 = bots do not divide the map among themselves, as before."));
	bool IsOn() { return Switch.GetValueOnGameThread() != 0; }
#else
	bool IsOn() { return true; }
#endif
}

namespace
{
	constexpr float CellSize = 1800.f;
	constexpr float Storey = 220.f;       // so much higher is another floor
	constexpr int32 Samples = 10;         // around each area

	FIntPoint CellOf(const FVector& At) { return FIntPoint(FMath::FloorToInt32(At.X / CellSize), FMath::FloorToInt32(At.Y / CellSize)); }

	float WayLength(UWorld* World, const FVector& From, const FVector& To)
	{
		const UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(World, From, To);
		return Path && Path->IsValid() && !Path->IsPartial() ? Path->GetPathLength() : -1.f;
	}
}

FBotGround& FBotGround::Get(UWorld* World, const FVector& Near)
{
	static FBotGround Ground;
	if (Ground.Of.Get() != World) { Ground = FBotGround(); Ground.Of = World; }
	// The navigation may still be loading with the map
	if (World && Ground.Areas.Num() == 0 && World->GetTimeSeconds() - Ground.TriedAt > 2.f)
	{
		Ground.TriedAt = World->GetTimeSeconds();
		Ground.Build(World, Near);
	}
	return Ground;
}

void FBotGround::Build(UWorld* World, const FVector& Near)
{
	const UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (Nav == nullptr) return;
	auto Add = [this](const FVector& At)
	{
		const FIntPoint Cell = CellOf(At);
		for (auto It = Cells.CreateConstKeyIterator(Cell); It; ++It)
		{
			FBotArea& Known = Areas[It.Value()];
			if (FMath::Abs(Known.Spots[0].Z - At.Z) >= Storey) continue;
			if (Known.Spots.Num() < 24) Known.Spots.Add(At);
			return;
		}
		Cells.Add(Cell, Areas.AddDefaulted());
		Areas.Last().Spots.Add(At);
	};
	// From area to area, as far as somebody can walk. One big search instead finds most of its places round the point it starts from
	FNavLocation Point;
	if (!Nav->GetRandomReachablePointInRadius(Near, 600.f, Point)) return;
	Add(Point.Location);
	for (int32 i = 0; i < Areas.Num() && i < 400; ++i)
	{
		const FVector From = Areas[i].Spots[0];
		for (int32 k = 0; k < Samples; ++k) if (Nav->GetRandomReachablePointInRadius(From, CellSize * 1.5f, Point)) Add(Point.Location);
	}
	// Every area counts the same
	TArray<FVector> Points;
	for (const FBotArea& Area : Areas) Points.Add(Area.Spots[0]);

	FVector Centre = FVector::ZeroVector;
	for (const FVector& At : Points) Centre += At / Points.Num();
	// The line everybody moves along: from base to base, or the long side of the map
	FVector Base[2] = { FVector::ZeroVector, FVector::ZeroVector };
	int32 Count[2] = { 0, 0 };
	for (TActorIterator<ATeamPlayerStart> It(World); It; ++It) { const int32 i = It->Team == ETeam::ET_GreenTeam ? 0 : 1; Base[i] += It->GetActorLocation(); ++Count[i]; }
	FVector Line;
	if (Count[0] && Count[1]) Line = (Base[1] / Count[1] - Base[0] / Count[0]).GetSafeNormal2D();
	else
	{
		double XX = 0., YY = 0., XY = 0.;
		for (const FVector& At : Points) { const FVector D = At - Centre; XX += D.X * D.X; YY += D.Y * D.Y; XY += D.X * D.Y; }
		const double Angle = 0.5 * FMath::Atan2(2. * XY, XX - YY);
		Line = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
	}
	const FVector Across(-Line.Y, Line.X, 0.f);
	TArray<float> Far, Side, Way;
	for (const FVector& At : Points) { Far.Add(FVector::Dist2D(At, Centre)); Side.Add(FVector::DotProduct(At, Across)); Way.Add(FVector::DotProduct(At, Line)); }
	Far.Sort(); Side.Sort(); Way.Sort();
	auto Share = [](const TArray<float>& Sorted, float Value) { return float(Algo::LowerBound(Sorted, Value)) / Sorted.Num(); };

	for (FBotArea& Area : Areas)
	{
		FVector Mean = FVector::ZeroVector;
		for (const FVector& At : Area.Spots) Mean += At / Area.Spots.Num();
		Area.At = Area.Spots[0];
		for (const FVector& At : Area.Spots) if (FVector::DistSquared(At, Mean) < FVector::DistSquared(Area.At, Mean)) Area.At = At;
		Area.Middle = Share(Far, FVector::Dist2D(Area.At, Centre));
		Area.Aside = Share(Side, FVector::DotProduct(Area.At, Across)) * 2.f - 1.f;
		Area.Along = Share(Way, FVector::DotProduct(Area.At, Line));
		for (auto It = Cells.CreateConstKeyIterator(CellOf(Area.At)); It; ++It) Area.bHigh |= Areas[It.Value()].Spots[0].Z < Area.Spots[0].Z - Storey;
	}
	for (TActorIterator<ABotHintPoint> It(World); It; ++It) if (const int32 i = Find(It->GetActorLocation()); i != INDEX_NONE) Areas[i].Hints.Add(*It);
	UE_LOG(LogTemp, Log, TEXT("[BotGround] %d areas"), Areas.Num());
}

int32 FBotGround::Find(const FVector& At) const
{
	int32 Best = INDEX_NONE;
	float Nearest = Storey * 1.4f;
	for (auto It = Cells.CreateConstKeyIterator(CellOf(At)); It; ++It)
	{
		// The middle of a soldier is a little less than a metre over the ground
		const float Gap = FMath::Abs(Areas[It.Value()].Spots[0].Z + 60.f - At.Z);
		if (Gap < Nearest) { Nearest = Gap; Best = It.Value(); }
	}
	return Best;
}

bool FBotGround::FindWayRound(UWorld* World, const FVector& From, const FVector& To, float Side, FVector& Out, float MostDetour) const
{
	const FVector Line = (To - From) * FVector(1., 1., 0.);
	const float Length = Line.Size();
	if (Length < 2500.f || Side == 0.f) return false;
	const FVector Ahead = Line / Length, Across(-Ahead.Y, Ahead.X, 0.f);
	TArray<TPair<float, FVector>> Ways;
	for (const FBotArea& Area : Areas)
	{
		if (Area.bHigh) continue;
		const FVector Spot = Area.Spots[FMath::RandHelper(Area.Spots.Num())];
		const float Done = FVector::DotProduct(Spot - From, Ahead) / Length, Off = FVector::DotProduct(Spot - From, Across) / Length * FMath::Sign(Side);
		if (Done < 0.25f || Done > 0.8f || Off < 0.12f || Off > 0.7f) continue;
		Ways.Add({ FMath::Abs(Off - 0.36f) + FMath::Abs(Done - 0.5f) * 0.3f + FMath::FRand() * 0.15f, Spot });
	}
	if (Ways.Num() == 0) return false;
	Ways.Sort([](const TPair<float, FVector>& A, const TPair<float, FVector>& B) { return A.Key < B.Key; });
	const float Straight = WayLength(World, From, To);
	if (Straight <= 0.f) return false;
	for (int32 i = 0; i < FMath::Min(Ways.Num(), 4); ++i)
	{
		const float First = WayLength(World, From, Ways[i].Value), Second = First > 0.f ? WayLength(World, Ways[i].Value, To) : -1.f;
		// A detour, but not a trip
		if (Second <= 0.f || First + Second > Straight * MostDetour + 600.f) continue;
		Out = Ways[i].Value;
		return true;
	}
	return false;
}
