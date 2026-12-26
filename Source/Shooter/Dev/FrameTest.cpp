// Test: how evenly does the game run? "game.Frames <name>" starts counting, "game.Frames" writes down what it saw:
// the usual frame, the slowest of a hundred, every hitch and what took so long. docs/systems/performance.md
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "RenderTimer.h"
#include "RHIStats.h"
#include "DynamicRHI.h"

namespace FrameTest
{
	struct FFrame { float Ms, Game, Draw, Gpu; };
	TArray<FFrame> Frames;
	FString Name;
	double Last = 0.;
	FTSTicker::FDelegateHandle Ticker;

	void Write()
	{
		if (Frames.Num() < 5) return;
		TArray<float> All; float Sum = 0.f, Game = 0.f, Draw = 0.f, Gpu = 0.f;
		for (const FFrame& Each : Frames) { All.Add(Each.Ms); Sum += Each.Ms; Game += Each.Game; Draw += Each.Draw; Gpu += Each.Gpu; }
		All.Sort();
		const int32 N = All.Num();
		int32 Hitches = 0; float Lost = 0.f;
		const float Usual = All[N / 2];
		FString Worst;
		for (int32 i = 0; i < N; ++i)
		{
			if (Frames[i].Ms < FMath::Max(25.f, Usual * 2.f)) continue;
			++Hitches; Lost += Frames[i].Ms - Usual;
			if (Hitches <= 40) Worst += FString::Printf(TEXT(" #%d %.0f (game %.0f draw %.0f gpu %.0f)"), i, Frames[i].Ms, Frames[i].Game, Frames[i].Draw, Frames[i].Gpu);
		}
		UE_LOG(LogTemp, Display, TEXT("[Frames] %s: %d frames, usual %.1f ms, mean %.1f, 99 of 100 under %.1f, worst %.1f | game %.1f draw %.1f gpu %.1f | hitches %d, %.0f ms lost:%s"),
			*Name, N, Usual, Sum / N, All[FMath::Min(N - 1, N * 99 / 100)], All.Last(), Game / N, Draw / N, Gpu / N, Hitches, Lost, *Worst);
	}

	static FAutoConsoleCommand Command(TEXT("game.Frames"), TEXT("Test: counts frame times from now on under a name; without a name writes them down"),
		FConsoleCommandWithArgsDelegate::CreateStatic([](const TArray<FString>& Args)
		{
			if (Ticker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Ticker); Ticker.Reset(); Write(); }
			Frames.Reset();
			if (Args.Num() == 0) return;
			Name = Args[0];
			Last = FPlatformTime::Seconds();
			Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic([](float)
			{
				const double Now = FPlatformTime::Seconds();
				Frames.Add({ float((Now - Last) * 1000.), FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()) });
				Last = Now;
				return true;
			}));
		}));
}
#endif
