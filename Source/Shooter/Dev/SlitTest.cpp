// Test: "climb.Slits [part of a name]" looks straight through every solid thing that was placed on the map, in lines 8 mm apart, and writes each
// narrow gap (under 15 cm, with something on both sides) one could see and shoot through

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

#if !UE_BUILD_SHIPPING
DEFINE_LOG_CATEGORY_STATIC(LogSlits, Display, All);

static FAutoConsoleCommandWithWorldAndArgs GSlits(TEXT("climb.Slits"), TEXT("Test: writes the narrow gaps one can see through"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr) return;
		const double Began = FPlatformTime::Seconds();
		constexpr double Step = 0.8, Widest = 15.;
		int32 Things = 0, Rays = 0, Bad = 0;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
			if (Mesh == nullptr || Mesh->GetStaticMesh() == nullptr || !Mesh->IsVisible() || It->IsHidden() || Mesh->GetCollisionResponseToChannel(ECC_Visibility) != ECR_Block) continue;
			const FString Name = Mesh->GetStaticMesh()->GetName();
			if (Args.Num() && !Name.Contains(Args[0])) continue;
			// In its own directions, so a turned one is looked through as straight as the others
			const FTransform At = Mesh->GetComponentTransform();
			const FBox Box = Mesh->GetStaticMesh()->GetBoundingBox();
			const FVector Size = Box.GetSize() * At.GetScale3D().GetAbs();
			if (Size.Z < 60. || FMath::Max(Size.X, Size.Y) < 60.) continue;
			++Things;
			TArray<FString> Found;
			for (int32 Way = 0; Way < 2; ++Way)
			{
				const int32 Side = 1 - Way;
				if (Size[Way] > 900.) continue;   // nobody looks along the whole of a wall
				// U: across, V: up, both 0 to 1
				auto Point = [&](double Deep, double U, double V)
				{
					FVector P;
					P[Way] = FMath::Lerp(Box.Min[Way], Box.Max[Way], Deep);
					P[Side] = FMath::Lerp(Box.Min[Side], Box.Max[Side], U);
					P.Z = FMath::Lerp(Box.Min.Z, Box.Max.Z, V);
					return At.TransformPosition(P);
				};
				auto Look = [&](bool bUp, double Fixed)
				{
					const double Length = bUp ? Size.Z : Size[Side];
					const int32 Num = FMath::CeilToInt(Length / Step);
					int32 OpenFrom = -1;
					bool bSolid = false;
					for (int32 i = 0; i <= Num; ++i)
					{
						const double T = double(i) / Num;
						const FVector From = bUp ? Point(-0.02, Fixed, T) : Point(-0.02, T, Fixed), To = bUp ? Point(1.02, Fixed, T) : Point(1.02, T, Fixed);
						FHitResult Hit;
						++Rays;
						const bool bHit = World->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(Slits), true));
						if (!bHit) { if (bSolid && OpenFrom < 0) OpenFrom = i; continue; }
						if (OpenFrom >= 0 && (i - OpenFrom) * Step < Widest)
						{
							const double M = (OpenFrom + i - 1) * 0.5 / Num;
							const FVector Mid = bUp ? Point(0.5, Fixed, M) : Point(0.5, M, Fixed);
							Found.Add(FString::Printf(TEXT("%s %.1f cm at %.0f %.0f %.0f"), bUp ? TEXT("lying") : TEXT("standing"), (i - OpenFrom) * Step, Mid.X, Mid.Y, Mid.Z));
						}
						OpenFrom = -1;
						bSolid = true;
					}
				};
				for (const double U : { 0.13, 0.31, 0.56, 0.78 }) Look(true, U);
				for (const double V : { 0.22, 0.45, 0.7 }) Look(false, V);
			}
			if (Found.Num() == 0) continue;
			++Bad;
			UE_LOG(LogSlits, Display, TEXT("[Slit] %s (%s): %d | %s"), *Name, *It->GetName(), Found.Num(), *FString::Join(TArrayView<FString>(Found).Left(FMath::Min(4, Found.Num())), TEXT(" ; ")));
		}
		UE_LOG(LogSlits, Display, TEXT("[Slit] done: %d things, %d with slits, %d rays, %.1f s"), Things, Bad, Rays, FPlatformTime::Seconds() - Began);
	}));
#endif
