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
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "Shooter/Audio/ShooterAudioSubsystem.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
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
	Smoke = Make(TEXT("Smoke"), TEXT("/Engine/BasicShapes/Plane"), TEXT("/Game/BluePrints/Weapon/Marks/M_GunSmoke"));
	Veil = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Veil"));
	Veil->SetupAttachment(RootComponent);
	Veil->SetMaterial(0, ConstructorHelpers::FObjectFinder<UMaterialInterface>(TEXT("/Game/BluePrints/Weapon/Marks/M_SmokeVeil")).Object);
	Veil->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Veil->SetGenerateOverlapEvents(false);
	Veil->SetCanEverAffectNavigation(false);
	Veil->SetCastShadow(false);
	Veil->SetReceivesDecals(false);
	Puffs.SetNum(NumPuffs);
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
	const int32 Clouds = bFull ? 4 : 1, Bits = bFull ? 6 : 2;
	for (int32 i = 0; i < Clouds; ++i)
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

AShotMarks::FPuff& AShotMarks::NewPuff()
{
	FPuff& Puff = Puffs[NextPuff];
	NextPuff = (NextPuff + 1) % NumPuffs;
	Puff = FPuff();
	Puff.Age = 0.f;
	Puff.Turn = FMath::FRandRange(0.f, UE_TWO_PI);
	Puff.Which = FMath::FRand();
	return Puff;
}

void AShotMarks::Prepare(UWorld* World)
{
	if (World && World->IsGameWorld() && !World->bIsTearingDown && World->GetNetMode() != NM_DedicatedServer && !TActorIterator<AShotMarks>(World)) World->SpawnActor<AShotMarks>();
}

void AShotMarks::GunBlast(const AWeapon* Gun, float Size)
{
	UWorld* World = Gun ? Gun->GetWorld() : nullptr;
	if (World == nullptr || World->bIsTearingDown || World->GetNetMode() == NM_DedicatedServer) return;
	TActorIterator<AShotMarks> It(World);
	AShotMarks* Me = It ? *It : World->SpawnActor<AShotMarks>();
	if (Me == nullptr) return;
	const FVector At = Gun->GetEffectTransform(Gun->GetMuzzleTip()).GetLocation();
	const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun->GetOwner());
	const FVector Way = Holder ? Holder->GetBaseAimRotation().Vector() : Gun->GetActorForwardVector();
	const FVector Aside = FVector::CrossProduct(FVector::UpVector, Way).GetSafeNormal();
	auto R = [](float A, float B) { return FMath::FRandRange(A, B); };
	const float Thin = Holder && Holder->IsAimingConst() && Holder->IsLocallyControlled() ? 0.6f : 1.f;   // it hangs right behind the sights: whoever aims has to see the target for the next shot
	// As in slow motion films of the real one: a ball of fire for a blink, and right after it clear air with hardly a haze in it
	for (int32 i = 0; i < 9; ++i)
	{
		FPuff& Puff = Me->NewPuff();
		const float Far = i / 8.f;
		Puff.Life = R(0.3f, 0.42f) * FMath::Lerp(1.f, Thin, 0.5f);
		Puff.At = At + Way * (2.f + 9.f * Far);
		Puff.Speed = FMath::VRandCone(Way, 0.14f) * (70.f + 640.f * Far) * R(0.85f, 1.15f);
		Puff.From = 9.f + 9.f * Far;
		Puff.To = R(46.f, 58.f) + 26.f * Far;
		Puff.Strength = 0.12f * Size * Thin;
		Puff.Glow = 2.4f * Size;
		Puff.Spin = R(-0.6f, 0.6f);
	}
	FBarrel* Hot = Me->Barrels.FindByPredicate([Gun](const FBarrel& Each) { return Each.Gun == Gun; });
	if (Hot == nullptr) Hot = &Me->Barrels.AddDefaulted_GetRef();
	Hot->Gun = Gun;
	Hot->Age = 0.f;
	Hot->Seed = FMath::FRandRange(0.f, 50.f);
	// The shot blows away what still hangs in front of the barrel
	for (int32 i = 0; i < Hot->Wisps.Num(); ++i)
	{
		FWisp& Wisp = Hot->Wisps[i];
		Wisp.Strength *= FMath::Min(1.f, (Hot->Wisps.Num() - 1 - i) / 7.f);   // it runs out here: no line from the old smoke to the new
		const float Near = FMath::Exp(-(float)FVector::Dist(Wisp.At, At) / 22.f);
		Wisp.Speed += Way * 70.f * Near;
		Wisp.Fade = FMath::Lerp(3.f, 16.f, Near);
	}
	Hot->Size = Size;
	Me->SetActorTickEnabled(true);
}

