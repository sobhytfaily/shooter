#include "PackBrass.h"
#include "PackCase.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

namespace PackBrass
{
	constexpr float Unit = 2.3f;                 // of the drawing, in cm
	constexpr float Floor = -3.4f, Thick = 1.1f; // of the case; half of a piece
	/** The mesh stands on its base. Here it lies, base to the camera */
	FQuat Lying() { return FQuat(FMatrix(FVector(0., 1., 0.), FVector(0., 0., 1.), FVector(1., 0., 0.), FVector::ZeroVector)); }
	float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }
	FVector Bow(const FVector& A, const FVector& B, const FVector& C, const FVector& D, double T)
	{
		const double U = 1. - T;
		return A * (U * U * U) + B * (3. * U * U * T) + C * (3. * U * T * T) + D * (T * T * T);
	}
	/** Mouth first along that line, rolling about itself (in turns) */
	FQuat Along(const FVector& A, const FVector& B, const FVector& C, const FVector& D, double T, float Roll)
	{
		const double Next = FMath::Min(T + 0.02, 1.), Before = Next - 0.02;
		return FQuat::FindBetweenNormals(FVector::UpVector, (Bow(A, B, C, D, Next) - Bow(A, B, C, D, Before)).GetSafeNormal()) * FQuat(FVector::UpVector, Roll * UE_TWO_PI);
	}
	/** It falls, jumps a little, jumps less, lies. Seconds since it first touched down; height in cm */
	float Bounce(float T)
	{
		float High = 1.5f, Long = 0.16f;
		for (int32 i = 0; i < 3; ++i)
		{
			if (T < Long) { const float X = T / Long; return 4.f * High * X * (1.f - X); }
			T -= Long; High *= 0.26f; Long *= 0.52f;
		}
		return 0.f;
	}
}

APackBrass::APackBrass()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> One(TEXT("/Game/BluePrints/HUD/Brass/SM_Brass"));
	Mesh = One.Object;
}

void APackBrass::BeginPlay()
{
	Super::BeginPlay();
	// Rows on top of each other, as in the drawings of the shop
	for (int32 Rows = 2; Rows <= 5; ++Rows)
	{
		FHeap& Heap = Heaps.AddDefaulted_GetRef();
		static const float Sizes[] = { 1.95f, 1.80f, 1.62f, 1.46f };
		Heap.Size = Sizes[Rows - 2];
		Heap.First = Heaps.Num() > 1 ? Heaps.Last(1).First + Heaps.Last(1).Places.Num() : 0;
		const float Tall = (Rows - 1) * 0.853f + 0.96f;
		int32 k = 0;
		for (int32 Row = 0; Row < Rows; ++Row) for (int32 i = 0; i < Rows - Row; ++i, ++k)
		{
			const float X = (i - (Rows - Row - 1) * 0.5f) * 0.985f, Y = Row * 0.853f + 0.48f - Tall * 0.5f, Z = FMath::Fmod(k * 37.f, 11.f) / 11.f * 0.12f - 2.f;
			Heap.Places.Add(FVector(Z, X, Y) * PackBrass::Unit);
			Heap.Rolls.Add(FMath::Fmod(k * 2.39f, 6.28f) * 0.16f - 0.5f);
		}
	}
	int32 All = 0;
	for (const FHeap& Heap : Heaps) All += Heap.Places.Num();
	for (int32 i = 0; i < All; ++i) Piece(Heaped, i);
	// Lying across the light they shine far more than standing or falling ones
	if (Mesh) if (UMaterialInstanceDynamic* Calm = UMaterialInstanceDynamic::Create(Mesh->GetMaterial(0), this))
	{
		Calm->SetScalarParameterValue(TEXT("Much"), 1.55f);
		for (UStaticMeshComponent* Each : Heaped) { Each->SetMaterial(0, Calm); Each->SetLightingChannels(false, false, false); }   // only the studio that is painted into the brass: the lamps made their sides white
	}
	for (int32 i = 0; i < 40; ++i) Piece(Loose, i);   // all of them now, nothing is made while something moves
}

