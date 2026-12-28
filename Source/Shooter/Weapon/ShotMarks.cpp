#include "ShotMarks.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/FirstPersonRigComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogMarks, Log, All);

AShotMarks::AShotMarks()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	for (const TCHAR* Kind : { TEXT("Concrete"), TEXT("Metal"), TEXT("Wood"), TEXT("Glass") })
	{
		for (int32 i = 1; i <= 3; ++i) Looks.Add(ConstructorHelpers::FObjectFinder<UMaterialInterface>(*FString::Printf(TEXT("/Game/BluePrints/Weapon/Marks/MI_Hole_%s_%d"), Kind, i)).Object);
	}
	Sparks = ConstructorHelpers::FObjectFinder<UParticleSystem>(TEXT("/Game/MilitaryWeapSilver/FX/P_Impact_Metal_Small_01")).Object;
	auto Make = [this](const TCHAR* Name, const TCHAR* Mesh, const TCHAR* Material)
	{
		UInstancedStaticMeshComponent* New = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		New->SetupAttachment(RootComponent);
		New->SetStaticMesh(ConstructorHelpers::FObjectFinder<UStaticMesh>(Mesh).Object);
		New->SetMaterial(0, ConstructorHelpers::FObjectFinder<UMaterialInterface>(Material).Object);
		New->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		New->SetGenerateOverlapEvents(false);
		New->SetCanEverAffectNavigation(false);
		New->SetCastShadow(false);
		New->SetReceivesDecals(false);
		New->NumCustomDataFloats = 4;   // strength, red, green, blue
		return New;
	};
	Dust = Make(TEXT("Dust"), TEXT("/Engine/BasicShapes/Plane"), TEXT("/Game/BluePrints/Weapon/Marks/M_Dust"));
	Chips = Make(TEXT("Chips"), TEXT("/Engine/BasicShapes/Cube"), TEXT("/Game/BluePrints/Weapon/Marks/M_Chip"));
	Lines = Make(TEXT("Lines"), TEXT("/Engine/BasicShapes/Plane"), TEXT("/Game/BluePrints/Weapon/Marks/M_Streak"));
	DustBits.SetNum(NumBits);
	ChipBits.SetNum(NumBits);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
}

void AShotMarks::Burst(const FVector& At, const FVector& Out, ESurface Surface, float Scale, bool bFull)
{
	// Broken stone is paler than its wall: that is what makes the dust show
	static const FLinearColor DustColour[] = { FLinearColor(0.72f, 0.64f, 0.54f), FLinearColor(0.5f, 0.5f, 0.5f), FLinearColor(0.6f, 0.45f, 0.3f), FLinearColor(0.75f, 0.82f, 0.85f), FLinearColor(0.74f, 0.52f, 0.32f) };
	static const FLinearColor ChipColour[] = { FLinearColor(0.5f, 0.42f, 0.34f), FLinearColor(0.25f, 0.25f, 0.27f), FLinearColor(0.34f, 0.2f, 0.1f), FLinearColor(0.7f, 0.85f, 0.9f), FLinearColor(0.5f, 0.3f, 0.16f) };
	const int32 Puffs = bFull ? 4 : 1, Bits = bFull ? 6 : 2;
	for (int32 i = 0; i < Puffs; ++i)
	{
		FBit& Bit = DustBits[NextDust];
		NextDust = (NextDust + 1) % NumBits;
		Bit.Age = 0.f;
		Bit.Life = FMath::FRandRange(0.4f, 0.75f);
		Bit.At = At + (Out * 8.f + FVector::VectorPlaneProject(FMath::VRand(), Out) * (i * 3.f)) * Scale;
		Bit.Speed = FMath::VRandCone(Out, 0.7f) * FMath::FRandRange(30.f, 110.f) * Scale + FVector(0.f, 0.f, 12.f);
		Bit.Size = DustSize * FMath::FRandRange(0.45f, 1.f) * Scale;
		Bit.Strength = DustStrength * FMath::FRandRange(0.7f, 1.f) * (Surface == Metal ? 0.35f : 1.f);
		Bit.Colour = DustColour[Surface];
		Bit.Turn = FQuat(FVector::UpVector, FMath::FRandRange(0.f, UE_TWO_PI));
	}
	for (int32 i = 0; i < Bits; ++i)
	{
		FBit& Bit = ChipBits[NextChip];
		NextChip = (NextChip + 1) % NumBits;
		Bit.Age = 0.f;
		Bit.Life = FMath::FRandRange(0.35f, 0.7f);
		Bit.At = At + Out * 2.f;
		Bit.Speed = FMath::VRandCone(Out, 0.95f) * FMath::FRandRange(120.f, 380.f);
		Bit.Size = ChipSize * FMath::FRandRange(0.45f, 1.f) * Scale;
		Bit.Strength = 1.f;
		Bit.Colour = ChipColour[Surface] * FMath::FRandRange(0.7f, 1.15f);
		Bit.Turn = FQuat(FMath::VRand(), FMath::FRandRange(0.f, UE_PI));
		Bit.Spin = FMath::VRand() * FMath::FRandRange(5.f, 25.f);
	}
	SetActorTickEnabled(true);
}

