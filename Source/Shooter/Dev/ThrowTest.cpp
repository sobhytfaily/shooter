// Test: how far does a thrown gun go on after it has come down? "gun.Throws" throws every gun from the player's eyes, level, down and up,
// and writes where it landed, how far it went from there, how far it turned and when it lay still. "gun.Grip 0" before it: as it was in 0.21.0
#include "CoreMinimal.h"
#if !UE_BUILD_SHIPPING
#include "Shooter/Weapon/ProjectileGranade.h"
#include "Shooter/Weapon.h"
#include "Shooter/ShooterCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "PhysicsEngine/BodyInstance.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogThrows, Display, All);

static TAutoConsoleVariable<float> CVarStall(TEXT("gun.Stall"), 0.4f, TEXT("Test: how long the picture stands still each time in gun.Throws stutter"));

namespace ThrowTesting
{
	struct FFlight
	{
		TWeakObjectPtr<AWeapon> Gun;
		FString Name;
		FVector From, Down = FVector::ZeroVector, Last;
		FQuat LastTurn;
		float Start = 0.f, DownAt = -1.f, StillSince = -1.f, Turned = 0.f, Path = 0.f, FallSpeed = 0.f;
		bool bDone = false;
	};
	TArray<FFlight> Flights;
	FTimerHandle Watch;
	double FloorZ = 0.;

	void Look(UWorld* World)
	{
		int32 Open = 0;
		const float Now = World->GetTimeSeconds();
		for (FFlight& F : Flights)
		{
			AWeapon* Gun = F.Gun.Get();
			if (F.bDone || Gun == nullptr) continue;
			USkeletalMeshComponent* Mesh = Gun->GetWeaponMesh();
			const FVector At = Mesh->GetCenterOfMass(), Speed = Mesh->GetPhysicsLinearVelocity();
			const FQuat Turn = Mesh->GetComponentQuat();
			// Falling no longer faster than before: something is under it
			if (F.DownAt < 0.f && Now - F.Start > 0.1f && Speed.Z > F.FallSpeed + 60.f) { F.DownAt = Now; F.Down = F.Last; }
			F.FallSpeed = Speed.Z;
			if (F.DownAt >= 0.f)
			{
				F.Path += FVector::Dist2D(At, F.Last);
				F.Turned += FMath::RadiansToDegrees(Turn.AngularDistance(F.LastTurn));
			}
			const bool bStill = F.DownAt >= 0.f && Speed.Size() < 4.f;
			if (!bStill) F.StillSince = -1.f; else if (F.StillSince < 0.f) F.StillSince = Now;
			F.Last = At; F.LastTurn = Turn;
			if ((bStill && Now - F.StillSince > 0.4f) || Now - F.Start > 9.f)
			{
				F.bDone = true;
				UE_LOG(LogThrows, Display, TEXT("[Throws] %-28s flew %3.0f cm, then went on %3.0f cm (path %3.0f), turned %4.0f deg, still after %.2f s%s, lean %.0f, %.0f cm over the floor%s"), *F.Name, FVector::Dist2D(F.From, F.Down), FVector::Dist2D(F.Down, At), F.Path, F.Turned,
					F.StillSince >= 0.f ? F.StillSince - F.DownAt : -1.f, bStill ? TEXT("") : TEXT(" NOT STILL"), 90. - FMath::RadiansToDegrees(FMath::Acos(FMath::Abs(Turn.GetForwardVector().Z))), At.Z - FloorZ, At.Z - FloorZ > 40. ? TEXT(" HANGS IN THE AIR") : TEXT(""));
				if (At.Z - FloorZ < 40.) Gun->Destroy();
			}
			else ++Open;
		}
		if (Open == 0) { World->GetTimerManager().ClearTimer(Watch); UE_LOG(LogThrows, Display, TEXT("[Throws] done")); }
	}

