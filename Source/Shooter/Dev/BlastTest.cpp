// Tests of the bomb's explosion, host only, in Search and Destroy:
//   Shooter.Test.BlastIn <seconds> [ahead] [aside] [pause]   the bomb lies planted that far (cm) from the own soldier and goes off after so many seconds
//   Shooter.Test.BlastRing [hide]                    everybody else stands around the bomb, one after another further away (3 m to 34 m), and stays there; hide: each with a wall in between
//   Shooter.Test.BlastDefuse                         a defender kneels at the bomb and defuses it (3.5 or 5 s); again and again, or a bot changes its mind
//   Shooter.Test.BlastView <far> <yaw> <high> [fov]  a camera that far from the bomb looks at it; without numbers: the own view again
//   Shooter.Test.Bodies                              where every fallen body is and how fast, on this machine

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Shooter/Search/Bomb.h"
#include "Shooter/Search/SearchGameMode.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "Shooter/ShooterCharacter.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs BlastIn(TEXT("Shooter.Test.BlastIn"), TEXT("The bomb goes off n seconds from now, near the own soldier"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			ASearchGameMode* Mode = World ? World->GetAuthGameMode<ASearchGameMode>() : nullptr;
			const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			const APawn* Me = PC ? PC->GetPawn() : nullptr;
			if (Bomb == nullptr || Mode == nullptr || Me == nullptr) { UE_LOG(LogTemp, Warning, TEXT("[Blast] no bomb, or not the host")); return; }
			const FRotator Look(0.f, PC->GetControlRotation().Yaw, 0.f);
			const FVector Off(Args.Num() > 1 ? FCString::Atof(*Args[1]) : 0.f, Args.Num() > 2 ? FCString::Atof(*Args[2]) : 0.f, 0.f);
			if (Args.Num() > 3) Mode->RoundOverSeconds = FCString::Atof(*Args[3]);
			TGuardValue<float> Soon(Mode->BombSeconds, Args.Num() ? FCString::Atof(*Args[0]) : 3.f);
			Bomb->TestPlant(Me->GetActorLocation() + Look.RotateVector(Off));
			UE_LOG(LogTemp, Log, TEXT("[Blast] bomb at %s, own soldier at %s"), *Bomb->GetActorLocation().ToCompactString(), *Me->GetActorLocation().ToCompactString());
		}));

	FAutoConsoleCommandWithWorldAndArgs Ring(TEXT("Shooter.Test.BlastRing"), TEXT("Everybody else around the bomb, further and further away"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			if (Bomb == nullptr || !Bomb->HasAuthority()) return;
			const bool bHide = Args.Num() > 0;
			int32 n = 0;
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				if (It->IsLocallyControlled() && It->IsPlayerControlled()) continue;
				const float Far = 300.f + 450.f * n;
				for (int32 Try = 0; Try < 24; ++Try)
				{
					// On the ground, not on a roof
					const FVector At = Bomb->GetActorLocation() + FRotator(0.f, n * 137.5f + Try * 15.f, 0.f).Vector() * Far;
					FHitResult Ground;
					if (!World->LineTraceSingleByChannel(Ground, At + FVector(0.f, 0.f, 260.f), At - FVector(0.f, 0.f, 600.f), ECC_Visibility) || Ground.bStartPenetrating) continue;
					FHitResult Wall;
					FCollisionQueryParams Params(NAME_None, false);
					for (TActorIterator<AShooterCharacter> Each(World); Each; ++Each) Params.AddIgnoredActor(*Each);
					const bool bWall = World->LineTraceSingleByChannel(Wall, Bomb->GetActorLocation() + FVector(0.f, 0.f, 60.f), Ground.ImpactPoint + FVector(0.f, 0.f, 100.f), ECC_Visibility, Params);
					if (bHide && !bWall) continue;
					if (!It->TeleportTo(Ground.ImpactPoint + FVector(0.f, 0.f, 92.f), It->GetActorRotation())) continue;
					It->GetCharacterMovement()->MaxWalkSpeed = 0.f;
					It->GetCharacterMovement()->DisableMovement();
					UE_LOG(LogTemp, Log, TEXT("[Blast] %s stands at %.0f, %s"), *It->GetName(), FVector::Dist(It->GetActorLocation(), Bomb->GetActorLocation()), bWall ? *(TEXT("behind ") + GetNameSafe(Wall.GetActor())) : TEXT("in the open"));
					break;
				}
				++n;
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs Defuse(TEXT("Shooter.Test.BlastDefuse"), TEXT("A defender defuses the bomb"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			if (Bomb == nullptr || !Bomb->HasAuthority()) return;
			for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				if (It->IsElimed() || It->GetTeam() != AShooterGameState::Defenders) continue;
				if (It->IsUsingBomb()) return;
				if (FVector::Dist2D(It->GetActorLocation(), Bomb->GetActorLocation()) > 110.f) It->TeleportTo(Bomb->GetActorLocation() + FVector(70.f, 0.f, 92.f), FRotator(0.f, 180.f, 0.f));
				It->GetCharacterMovement()->StopMovementImmediately();
				It->SetUsingBomb(true);
				UE_LOG(LogTemp, Log, TEXT("[Blast] %s defuses, can: %d"), *It->GetName(), (int32)Bomb->WhatCanDo(*It));
				return;
			}
		}));

	FAutoConsoleCommandWithWorldAndArgs View(TEXT("Shooter.Test.BlastView"), TEXT("A camera that looks at the bomb"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			const ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
			if (PC == nullptr) return;
			if (Bomb == nullptr || Args.Num() < 3) { if (PC->GetPawn()) PC->SetViewTarget(PC->GetPawn()); return; }
			const float Far = FCString::Atof(*Args[0]), High = FCString::Atof(*Args[2]);
			const FVector At = Bomb->GetActorLocation() + FRotator(0.f, FCString::Atof(*Args[1]), 0.f).Vector() * Far + FVector(0.f, 0.f, High);
			ACameraActor* Eye = World->SpawnActor<ACameraActor>(At, (Bomb->GetActorLocation() + FVector(0.f, 0.f, 120.f + Far * 0.12f) - At).Rotation());
			Eye->GetCameraComponent()->SetConstraintAspectRatio(false);
			Eye->GetCameraComponent()->SetFieldOfView(Args.Num() > 3 ? FCString::Atof(*Args[3]) : 90.f);
			PC->SetViewTarget(Eye);
			FHitResult Wall;
			const bool bWall = World->LineTraceSingleByChannel(Wall, At, Bomb->GetActorLocation() + FVector(0.f, 0.f, 200.f), ECC_Visibility);
			UE_LOG(LogTemp, Log, TEXT("[Blast] view from %s, %s"), *At.ToCompactString(), bWall ? *FString::Printf(TEXT("a wall after %.0f"), Wall.Distance) : TEXT("nothing between"));
		}));

	FAutoConsoleCommandWithWorldAndArgs Bodies(TEXT("Shooter.Test.Bodies"), TEXT("Where the fallen bodies are on this machine"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
		{
			const ABomb* Bomb = World ? ABomb::Get(World) : nullptr;
			if (World) for (TActorIterator<AShooterCharacter> It(World); It; ++It)
			{
				if (!It->IsElimed()) continue;
				const FVector From = Bomb ? Bomb->GetActorLocation() : FVector::ZeroVector, At = It->GetMesh()->GetBoneLocation(TEXT("pelvis")) - From, Stood = It->GetActorLocation() - From;
				UE_LOG(LogTemp, Log, TEXT("[Blast] body %s stood at %.0f, way %.0f deg, now at %.0f, way %.0f deg, %.0f up, speed %.0f"), *It->GetName(), Stood.Size2D(), Stood.Rotation().Yaw, At.Size2D(), At.Rotation().Yaw, At.Z, It->GetMesh()->GetPhysicsLinearVelocity(TEXT("pelvis")).Size());
			}
		}));
}
#endif