void AShotMarks::Gas(const UObject* Context, const FVector& At, const FVector& Speed, float Size)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	FBit& Bit = Me->DustBits[Me->NextDust];
	Me->NextDust = (Me->NextDust + 1) % NumBits;
	Bit.Age = 0.f;
	Bit.Life = FMath::FRandRange(0.28f, 0.42f);
	Bit.At = At;
	Bit.Speed = Speed;
	Bit.Size = 11.f * FMath::FRandRange(0.8f, 1.2f) * Size;
	Bit.Strength = 0.16f;
	Bit.Colour = FLinearColor(0.62f, 0.62f, 0.62f);
	Bit.Turn = FQuat(FVector::UpVector, FMath::FRandRange(0.f, UE_TWO_PI));
	Me->SetActorTickEnabled(true);
}

void AShotMarks::Bleed(const FVector& At, const FVector& Way, float Scale, bool bFull)
{
	// Dark, not bright red: in this light a bright one looks like paint
	const FLinearColor Mist(0.42f, 0.03f, 0.025f), Drop(0.3f, 0.015f, 0.012f);
	for (int32 i = 0; i < (bFull ? 2 : 1); ++i)
	{
		FBit& Bit = DustBits[NextDust];
		NextDust = (NextDust + 1) % NumBits;
		Bit.Age = 0.f;
		Bit.Life = FMath::FRandRange(0.3f, 0.5f);
		// Mostly out of the far side, a little back towards the shooter
		const FVector Dir = i == 0 ? Way : -Way * 0.6f;
		Bit.At = At + Dir * 6.f * Scale;
		Bit.Speed = FMath::VRandCone(Dir, 0.5f) * FMath::FRandRange(40.f, 90.f) * Scale;
		Bit.Size = BloodMistSize * FMath::FRandRange(0.7f, 1.f) * Scale * (i == 0 ? 1.f : 0.7f);
		Bit.Strength = BloodMistStrength * FMath::FRandRange(0.8f, 1.f);
		Bit.Colour = Mist;
		Bit.Turn = FQuat(FVector::UpVector, FMath::FRandRange(0.f, UE_TWO_PI));
	}
	for (int32 i = 0; i < (bFull ? 6 : 2); ++i)
	{
		FBit& Bit = ChipBits[NextChip];
		NextChip = (NextChip + 1) % NumBits;
		Bit.Age = 0.f;
		Bit.Life = FMath::FRandRange(0.35f, 0.6f);
		Bit.At = At + Way * 3.f;
		Bit.Speed = FMath::VRandCone(Way, 0.6f) * FMath::FRandRange(90.f, 240.f) + FVector(0.f, 0.f, 40.f);
		Bit.Size = BloodDropSize * FMath::FRandRange(0.6f, 1.f) * FMath::Min(Scale, 1.5f);
		Bit.Strength = 1.f;
		Bit.Colour = Drop * FMath::FRandRange(0.85f, 1.15f);
		Bit.Turn = FQuat(FMath::VRand(), FMath::FRandRange(0.f, UE_PI));
		Bit.Spin = FMath::VRand() * FMath::FRandRange(3.f, 10.f);
	}
	SetActorTickEnabled(true);
}

