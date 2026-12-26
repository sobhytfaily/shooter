// Test: where can somebody get to by jumping who should not be there? Looks at every place on the map where feet find a hold, begins at the spawn points and jumps from
// place to place as far and as high as a soldier can. climb.Spots writes them all to Saved/Climb/<map>.csv; docs/maps/no_climb.py puts invisible barriers over the bad ones
//   climb.Spots [speed] [reach in cm, 0: the soldier's own] [open: as if the barriers were not there] [first: does not go on from a place that will be closed anyway]
//   climb.Try [open]   a real soldier runs, jumps and draws up the legs at every place in Saved/Climb/<map>_try.csv (x,y,z,fx,fy,fz), and what they stand on in the end counts

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Async/ParallelFor.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Containers/Ticker.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "NavigationSystem.h"
#include "Shooter/ShooterCharacter.h"

namespace ClimbTest
{
	constexpr float Cell = 25.f;
	struct FSpot { FVector Feet; int32 X, Y; uint8 How = 0; uint8 Tries = 0; int32 From = -1; TWeakObjectPtr<UPrimitiveComponent> On; };   // How: 0 out of reach, 1 on foot, 2 with jumps

	void Barriers(UWorld* World, bool bOn)
	{
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It) if (It->GetActorNameOrLabel().StartsWith(TEXT("NoClimb"))) It->SetActorEnableCollision(bOn);
	}

	struct FTry { FVector To, From; bool bUp = false; };
	struct FTrial
	{
		TWeakObjectPtr<AShooterCharacter> Me;
		TArray<FTry> All;
		int32 Now = 0, Way = 0;   // Way: with and without drawing up the legs
		float Time = -1.f;
		bool bTucked = false;

		bool Tick(float)
		{
			AShooterCharacter* Soldier = Me.Get();
			UWorld* World = Soldier ? Soldier->GetWorld() : nullptr;
			if (World == nullptr) return false;
			UCharacterMovementComponent* Legs = Soldier->GetCharacterMovement();
			const float Delta = World->GetDeltaSeconds(), Tall = Soldier->GetClass()->GetDefaultObject<AShooterCharacter>()->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
			while (All.IsValidIndex(Now) && Way >= 2) { Way = 0; ++Now; }
			if (!All.IsValidIndex(Now))
			{
				int32 Ups = 0;
				for (const FTry& T : All) if (T.bUp) { ++Ups; UE_LOG(LogTemp, Display, TEXT("[Climb] up at %s from %s"), *T.To.ToCompactString(), *T.From.ToCompactString()); }
				UE_LOG(LogTemp, Display, TEXT("[Climb] tried %d places for real, got up at %d"), All.Num(), Ups);
				return false;
			}
			FTry& T = All[Now];
			const FVector Flat = (T.To - T.From) * FVector(1., 1., 0.), Dir = Flat.GetSafeNormal();
			if (Time < 0.f)
			{
				Legs->bWantsToCrouch = false; bTucked = false; Time = 0.f;
				Soldier->TeleportTo(T.From + FVector(0., 0., Tall + 3.), Dir.Rotation(), false, true);
				Legs->Velocity = FVector::ZeroVector;
				return true;
			}
			Time += Delta;
			const float G = -Legs->GetGravityZ();
			if (Time > 0.25f && Time - Delta <= 0.25f)
			{
				const float V = Legs->JumpZVelocity, Rise = FMath::Min(T.To.Z - T.From.Z, V * V / (2.f * G) - 2.f), Fly = (V + FMath::Sqrt(FMath::Max(0.f, V * V - 2.f * G * Rise))) / G;
				Legs->Velocity = Dir * FMath::Clamp(Flat.Size() / Fly * 1.15f, 250.f, 750.f);
				Soldier->ACharacter::Jump();
			}
			if (Time > 0.25f) Soldier->AddMovementInput(Dir, 1.f, true);
			if (Time > 0.36f && !bTucked && Way != 1) { Legs->bWantsToCrouch = true; bTucked = true; }
			const FVector Feet = Soldier->GetActorLocation() - FVector(0., 0., Soldier->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
			const bool bUp = Time > 0.45f && Legs->IsMovingOnGround() && FMath::Abs(Feet.Z - T.To.Z) < 25.f;
			T.bUp |= bUp;
			if (bUp || Time > 1.3f) { Soldier->StopJumping(); Way = T.bUp ? 2 : Way + 1; Time = -1.f; }
			return true;
		}
	};

	void Try(const TArray<FString>& Args, UWorld* World)
	{
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		TSharedRef<FTrial> Trial = MakeShared<FTrial>();
		Trial->Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (!Trial->Me.IsValid()) return;
		Trial->Me->SetCanBeDamaged(false);
		Barriers(World, !Args.Contains(TEXT("open")));
		TArray<FString> Lines;
		FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectSavedDir() / TEXT("Climb") / World->GetMapName() + TEXT("_try.csv")));
		for (const FString& Line : Lines)
		{
			TArray<FString> P;
			if (Line.ParseIntoArray(P, TEXT(",")) < 6) continue;
			FTry& T = Trial->All.AddDefaulted_GetRef();
			T.To = FVector(FCString::Atof(*P[0]), FCString::Atof(*P[1]), FCString::Atof(*P[2])); T.From = FVector(FCString::Atof(*P[3]), FCString::Atof(*P[4]), FCString::Atof(*P[5]));
		}
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Trial](float D) { return Trial->Tick(D); }));
	}
	FAutoConsoleCommandWithWorldAndArgs TryCommand(TEXT("climb.Try"), TEXT("Test: a real soldier jumps at the places in Saved/Climb/<map>_try.csv"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Try));

	void Run(const TArray<FString>& Args, UWorld* World)
	{
		if (World) Barriers(World, !Args.Contains(TEXT("open")));
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		UNavigationSystemV1* Nav = World ? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World) : nullptr;
		const ANavigationData* Data = Nav ? Nav->GetDefaultNavDataInstance() : nullptr;
		if (Me == nullptr || Data == nullptr) { UE_LOG(LogTemp, Error, TEXT("[Climb] no soldier or no navigation")); return; }
		const UCharacterMovementComponent* Legs = Me->GetCharacterMovement();
		const AShooterCharacter* Plain = Me->GetClass()->GetDefaultObject<AShooterCharacter>();
		const float Radius = Plain->GetCapsuleComponent()->GetUnscaledCapsuleRadius(), Half = Legs->GetCrouchedHalfHeight(), Tall = Plain->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
		const float G = -World->GetGravityZ() * Plain->GetCharacterMovement()->GravityScale, V0 = Plain->GetCharacterMovement()->JumpZVelocity;
		const float Speed = Args.Num() ? FCString::Atof(*Args[0]) : 750.f;
		const float Reach = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f;
		const float Up = Reach > 0.f ? Reach : V0 * V0 / (2.f * G) + (Tall - Half) + 5.f;   // legs drawn up in the air
		const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius - 1.f, Half - 1.f);
		FCollisionQueryParams Q(SCENE_QUERY_STAT(Climb), false);
		for (TActorIterator<APawn> It(World); It; ++It) Q.AddIgnoredActor(*It);
		const double Began = FPlatformTime::Seconds();

		// Where feet find a hold, floor by floor
		FBox All(ForceInit);
		for (TActorIterator<APlayerStart> It(World); It; ++It) All += It->GetActorLocation();
		All = All.ExpandBy(FVector(2200.f, 2200.f, 0.f));
		All = FBox(FVector(FMath::Max(All.Min.X, Data->GetBounds().Min.X - 300.), FMath::Max(All.Min.Y, Data->GetBounds().Min.Y - 300.), 0.), FVector(FMath::Min(All.Max.X, Data->GetBounds().Max.X + 300.), FMath::Min(All.Max.Y, Data->GetBounds().Max.Y + 300.), 0.));
		const int32 NX = FMath::CeilToInt32(All.GetSize().X / Cell), NY = FMath::CeilToInt32(All.GetSize().Y / Cell);
		const float Roof = 2200.f, Floor = (float)Data->GetBounds().Min.Z - 200.f;
		TArray<FSpot> Spots;
		TArray<TArray<int32, TInlineAllocator<4>>> At; At.SetNum(NX * NY);
		TArray<TArray<FSpot>> Rows; Rows.SetNum(NX);
		ParallelFor(NX, [&](int32 X)
		{
			for (int32 Y = 0; Y < NY; ++Y)
			{
				const int32 First = Rows[X].Num();
				for (int32 Sub = 0; Sub < 9; ++Sub)   // a ledge a hand wide holds the feet and would slip through one look for each cell
				{
					const FVector2D P(All.Min.X + (X + (Sub % 3 * 2 + 1) / 6.f) * Cell, All.Min.Y + (Y + (Sub / 3 * 2 + 1) / 6.f) * Cell);
					float Z = Roof;
					for (int32 Try = 0; Try < 250 && Z > Floor; ++Try)
					{
						FHitResult Hit;
						if (!World->SweepSingleByChannel(Hit, FVector(P, Z), FVector(P, Floor), FQuat::Identity, ECC_Pawn, Body, Q)) break;
						if (Hit.bStartPenetrating) { Z -= 12.f; continue; }
						const FVector Feet = Hit.Location - FVector(0.f, 0.f, Half);
						bool bNew = Legs->IsWalkable(Hit) && FVector2D::Distance(FVector2D(Hit.ImpactPoint), P) < Radius - 8.f;
						for (int32 i = First; bNew && i < Rows[X].Num(); ++i) bNew = FMath::Abs(Rows[X][i].Feet.Z - Feet.Z) > 12.f;
						if (bNew)
						{
							FSpot& New = Rows[X].AddDefaulted_GetRef();
							New.Feet = Feet; New.X = X; New.Y = Y; New.On = Hit.GetComponent();
						}
						Z = Hit.Location.Z - Half * 2.f - 10.f;
					}
				}
			}
		});
		for (const TArray<FSpot>& Row : Rows) for (const FSpot& One : Row) At[One.X * NY + One.Y].Add(Spots.Add(One));

		// On foot: what the navigation reaches from a spawn point, ladders and jumps of the bots included
		FVector Home = FVector::ZeroVector;
		for (TActorIterator<APlayerStart> It(World); It; ++It) { Home = It->GetActorLocation(); break; }
		TMap<NavNodeRef, bool> Known;
		TArray<int32> Queue;
		for (int32 i = 0; i < Spots.Num(); ++i)
		{
			FNavLocation On;
			if (!Nav->ProjectPointToNavigation(Spots[i].Feet, On, FVector(35.f, 35.f, 45.f))) continue;
			bool* Way = Known.Find(On.NodeRef);
			if (Way == nullptr)
			{
				FPathFindingQuery Ask(Me, *Data, Home, On.Location);
				Way = &Known.Add(On.NodeRef, Nav->TestPathSync(Ask, EPathFindingMode::Regular));
			}
			if (*Way) { Spots[i].How = 1; Queue.Add(i); }
		}
		const int32 OnFoot = Queue.Num();

		const auto Free = [&](const FVector& A, const FVector& B) { FHitResult Hit; return A.Equals(B, .5f) || !World->SweepSingleByChannel(Hit, A, B, FQuat::Identity, ECC_Pawn, Body, Q); };
		const FVector Mid(0.f, 0.f, Half + 3.f);
		const int32 Far = FMath::CeilToInt32(Speed * 2.f * V0 / G / Cell) + 3;
		int64 Sweeps = 0;
		// The rule of no_climb.py: more than a chest over the floor beside it, and nothing one may stand on
		const bool bFirst = Args.Contains(TEXT("first"));
		const auto Closed = [&](const FSpot& S)
		{
			const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(S.On.Get());
			const FString Name = Mesh ? GetNameSafe(Mesh->GetStaticMesh()) : FString(), Actor = Mesh && Mesh->GetOwner() ? Mesh->GetOwner()->GetActorNameOrLabel() : FString();
			for (const TCHAR* Stay : { TEXT("SM_Prop_Crate"), TEXT("SM_Veh_"), TEXT("SM_Prop_Gastank"), TEXT("SM_Prop_Generator"), TEXT("SM_Prop_Gunrack") }) if (Name.StartsWith(Stay)) return false;
			if (Actor.StartsWith(TEXT("OT_Stair"))) return false;
			float Ground = -MAX_flt;
			for (int32 D = 0; D <= 12 && !(D > 4 && Ground > -MAX_flt); ++D)
				for (int32 X = FMath::Max(0, S.X - D); X <= FMath::Min(NX - 1, S.X + D); ++X) for (int32 Y = FMath::Max(0, S.Y - D); Y <= FMath::Min(NY - 1, S.Y + D); ++Y)
					if (FMath::Max(FMath::Abs(X - S.X), FMath::Abs(Y - S.Y)) == D) for (const int32 K : At[X * NY + Y]) if (Spots[K].How == 1 && Spots[K].Feet.Z <= S.Feet.Z + 20.f) Ground = FMath::Max(Ground, (float)Spots[K].Feet.Z);
			return S.Feet.Z - Ground >= 150.f;
		};
		for (int32 Next = 0; Next < Queue.Num(); ++Next)
		{
			const int32 I = Queue[Next];
			if (bFirst && Spots[I].How == 2 && Closed(Spots[I])) continue;
			const FVector A = Spots[I].Feet;
			for (int32 X = FMath::Max(0, Spots[I].X - Far); X <= FMath::Min(NX - 1, Spots[I].X + Far); ++X) for (int32 Y = FMath::Max(0, Spots[I].Y - Far); Y <= FMath::Min(NY - 1, Spots[I].Y + Far); ++Y) for (const int32 J : At[X * NY + Y])
			{
				FSpot& To = Spots[J];
				if (To.How || To.Tries >= 250) continue;
				const FVector B = To.Feet;
				const float Rise = B.Z - A.Z, Wide = FVector::Dist2D(A, B);
				if (Rise > Up || Rise < -700.f) continue;
				const bool bStep = Wide < Cell * 1.5f && Rise < 50.f;
				const float Drop = V0 * V0 - 2.f * G * FMath::Max(Rise - FMath::Max(Tall - Half, Up - V0 * V0 / (2.f * G)), -700.f);
				if (!bStep && (Drop < 0.f || Wide > Speed * (V0 + FMath::Sqrt(Drop)) / G + Radius)) continue;
				bool bGo = false;
				for (const float Top : { FMath::Max(A.Z, B.Z) + 12.f, A.Z + Up })
				{
					const FVector T0 = FVector(A.X, A.Y, Top) + Mid, T1 = FVector(B.X, B.Y, Top) + Mid;
					FHitResult Line;
					if (World->LineTraceSingleByChannel(Line, T0, T1, ECC_Pawn, Q)) continue;
					Sweeps += 3;
					if (Free(A + Mid, T0) && Free(T0, T1) && Free(T1, B + Mid)) { bGo = true; break; }
				}
				++To.Tries;
				if (!bGo) continue;
				To.How = bFirst && bStep && Spots[I].How == 1 && FMath::Abs(Rise) <= 28.f ? 1 : 2; To.From = I;
				Queue.Add(J);
			}
		}

		FString Out = TEXT("x,y,z,how,fx,fy,fz,on,mesh\n");
		for (const FSpot& S : Spots) if (S.How)
		{
			const FVector From = S.From >= 0 ? Spots[S.From].Feet : S.Feet;
			const UPrimitiveComponent* On = S.On.Get();
			const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(On);
			Out += FString::Printf(TEXT("%.0f,%.0f,%.0f,%d,%.0f,%.0f,%.0f,%s,%s\n"), S.Feet.X, S.Feet.Y, S.Feet.Z, S.How, From.X, From.Y, From.Z, On && On->GetOwner() ? *On->GetOwner()->GetActorNameOrLabel() : TEXT("?"), Mesh ? *GetNameSafe(Mesh->GetStaticMesh()) : TEXT("?"));
		}
		const FString File = FPaths::ProjectSavedDir() / TEXT("Climb") / World->GetMapName() + (Args.Contains(TEXT("open")) ? TEXT("_open.csv") : TEXT(".csv"));
		FFileHelper::SaveStringToFile(Out, *File);
		UE_LOG(LogTemp, Display, TEXT("[Climb] %d x %d columns, %d places, %d on foot, %d with jumps; jumps %.0f high (%.0f with drawn-up legs), gravity %.0f, radius %.0f, half %.0f/%.0f, sprint now %.0f; %lld sweeps, %.1f s"),
			NX, NY, Spots.Num(), OnFoot, Queue.Num() - OnFoot, V0 * V0 / (2.f * G), Up, G, Radius, Tall, Half, Legs->GetMaxSpeed(), Sweeps, FPlatformTime::Seconds() - Began);
	}
	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("climb.Spots"), TEXT("Test: every place on the map that can be reached with jumps, into Saved/Climb"), FConsoleCommandWithWorldAndArgsDelegate::CreateStatic(&Run));
}
#endif