UStaticMeshComponent* APackBrass::Piece(TArray<TObjectPtr<UStaticMeshComponent>>& Of, int32 i)
{
	while (Of.Num() <= i)
	{
		UStaticMeshComponent* Each = NewObject<UStaticMeshComponent>(this);
		Each->SetMobility(EComponentMobility::Movable);
		Each->SetStaticMesh(Mesh);
		Each->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Each->SetLightingChannels(false, true, false);
		Each->SetVisibility(false);
		Each->SetupAttachment(RootComponent);
		Each->RegisterComponent();
		Of.Add(Each);
	}
	return Of[i];
}

void APackBrass::SetCase(APackCase* What)
{
	Case = What;
	if (Case) AddTickPrerequisiteActor(Case);   // what lies in it moves with it
}

void APackBrass::Clear()
{
	Flying.Reset();
	Gone = There = 0.f;
	for (UStaticMeshComponent* Each : Loose) Each->SetVisibility(false);
}

void APackBrass::Pay(int32 Many, const FVector& From)
{
	using namespace PackBrass;
	if (Case == nullptr) return;
	Clear();
	const int32 Count = FMath::Clamp(FMath::RoundToInt(9 + Many * 0.034f), 12, 36);   // several packs at once: a bigger heap, in one go
	FRandomStream Luck(FMath::Rand());
	// Beds for all of them: six beside each other, two behind each other, as many layers as it takes. Taken in no order
	TArray<int32> Beds;
	for (int32 i = 0; i < Count; ++i) Beds.Add(i);
	const int32 Lowest = FMath::Min(12, Count);
	for (int32 i = Lowest - 1; i > 0; --i) Beds.Swap(i, Luck.RandRange(0, i));
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 Bed = Beds[i], Layer = Bed / 12, Column = Bed % 6, Line = (Bed / 6) % 2;
		FFlying& Each = Flying.AddDefaulted_GetRef();
		const float Yaw = Luck.FRandRange(-34.f, 34.f) + (Layer % 2 ? 58.f : 0.f) + (Luck.FRand() < 0.5f ? 180.f : 0.f);
		const FVector Along = FRotator(Luck.FRandRange(-3.f, 3.f) * (1 + Layer), Yaw + 90.f, 0.f).Vector();
		Each.Rest = FQuat::FindBetweenNormals(FVector::UpVector, Along) * FQuat(FVector::UpVector, Luck.FRandRange(0.f, 6.28f));
		const FVector Mid((Line - 0.5) * 7.6 + Luck.FRandRange(-0.8f, 0.8f), (Column - 2.5) * 8.9 + (Layer % 2 ? 3.2 : 0.) + Luck.FRandRange(-0.9f, 0.9f), Floor + Thick + Layer * 1.95);
		Each.To = Mid - Along * (2. * Unit) * 0.92;   // the mesh begins at its base
		Each.Over = FMath::Lerp(FVector(-2., 5., 30.), Each.To + FVector(-2., 5., 34.), 0.3);   // nearly the same place for all of them: they part only on the last stretch
		Each.From = From;
		Each.Out = From + FVector(-16., -30., 4.);   // all on one line: a stream, not a cloud. It opens up over the case, where each has its own bed
		Each.Axis = Luck.GetUnitVector();
		Each.Turns = 0.9f;
		Each.Wait = FMath::Min(0.062f, 1.35f / Count) * i;   // one after the other, evenly
		Each.Takes = 0.86f;
		Each.Size = 0.92f;
		Each.Age = 0.f;
		Each.bInto = true;
		Each.bDown = false;
		Piece(Loose, i);
	}
}

void APackBrass::Gain(int32 Heap, const FVector& To)
{
	Clear();
	if (!Heaps.IsValidIndex(Heap)) return;
	const FHeap& From = Heaps[Heap];
	FRandomStream Luck(FMath::Rand());
	const int32 Count = FMath::Max(14, From.Places.Num() * 2);
	for (int32 i = 0; i < Count; ++i)
	{
		const int32 k = From.Places.Num() - 1 - i % From.Places.Num();   // from the top
		FFlying& Each = Flying.AddDefaulted_GetRef();
		Each.From = From.At.TransformPosition(From.Places[k]);
		Each.Rest = From.At.GetRotation() * PackBrass::Lying();
		Each.To = To;
		Each.Out = Each.From + FVector(-12., 4., 20.);
		Each.Over = To + FVector(-16., -30., 4.);
		Each.Axis = Luck.GetUnitVector();
		Each.Turns = 0.7f;
		Each.Wait = 0.045f * i;
		Each.Takes = 0.90f;
		Each.Size = From.Size;
		Each.Age = 0.f;
		Each.bInto = Each.bDown = false;
		Piece(Loose, i);
	}
}