void AShotMarks::DeathBlood(const AShooterCharacter* Victim)
{
	UWorld* World = Victim ? Victim->GetWorld() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return;
	if (Victim->IsLocallyControlled() && Victim->FirstPersonRig && Victim->FirstPersonRig->IsOwnView()) return;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	// Where the killing bullet went in; a fall or a grenade has none, so the chest
	FVector At, Way;
	if (Me->LastBled.Get() == Victim && World->GetTimeSeconds() - Me->LastBledTime < 0.4)
	{
		At = Me->LastBledAt;
		Way = Me->LastBledWay;
	}
	else
	{
		const USkeletalMeshComponent* Body = Victim->GetMesh();
		At = Body && Body->DoesSocketExist(TEXT("spine_03")) ? Body->GetSocketLocation(TEXT("spine_03")) : Victim->GetActorLocation() + FVector(0.f, 0.f, 40.f);
		Way = (-Victim->GetActorForwardVector() + FVector(0.f, 0.f, 0.3f)).GetSafeNormal();
	}
	const APlayerController* Viewer = World->GetFirstPlayerController();
	const float Away = Viewer && Viewer->PlayerCameraManager ? FVector::Dist(Viewer->PlayerCameraManager->GetCameraLocation(), At) : 0.f;
	if (Away > 8000.f) return;
	const float Far = Me->DeathBloodScale * FMath::GetMappedRangeValueClamped(FVector2f(300.f, 3000.f), FVector2f(1.f, 1.6f), Away);
	// A main burst through the body and two smaller ones around it
	Me->Bleed(At, Way, Far, true);
	Me->Bleed(At, (Way + FMath::VRand() * 0.5f).GetSafeNormal(), Far * 0.75f, true);
	Me->Bleed(At + FVector(0.f, 0.f, 8.f), (Way * 0.5f + FVector(0.f, 0.f, 0.6f)).GetSafeNormal(), Far * 0.6f, true);
	UE_LOG(LogTemp, Log, TEXT("[Blood] %s died at %.0f m, size %.2f"), *GetNameSafe(Victim), Away / 100.f, Far);
}

void AShotMarks::Blood(const UObject* Context, const FHitResult& Hit, const FVector& Way, float Size, bool bFull, bool bSound)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer || !Hit.bBlockingHit) return;
	const AShooterCharacter* Victim = Cast<AShooterCharacter>(Hit.GetActor());
	if (Victim && Victim->GetSpawnProtectionLeft() > 0.f) return;   // only just spawned: nothing can hurt them yet
	// Never in a player's own face: their own body in first person shows nothing
	if (Victim && Victim->IsLocallyControlled() && Victim->FirstPersonRig && Victim->FirstPersonRig->IsOwnView()) return;
	const APlayerController* Viewer = World->GetFirstPlayerController();
	const float Away = Viewer && Viewer->PlayerCameraManager ? FVector::Dist(Viewer->PlayerCameraManager->GetCameraLocation(), Hit.ImpactPoint) : 0.f;
	if (Away > 6000.f) return;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	// Every bullet that lands in somebody is heard, the pellets of one shell as one
	if (UShooterAudioSubsystem* Audio = bFull && bSound ? UShooterAudioSubsystem::Get(World) : nullptr) Audio->PlayWorld(TEXT("Hit_Flesh"), Hit.ImpactPoint, 0.8f, ECarry::Impact);
	// A little bigger far away, or nobody sees it; through a scope everything is close already
	const float Zoom = Viewer && Viewer->PlayerCameraManager ? FMath::Min(1.f, FMath::Tan(FMath::DegreesToRadians(Viewer->PlayerCameraManager->GetFOVAngle() * 0.5f))) : 1.f;
	const float Far = FMath::Clamp(Size, 0.7f, 1.3f) * FMath::GetMappedRangeValueClamped(FVector2f(300.f, 3000.f), FVector2f(1.f, 1.8f), Away * Zoom);
	const FVector Dir = Way.IsNearlyZero() ? FVector(-Hit.ImpactNormal) : Way.GetSafeNormal();
	Me->Bleed(Hit.ImpactPoint, Dir, Far, bFull);
	Me->LastBled = Hit.GetActor();
	Me->LastBledAt = Hit.ImpactPoint;
	Me->LastBledWay = Dir;
	Me->LastBledTime = World->GetTimeSeconds();
	UE_LOG(LogTemp, Log, TEXT("[Blood] %s hit at %.0f m, size %.2f"), *GetNameSafe(Hit.GetActor()), Away / 100.f, Far);
}