void AShotMarks::DrawSmoke(const FVector& Eye, float DeltaTime, bool& bAny)
{
	TArray<FTransform> Shown;
	TArray<float> Data;
	TArray<const FPuff*, TInlineAllocator<NumPuffs>> InOrder;
	for (FPuff& Puff : Puffs)
	{
		if (Puff.Age >= Puff.Life) continue;
		Puff.Age += DeltaTime;
		Puff.Speed *= FMath::Exp(-7.5f * DeltaTime);   // stops in the air within a hand's breadth
		Puff.Speed.Z += 14.f * DeltaTime;
		Puff.At += Puff.Speed * DeltaTime;
		Puff.Turn += Puff.Spin * DeltaTime;
		if (Puff.Age < Puff.Life) InOrder.Add(&Puff);
	}
	InOrder.Sort([&Eye](const FPuff& A, const FPuff& B) { return FVector::DistSquared(A.At, Eye) > FVector::DistSquared(B.At, Eye); });   // far ones first
	for (const FPuff* Puff : InOrder)
	{
		const float Share = Puff->Age / Puff->Life, Wide = FMath::Lerp(Puff->From, Puff->To, FMath::Sqrt(Share));
		Shown.Add(FTransform(FRotationMatrix::MakeFromZ(Eye - Puff->At).ToQuat() * FQuat(FVector::UpVector, Puff->Turn), Puff->At, FVector(Wide / 100.f)));
		// Nothing right in front of the eye: running into the own smoke would be a grey wall
		const float Near = FMath::SmoothStep(14.f, 45.f, (float)FVector::Dist(Puff->At, Eye));
		Data.Append({ Puff->Strength * FMath::Min(1.f, 0.35f + Share * 14.f) * FMath::Square(1.f - Share) * Near, Share, Puff->Glow * FMath::Square(FMath::Max(0.f, 1.f - Puff->Age / 0.085f)), Puff->Which });
	}
	bAny |= Shown.Num() > 0;
	Show(Smoke, Shown, Data);
}