	/** The bone furthest from the gun, and how far it is there at rest */
	void Stretch(UWorld* World)
	{
		for (TActorIterator<AWeapon> It(World); It; ++It)
		{
			const USkeletalMeshComponent* Mesh = It->GetWeaponMesh();
			if (Mesh == nullptr || ((int32)It->GetWeaponState() == 0 && !Mesh->IsSimulatingPhysics()) || !It->GetName().Contains(TEXT("SMG")) || Mesh->GetSkeletalMeshAsset() == nullptr) continue;
			const FReferenceSkeleton& Bones = Mesh->GetSkeletalMeshAsset()->GetRefSkeleton();
			double Far = 0., Rest = 0.;
			for (int32 Bone = 0; Bone < Bones.GetNum(); ++Bone)
			{
				FTransform At = FTransform::Identity;
				for (int32 Up = Bone; Up != INDEX_NONE; Up = Bones.GetParentIndex(Up)) At = At * Bones.GetRefBonePose()[Up];
				Rest = FMath::Max(Rest, At.GetLocation().Size() * Mesh->GetComponentScale().X);
				Far = FMath::Max(Far, FVector::Dist(Mesh->GetBoneTransform(Bone).GetLocation(), Mesh->GetComponentLocation()));
			}
			UE_LOG(LogThrows, Display, TEXT("[Throws] stretch %s state %d held by %s: furthest bone %.0f cm, at rest %.0f, %d bodies"), *It->GetName(), (int32)It->GetWeaponState(), *GetNameSafe(It->GetAttachParentActor()), Far, Rest, Mesh->Bodies.Num());
		}
	}