void AShotMarks::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	const FVector Eye = Viewer && Viewer->PlayerCameraManager ? Viewer->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
	bool bAny = false;
	Draw(Dust, DustBits, true, Eye, DeltaTime, bAny);
	Draw(Chips, ChipBits, false, Eye, DeltaTime, bAny);
	int32 Wide = 0, High = 0;
	if (Viewer) Viewer->GetViewportSize(Wide, High);
	DrawStreaks(Eye, Viewer && Viewer->PlayerCameraManager ? 2.f * FMath::Tan(FMath::DegreesToRadians(Viewer->PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max(Wide, 640) : 0.001f, DeltaTime, bAny);
	if (!bAny) SetActorTickEnabled(false);
}

void AShotMarks::Streak(const UObject* Context, const FVector& From, const FVector& To, float Dark)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return;
	FStreak New;
	New.Way = To - From;
	New.Length = New.Way.Size();
	if (New.Length < Dark + 150.f) return;
	New.Way /= New.Length;
	New.From = From;
	New.Dark = Dark;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	if (Me->Streaks.Num() >= 48) Me->Streaks.RemoveAt(0);
	Me->Streaks.Add(New);
	Me->SetActorTickEnabled(true);
}

void AShotMarks::DrawStreaks(const FVector& Eye, float Pixel, float DeltaTime, bool& bAny)
{
	static const FLinearColor Glow(1.f, 0.75f, 0.42f);
	TArray<FTransform> Shown;
	TArray<float> Data;
	for (int32 i = Streaks.Num() - 1; i >= 0; --i)
	{
		FStreak& Each = Streaks[i];
		Each.Flown += StreakSpeed * DeltaTime;
		const float Head = FMath::Min(Each.Flown, Each.Length), Tail = FMath::Max(Each.Flown - StreakLength, Each.Dark);
		if (Tail >= Each.Length) { Streaks.RemoveAtSwap(i); continue; }
		if (Head - Tail < 30.f) continue;
		const FVector Middle = Each.From + Each.Way * ((Head + Tail) * 0.5f);
		// Never thinner than two pixels, or it breaks up into dots far away
		const float Width = FMath::Max(StreakWidth, 2.f * Pixel * (float)FVector::Dist(Eye, Middle));
		Shown.Add(FTransform(FRotationMatrix::MakeFromXZ(Each.Way, Eye - Middle).ToQuat(), Middle, FVector((Head - Tail) / 100.f, Width / 100.f, 1.f)));
		Data.Append({ StreakStrength, Glow.R, Glow.G, Glow.B });
	}
	bAny |= Streaks.Num() > 0;
	Show(Lines, Shown, Data);
}