void APackBrass::Back(int32 Many, const FVector& To)
{
	Clear();
	if (Case == nullptr) return;
	FRandomStream Luck(FMath::Rand());
	const int32 Count = FMath::Clamp(FMath::RoundToInt(9 + Many * 0.07f), 12, 24);
	const FVector Mid = Case->GetActorLocation();
	for (int32 i = 0; i < Count; ++i)
	{
		// A sunflower: evenly spread, no two on top of each other
		const float Far = FMath::Sqrt((i + 0.5f) / Count), Round = i * 2.39996f;
		FFlying& Each = Flying.AddDefaulted_GetRef();
		Each.From = Mid + FVector(0., Luck.FRandRange(-5.f, 5.f), 0.);
		Each.Out = Mid + FVector(Luck.FRandRange(-7.f, 1.f), FMath::Cos(Round) * Far * 21.f, 13.f + FMath::Sin(Round) * Far * 11.f);
		Each.Over = To + FVector(-16., -30., 4.);
		Each.To = To;
		Each.Rest = FQuat(Luck.GetUnitVector(), Luck.FRandRange(0.f, 6.28f));
		Each.Axis = Luck.GetUnitVector();
		Each.Turns = 0.7f;
		Each.Wait = 0.f;
		Each.Takes = 1.75f + 0.045f * i;   // they leave one after the other
		Each.Size = 1.12f;
		Each.Age = 0.f;
		Each.bInto = Each.bDown = false;
		Each.bHangs = true;
		Piece(Loose, i);
	}
}

void APackBrass::Shop(bool bNow, const TArray<FVector>& Places, int32 Pick)
{
	if (bNow && !bShop) ShopAge = 0.f;
	bShop = bNow;
	if (Places.Num()) Spots = Places;
	Picked = Pick;
}