	void Run(UWorld* World, bool bStutter, bool bFall)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		AShooterCharacter* Me = PC ? Cast<AShooterCharacter>(PC->GetPawn()) : nullptr;
		if (Me == nullptr || !Me->HasAuthority()) return;
		Flights.Reset();
		// A clean floor high over the map, or half of them meet crates and walls
		const FVector Floor = Me->GetActorLocation() + FVector(0., 0., 6000.);
		static TWeakObjectPtr<AStaticMeshActor> Slab;
		if (!Slab.IsValid())
		{
			Slab = World->SpawnActor<AStaticMeshActor>(Floor - FVector(0., 0., 50.), FRotator::ZeroRotator);
			Slab->SetMobility(EComponentMobility::Movable);
			Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Slab->SetActorScale3D(FVector(120.f, 120.f, 1.f));
		}
		FloorZ = Slab->GetActorLocation().Z + 50.;
		FRandomStream Dice(7);
		int32 Lane = 0;
		for (const TCHAR* Key : { TEXT("BP_AK"), TEXT("BP_AssualtRifle"), TEXT("BP_LMG"), TEXT("BP_SMG"), TEXT("BP_shotgun"), TEXT("BP_SniperRifle"), TEXT("BP_Glock"), TEXT("BP_Pistol"), TEXT("BP_RocketLuncher"), TEXT("BP_GranadeLuncher"), TEXT("BP_DesertEagle"), TEXT("BP_Dragunov") })
		{
			UClass* Class = LoadClass<AWeapon>(nullptr, *FString::Printf(TEXT("/Game/BluePrints/Weapon/%s.%s_C"), Key, Key));
			if (Class == nullptr) { UE_LOG(LogThrows, Warning, TEXT("[Throws] no %s"), Key); continue; }
			for (const float Pitch : { 0.f, -35.f, 25.f })
			{
				// The numbers of UCombatComponent::LetGo. Side by side, so that none meets another
				const FRotator Aim(Pitch, Me->GetActorRotation().Yaw, 0.f);
				const FVector Way = Aim.Vector(), Side = FRotationMatrix(Aim).GetUnitAxis(EAxis::Y);
				const FVector From = FVector(Slab->GetActorLocation()) + FVector(0., 0., 50. + 164.) + Way * 45. + Side * ((Lane++ - 14.5) * 130.) - FVector(0., 0., 22.);
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				AWeapon* Gun = World->SpawnActor<AWeapon>(Class, From, Aim, Params);
				if (Gun == nullptr) continue;
				Gun->bDestroyWeapon = false;
				Gun->Dropped();
				if (!bFall) Gun->Throw(From, Way * 480. + FVector(0., 0., 170.), Side * -190. + FVector(0., 0., Dice.FRandRange(-90.f, 90.f)));
				FFlight F;
				F.Gun = Gun; F.From = From; F.Start = World->GetTimeSeconds();
				F.Name = FString::Printf(TEXT("%s %+.0f"), Key, Pitch);
				F.Last = Gun->GetWeaponMesh()->GetCenterOfMass(); F.LastTurn = Gun->GetWeaponMesh()->GetComponentQuat();
				Flights.Add(F);
				if (Pitch == 0.f)
					for (const FBodyInstance* Body : Gun->GetWeaponMesh()->Bodies) UE_LOG(LogThrows, Display, TEXT("[Throws] %s: %d bodies, %.1f kg, damping %.2f / %.2f, simulates %d"), Key, Gun->GetWeaponMesh()->Bodies.Num(), Body->GetBodyMass(), Body->LinearDamping, Body->AngularDamping, Body->IsInstanceSimulatingPhysics());
			}
		}
		// A computer that stands still for a moment while they fly, as it does when a match loads something: "gun.Throws stutter". With "fall" they are let go without a push, like the gun of somebody who died
		static FTimerHandle Stutter;
		static int32 Stops;
		Stops = 0;
		if (bStutter) World->GetTimerManager().SetTimer(Stutter, FTimerDelegate::CreateWeakLambda(World, [World] { FPlatformProcess::Sleep(CVarStall.GetValueOnGameThread()); if (++Stops * CVarStall.GetValueOnGameThread() >= 2.4f) World->GetTimerManager().ClearTimer(Stutter); }), 0.01f, true, 0.2f);
		World->GetTimerManager().SetTimer(Watch, FTimerDelegate::CreateWeakLambda(World, [World] { Look(World); }), 0.0166f, true);
	}

	static FAutoConsoleCommandWithWorldAndArgs Command(TEXT("gun.Throws"), TEXT("Test: throws every gun and writes how far it slides and turns on the ground"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World) { Run(World, Args.Contains(TEXT("stutter")), Args.Contains(TEXT("fall"))); }));
	static FAutoConsoleCommandWithWorldAndArgs StretchCommand(TEXT("gun.Stretch"), TEXT("Test: is a strap drawn out?"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (World) Stretch(World); }));
	/** Every loose gun with nothing under it, twice a second as long as the match runs: "gun.Hanging" */
	void Hanging(UWorld* World)
	{
		static FTimerHandle Again;
		static TMap<TWeakObjectPtr<AWeapon>, TPair<FVector, int32>> Seen;
		Seen.Reset();
		World->GetTimerManager().SetTimer(Again, FTimerDelegate::CreateWeakLambda(World, [World]
		{
			int32 Loose = 0, Hang = 0;
			for (TActorIterator<AWeapon> It(World); It; ++It)
			{
				USkeletalMeshComponent* Mesh = It->GetWeaponMesh();
				if (Mesh == nullptr || It->GetAttachParentActor() || Mesh->GetAttachParent() || (It->GetWeaponState() == EWeaponState::EWS_intial && It->IsNetStartupActor())) continue;   // new guns that nobody took stay where they were made
				++Loose;
				const FBoxSphereBounds Box = Mesh->Bounds;
				FHitResult Floor;
				FCollisionQueryParams Params(SCENE_QUERY_STAT(Hanging), true, *It);
				FCollisionObjectQueryParams What(ECC_WorldStatic);
				What.AddObjectTypesToQuery(ECC_WorldDynamic);
				What.AddObjectTypesToQuery(ECC_PhysicsBody);
				const bool bFloor = World->LineTraceSingleByObjectType(Floor, Box.Origin, Box.Origin - FVector(0., 0., 3000.), What, Params);
				const double Gap = bFloor ? Floor.Distance - Box.BoxExtent.Z : 9999.;
				TPair<FVector, int32>& Last = Seen.FindOrAdd(*It, TPair<FVector, int32>(FVector::ZeroVector, 0));
				Last.Value = FVector::DistSquared(Last.Key, Box.Origin) < 1. ? Last.Value + 1 : 0;
				Last.Key = Box.Origin;
				if (Gap < 12. || Last.Value < 2) continue;
				++Hang;
				if (Last.Value == 2 || Last.Value % 20 == 0) UE_LOG(LogThrows, Display, TEXT("[Hang] %s state %d, %.0f cm over %s, still for %.1f s, simulates %d, awake %d, gravity %d, owner %s, at %s"), *It->GetName(), (int32)It->GetWeaponState(), Gap, bFloor ? *GetNameSafe(Floor.GetActor()) : TEXT("nothing"), Last.Value * 0.5f, Mesh->IsSimulatingPhysics(), Mesh->RigidBodyIsAwake(), Mesh->IsGravityEnabled(), *GetNameSafe(It->GetOwner()), *Box.Origin.ToCompactString());
			}
			static int32 Count = 0;
			if (++Count % 20 == 0) UE_LOG(LogThrows, Display, TEXT("[Hang] %d loose guns, %d hang"), Loose, Hang);
		}), 0.5f, true);
	}
	/** Every frag that is about, five times a second: "gun.Frags" */
	void Frags(UWorld* World)
	{
		static FTimerHandle Again;
		static TSet<FName> Known;
		World->GetTimerManager().SetTimer(Again, FTimerDelegate::CreateWeakLambda(World, [World]
		{
			TSet<FName> Now;
			for (TActorIterator<AProjectileGranade> It(World); It; ++It)
			{
				Now.Add(It->GetFName());
				FHitResult Floor;
				World->LineTraceSingleByChannel(Floor, It->GetActorLocation(), It->GetActorLocation() - FVector(0., 0., 1000.), ECC_WorldStatic, FCollisionQueryParams(SCENE_QUERY_STAT(Frags), true, *It));
				UE_LOG(LogThrows, Display, TEXT("[Frag] %s of %s at %s, %.0f cm over the ground, speed %.0f"), *It->GetName(), *GetNameSafe(It->GetInstigator()), *It->GetActorLocation().ToCompactString(), Floor.Distance, It->GetVelocity().Size());
			}
			for (const FName& Each : Known) if (!Now.Contains(Each)) UE_LOG(LogThrows, Display, TEXT("[Frag] %s is gone"), *Each.ToString());
			Known = Now;
		}), 0.2f, true);
	}
	static FAutoConsoleCommandWithWorldAndArgs FragCommand(TEXT("gun.Frags"), TEXT("Test: writes where every grenade is"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (World) Frags(World); }));
	static FAutoConsoleCommandWithWorldAndArgs HangCommand(TEXT("gun.Hanging"), TEXT("Test: writes every loose gun with nothing under it, as long as the match runs"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (World) Hanging(World); }));
	/** Places where something ends high above the ground: for the smoke that has to pour over the edge */
	void Ledges(UWorld* World)
	{
		const APlayerController* PC = World->GetFirstPlayerController();
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		if (Me == nullptr) return;
		auto High = [World](const FVector& At, FHitResult& Hit) { return World->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 900.), At - FVector(0., 0., 400.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(Ledges), true)); };
		const FVector Feet = Me->GetActorLocation() - FVector(0., 0., 88.);
		int32 Found = 0;
		for (int32 X = -20; X <= 20; ++X) for (int32 Y = -20; Y <= 20; ++Y)
		{
			FHitResult Top, Low;
			const FVector At = Feet + FVector(X, Y, 0.) * 200.;
			if (!High(At, Top) || Top.ImpactNormal.Z < 0.9 || Top.ImpactPoint.Z < Feet.Z + 200. || Top.ImpactPoint.Z > Feet.Z + 480.) continue;
			for (const FVector& Side : { FVector(150., 0., 0.), FVector(-150., 0., 0.), FVector(0., 150., 0.), FVector(0., -150., 0.) })
				if (High(At + Side, Low) && Low.ImpactPoint.Z < Top.ImpactPoint.Z - 180. && Found++ < 40)
				{
					UE_LOG(LogThrows, Display, TEXT("[Throws] ledge %.0f %.0f %.0f, %.0f high, open to %.0f %.0f: %s"), Top.ImpactPoint.X, Top.ImpactPoint.Y, Top.ImpactPoint.Z, Top.ImpactPoint.Z - Low.ImpactPoint.Z, Side.X, Side.Y, *GetNameSafe(Top.GetActor()));
					break;
				}
		}
	}
	static FAutoConsoleCommandWithWorldAndArgs LedgeCommand(TEXT("gun.Ledges"), TEXT("Test: lists edges high above the ground around the player"),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (World) Ledges(World); }));
}
#endif