void AShotMarks::Draw(UInstancedStaticMeshComponent* Mesh, TArray<FBit>& Bits, bool bDust, const FVector& Eye, float DeltaTime, bool& bAny)
{
	TArray<FTransform> Shown;
	TArray<float> Data;
	for (FBit& Bit : Bits)
	{
		if (Bit.Age >= Bit.Life) continue;
		const float Share = Bit.Age / Bit.Life;
		Bit.Age += DeltaTime;
		FTransform At;
		if (bDust)
		{
			Bit.Speed *= FMath::Exp(-5.f * DeltaTime);
			// Fast out of the wall, then it hangs and thins
			const float Wide = Bit.Size * FMath::Lerp(0.3f, 1.f, FMath::Sqrt(Share));
			At = FTransform(FRotationMatrix::MakeFromZ(Eye - Bit.At).ToQuat() * Bit.Turn, Bit.At, FVector(Wide / 100.f));
			Data.Add(Bit.Strength * FMath::Pow(1.f - Share, 1.4f));
		}
		else
		{
			Bit.Speed.Z -= 980.f * DeltaTime;
			Bit.Turn = FQuat::MakeFromRotationVector(Bit.Spin * DeltaTime) * Bit.Turn;
			At = FTransform(Bit.Turn, Bit.At, FVector(1.f, 0.7f, 0.4f) * Bit.Size / 100.f * FMath::Min(1.f, (1.f - Share) * 4.f));
			Data.Add(1.f);
		}
		Data.Append({ Bit.Colour.R, Bit.Colour.G, Bit.Colour.B });
		Bit.At += Bit.Speed * DeltaTime;
		Shown.Add(At);
	}
	bAny |= Shown.Num() > 0;
	Show(Mesh, Shown, Data);
}

void AShotMarks::Show(UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Shown, const TArray<float>& Data)
{
	while (Mesh->GetInstanceCount() > Shown.Num()) Mesh->RemoveInstance(Mesh->GetInstanceCount() - 1);
	if (Shown.Num() == 0) return;
	const int32 Have = Mesh->GetInstanceCount();
	if (Have > 0) Mesh->BatchUpdateInstancesTransforms(0, TArray<FTransform>(Shown.GetData(), Have), true, false, true);
	for (int32 i = Have; i < Shown.Num(); ++i) Mesh->AddInstance(Shown[i], true);
	for (int32 i = 0; i < Shown.Num(); ++i) Mesh->SetCustomData(i, MakeArrayView(&Data[i * 4], 4), false);
	Mesh->MarkRenderStateDirty();
}

AShotMarks::ESurface AShotMarks::SurfaceOf(const UPrimitiveComponent* Part)
{
	// The maps have no physical surfaces: the name of the mesh says what it is
	FString Name = Part->GetClass()->GetName();
	if (const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Part)) Name += TEXT(" ") + GetNameSafe(Static->GetStaticMesh());
	auto Has = [&Name](std::initializer_list<const TCHAR*> Words) { for (const TCHAR* Word : Words) if (Name.Contains(Word)) return true; return false; };
	if (Has({ TEXT("Landscape"), TEXT("Sand"), TEXT("Dirt"), TEXT("Ground"), TEXT("Terrain"), TEXT("Grass"), TEXT("FloatingIsland"), TEXT("Dune"), TEXT("Plant"), TEXT("Bush"), TEXT("Flower"), TEXT("Rug"), TEXT("Sack"), TEXT("Bag"), TEXT("Cloth"), TEXT("Tarp"), TEXT("Canopy"), TEXT("Pillow"), TEXT("Bed_"), TEXT("Leaves"), TEXT("Tire"), TEXT("Rubbish"), TEXT("Cardboard"), TEXT("Paper"), TEXT("Poster"), TEXT("Book"), TEXT("Couch"), TEXT("CamoNet"), TEXT("Tent_"), TEXT("Shoes") })) return Soft;
	if (Has({ TEXT("Glass"), TEXT("Window"), TEXT("_Tv_"), TEXT("_TV_"), TEXT("Monitor") })) return Glass;
	if (Has({ TEXT("Garage"), TEXT("Locker"), TEXT("Fridge"), TEXT("Washer"), TEXT("Veh_"), TEXT("Metal") })) return Metal;   // some of these have "Door" or "Table" in the name too
	if (Has({ TEXT("Wood"), TEXT("Crate"), TEXT("Pallet"), TEXT("Plank"), TEXT("Door"), TEXT("Table"), TEXT("Chair"), TEXT("Stool"), TEXT("Shelf"), TEXT("Tree"), TEXT("Palm"), TEXT("Powerline"), TEXT("Powerpole"), TEXT("Cabinet"), TEXT("Basket"), TEXT("Shack"), TEXT("Stall"), TEXT("Shelves"), TEXT("Desk"), TEXT("Wardrobe"), TEXT("Briefing") })) return Wood;
	if (Has({ TEXT("Steel"), TEXT("Container"), TEXT("Tank"), TEXT("Vehicle"), TEXT("Grate"), TEXT("Ladder"), TEXT("Corrugated"), TEXT("Catwalk"), TEXT("Hangar"), TEXT("Barrel"), TEXT("Pipe"), TEXT("Fence"), TEXT("Generator"), TEXT("Airconditioner"), TEXT("Gunrack"), TEXT("AmmoBox"), TEXT("Propane"), TEXT("GasCan"), TEXT("Antenna"), TEXT("Satellite"), TEXT("Missle"), TEXT("PowerBox"), TEXT("GasTower"), TEXT("OilTower"), TEXT("Gaspump"), TEXT("Gunlocker") })) return Metal;
	return Stone;
}

