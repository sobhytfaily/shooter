#include "SmashProps.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Shooter/PickUps/PickUp.h"
#include "Shooter/PickUps/ThrowablesBox.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogSmash, Log, All);

ASmashProps::ASmashProps()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetHidden(false);   // an Info is hidden, and so would be everything that falls or flies
	SetNetUpdateFrequency(20.f);
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	static ConstructorHelpers::FObjectFinder<USmashSet> List(TEXT("/Game/BluePrints/Props/DA_SmashProps"));
	Set = List.Object;
}

void ASmashProps::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ASmashProps, Entries);
}

ASmashProps* ASmashProps::Get(const UObject* Context)
{
	UWorld* World = Context ? Context->GetWorld() : nullptr;
	if (World == nullptr) return nullptr;
	TActorIterator<ASmashProps> It(World);
	return It && It->bBuilt ? *It : nullptr;
}

void ASmashProps::BeginPlay()
{
	Super::BeginPlay();
	Build();
	// Whoever joins late finds things as they are: no pieces flying, no noise
	if (!HasAuthority()) Match(true);
}

void ASmashProps::Build()
{
	if (bBuilt || Set == nullptr) return;
	TMap<const UStaticMesh*, int32> Kinds;
	for (int32 i = 0; i < Set->Kinds.Num(); ++i) if (Set->Kinds[i].Mesh && (Set->Kinds[i].Loose || Set->Kinds[i].Pieces.Num() > 0)) Kinds.Add(Set->Kinds[i].Mesh, i);

	TArray<FBox> Others;
	TArray<AStaticMeshActor*> Light;
	for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
	{
		const UStaticMeshComponent* Mesh = It->GetStaticMeshComponent();
		if (Mesh == nullptr || Mesh->GetStaticMesh() == nullptr || It->IsHidden() || !Mesh->IsVisible()) continue;
		if (const int32* Kind = Kinds.Find(Mesh->GetStaticMesh()))
		{
			FProp& Prop = Props.AddDefaulted_GetRef();
			Prop.Actor = *It;
			Prop.Kind = *Kind;
			Prop.Place = Mesh->GetComponentTransform();
			Prop.Local = Mesh->GetStaticMesh()->GetBoundingBox();
			Prop.World = Prop.Local.TransformBy(Prop.Place);
		}
		else if (Mesh->Bounds.BoxExtent.GetMax() < 130.f)
		{
			if (Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision || Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryOnly) Light.Add(*It);
			else Others.Add(Mesh->Bounds.GetBox());
		}
	}
	// Guns and pickups do not fall: what they lie on stays
	for (TActorIterator<AActor> It(GetWorld()); It; ++It) if (It->IsA<AWeapon>() || It->IsA<APickUp>() || It->IsA<AThrowablesBox>()) Others.Add(It->GetComponentsBoundingBox(true));
	// The same order on every machine, so a number is enough to name one
	Props.Sort([](const FProp& A, const FProp& B) { return A.Actor->GetFName().LexicalLess(B.Actor->GetFName()); });
	int32 Held = 0, Riding = 0;
	for (FProp& Prop : Props)
	{
		const FBox& B = Prop.World;
		// What stands on something that rides comes down too: the lamps on the pole on the stand
		float Top = B.Max.Z;
		for (int32 Had = -1; Had != Prop.Riders.Num();)
		{
			Had = Prop.Riders.Num();
			for (AStaticMeshActor* Each : Light)
			{
				const FBox Other = Each->GetStaticMeshComponent()->Bounds.GetBox();
				const FVector C = Other.GetCenter();
				if (C.X < B.Min.X || C.X > B.Max.X || C.Y < B.Min.Y || C.Y > B.Max.Y || Other.Min.Z < B.Min.Z + B.GetSize().Z * 0.2f || Other.Min.Z > Top + 6.f || Prop.Riders.Contains(Each)) continue;
				Prop.Riders.Add(Each);
				Top = FMath::Max(Top, (float)Other.Max.Z);
				++Riding;
				UE_LOG(LogSmash, Verbose, TEXT("%s rides on %s"), *Each->GetStaticMeshComponent()->GetStaticMesh()->GetName(), *KindOf(Prop).Mesh->GetName());
			}
		}
		for (const FBox& Other : Others)
		{
			const FVector C = Other.GetCenter();
			if (C.X < B.Min.X || C.X > B.Max.X || C.Y < B.Min.Y || C.Y > B.Max.Y || Other.Min.Z < B.Min.Z + B.GetSize().Z * 0.4f || Other.Min.Z > B.Max.Z + 6.f) continue;
			Prop.bHeld = true;
			++Held;
			break;
		}
	}
	bBuilt = true;
	UE_LOG(LogSmash, Display, TEXT("%d props can fall or break here, %d carry something and stay, %d things come down with them"), Props.Num(), Held, Riding);
}

