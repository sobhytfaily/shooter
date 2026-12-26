// Test: the player stands against walls and props all over the map, and looks at them from all sides. Does the gun stick through, and on which side do shots begin?
// gun.Walls <seconds> [part of a name: only against those], with shooter.GunRoom 0 for how it was before
// The eye as well: does it look out from behind the surface? shooter.EyeRoom 0 for how that was before

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Containers/Ticker.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"

namespace GunRoomTest
{
	FAutoConsoleVariableRef EyeRoom(TEXT("shooter.EyeRoom"), AShooterCharacter::EyeRoom, TEXT("Cm the first-person eye keeps from anything solid; 0: free as before"));

	struct FRun
	{
		TWeakObjectPtr<UWorld> World;
		double Until = 0., Look = 0.;
		FString Wall;
		FRandomStream Dice = FRandomStream(77);
		int32 Spots = 0, Through = 0, GripThrough = 0, MuzzleBehind = 0, ShotsBehind = 0, EyeThrough = 0;
		FString Only;
		float EyeDeepest = 0.f;
		TSet<FString> Seen;
		float Deepest = 0.f;
		TMap<FString, int32> What;
	};

	/** How far behind something solid a point is, as the eye sees it */
	float Behind(const UWorld* World, AShooterCharacter* Me, const FVector& Eye, const FVector& Point, FString* Wall = nullptr)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(GunWalls), true, Me);
		if (Me->GetEqiuppedWeapon()) Params.AddIgnoredActor(Me->GetEqiuppedWeapon());
		FCollisionResponseParams Solid;
		Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
		Solid.CollisionResponse.SetResponse(ECC_PhysicsBody, ECR_Ignore);
		FHitResult Hit;
		if (!World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params, Solid)) return 0.f;
		if (Wall) *Wall = Hit.GetActor() ? Hit.GetActor()->GetActorNameOrLabel() : FString();
		return FVector::Dist(Hit.ImpactPoint, Point);
	}

	bool NextSpot(FRun& R, UWorld* World, AShooterCharacter* Me, APlayerController* PC)
	{
		UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		FNavLocation At;
		for (int32 Try = 0; Nav && Try < (R.Only.IsEmpty() ? 40 : 1500); ++Try)
		{
			if (!Nav->GetRandomPoint(At)) return false;
			const FVector Middle = At.Location + FVector(0.f, 0.f, 82.f), Way = FRotator(0.f, R.Dice.FRandRange(0.f, 360.f), 0.f).Vector();
			FHitResult Hit;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(GunWallsSpot), false, Me);
			if (!World->SweepSingleByChannel(Hit, Middle, Middle + Way * 900.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(33.f, 78.f), Params) || Hit.bStartPenetrating || Cast<APawn>(Hit.GetActor())) continue;
			if (!R.Only.IsEmpty())
			{
				const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Hit.GetComponent());
				const FString Name = Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetName() : GetNameSafe(Hit.GetActor());
				if (!Name.Contains(R.Only)) continue;
				R.Seen.Add(Name);
			}
			if (!Me->TeleportTo(Hit.Location + Hit.ImpactNormal.GetSafeNormal2D() * 1.f, Me->GetActorRotation())) continue;
			Me->GetCharacterMovement()->StopMovementImmediately();
			PC->SetControlRotation(FRotator(R.Dice.FRandRange(-30.f, 30.f), (-Hit.ImpactNormal).Rotation().Yaw + R.Dice.FRandRange(-55.f, 55.f), 0.f));
			return true;
		}
		return false;
	}

	bool Tick(TSharedRef<FRun> R)
	{
		UWorld* World = R->World.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (World == nullptr) return false;
		const double Now = World->GetTimeSeconds();
		if (Me && !Me->IsElimed() && Me->GetEqiuppedWeapon() && Now > R->Look)
		{
			if (R->Look > 0.)
			{
				const AWeapon* Gun = Me->GetEqiuppedWeapon();
				const FVector Eye = Me->GetShotEye();
				FString Wall;
				const float Tip = Behind(World, Me, Eye, Gun->GetMuzzleTip().GetLocation(), &Wall), Grip = Behind(World, Me, Eye, Gun->GetWeaponMesh()->GetComponentLocation());
				++R->Spots;
				const FVector Looks = PC->PlayerCameraManager->GetCameraLocation(), Neck(Me->GetActorLocation().X, Me->GetActorLocation().Y, Looks.Z);
				FString Rock;
				const float Out = Behind(World, Me, Neck, Looks + (Looks - Neck).GetSafeNormal() * 2.f, &Rock);   // the near plane is as far as that
				if (Out > 0.f) UE_LOG(LogTemp, Display, TEXT("[GunWalls] EYE %.0f cm inside %s at %s"), Out, *Rock, *Me->GetActorLocation().ToCompactString());
				R->EyeThrough += Out > 0.f;
				R->EyeDeepest = FMath::Max(R->EyeDeepest, Out);
				R->Through += Tip > 4.f;
				R->GripThrough += Grip > 4.f;
				R->MuzzleBehind += Behind(World, Me, Eye, Gun->GetMuzzleLocation()) > 1.f;
				const float Shot = Behind(World, Me, Eye, Gun->GetShotOrigin());
				R->ShotsBehind += Shot > 0.5f;
				R->Deepest = FMath::Max(R->Deepest, Tip);
				if (Tip > 4.f || Shot > 0.5f)
				{
					++R->What.FindOrAdd(Wall);
					UE_LOG(LogTemp, Display, TEXT("[GunWalls] %s: tip %.0f, grip %.0f, shot %.1f behind it, barrel %s, turned %s, at %s looking %s"), *Wall, Tip, Grip, Shot, *(Gun->GetMuzzleTip().GetLocation() - Gun->GetWeaponMesh()->GetComponentLocation()).ToCompactString(), *(Gun->GetMuzzleLocation() - Gun->GetMuzzleTip().GetLocation()).ToCompactString(), *Me->GetActorLocation().ToCompactString(), *PC->GetControlRotation().ToCompactString());
				}
			}
			R->Look = NextSpot(*R, World, Me, PC) ? Now + 1.1 : 0.;
		}
		if (Now < R->Until) return true;
		UE_LOG(LogTemp, Display, TEXT("[GunWalls] %s in %s person, %d spots: tip through %d (deepest %.0f cm), grip through %d, place of the muzzle without a wall behind it %d, SHOTS FROM BEHIND %d, EYE INSIDE %d (deepest %.0f), against %s"),
			Me ? *GetNameSafe(Me->GetEqiuppedWeapon()) : TEXT("-"), Me && Me->IsInFirstPersonView() ? TEXT("first") : TEXT("third"), R->Spots, R->Through, R->Deepest, R->GripThrough, R->MuzzleBehind, R->ShotsBehind, R->EyeThrough, R->EyeDeepest, *FString::Join(R->Seen, TEXT(" ")));
		return false;
	}

	/** Pressed against a rock, standing and crouched, the eye goes round in every direction: one look each frame */
	struct FEyes { FRun Run; int32 At = -1, Looks = 0, Inside = 0, Spots = 0, Shots = 0; double Next = 0.; float Yaw = 0.f, Deepest = 0.f; TSet<FString> Bad; };

	bool TickEyes(TSharedRef<FEyes> E)
	{
		UWorld* World = E->Run.World.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (World == nullptr) return false;
		const double Now = World->GetTimeSeconds();
		constexpr int32 Yaws = 9, Pitches = 5, All = Yaws * Pitches;
		// They push against it all the time: crouched the body goes in under a bulge, and the eye comes up inside it
		if (Me && E->At >= 0) Me->AddMovementInput(FRotator(0.f, E->Yaw, 0.f).Vector(), 1.f);
		if (Me && !Me->IsElimed() && Now > E->Next)
		{
			if (E->At >= 0 && E->At < All * 2)
			{
				// What the last frame looked at
				const FVector Looks = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
				const FVector Neck(Me->GetActorLocation().X, Me->GetActorLocation().Y, FMath::Min(Looks.Z, Me->GetActorLocation().Z + Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f));
				FString Rock;
				const float Out = Behind(World, Me, Neck, Looks + Ahead * 1.5f, &Rock);
				++E->Looks;
				const AWeapon* Gun = Me->GetEqiuppedWeapon();
				if (Gun && Behind(World, Me, Neck, Gun->GetShotOrigin(), &Rock) > 0.5f) { ++E->Shots; E->Bad.Add(Rock + TEXT(" (shot)")); }
				if (Out > 0.f)
				{
					++E->Inside;
					if (Out > E->Deepest) UE_LOG(LogTemp, Display, TEXT("[EyeWalls] %.0f cm inside %s at %s looking %s%s"), Out, *Rock, *Me->GetActorLocation().ToCompactString(), *PC->GetControlRotation().ToCompactString(), Me->bIsCrouched ? TEXT(" crouched") : TEXT(""));
					E->Deepest = FMath::Max(E->Deepest, Out);
					E->Bad.Add(Rock);
				}
			}
			++E->At;
			if (E->At == All) { Me->Crouch(); E->Next = Now + 1.0; }
			if (E->At >= All * 2 || E->At == 0)
			{
				Me->UnCrouch();
				if (!NextSpot(E->Run, World, Me, PC)) { E->At = -1; return Now < E->Run.Until; }
				E->Yaw = FRotator::NormalizeAxis(PC->GetControlRotation().Yaw);
				++E->Spots;
				E->At = 0;
				E->Next = Now + 0.6;
			}
			const int32 i = E->At % All;
			PC->SetControlRotation(FRotator(-76.f + 38.f * (i / Yaws), E->Yaw - 120.f + 30.f * (i % Yaws), 0.f));
		}
		if (Now < E->Run.Until) return true;
		if (Me) Me->UnCrouch();
		UE_LOG(LogTemp, Display, TEXT("[EyeWalls] %s person, room %.0f: %d spots, %d looks, INSIDE %d (deepest %.0f cm), shots from inside %d, %s, against %s"), Me && Me->IsInFirstPersonView() ? TEXT("first") : TEXT("third"), AShooterCharacter::EyeRoom,
			E->Spots, E->Looks, E->Inside, E->Deepest, E->Shots, *FString::Join(E->Bad.Array(), TEXT(" ")), *FString::Join(E->Run.Seen.Array(), TEXT(" ")));
		return false;
	}

	// Round and round a rock: from every ten degrees they walk at it crouched, keep pushing, and look about
	struct FRound { TWeakObjectPtr<UWorld> World; TArray<TWeakObjectPtr<AActor>> Rocks; int32 Rock = 0, Step = -1, From = 0, To = 36, Spots = 0, Looks = 0, Inside = 0, Shots = 0, Phased = 0; double Since = 0.; float Deepest = 0.f; FVector Way = FVector::ForwardVector, Was = FVector::ZeroVector; bool bIn = false; FRandomStream Dice{ 7 }; };

	bool TickRound(TSharedRef<FRound> E)
	{
		UWorld* World = E->World.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (World == nullptr) return false;
		if (Me == nullptr || Me->IsElimed()) return true;
		const double Now = World->GetTimeSeconds();
		constexpr int32 Turns = 7;
		constexpr double Each = 1.9;
		const FVector Here = Me->GetActorLocation();
		if (E->Step >= 0)
		{
			const double T = Now - E->Since;
			Me->AddMovementInput(E->Way, 1.f);
			// Walks in, goes down, comes up, goes down again, and pushes all the time
			const bool bDown = T > 0.6 && T < 1.1 || T > 1.35;
			if (bDown != Me->bIsCrouched) { if (bDown) Me->Crouch(); else Me->UnCrouch(); }
			auto Say = [&](const TCHAR* What, float Cm, const FString& Name)
			{
				UE_LOG(LogTemp, Display, TEXT("[EyeRound] %s %.0f cm, %s: tp %.0f %.0f %.0f look %.0f %.0f push %.0f%s"), What, Cm, *Name, Here.X, Here.Y, Here.Z, PC->GetControlRotation().GetNormalized().Pitch, PC->GetControlRotation().GetNormalized().Yaw, E->Way.Rotation().Yaw, Me->bIsCrouched ? TEXT(" crouched") : TEXT(""));
			};
			FString Name;
			// The middle of the body may never cross a surface
			if (T > 0.1 && !E->bIn && Behind(World, Me, E->Was, Here, &Name) > 0.f) { E->bIn = true; ++E->Phased; Say(TEXT("BODY went through"), 0.f, Name); }
			if (T > 0.35)
			{
				const FVector Eye = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
				const FVector Neck(Here.X, Here.Y, FMath::Min(Eye.Z, Here.Z + Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f));
				const float Out = Behind(World, Me, Neck, Eye + Ahead * 1.5f, &Name);
				++E->Looks;
				const AWeapon* Gun = Me->GetEqiuppedWeapon();
				if (Gun && Behind(World, Me, Neck, Gun->GetShotOrigin(), &Name) > 0.5f) ++E->Shots;
				if (Out > 0.f) { ++E->Inside; if (Out > E->Deepest) { E->Deepest = Out; Say(TEXT("eye inside"), Out, Name); } }
			}
		}
		E->Was = Here;
		if (E->Step < 0 || Now - E->Since > Each)
		{
			for (;;)
			{
				if (E->Step < 0) E->Step = E->From * Turns - 1;
				if (++E->Step >= E->To * Turns) { E->Step = E->From * Turns; ++E->Rock; }
				if (!E->Rocks.IsValidIndex(E->Rock))
				{
					UE_LOG(LogTemp, Display, TEXT("[EyeRound] done: %d rocks, %d pushes, %d looks, eye INSIDE %d (deepest %.0f cm), body THROUGH %d, shots from inside %d"), E->Rocks.Num(), E->Spots, E->Looks, E->Inside, E->Deepest, E->Phased, E->Shots);
					Me->UnCrouch();
					return false;
				}
				const FBox Box = E->Rocks[E->Rock]->GetComponentsBoundingBox();
				const float Turn = E->Step / Turns * 10.f;
				const FVector In = -FRotator(0.f, Turn, 0.f).Vector();
				const FVector From = Box.GetCenter() - In * (FMath::Max(Box.GetExtent().X, Box.GetExtent().Y) + 60.f);
				FHitResult Ground;
				if (!World->LineTraceSingleByChannel(Ground, FVector(From.X, From.Y, Box.Min.Z + 260.f), FVector(From.X, From.Y, Box.Min.Z - 200.f), ECC_Visibility, FCollisionQueryParams(NAME_None, false, Me)) || Ground.bStartPenetrating) continue;
				Me->UnCrouch();
				if (!Me->TeleportTo(Ground.ImpactPoint + FVector(0.f, 0.f, 90.f), FRotator(0.f, In.Rotation().Yaw, 0.f))) continue;
				E->Way = FRotator(0.f, In.Rotation().Yaw + (E->Step % Turns - Turns / 2) * 24.f, 0.f).Vector();
				break;
			}
			++E->Spots;
			E->bIn = false;
			E->Was = Me->GetActorLocation();
			E->Since = Now;
		}
		// Mostly where they push, sometimes far round, as somebody does who is stuck in a corner
		PC->SetControlRotation(FRotator(E->Dice.FRandRange(-40.f, 40.f), E->Way.Rotation().Yaw + E->Dice.FRandRange(-90.f, 90.f), 0.f));
		return true;
	}

	// Narrow places: something close in front and something close behind. Crouched there, looking at both, and the body as well may not come through
	struct FGaps { TWeakObjectPtr<UWorld> World; TArray<TPair<FVector, float>> Spots; int32 At = -1, Inside = 0, Bad = 0; double Since = 0.; float Deepest = 0.f, Here = 0.f, Shift = 0.f, Far = 0.f, High = 0.f, Front = 0.f; };

	bool TickGaps(TSharedRef<FGaps> E)
	{
		UWorld* World = E->World.Get();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (World == nullptr) return false;
		if (Me == nullptr || Me->IsElimed()) return true;
		const double Now = World->GetTimeSeconds(), T = Now - E->Since;
		if (E->At >= 0)
		{
			Me->AddMovementInput(FRotator(0.f, E->Spots[E->At].Value, 0.f).Vector(), 1.f);
			const FVector Body = Me->GetActorLocation(), Eye = PC->PlayerCameraManager->GetCameraLocation(), Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
			const FVector Neck(Body.X, Body.Y, FMath::Min(Eye.Z, Body.Z + Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 4.f));
			FString Name;
			const float Out = T > 0.2 ? Behind(World, Me, Neck, Eye + Ahead * 1.5f, &Name) : 0.f;
			if (Out > 0.f && E->Here <= 0.f) ++E->Bad;
			E->Shift = FMath::Max(E->Shift, Me->GetWallShift());
			E->Far = FMath::Max(E->Far, float(FVector::Dist2D(Neck, Eye)));
			E->High = float(Eye.Z - Body.Z);
			FHitResult Ahead2;
			const FCollisionQueryParams Mine(SCENE_QUERY_STAT(EyeGaps), true, Me);
			E->Front = World->LineTraceSingleByChannel(Ahead2, Neck, Neck + FRotator(0.f, E->Spots[E->At].Value, 0.f).Vector() * 200., ECC_Visibility, Mine) ? Ahead2.Distance : 200.f;
			E->Here = FMath::Max(E->Here, Out);
			if (Out > E->Deepest)
			{
				E->Deepest = Out;
				UE_LOG(LogTemp, Display, TEXT("[EyeGaps] %.0f cm inside %s: tp %.0f %.0f %.0f look %.0f %.0f%s"), Out, *Name, Body.X, Body.Y, Body.Z, PC->GetControlRotation().GetNormalized().Pitch, PC->GetControlRotation().GetNormalized().Yaw, Me->bIsCrouched ? TEXT(" crouched") : TEXT(""));
			}
		}
		if (E->At < 0 || T > 0.9)
		{
			if (E->At >= 0 && E->At < 40)
				UE_LOG(LogTemp, Display, TEXT("[EyeGaps] %d: pushed ahead %.0f, eye %.0f cm out and %.0f up, wall ahead %.0f, %s, %s: tp %.0f %.0f %.0f look 0 %.0f"), E->At, E->Shift, E->Far, E->High, E->Front, Me->IsInFirstPersonView() ? TEXT("own eyes") : TEXT("third person"), Me->bIsCrouched ? TEXT("crouched") : TEXT("standing"), Me->GetActorLocation().X, Me->GetActorLocation().Y, Me->GetActorLocation().Z, E->Spots[E->At].Value);
			E->Shift = E->Far = 0.f;
			if (!E->Spots.IsValidIndex(++E->At))
			{
				UE_LOG(LogTemp, Display, TEXT("[EyeGaps] done: %d narrow places, eye inside in %d (deepest %.0f cm)"), E->Spots.Num(), E->Bad, E->Deepest);
				Me->UnCrouch();
				return false;
			}
			E->Here = 0.f;
			E->Since = Now;
			Me->UnCrouch();
			Me->TeleportTo(E->Spots[E->At].Key, FRotator(0.f, E->Spots[E->At].Value, 0.f));
		}
		else if (T > 0.3 && !Me->bIsCrouched) Me->Crouch();
		PC->SetControlRotation(FRotator(20. * FMath::Sin(Now * 9.), E->Spots[E->At].Value + 25. * FMath::Sin(Now * 7.), 0.f));
		return true;
	}

	FAutoConsoleCommandWithWorldAndArgs GapsCommand(TEXT("eye.Gaps"), TEXT("Test: crouched in the narrow places round these things. eye.Gaps <part of a name> [most places]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		AShooterCharacter* Me = World && World->GetFirstPlayerController() ? Cast<AShooterCharacter>(World->GetFirstPlayerController()->GetPawn()) : nullptr;
		if (Me == nullptr || Args.IsEmpty()) return;
		TSharedRef<FGaps> E = MakeShared<FGaps>();
		E->World = World;
		const FCollisionQueryParams Params(SCENE_QUERY_STAT(EyeGaps), false, Me);
		TArray<TPair<FVector, float>> All;
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
		{
			const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
			if (Mesh == nullptr || !Mesh->GetName().Contains(Args[0]) || It->GetStaticMeshComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
			const FBox Box = It->GetComponentsBoundingBox().ExpandBy(FVector(70., 70., 0.));
			for (double X = Box.Min.X; X <= Box.Max.X; X += 14.) for (double Y = Box.Min.Y; Y <= Box.Max.Y; Y += 14.)
			{
				FHitResult Ground, Front, Back;
				if (!World->LineTraceSingleByChannel(Ground, FVector(X, Y, Box.Min.Z + 170.), FVector(X, Y, Box.Min.Z - 60.), ECC_Visibility, Params) || Ground.bStartPenetrating || Ground.ImpactNormal.Z < 0.7) continue;
				const FVector Middle = Ground.ImpactPoint + FVector(0., 0., 84.);
				if (World->OverlapBlockingTestByChannel(Middle, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(32.f, 79.f), Params)) continue;
				for (float Yaw = 0.f; Yaw < 360.f; Yaw += 30.f)
				{
					const FVector Way = FRotator(0.f, Yaw, 0.f).Vector(), Low = Ground.ImpactPoint + FVector(0., 0., 55.);
					if (World->LineTraceSingleByChannel(Front, Low, Low + Way * 75., ECC_Visibility, Params) && World->LineTraceSingleByChannel(Back, Low, Low - Way * 100., ECC_Visibility, Params)) All.Emplace(Middle, Yaw);
				}
			}
		}
		FRandomStream Dice(3);
		for (int32 i = All.Num() - 1; i > 0; --i) All.Swap(i, Dice.RandRange(0, i));
		All.SetNum(FMath::Min(All.Num(), Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 250));
		E->Spots = MoveTemp(All);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([E](float) { return TickGaps(E); }));
	}));

	FAutoConsoleCommandWithWorldAndArgs RoundCommand(TEXT("eye.Round"), TEXT("Test: crouched, pressed into these rocks from every side. eye.Round <part of a name>"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr || Args.IsEmpty()) return;
		TSharedRef<FRound> E = MakeShared<FRound>();
		E->World = World;
		if (Args.Num() > 2) { E->From = FCString::Atoi(*Args[1]) / 10; E->To = FCString::Atoi(*Args[2]) / 10; }   // only these sides, in degrees
		for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
			if (It->GetStaticMeshComponent()->GetStaticMesh() && It->GetStaticMeshComponent()->GetStaticMesh()->GetName().Contains(Args[0]) && !It->GetStaticMeshComponent()->GetStaticMesh()->GetName().Contains(TEXT("Glow"))) E->Rocks.Add(*It);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([E](float) { return TickRound(E); }));
	}));

	FAutoConsoleCommandWithWorldAndArgs EyesCommand(TEXT("eye.Walls"), TEXT("Test: does the eye of a player pressed against things look out from inside them? eye.Walls <seconds> [part of a name]"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr) return;
		TSharedRef<FEyes> E = MakeShared<FEyes>();
		if (Args.Num() > 1) E->Run.Only = Args[1];
		E->Run.World = World;
		E->Run.Until = World->GetTimeSeconds() + (Args.Num() ? FCString::Atof(*Args[0]) : 40.f);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([E](float) { return TickEyes(E); }));
	}));

	FAutoConsoleCommandWithWorldAndArgs Command(TEXT("gun.Walls"), TEXT("Test: the gun and the shots of a player who stands against walls"), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		if (World == nullptr) return;
		TSharedRef<FRun> R = MakeShared<FRun>();
		if (Args.Num() > 1) R->Only = Args[1];
		R->World = World;
		R->Until = World->GetTimeSeconds() + (Args.Num() ? FCString::Atof(*Args[0]) : 40.f);
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([R](float) { return Tick(R); }));
	}));
}
#endif