const TCHAR* AShotMarks::SoundOf(const UPrimitiveComponent* Part)
{
	if (Part == nullptr) return TEXT("Stone");
	const UStaticMeshComponent* Static = Cast<UStaticMeshComponent>(Part);
	const FString Name = Part->GetClass()->GetName() + TEXT(" ") + (Static ? GetNameSafe(Static->GetStaticMesh()) : FString());
	auto Has = [&Name](std::initializer_list<const TCHAR*> Words) { for (const TCHAR* Word : Words) if (Name.Contains(Word)) return true; return false; };
	switch (SurfaceOf(Part))
	{
	case Metal: return Has({ TEXT("Veh_"), TEXT("Vehicle"), TEXT("Tank"), TEXT("Container"), TEXT("Steel"), TEXT("Generator"), TEXT("Missle") }) ? TEXT("Steel") : TEXT("Metal");   // thick or thin
	case Wood: return TEXT("Wood");
	case Glass: return TEXT("Glass");
	case Soft: return Has({ TEXT("Grass"), TEXT("FloatingIsland"), TEXT("Plant"), TEXT("Bush"), TEXT("Flower"), TEXT("Leaves") }) ? TEXT("Grass")
		: Has({ TEXT("Landscape"), TEXT("Sand"), TEXT("Dirt"), TEXT("Ground"), TEXT("Terrain"), TEXT("Dune") }) ? TEXT("Dirt") : TEXT("Cloth");
	default: return Has({ TEXT("Rock"), TEXT("Cliff"), TEXT("Boulder"), TEXT("Rubble"), TEXT("Stone_") }) ? TEXT("Rock") : TEXT("Stone");
	}
}