FVector ASmashProps::MiddleOf(const FProp& Prop) const
{
	const UStaticMeshComponent* Body = Prop.Body.Get();
	return Body ? FVector(Body->Bounds.Origin) : Prop.World.GetCenter();
}

bool ASmashProps::Crosses(const FProp& Prop, const FVector& From, const FVector& To, FVector& At) const
{
	const UStaticMeshComponent* Body = Prop.Body.Get();
	const FVector Middle = MiddleOf(Prop);
	const float Reach = Prop.World.GetExtent().Size() + 4.f;
	if (FMath::PointDistToSegmentSquared(Middle, From, To) > FMath::Square(Reach)) return false;
	const FTransform Place = Body ? Body->GetComponentTransform() : Prop.Place;
	const FVector A = Place.InverseTransformPosition(From), B = Place.InverseTransformPosition(To);
	const FBox Box = Prop.Local.ExpandBy(FVector(2.f) / Place.GetScale3D().GetAbs().ComponentMax(FVector(0.05f)));
	FVector Hit, Normal;
	float Time = 0.f;
	if (Box.IsInside(A)) Hit = A;
	else if (!FMath::LineExtentBoxIntersection(Box, A, B, FVector::ZeroVector, Hit, Normal, Time)) return false;
	At = Place.TransformPosition(Hit);
	return true;
}

void ASmashProps::Shot(const APawn* Shooter, const FVector& From, const FVector& To, float Power)
{
	if (Shooter == nullptr || !(Shooter->HasAuthority() || (Shooter->IsLocallyControlled() && Shooter->IsPlayerControlled()))) return;
	ASmashProps* Me = Get(Shooter);
	if (Me == nullptr) return;
	const FVector Dir = (To - From).GetSafeNormal();
	if (Dir.IsNearlyZero()) return;
	UE_LOG(LogSmash, Verbose, TEXT("shot by %s %s -> %s"), *Shooter->GetName(), *From.ToCompactString(), *To.ToCompactString());
	for (int32 i = 0; i < Me->Props.Num(); ++i)
	{
		FVector At;
		if (Me->Props[i].State != ESmash::Broken && Me->Crosses(Me->Props[i], From, To, At)) Me->React(i, Dir, At - Me->MiddleOf(Me->Props[i]), Power, true);
	}
}

void ASmashProps::Blast(const UObject* Context, const FVector& Origin, float Radius, float Nearest, float Furthest)
{
	ASmashProps* Me = Get(Context);
	if (Me == nullptr || Radius < 1.f) return;
	const FVector From = Origin + FVector(0.f, 0.f, 15.f);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(SmashBlast), true);
	for (TActorIterator<APawn> It(Me->GetWorld()); It; ++It)
	{
		Params.AddIgnoredActor(*It);
		TArray<AActor*> Carried;
		It->GetAttachedActors(Carried);
		Params.AddIgnoredActors(Carried);
	}
	for (int32 i = 0; i < Me->Props.Num(); ++i)
	{
		FProp& Prop = Me->Props[i];
		if (Prop.State == ESmash::Broken || (Prop.State == ESmash::Whole && !Me->HasAuthority())) continue;
		const FVector Middle = Me->MiddleOf(Prop);
		const float Away = FVector::Dist(From, Middle) / Radius;
		if (Away >= 1.f || Away * Radius < Nearest || Away * Radius >= Furthest) continue;
		FCollisionQueryParams Own = Params;
		if (Prop.Actor.IsValid()) Own.AddIgnoredActor(Prop.Actor.Get());
		FHitResult Wall;
		// What stands close together does not shelter each other
		if (Me->GetWorld()->LineTraceSingleByChannel(Wall, From, Middle, ECC_Visibility, Own) && FVector::DistSquared(Wall.ImpactPoint, Middle) > FMath::Square(60.f)) continue;
		const FVector Dir = ((Middle - From).GetSafeNormal() + FVector(0.f, 0.f, 0.55f)).GetSafeNormal();
		const float Power = FMath::Lerp(3.2f, 1.f, Away);
		if (Prop.State == ESmash::Loose && !(Me->HasAuthority() && Me->KindOf(Prop).Pieces.Num() > 0)) Me->Push(Prop, Dir, -Dir * 10.f, Power, 0.f);
		else if (Me->HasAuthority()) Me->React(i, Dir, -Dir * 10.f, Power, Away < 0.8f, false);
	}
}

