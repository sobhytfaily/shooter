// slide.Stairs [part of a name, * for all] [loud] [quit]: slides down every flight of stairs, ramp and slope of the map at a run and tells where it stops before the bottom

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Components/CapsuleComponent.h"
#include "Async/ParallelFor.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/ShooterMovementComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogSlide, Display, All);

namespace SlideTest
{
	struct FFlight { FString Name; FVector Top, Way; float Long = 0.f, Drop = 0.f; };

	static bool Under(const UWorld& World, const AActor* Me, const FVector& At, float Up, float Down, FHitResult& Hit)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideTest), false, Me);
		return World.LineTraceSingleByChannel(Hit, At + FVector(0.f, 0.f, Up), At - FVector(0.f, 0.f, Down), ECC_Pawn, Params);
	}

	/** Every way down on foot of more than 90 cm with a few steps of level floor before it, whatever it is made of: stairs, ramps, slopes */
	static void Find(const UWorld& World, const AActor* Me, TArray<FFlight>& Out)
	{
		FBox Area(ForceInit);
		for (TActorIterator<APlayerStart> It(&World); It; ++It) Area += It->GetActorLocation();
		Area = Area.ExpandBy(FVector(2500., 2500., 0.));
		FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideTest), false, Me);
		constexpr double Cell = 70.;
		auto Floor = [&](const FVector& At, double Up, double Down, FVector& Feet)
		{
			FHitResult Hit;
			if (!Under(World, Me, At, Up, Down, Hit) || Hit.bStartPenetrating || Hit.ImpactNormal.Z < 0.72) return false;
			Feet = Hit.ImpactPoint;
			return true;
		};
		auto Room = [&](const FVector& Feet) { return !World.OverlapBlockingTestByChannel(Feet + FVector(0., 0., 146.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 90.f), Params); };
		TArray<FFlight> All;
		FCriticalSection Lock;
		const int32 NX = FMath::CeilToInt(Area.GetSize().X / Cell), NY = FMath::CeilToInt(Area.GetSize().Y / Cell);
		ParallelFor(NX, [&](int32 X)
		{
			for (int32 Y = 0; Y < NY; ++Y)
			{
				double Top = Area.Max.Z + 3000.;
				for (int32 Layer = 0; Layer < 10; ++Layer)
				{
					const FVector Column(Area.Min.X + X * Cell, Area.Min.Y + Y * Cell, Top);
					FHitResult Hit;
					if (!World.LineTraceSingleByChannel(Hit, Column, FVector(Column.X, Column.Y, Area.Min.Z - 2000.), ECC_Pawn, Params)) break;
					Top = Hit.ImpactPoint.Z - 20.;
					if (Hit.bStartPenetrating) { Top -= 100.; continue; }
					const FVector Feet = Hit.ImpactPoint;
					if (Hit.ImpactNormal.Z < 0.72 || !Room(Feet)) continue;
					for (int32 Turn = 0; Turn < 8; ++Turn)
					{
						const FVector Way = FRotator(0., Turn * 45., 0.).Vector();
						FVector P = Feet, Next;
						bool bLevel = true;
						for (int32 i = 1; i <= 5 && bLevel; ++i) { bLevel = Floor(P - Way * 25., 30., 30., Next) && FMath::Abs(Next.Z - Feet.Z) < 12. && (i < 5 || Room(Next)); P = Next; }
						if (!bLevel) continue;
						P = Feet;
						int32 Flat = 0, Down = 0;
						double Lowest = Feet.Z, Long = 0.;
						for (int32 i = 1; i <= 48; ++i)
						{
							if (!Floor(P + Way * 25., 30., 52., Next) || Next.Z > P.Z + 8. || (i % 2 == 0 && !Room(Next))) break;
							P = Next;
							if (P.Z < Lowest - 2.) { Lowest = P.Z; Long = i * 25.; Flat = 0; ++Down; }
							else if (++Flat > (Down ? 3 : 2)) break;
						}
						if (Feet.Z - Lowest < 90. || Down < 3) continue;
						FFlight Each;
						Each.Name = GetNameSafe(Hit.GetActor()) + TEXT(" ") + (Cast<UStaticMeshComponent>(Hit.GetComponent()) ? GetNameSafe(Cast<UStaticMeshComponent>(Hit.GetComponent())->GetStaticMesh()) : FString());
						Each.Way = Way; Each.Top = Feet; Each.Long = Long; Each.Drop = Feet.Z - Lowest;
						FScopeLock Hold(&Lock);
						All.Add(Each);
					}
				}
			}
		});
		// One for each flight and direction: the longest way down
		All.Sort([](const FFlight& A, const FFlight& B) { return A.Drop != B.Drop ? A.Drop > B.Drop : A.Top.X != B.Top.X ? A.Top.X < B.Top.X : A.Top.Y < B.Top.Y; });
		for (const FFlight& Each : All)
			if (!Out.ContainsByPredicate([&](const FFlight& Had) { return FVector::Dist(Had.Top, Each.Top) < 260.; })) Out.Add(Each);
	}

	struct FRun
	{
		TWeakObjectPtr<AShooterCharacter> Me;
		TArray<FFlight> All;
		int32 Now = -1, Bad = 0;
		float Waited = 0.f, Age = 0.f, Slowest = 0.f, Reached = 0.f, SlideTime = 0.f, FallTime = 0.f, StuckAt = -1.f;
		FString Why, Began;
		bool bLoud = false, bLeave = false;

		void Next()
		{
			++Now;
			Age = SlideTime = FallTime = Reached = 0.f;
			StuckAt = -1.f;
			Why.Reset();
			Slowest = 5000.f;
			if (!All.IsValidIndex(Now)) return;
			const FFlight& F = All[Now];
			AShooterCharacter* Who = Me.Get();
			const float Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			// As far back from the edge as the floor up there goes
			FVector Start = F.Top;
			for (float Back = 30.f; Back <= 150.f; Back += 30.f)
			{
				FHitResult Hit;
				const FVector P = F.Top - F.Way * Back;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideTest), false, Who);
				if (!Under(*Who->GetWorld(), Who, P, 60.f, 40.f, Hit) || FMath::Abs(Hit.ImpactPoint.Z - F.Top.Z) > 25.f) break;
				const FVector Middle = Hit.ImpactPoint + FVector(0.f, 0.f, 92.f);
				if (Who->GetWorld()->OverlapBlockingTestByChannel(Middle, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(36.f, 86.f), Params)) break;
				Start = Hit.ImpactPoint;
			}
			UShooterMovementComponent* Legs = CastChecked<UShooterMovementComponent>(Who->GetCharacterMovement());
			Who->UnCrouch();
			Legs->SetMovementMode(MOVE_Walking);
			Who->TeleportTo(Start + FVector(0.f, 0.f, Half + 14.f), F.Way.Rotation(), false, true);
			if (Who->GetController()) Who->GetController()->SetControlRotation(F.Way.Rotation());
			Legs->Velocity = FVector::ZeroVector;
		}

		bool Tick(float Dt)
		{
			AShooterCharacter* Who = Me.Get();
			if (Who == nullptr) return false;
			if (!All.IsValidIndex(Now)) { UE_LOG(LogSlide, Display, TEXT("[Slide] done: %d flights, %d stuck"), All.Num(), Bad); if (bLeave) FPlatformMisc::RequestExit(false); return false; }
			const FFlight& F = All[Now];
			UShooterMovementComponent* Legs = CastChecked<UShooterMovementComponent>(Who->GetCharacterMovement());
			const float Before = Age;
			Age += Dt;
			if (Age < 0.8f && Before < 0.4f && Age >= 0.4f) Who->UnCrouch();
			if (Age < 0.8f) return true;   // the cooldown of the last slide, and standing on the floor
			if (Before < 0.8f)
			{
				if (Who->bIsCrouched || !Legs->IsMovingOnGround()) { Age = Before; if ((Waited += Dt) < 1.f) return true; }   // still coming down from the last one
				Waited = 0.f;
				Began = FString::Printf(TEXT("mode %d crouched %d"), (int32)Legs->MovementMode, (int32)Who->bIsCrouched);
				Age = FMath::Max(Age, 0.8f);
				Legs->Velocity = F.Way * 650.f;
				Who->Crouch();
				return true;
			}
			const FVector At = Who->GetActorLocation();
			const float Feet = At.Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const float Speed = Who->GetVelocity().Size2D(), Along = FVector::DotProduct(At - F.Top, F.Way), Down = F.Top.Z - Feet;
			FHitResult InTheWay;
			if (bLoud) Who->GetWorld()->SweepSingleByChannel(InTheWay, At, At + F.Way * 15., FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 1.f), FCollisionQueryParams(SCENE_QUERY_STAT(SlideTest), false, Who));
			if (bLoud) UE_LOG(LogSlide, Display, TEXT("[Slide]   %.3f along %.0f down %.0f speed %.0f z %.0f mode %d.%d crouch %d %s %.0f"), Age - 0.8f, Along, Down, Speed, Who->GetVelocity().Z, (int32)Legs->MovementMode, (int32)Legs->CustomMovementMode, Who->bIsCrouched, InTheWay.bBlockingHit ? *InTheWay.GetActor()->GetActorNameOrLabel() : TEXT("-"), InTheWay.bBlockingHit ? InTheWay.ImpactPoint.Z - Feet : 0.);
			if (Legs->IsSliding()) SlideTime += Dt; else if (Legs->IsFalling()) FallTime += Dt;
			Reached = FMath::Max(Reached, Down);
			const bool bBottom = Down > F.Drop - 22.f;
			if (!bBottom) Slowest = FMath::Min(Slowest, Speed);
			const bool bStuck = !bBottom && Age > 0.9f && !Legs->IsFalling() && (Speed < 230.f || !Legs->IsSliding());
			if (bStuck && StuckAt < 0.f)
			{
				// What stands there, or on what it stopped
				StuckAt = Along;
				FHitResult Wall;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideTest), false, Who);
				const float Half = Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				Who->GetWorld()->SweepSingleByChannel(Wall, At, At + F.Way * 25.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, Half - 1.f), Params);
				Why = Wall.bBlockingHit ? FString::Printf(TEXT("against %s %.0f high, facing %.2f"), Wall.GetActor() ? *Wall.GetActor()->GetActorNameOrLabel() : TEXT("-"), Wall.ImpactPoint.Z - Feet, Wall.ImpactNormal.Z) : FString::Printf(TEXT("nothing there, floor %.2f, began %s"), Legs->CurrentFloor.HitResult.ImpactNormal.Z, *Began);

			}
			if (!bBottom && Age < 4.5f && !(StuckAt >= 0.f && Age > 3.f)) return true;
			const bool bFine = bBottom && StuckAt < 0.f;
			Bad += !bFine;
			UE_LOG(LogSlide, Display, TEXT("[Slide] %s %s: drop %.0f long %.0f, came down %.0f in %.2f s, slowest %.0f, end %.0f, slid %.2f fell %.2f, stuck at %.0f | %s | top %.0f %.0f %.0f yaw %.0f"), bFine ? TEXT("ok   ") : TEXT("STUCK"), *F.Name, F.Drop, F.Long, Reached, Age - 0.8f, Slowest, Speed, SlideTime, FallTime, StuckAt, *Why,
				F.Top.X, F.Top.Y, F.Top.Z, F.Way.Rotation().Yaw);
			Next();
			return true;
		}
	};

	static FAutoConsoleCommandWithWorldAndArgs Command(TEXT("slide.Stairs"), TEXT("Slides down every flight of stairs. slide.Stairs [part of a name] [loud]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		TSharedRef<FRun> Run = MakeShared<FRun>();
		for (TActorIterator<AShooterCharacter> It(World); It; ++It) if (It->IsPlayerControlled() && It->IsLocallyControlled()) Run->Me = *It;
		if (!Run->Me.IsValid()) return;
		Find(*World, Run->Me.Get(), Run->All);
		if (Args.Num() && Args[0] != TEXT("*")) Run->All.RemoveAll([&](const FFlight& Each) { return !Each.Name.Contains(Args[0]); });
		// at=X,Y: only the ways down that begin there
		for (const FString& Arg : Args)
		{
			FString X, Y;
			if (Arg.StartsWith(TEXT("at=")) && Arg.Mid(3).Split(TEXT(","), &X, &Y)) Run->All.RemoveAll([&](const FFlight& Each) { return FVector::Dist2D(Each.Top, FVector(FCString::Atof(*X), FCString::Atof(*Y), 0.)) > 60.; });
		}
		Run->bLoud = Args.Contains(TEXT("loud"));
		Run->bLeave = Args.Contains(TEXT("quit"));
		UE_LOG(LogSlide, Display, TEXT("[Slide] %d flights"), Run->All.Num());
		Run->Next();
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Run](float Dt) { return Run->Tick(Dt); }));
	}));
	// Two machines: the host sets the other player before every way down with a run-up, one after the other (slide.Other <seconds>), and that player's
	// own machine, which keeps W and the sprint down, crouches after four metres of running (slide.Follow)
	static FAutoConsoleCommandWithWorldAndArgs Other(TEXT("slide.Other"), TEXT("The host: another player to every way down with a run-up"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		TWeakObjectPtr<AShooterCharacter> Who;
		for (TActorIterator<AShooterCharacter> It(World); It; ++It) if (It->IsPlayerControlled() && !It->IsLocallyControlled()) Who = *It;
		if (!Who.IsValid()) { UE_LOG(LogSlide, Display, TEXT("[Slide] nobody else here")); return; }
		TArray<FFlight> All;
		Find(*World, Who.Get(), All);
		TArray<FVector> From;
		TArray<FFlight> Good;
		for (const FFlight& F : All)
		{
			FCollisionQueryParams Params(SCENE_QUERY_STAT(SlideTest), false, Who.Get());
			FHitResult Hit;
			const FVector Back = F.Top - F.Way * 480.f;
			if (!Under(*World, Who.Get(), Back, 60.f, 60.f, Hit) || FMath::Abs(Hit.ImpactPoint.Z - F.Top.Z) > 25.f) continue;
			FHitResult Way;
			if (World->SweepSingleByChannel(Way, Hit.ImpactPoint + FVector(0., 0., 125.), F.Top + FVector(0., 0., 125.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), Params)) continue;
			Good.Add(F); From.Add(Hit.ImpactPoint);
		}
		UE_LOG(LogSlide, Display, TEXT("[Slide] %d of %d with a run-up"), Good.Num(), All.Num());
		const int32 Part = Args.Num() ? FMath::Max(FCString::Atoi(*Args[0]), 1) : 1, First = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 0;   // every n-th, from there
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Who, Good, From, Part, i = First - Part, Age = 100.f, Down = 0.f, Slow = 0.f, Slid = 0.f](float Dt) mutable
		{
			AShooterCharacter* Me = Who.Get();
			if (Me == nullptr) return false;
			const UShooterMovementComponent* Legs = CastChecked<UShooterMovementComponent>(Me->GetCharacterMovement());
			if (i >= 0)
			{
				const FFlight& F = Good[i];
				const float Now = F.Top.Z - (Me->GetActorLocation().Z - Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
				Down = FMath::Max(Down, Now);
				Slid += Legs->IsSliding() ? Dt : 0.f;
				if (Now > 15.f && Down < F.Drop - 22.f) Slow = FMath::Min(Slow, Me->GetVelocity().Size2D());
				if ((Age += Dt) < 4.f && Down < F.Drop - 22.f) return true;   // and then as long as a slide needs before the next one
				if (Age < 3.8f) return true;
				UE_LOG(LogSlide, Display, TEXT("[Slide] other %s drop %.0f came down %.0f slowest %.0f slid %.2f %s"), Down > F.Drop - 22.f && Slow > 230.f ? TEXT("ok   ") : TEXT("STUCK"), F.Drop, Down, Slow, Slid, *F.Name);
			}
			if ((i += Part) >= Good.Num()) { UE_LOG(LogSlide, Display, TEXT("[Slide] other done")); return false; }
			Age = Down = Slid = 0.f; Slow = 5000.f;
			Me->TeleportTo(From[i] + FVector(0., 0., 106.), Good[i].Way.Rotation(), false, true);
			if (APlayerController* PC = Cast<APlayerController>(Me->GetController())) PC->ClientSetRotation(Good[i].Way.Rotation());
			return true;
		}));
	}));

	static FAutoConsoleCommandWithWorldAndArgs Follow(TEXT("slide.Follow"), TEXT("The other player: crouches after four metres of running"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Weak = TWeakObjectPtr<UWorld>(World), Last = FVector::ZeroVector, From = FVector::ZeroVector, bDone = true, Low = 0.f](float Dt) mutable
		{
			UWorld* W = Weak.Get();
			if (W == nullptr) return false;
			APlayerController* PC = W->GetFirstPlayerController();
			AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
			if (Me == nullptr) return true;
			const FVector At = Me->GetActorLocation();
			if (FVector::Dist(At, Last) > 300.) { From = At; bDone = false; Me->UnCrouch(); }
			Last = At;
			if (!bDone && FVector::Dist2D(At, From) > 400.) { bDone = true; Low = 2.f; Me->Crouch(); }
			else if (Low > 0.f && (Low -= Dt) <= 0.f) Me->UnCrouch();
			return true;
		}));
	}));
}

#endif