void AShotMarks::Hit(const UObject* Context, const FHitResult& Hit, float Size, bool bFull, bool bSound)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	const UPrimitiveComponent* Part = Hit.GetComponent();
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer || Part == nullptr || !Hit.bBlockingHit) return;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	const ESurface Surface = SurfaceOf(Part);
	UE_LOG(LogMarks, Verbose, TEXT("%d on %s at %s"), (int32)Surface, Cast<UStaticMeshComponent>(Part) ? *GetNameSafe(Cast<UStaticMeshComponent>(Part)->GetStaticMesh()) : *Part->GetName(), *Hit.ImpactPoint.ToCompactString());
	const FVector Out = Hit.ImpactNormal.IsNearlyZero() ? FVector(FVector::UpVector) : FVector(Hit.ImpactNormal);

	const APlayerController* Viewer = World->GetFirstPlayerController();
	const float Away = Viewer && Viewer->PlayerCameraManager ? FVector::Dist(Viewer->PlayerCameraManager->GetCameraLocation(), Hit.ImpactPoint) : 0.f;
	if (Away < 8000.f)
	{
		// Through a scope everything is close already: no growing with distance, and less of it, or the puff hides the target
		const float Zoom = Viewer && Viewer->PlayerCameraManager ? FMath::Min(1.f, FMath::Tan(FMath::DegreesToRadians(Viewer->PlayerCameraManager->GetFOVAngle() * 0.5f))) : 1.f;
		const float Far = FMath::Clamp(Size, 0.7f, 1.4f) * FMath::GetMappedRangeValueClamped(FVector2f(300.f, 3000.f), FVector2f(1.f, Me->FarSize), Away * Zoom) * FMath::Clamp(FMath::Sqrt(Zoom), 0.4f, 1.f);
		Me->Burst(Hit.ImpactPoint, Out, Surface, Far, bFull);
		if (Surface == Metal && bFull && Me->Sparks) UGameplayStatics::SpawnEmitterAtLocation(World, Me->Sparks, Hit.ImpactPoint + Out, Out.Rotation(), FVector(Me->SparkSize * Far), true, EPSCPoolMethod::AutoRelease);
	}
	if (UShooterAudioSubsystem* Audio = bFull && bSound ? UShooterAudioSubsystem::Get(World) : nullptr)
	{
		const FString Kind = SoundOf(Part);
		// Cloth and cardboard swallow it. A pellet is smaller and higher than a rifle's bullet, a sniper's bigger
		const bool bCloth = Kind == TEXT("Cloth");
		Audio->PlayWorld(bCloth ? FName(TEXT("Hit_Dirt")) : FName(*(TEXT("Hit_") + Kind)), Hit.ImpactPoint + Out * 5.f, (bCloth ? 0.45f : 0.8f) * FMath::Clamp(Size, 0.7f, 1.25f), ECarry::Impact, FMath::GetMappedRangeValueClamped(FVector2D(0.6f, 1.6f), FVector2D(1.12f, 0.92f), Size) * (bCloth ? 0.85f : 1.f));
	}
	// Sand closes again, cloth shows nothing; and what moves or has just been shot to pieces keeps no hole (the parked cars are set to movable, but they are scenery)
	const AActor* Struck = Hit.GetActor();
	if (Surface == Soft || (Part->Mobility == EComponentMobility::Movable && (Part->IsSimulatingPhysics() || !Struck || !Struck->IsA<AStaticMeshActor>())) || (Struck && Struck->IsHidden())) return;
	UMaterialInterface* Look = Me->Looks.IsValidIndex(Surface * 3 + 2) ? Me->Looks[Surface * 3 + FMath::RandHelper(3)].Get() : nullptr;
	if (Look == nullptr) return;
	UDecalComponent* Hole = nullptr;
	if (Me->Holes.Num() < Me->MaxHoles)
	{
		Hole = NewObject<UDecalComponent>(Me, NAME_None, RF_Transient);
		Hole->SetUsingAbsoluteScale(true);
		Hole->FadeScreenSize = 0.002f;
		Hole->RegisterComponent();
		Me->Holes.Add(Hole);
	}
	else
	{
		Hole = Me->Holes[Me->Next];
		Me->Next = (Me->Next + 1) % Me->Holes.Num();
	}
	if (Hole == nullptr) return;
	const float Half = Me->HoleSize * 0.5f * Size * FMath::FRandRange(0.85f, 1.15f) * (Surface == Glass ? 1.5f : 1.f);
	FRotator Turn = (-Out).Rotation();
	Turn.Roll = FMath::FRandRange(0.f, 360.f);
	Hole->DecalSize = FVector(4.f, Half, Half);
	Hole->SetDecalMaterial(Look);
	Hole->SetWorldLocationAndRotation(Hit.ImpactPoint, Turn);
	Hole->MarkRenderStateDirty();
}