void ASmashProps::React(int32 Index, const FVector& Dir, const FVector& Off, float Power, bool bBreaks, bool bTell)
{
	FProp& Prop = Props[Index];
	const FSmashKind& Kind = KindOf(Prop);
	const bool bServer = HasAuthority();
	const float Now = GetWorld()->GetTimeSeconds();
	if (Prop.bHeld) return;
	UE_LOG(LogSmash, Verbose, TEXT("hit %s, power %.1f"), *Kind.Mesh->GetName(), Power);
	if (bBreaks && Kind.Pieces.Num() > 0)
	{
		// Only the server counts; a shooter's screen guesses for what breaks at once
		if (!bServer && Kind.Hits > 1) return;
		Prop.Hits += Power > 2.f ? Kind.Hits : 1;
		if (Prop.Hits < Kind.Hits) return;
		if (bServer) { SetEntry(Index, ESmash::Broken, Dir, Off, Power); DropAbove(Index); }
		else Prop.Guessed = Now;
		Show(Index, ESmash::Broken, Dir, Off, Power);
		return;
	}
	if (Kind.Loose == nullptr) return;
	if (Prop.State == ESmash::Loose)
	{
		if (Now - Prop.LastKick < 0.08f) return;
		Push(Prop, Dir, Off, Power, 0.f);
		if (bServer && bTell) MulticastPush(Index, Dir, Off, (uint8)FMath::Clamp(FMath::RoundToInt(Power * 10.f), 1, 255));
		return;
	}
	if (bServer) { SetEntry(Index, ESmash::Loose, Dir, Off, Power); DropAbove(Index); }
	else Prop.Guessed = Now;
	Show(Index, ESmash::Loose, Dir, Off, Power);
}

void ASmashProps::SetEntry(int32 Index, ESmash State, const FVector& Dir, const FVector& Off, float Power)
{
	FProp& Prop = Props[Index];
	if (Prop.Entry == INDEX_NONE) Prop.Entry = Entries.AddDefaulted();
	FSmashEntry& Entry = Entries[Prop.Entry];
	Entry.Prop = (uint16)Index;
	Entry.State = State;
	Entry.Dir = Dir;
	Entry.Off = Off;
	Entry.Power10 = (uint8)FMath::Clamp(FMath::RoundToInt(Power * 10.f), 1, 255);
	ForceNetUpdate();
}

void ASmashProps::DropAbove(int32 Index)
{
	const FProp& Under = Props[Index];
	if (Under.State != ESmash::Whole) return;
	const FBox B = Under.World;
	for (int32 i = 0; i < Props.Num(); ++i)
	{
		const FProp& Prop = Props[i];
		if (i == Index || Prop.Entry != INDEX_NONE || Prop.bHeld || KindOf(Prop).Loose == nullptr) continue;
		const FVector C = Prop.World.GetCenter();
		if (C.X < B.Min.X - 5.f || C.X > B.Max.X + 5.f || C.Y < B.Min.Y - 5.f || C.Y > B.Max.Y + 5.f || Prop.World.Min.Z < B.GetCenter().Z || Prop.World.Min.Z > B.Max.Z + 8.f) continue;
		SetEntry(i, ESmash::Loose, FVector::DownVector, FVector::ZeroVector, 0.1f);
		DropAbove(i);
		Show(i, ESmash::Loose, FVector::DownVector, FVector::ZeroVector, 0.1f);
	}
}

// ---- what this machine shows ----