void APackBrass::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	using namespace PackBrass;
	const float Dt = FMath::Min(DeltaTime, 0.04f);

	// ---- on their way
	int32 Left = 0, In = 0;
	for (int32 i = 0; i < Flying.Num(); ++i)
	{
		FFlying& Each = Flying[i];
		Each.Age += Dt;
		const float T = (Each.Age - Each.Wait) / Each.Takes;
		UStaticMeshComponent* Shape = Loose[i];
		Left += T > 0.f;
		In += T >= 1.f;
		if (T >= 1.f && !Each.bDown)
		{
			Each.bDown = true;
			++Hits;
			if (Each.bInto && Case) Case->Nudge();
		}
		const bool bSeen = T > 0.f && (Each.bInto ? Case && !Case->IsHidden() : T < 1.f);
		Shape->SetVisibility(bSeen);
		if (!bSeen) continue;
		const float Way = FMath::Clamp(T, 0.f, 1.f);
		if (Each.bInto)
		{
			const FTransform Now = Case->GetActorTransform();
			const FVector Over = Now.TransformPosition(Each.Over), To = Now.TransformPosition(Each.To);
			const float Far = FMath::Pow(Way, 1.4f);   // it leaves slowly and falls faster and faster
			const FVector At = Bow(Each.From, Each.Out, Over, To, Far);
			const float Since = FMath::Max(0.f, Each.Age - Each.Wait - Each.Takes);
			const float Rock = T >= 1.f ? 0.10f * FMath::Exp(-Since * 11.f) * FMath::Sin(Since * 30.f) : 0.f;
			const FQuat Down = Now.GetRotation() * FQuat(Each.Axis, Rock) * Each.Rest;
			const FQuat Turn = FQuat::Slerp(Along(Each.From, Each.Out, Over, To, Far, Way * Each.Turns), Down, Ease((Way - 0.55f) / 0.45f));
			Shape->SetWorldTransform(FTransform(Turn, At + Now.TransformVector(FVector(0., 0., T >= 1.f ? Bounce(Since) : 0.f)), FVector(Each.Size * FMath::Max(0.01f, Ease(Far * 6.f)))));   // it grows out of the counter
		}
		else if (Each.bHangs)
		{
			constexpr float Up = 0.55f, Leave = 0.80f;
			const float Go = FMath::Clamp((Each.Age - (Each.Takes - Leave)) / Leave, 0.f, 1.f), Far = FMath::Pow(Go, 1.6f), Rise = 1.f - FMath::Pow(1.f - FMath::Clamp(Each.Age / Up, 0.f, 1.f), 3.f);
			const FVector Hang = FMath::Lerp(Each.From, Each.Out, Rise) + FVector(0., 0., 1.1 * FMath::Sin(Each.Age * 2.1f + i) * Rise);   // up fast, then nearly still
			const FQuat Turn = FQuat::Slerp(FQuat(Each.Axis, Each.Age * 1.15f + 2.4f * Rise) * Each.Rest, Along(Each.Out, Each.Out + FVector(-10., 0., 9.), Each.Over, Each.To, FMath::Max(Far, 0.01f), Go * Each.Turns), Ease(Go / 0.5f));
			Shape->SetWorldTransform(FTransform(Turn, Go > 0.f ? Bow(Hang, Hang + FVector(-10., 0., 9.), Each.Over, Each.To, Far) : Hang, FVector(Each.Size * FMath::Max(0.01f, FMath::Min(Ease(Each.Age / 0.14f), 1.f - Ease((Far - 0.55f) / 0.45f))))));
		}
		else
		{
			const float Far = FMath::Pow(Way, 1.5f);
			const FQuat Turn = FQuat::Slerp(Each.Rest, Along(Each.From, Each.Out, Each.Over, Each.To, Far, Way * Each.Turns), Ease(Way / 0.45f));
			Shape->SetWorldTransform(FTransform(Turn, Bow(Each.From, Each.Out, Each.Over, Each.To, Far), FVector(Each.Size * FMath::Max(0.01f, 1.f - Ease((Far - 0.55f) / 0.45f)))));
		}
	}
	if (Flying.Num())
	{
		Gone = float(Left) / Flying.Num();
		There = float(In) / Flying.Num();
		if (!Flying[0].bInto && In == Flying.Num()) Clear();
	}

	// ---- the heaps: they fall into place one piece after the other
	ShopIn = FMath::FInterpTo(ShopIn, bShop ? 1.f : 0.f, Dt, bShop ? 30.f : 16.f);
	ShopAge += Dt;
	for (int32 h = 0; h < Heaps.Num(); ++h)
	{
		FHeap& Heap = Heaps[h];
		const bool bThere = ShopIn > 0.02f && Spots.IsValidIndex(h);
		Heap.Near = FMath::FInterpTo(Heap.Near, Picked == h ? 1.f : 0.f, Dt, 9.f);
		if (bThere)
		{
			const FQuat Turn = FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(19.f)) * FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(33.f));   // they stand still
			Heap.At = FTransform(Turn, Spots[h] + FVector(-6. * Heap.Near, 0., 0.9 * Heap.Near), FVector(Heap.Size * (1.f + 0.03f * Heap.Near) * (bShop ? 1.f : ShopIn)));
		}
		for (int32 i = 0; i < Heap.Places.Num(); ++i)
		{
			UStaticMeshComponent* Shape = Heaped[Heap.First + i];
			const float Fall = (ShopAge - 0.07f * h - 0.028f * i) / 0.34f;
			const bool bSeen = bThere && Fall > 0.f;
			Shape->SetVisibility(bSeen);
			if (!bSeen) continue;
			const float High = Fall < 1.f ? 34.f * (1.f - Fall * Fall) : 0.55f * Bounce((Fall - 1.f) * 0.34f);
			Shape->SetWorldTransform(FTransform(PackBrass::Lying() * FQuat(FVector::UpVector, Heap.Rolls[i]), Heap.Places[i] + FVector(0., 0., High), FVector::OneVector) * Heap.At);
		}
	}
}