void AShotMarks::DrawVeil(const FVector& Eye, float DeltaTime, bool& bAny)
{
	constexpr float Smokes = 1.5f, Every = 0.02f;   // how long the barrel smokes after a shot, and how far apart in time the points of the ribbon are
	constexpr int32 Between = 3, Strands = 3;       // steps drawn from point to point, and ribbons lying over each other
	const double Now = GetWorld()->GetTimeSeconds();
	TArray<FVector> Points, Normals;
	TArray<FVector2D> UV0, UV1, UV2, UV3;
	auto Row = [&](const FVector& At, const FVector& Half, float Along, float Strength, float Seed, float Share)
	{
		for (int32 Side = 0; Side < 2; ++Side)
		{
			Points.Add(At + Half * (Side ? 1.0 : -1.0));
			UV0.Add(FVector2D(Side, Along));
			UV1.Add(FVector2D(Strength, Seed));
			UV2.Add(FVector2D(Share, 0.0));
		}
	};
	for (int32 i = Barrels.Num() - 1; i >= 0; --i)
	{
		FBarrel& Hot = Barrels[i];
		Hot.Age += DeltaTime;
		Hot.Clock += DeltaTime;
		for (FWisp& Wisp : Hot.Wisps)
		{
			Wisp.Age += DeltaTime;
			Wisp.Strength *= FMath::Exp(-Wisp.Fade * DeltaTime);
			// What pushed it out is spent soon, then the warm smoke climbs. The air that bends it is the same for its neighbours: the ribbon curls, it never tears
			Wisp.Speed.X *= FMath::Exp(-4.5f * DeltaTime);
			Wisp.Speed.Y *= FMath::Exp(-4.5f * DeltaTime);
			Wisp.Speed.Z = FMath::Lerp(34.0, Wisp.Speed.Z, (double)FMath::Exp(-4.f * DeltaTime));
			const float Lift = Wisp.At.Z * 0.045f - Now * 1.1f, Loose = FMath::Min(1.f, Wisp.Age * 2.2f);
			const FVector Air(FMath::PerlinNoise1D(Lift + Hot.Seed) + 0.5f * FMath::PerlinNoise1D(Lift * 2.3f + Hot.Seed + 9.f), FMath::PerlinNoise1D(Lift + Hot.Seed + 37.f) + 0.5f * FMath::PerlinNoise1D(Lift * 2.3f + Hot.Seed + 71.f), 0.f);
			Wisp.At += (Wisp.Speed + Air * 26.f * Loose) * DeltaTime;
		}
		// Smoke spreads: a sharp bend from the kick of the gun rounds itself off
		const double Even = 1.0 - FMath::Exp(-16.0 * DeltaTime);
		FVector Was = Hot.Wisps.Num() > 0 ? Hot.Wisps[0].At : FVector::ZeroVector;
		for (int32 w = 1; w < Hot.Wisps.Num() - 1; ++w)
		{
			const FVector Mine = Hot.Wisps[w].At;
			Hot.Wisps[w].At = FMath::Lerp(Mine, (Was + Hot.Wisps[w + 1].At) * 0.5, Even);
			Was = Mine;
		}
		int32 Gone = 0;
		while (Gone < Hot.Wisps.Num() && Hot.Wisps[Gone].Age >= Hot.Wisps[Gone].Life) ++Gone;
		if (Gone > 0) Hot.Wisps.RemoveAt(0, Gone);
		const AWeapon* Gun = Hot.Gun.Get();
		const bool bSmokes = Gun && Hot.Age < Smokes && !Gun->IsHidden();
		if (!bSmokes && Hot.Wisps.Num() < 2) { Barrels.RemoveAtSwap(i); continue; }
		bAny = true;
		TArray<FWisp> Line = Hot.Wisps;
		if (bSmokes)
		{
			const FTransform Tip = Gun->GetMuzzleTip();
			const FVector At = Gun->GetEffectTransform(Tip).GetLocation();
			const FVector Way = (At - Gun->GetEffectTransform(FTransform(Tip.GetRotation(), Tip.GetLocation() - Gun->GetWeaponMesh()->GetComponentQuat().GetAxisY() * 10.0)).GetLocation()).GetSafeNormal();
			const AShooterCharacter* Holder = Cast<AShooterCharacter>(Gun->GetOwner());
			const FVector With = Holder ? Holder->GetVelocity() * 0.35 : FVector::ZeroVector;
			const bool bSights = Holder && Holder->IsAimingConst() && Holder->IsLocallyControlled();   // the shooter has to see past it
			const float Left = 1.f - Hot.Age / Smokes;
			if (Hot.Wisps.Num() == 0 || Hot.WasWay.IsZero()) { Hot.Was = At; Hot.WasWay = Way; Hot.WasWith = With; }
			auto Leave = [&](float Back)   // Back: 0 now, 1 at the last frame
			{
				FWisp New;
				const FVector Dir = FMath::Lerp(Way, Hot.WasWay, Back);
				New.Age = Back * DeltaTime;
				New.Speed = Dir * (22.f + 150.f * FMath::Square(Left)) + FMath::Lerp(With, Hot.WasWith, Back);
				New.At = FMath::Lerp(At, Hot.Was, Back) + New.Speed * New.Age;
				New.Life = 0.55f + 0.5f * Left;
				New.Strength = FMath::SmoothStep(0.f, 0.1f, Hot.Age) * FMath::SmoothStep(0.f, 0.6f, Left) * Hot.Size * (bSights ? 0.5f : 1.f);
				New.Born = Hot.Clock - New.Age;
				return New;
			};
			for (Hot.Owed += DeltaTime; Hot.Owed >= Every; Hot.Owed -= Every) Hot.Wisps.Add(Leave(FMath::Clamp((Hot.Owed - Every) / FMath::Max(DeltaTime, 0.001f), 0.f, 1.f)));
			Line = Hot.Wisps;
			Line.Add(Leave(0.f));   // it always begins at the barrel, wherever that has moved to
			Hot.Was = At;
			Hot.WasWay = Way;
			Hot.WasWith = With;
		}
		// How dense it is at each point. The same smoke drawn out over a longer way is thinner; where it turns back on itself it would show an edge
		TArray<float> Thick;
		Thick.Init(1.f, Line.Num());
		for (int32 p = 0; p < Line.Num(); ++p)
		{
			const FVector Before = Line[p].At - Line[FMath::Max(p - 1, 0)].At, After = Line[FMath::Min(p + 1, Line.Num() - 1)].At - Line[p].At;
			const FVector Come = Line[p].At - Line[FMath::Max(p - 4, 0)].At, Go = Line[FMath::Min(p + 4, Line.Num() - 1)].At - Line[p].At;
			const float Drawn = (Before.Size() + After.Size()) * 0.5f / Every, Bend = Come.IsNearlyZero(0.05) || Go.IsNearlyZero(0.05) ? 1.f : (float)(Come.GetSafeNormal() | Go.GetSafeNormal());
			Thick[p] = Line[p].Strength * FMath::Clamp(105.f / FMath::Max(Drawn, 1.f), 0.12f, 1.f) * FMath::SmoothStep(-0.2f, 0.75f, Bend) * FMath::Min(1.f, p / 6.f);
		}
		for (int32 Round = 0; Round < 3; ++Round)
		{
			const TArray<float> Raw = Thick;
			for (int32 p = 0; p < Raw.Num(); ++p) Thick[p] = (Raw[FMath::Max(p - 1, 0)] + 2.f * Raw[p] + Raw[FMath::Min(p + 1, Raw.Num() - 1)]) * 0.25f;
		}
		if (Line.Num() < 2 || Points.Num() / 2 + (Line.Num() * Between + 2) * Strands > VeilRows) continue;
		for (int32 Strand = 0; Strand < Strands; ++Strand)
		{
			FVector WasSide = FVector::ZeroVector;
			const float Mine = Hot.Seed + Strand * 13.7f;
			for (int32 p = 0; p < Line.Num() - 1; ++p)
			{
				const FWisp &P0 = Line[FMath::Max(p - 1, 0)], &P1 = Line[p], &P2 = Line[p + 1], &P3 = Line[FMath::Min(p + 2, Line.Num() - 1)];
				const int32 Last = p == Line.Num() - 2 ? Between : Between - 1;
				for (int32 Step = 0; Step <= Last; ++Step)
				{
					const float T = Step / (float)Between, Age = FMath::Lerp(P1.Age, P2.Age, T), Share = FMath::Clamp(Age / FMath::Lerp(P1.Life, P2.Life, T), 0.f, 1.f), Born = FMath::Lerp(P1.Born, P2.Born, T);
					FVector At = FMath::CubicInterp(P1.At, (P2.At - P0.At) * 0.5, P2.At, (P3.At - P1.At) * 0.5, (double)T);
					const FVector Dir = FMath::CubicInterpDerivative(P1.At, (P2.At - P0.At) * 0.5, P2.At, (P3.At - P1.At) * 0.5, (double)T).GetSafeNormal();
					const FVector Look = (Eye - At).GetSafeNormal();
					FVector Side = FVector::CrossProduct(Dir, Look);
					if (!WasSide.IsZero())
					{
						if ((Side | WasSide) < 0.0) Side = -Side;
						Side = FMath::Lerp(WasSide, Side, 0.22);   // seen end on it has no side of its own: it keeps the one before
					}
					Side = Side.GetSafeNormal(UE_SMALL_NUMBER, FVector::CrossProduct(FVector::UpVector, Look).GetSafeNormal());
					WasSide = Side;
					// Wide where it is old. A sheet that turns as it climbs: narrow and dense seen from its edge, wide and nearly clear from its face
					const float Open = 0.5f + 0.5f * FMath::Sin(Born * (5.1f + Strand) + Mine + Age * 1.7f), Full = 1.1f + (Strand == 0 ? 17.f : 10.f) * FMath::Pow(Age, 1.15f);
					const float Wide = Full * FMath::Lerp(0.4f, 1.f, Open);
					At += Side * (Strand == 0 ? 0.f : Full * 0.55f * FMath::PerlinNoise1D(Born * 2.6f + Mine) * FMath::Min(1.f, Age * 4.f));
					const float Near = FMath::SmoothStep(14.f, 45.f, (float)FVector::Dist(At, Eye));
					const float Dense = (Strand == 0 ? 0.78f : 0.5f) * FMath::Lerp(1.25f, 0.75f, Open) * FMath::Lerp(Thick[p], Thick[p + 1], T) * FMath::Pow(1.f - Share, 1.1f) * FMath::SmoothStep(0.f, 0.03f, Age + 0.012f) * Near;
					const bool bEnd = (p == 0 && Step == 0) || (p == Line.Num() - 2 && Step == Last);
					Row(At, Side * Wide * 0.5, Born * 3.f, Dense, Mine, Share);
					if (bEnd) Row(At, Side * Wide * 0.5, Born * 3.f, Dense, Mine, Share);   // twice: the piece to the next ribbon has no width, so nothing is drawn
				}
			}
		}
	}
	const bool bShow = Points.Num() > 0;
	if (Veil->IsVisible() != bShow) Veil->SetVisibility(bShow);
	if (!bShow) return;
	// Always as many as were made at the start, the rest lies on one spot
	const FVector Rest = Points.Last();
	while (Points.Num() < VeilRows * 2) { Points.Add(Rest); UV0.Add(FVector2D::ZeroVector); UV1.Add(FVector2D::ZeroVector); UV2.Add(FVector2D::ZeroVector); }
	Veil->UpdateMeshSection(0, Points, Normals, UV0, UV1, UV2, UV3, TArray<FColor>(), TArray<FProcMeshTangent>());
}

void AShotMarks::BeginPlay()
{
	Super::BeginPlay();
	// Its material is set before the first shot, so the card can get ready
	TArray<FVector> Points;
	TArray<FVector2D> UV;
	TArray<int32> Corners;
	Points.Init(GetActorLocation(), VeilRows * 2);
	UV.Init(FVector2D::ZeroVector, VeilRows * 2);
	for (int32 i = 0; i < VeilRows - 1; ++i) Corners.Append({ i * 2, i * 2 + 1, i * 2 + 2, i * 2 + 2, i * 2 + 1, i * 2 + 3 });
	Veil->CreateMeshSection(0, Points, Corners, TArray<FVector>(), UV, UV, UV, TArray<FVector2D>(), TArray<FColor>(), TArray<FProcMeshTangent>(), false);
	Veil->SetVisibility(false);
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
	DrawSmoke(Eye, DeltaTime, bAny);
	DrawVeil(Eye, DeltaTime, bAny);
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