void ASmashProps::Show(int32 Index, ESmash State, const FVector& Dir, const FVector& Off, float Power, bool bQuiet)
{
	FProp& Prop = Props[Index];
	if (Prop.State >= State) return;
	if (!bQuiet && Budget <= 0)
	{
		// A blast can take thirty at once: a few each frame
		Waiting.Add({ Index, State, Dir, Off, Power });
		return;
	}
	--Budget;
	if (State == ESmash::Loose) Loosen(Prop, Dir, Off, Power, Index, bQuiet);
	else if (bQuiet)
	{
		Prop.State = ESmash::Broken;
		if (AStaticMeshActor* Actor = Prop.Actor.Get()) { Actor->SetActorHiddenInGame(true); Actor->SetActorEnableCollision(false); }
		DropRiders(Prop, FVector::ZeroVector, true);
	}
	else Break(Prop, Dir, Off, Power, Index);
}

UStaticMeshComponent* ASmashProps::MakeBody(UStaticMesh* Mesh, const FTransform& At, const UStaticMeshComponent* Like)
{
	UStaticMeshComponent* Body = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Body->SetStaticMesh(Mesh);
	if (Like) for (int32 i = 0; i < FMath::Min(Body->GetNumMaterials(), Like->GetNumMaterials()); ++i) Body->SetMaterial(i, Like->GetMaterial(i));
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetCollisionObjectType(ECC_PhysicsBody);
	// Bullets, cameras and players pass through: where it lies differs a little from machine to machine, so it may not decide anything
	Body->SetCollisionResponseToAllChannels(ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Body->SetCanEverAffectNavigation(false);
	Body->SetGenerateOverlapEvents(false);
	Body->SetWorldTransform(At);
	Body->SetLinearDamping(0.15f);
	Body->SetAngularDamping(0.9f);
	Body->RegisterComponent();
	Body->BodyInstance.SetMaxDepenetrationVelocity(120.f);   // many stand a little inside the floor: no jump
	Body->SetSimulatePhysics(true);
	return Body;
}

// Which set a prop sounds like, when its entry in the list names no sound of its own
static FName SoundOf(const FSmashKind& Kind, bool bBreaks)
{
	const FString Name = GetNameSafe(Kind.Mesh);
	auto Has = [&Name](std::initializer_list<const TCHAR*> Words) { for (const TCHAR* Word : Words) if (Name.Contains(Word)) return true; return false; };
	if (bBreaks) return Has({ TEXT("Vase"), TEXT("Clay") }) ? TEXT("Break_Clay") : TEXT("Break_Glass");
	if (Has({ TEXT("Can_"), TEXT("GasCan"), TEXT("Light"), TEXT("Cup"), TEXT("TeaPot"), TEXT("Folding") })) return TEXT("Knock_Metal");
	return Has({ TEXT("Chair"), TEXT("Stool") }) ? TEXT("Knock_Wood") : TEXT("Knock_Soft");
}

void ASmashProps::Loosen(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, int32 Seed, bool bQuiet)
{
	AStaticMeshActor* Actor = Prop.Actor.Get();
	const FSmashKind& Kind = KindOf(Prop);
	if (Actor == nullptr || Kind.Loose == nullptr) return;
	Prop.State = ESmash::Loose;
	Actor->SetActorHiddenInGame(true);
	Actor->SetActorEnableCollision(false);
	Prop.Body = MakeBody(Kind.Loose, Prop.Place, Actor->GetStaticMeshComponent());
	Push(Prop, Dir, Off, Power, 0.f);
	DropRiders(Prop, Dir * 120.f, bQuiet);
	if (bQuiet) return;
	if (Kind.KnockSound) UGameplayStatics::PlaySoundAtLocation(this, Kind.KnockSound, MiddleOf(Prop));
	else if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayWorld(SoundOf(Kind, false), MiddleOf(Prop), 0.8f, ECarry::Close);
}

void ASmashProps::Push(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, float Wait)
{
	UStaticMeshComponent* Body = Prop.Body.Get();
	const float Now = GetWorld()->GetTimeSeconds();
	if (Body == nullptr || Now - Prop.LastKick < Wait) return;
	Prop.LastKick = Now;
	const FSmashKind& Kind = KindOf(Prop);
	const float Hard = Power * Kind.Light * Set->Strength;
	const float Half = FMath::Max(8.f, (float)Prop.World.GetExtent().GetMax());
	const FVector Lift(0.f, 0.f, FMath::Min(260.f, 175.f * Hard));
	Body->WakeRigidBody();
	Body->SetPhysicsLinearVelocity(FMath::Lerp(FVector(Body->GetPhysicsLinearVelocity()), FVector::ZeroVector, 0.5f) + Dir * 360.f * Hard + Lift);
	// Hit high it goes over backwards, hit low its feet go; a little turn of its own keeps two from falling alike
	FRandomStream Dice(GetTypeHash(Prop.Place.GetLocation()));
	const FVector Arm = (Off / Half).GetClampedToMaxSize(1.f);
	const FVector Over = FVector::CrossProduct(FVector::UpVector, Dir);
	FVector Spin = FVector::CrossProduct(Arm, Dir) * 560.f + Over * 330.f + Dice.VRand() * 90.f;
	Body->SetPhysicsAngularVelocityInDegrees(Spin * FMath::Clamp(Hard, 0.75f, 2.f));
}

void ASmashProps::Break(FProp& Prop, const FVector& Dir, const FVector& Off, float Power, int32 Seed)
{
	AStaticMeshActor* Actor = Prop.Actor.Get();
	if (Actor == nullptr) return;
	const FSmashKind& Kind = KindOf(Prop);
	UStaticMeshComponent* Old = Prop.Body.Get();
	const FTransform At = Old ? Old->GetComponentTransform() : Prop.Place;
	const FVector Middle = MiddleOf(Prop), Moving = Old ? FVector(Old->GetPhysicsLinearVelocity()) : FVector::ZeroVector;
	const FVector Hit = Middle + Off;
	Prop.State = ESmash::Broken;
	Actor->SetActorHiddenInGame(true);
	Actor->SetActorEnableCollision(false);
	if (Old) Old->DestroyComponent();
	Prop.Body = nullptr;
	FRandomStream Dice(Seed * 7919 + 13);
	const float Size = FMath::Max(10.f, (float)Prop.World.GetExtent().GetMax());
	const float Hard = FMath::Clamp(Power, 0.5f, 3.f) * Set->Strength;
	for (const TObjectPtr<UStaticMesh>& Mesh : Kind.Pieces)
	{
		if (Mesh == nullptr) continue;
		UStaticMeshComponent* Body = MakeBody(Mesh, At, Actor->GetStaticMeshComponent());
		const FVector C = Body->Bounds.Origin;
		// Close to the bullet they fly with it, the rest just comes apart
		const float Near = 1.f - FMath::Clamp(FVector::Dist(C, Hit) / (Size * 2.f), 0.f, 0.85f);
		const FVector Apart = (C - Middle).GetSafeNormal();
		Body->SetPhysicsLinearVelocity(Moving * 0.5f + (Dir * Dice.FRandRange(220.f, 520.f) * Near + Apart * Dice.FRandRange(120.f, 300.f) + FVector(0.f, 0.f, Dice.FRandRange(60.f, 240.f))) * Hard);
		Body->SetPhysicsAngularVelocityInDegrees(Dice.VRand() * Dice.FRandRange(150.f, 620.f));
		FPiece& Piece = Flying.AddDefaulted_GetRef();
		Piece.Body = Body;
		Piece.Age = Dice.FRandRange(0.f, 2.f);
		Piece.Scale = At.GetScale3D();
	}
	DropRiders(Prop, Dir * 90.f * Hard, false);
	if (Kind.BreakSound) UGameplayStatics::PlaySoundAtLocation(this, Kind.BreakSound, Middle);
	else if (UShooterAudioSubsystem* Audio = UShooterAudioSubsystem::Get(this)) Audio->PlayWorld(SoundOf(Kind, true), Middle, 0.8f, ECarry::Close, Size > 45.f ? 0.92f : 1.06f);
}

void ASmashProps::DropRiders(FProp& Prop, const FVector& Speed, bool bQuiet)
{
	for (const TWeakObjectPtr<AStaticMeshActor>& Each : Prop.Riders)
	{
		AStaticMeshActor* Rider = Each.Get();
		if (Rider == nullptr || Rider->IsHidden()) continue;
		const UStaticMeshComponent* Mesh = Rider->GetStaticMeshComponent();
		Rider->SetActorHiddenInGame(true);
		const UBodySetup* Shape = Mesh->GetStaticMesh()->GetBodySetup();
		if (bQuiet || Shape == nullptr || Shape->AggGeom.GetElementCount() == 0 || Shape->CollisionTraceFlag == CTF_UseComplexAsSimple) continue;
		UStaticMeshComponent* Body = MakeBody(Mesh->GetStaticMesh(), Mesh->GetComponentTransform(), Mesh);
		Body->SetPhysicsLinearVelocity(Speed + FVector(0.f, 0.f, 60.f));
		Body->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Speed.GetSafeNormal()) * 110.f);
		FPiece& Piece = Flying.AddDefaulted_GetRef();
		Piece.Body = Body;
		Piece.Scale = Mesh->GetComponentScale();
	}
}

void ASmashProps::AgePieces(float DeltaTime)
{
	constexpr float ShrinkTime = 0.5f;
	const int32 TooMany = Flying.Num() - Set->MaxPieces;
	for (int32 i = 0; i < Flying.Num(); ++i)
	{
		FPiece& Piece = Flying[i];
		UStaticMeshComponent* Body = Piece.Body.Get();
		if (Body == nullptr) continue;
		Piece.Age += DeltaTime;
		if (Piece.Shrink < 0.f)
		{
			if (Piece.Age < Set->PieceSeconds && i >= TooMany) continue;
			Piece.Shrink = 0.f;
			Piece.Middle = Body->Bounds.Origin;
			Body->SetSimulatePhysics(false);
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		Piece.Shrink += DeltaTime;
		const float Left = 1.f - Piece.Shrink / ShrinkTime;
		if (Left <= 0.02f) { Body->DestroyComponent(); Piece.Body = nullptr; continue; }
		// Round its own middle: the pivot is still the whole prop's
		Body->SetWorldScale3D(Piece.Scale * Left);
		Body->AddWorldOffset(Piece.Middle - Body->Bounds.Origin);
	}
	Flying.RemoveAll([](const FPiece& Piece) { return !Piece.Body.IsValid(); });
}

void ASmashProps::StandUp(FProp& Prop)
{
	if (UStaticMeshComponent* Body = Prop.Body.Get()) Body->DestroyComponent();
	Prop.Body = nullptr;
	Prop.State = ESmash::Whole;
	Prop.Hits = 0;
	Prop.Guessed = -10.f;
	for (const TWeakObjectPtr<AStaticMeshActor>& Rider : Prop.Riders) if (Rider.IsValid()) Rider->SetActorHiddenInGame(false);
	if (AStaticMeshActor* Actor = Prop.Actor.Get()) { Actor->SetActorHiddenInGame(false); Actor->SetActorEnableCollision(true); }
}

void ASmashProps::PutBack()
{
	if (!HasAuthority()) return;
	const int32 Before = Entries.Num();
	Entries.Reset();
	Waiting.Reset();
	for (FProp& Prop : Props)
	{
		Prop.Entry = INDEX_NONE;
		Prop.Hits = 0;
		if (Prop.State != ESmash::Whole) StandUp(Prop);
	}
	for (FPiece& Piece : Flying) if (Piece.Body.IsValid()) Piece.Body->DestroyComponent();
	Flying.Reset();
	ForceNetUpdate();
	UE_LOG(LogSmash, Log, TEXT("new round: %d stand again, now %s"), Before, *Count());
}

// ---- from the server ----

void ASmashProps::OnRep_Entries()
{
	if (HasActorBegunPlay() && bBuilt) Match(false);
}

void ASmashProps::Match(bool bQuiet)
{
	TSet<int32> Told;
	for (const FSmashEntry& Entry : Entries)
	{
		if (!Props.IsValidIndex(Entry.Prop)) continue;
		Told.Add(Entry.Prop);
		Show(Entry.Prop, Entry.State, Entry.Dir, Entry.Off, Entry.Power10 / 10.f, bQuiet);
	}
	const bool bAllBack = Entries.Num() == 0;
	if (bAllBack) Waiting.Reset();
	const float Now = GetWorld()->GetTimeSeconds();
	bool bAny = false;
	// Back up for a new round, or this screen guessed and the server saw it otherwise
	for (int32 i = 0; i < Props.Num(); ++i) if (Props[i].State != ESmash::Whole && !Told.Contains(i) && Now - Props[i].Guessed > 2.f) { StandUp(Props[i]); bAny = true; }
	if (bAny && bAllBack)
	{
		for (FPiece& Piece : Flying) if (Piece.Body.IsValid()) Piece.Body->DestroyComponent();
		Flying.Reset();
	}
}

void ASmashProps::MulticastPush_Implementation(uint16 Index, FVector_NetQuantizeNormal Dir, FVector_NetQuantize Off, uint8 Power10)
{
	// The shooter's own screen has already done it
	if (!HasAuthority() && Props.IsValidIndex(Index)) Push(Props[Index], Dir, Off, Power10 / 10.f, 0.3f);
}

void ASmashProps::Walk()
{
	for (TActorIterator<AShooterCharacter> It(GetWorld()); It; ++It)
	{
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		const FVector Speed(It->GetVelocity().X, It->GetVelocity().Y, 0.f);
		if (Capsule == nullptr || It->IsElimed() || Speed.SizeSquared() < FMath::Square(130.f)) continue;
		const bool bDecides = HasAuthority() || (It->IsLocallyControlled() && It->IsPlayerControlled());
		const float Radius = Capsule->GetScaledCapsuleRadius(), Half = Capsule->GetScaledCapsuleHalfHeight();
		// A moment ahead, or it has already stopped the runner
		const FVector At = It->GetActorLocation() + Speed * 0.08f;
		const float Feet = At.Z - Half, Head = At.Z + Half;
		for (int32 i = 0; i < Props.Num(); ++i)
		{
			FProp& Prop = Props[i];
			if (Prop.State == ESmash::Broken || !KindOf(Prop).bKick || Prop.bHeld || (Prop.State == ESmash::Whole && !bDecides)) continue;
			const UStaticMeshComponent* Body = Prop.Body.Get();
			const FBox Box = Body ? Body->Bounds.GetBox() : Prop.World;
			if (Feet > Box.Max.Z - 5.f || Head < Box.Min.Z) continue;
			const float DX = FMath::Max3(Box.Min.X - At.X, 0., At.X - Box.Max.X), DY = FMath::Max3(Box.Min.Y - At.Y, 0., At.Y - Box.Max.Y);
			if (DX * DX + DY * DY > FMath::Square(Radius + 3.f)) continue;
			const FVector Middle = Box.GetCenter();
			const FVector Way = FVector(Middle.X - It->GetActorLocation().X, Middle.Y - It->GetActorLocation().Y, 0.f).GetSafeNormal();
			if ((Speed | Way) < 0.f) continue;
			const FVector Dir = (Speed.GetSafeNormal() * 0.7f + Way * 0.5f).GetSafeNormal();
			const float Power = FMath::Clamp(Speed.Size() / 900.f, 0.3f, 0.75f);
			const FVector Off(0.f, 0.f, Box.GetExtent().Z * 0.6f);   // always over forwards
			if (Prop.State == ESmash::Loose) Push(Prop, Dir, Off, Power, 0.3f);
			else React(i, Dir, Off, Power, false);
		}
	}
}

void ASmashProps::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bBuilt) return;
	Budget = 8;
	while (Budget > 0 && Waiting.Num() > 0)
	{
		const FJob Job = Waiting[0];
		Waiting.RemoveAt(0);
		Show(Job.Prop, Job.State, Job.Dir, Job.Off, Job.Power);
	}
	AgePieces(DeltaTime);
	WalkWait -= DeltaTime;
	if (WalkWait <= 0.f && Set->bWalkingKnocksOver) { WalkWait = 0.04f; Walk(); }
	MatchWait -= DeltaTime;
	if (MatchWait <= 0.f && !HasAuthority()) { MatchWait = 1.f; Match(false); }
}

FString ASmashProps::Count() const
{
	int32 N[3] = { 0, 0, 0 };
	for (const FProp& Prop : Props) ++N[(int32)Prop.State];
	return FString::Printf(TEXT("whole %d loose %d broken %d pieces %d told %d"), N[0], N[1], N[2], Flying.Num(), Entries.Num());
}

bool ASmashProps::Find(const FString& Mesh, int32 Nth, FVector& Where) const
{
	for (const FProp& Prop : Props)
	{
		if (Prop.State != ESmash::Whole || Prop.bHeld || !KindOf(Prop).Mesh->GetName().StartsWith(Mesh) || Nth-- > 0) continue;
		Where = Prop.World.GetCenter();
		return true;
	}
	return false;
}
