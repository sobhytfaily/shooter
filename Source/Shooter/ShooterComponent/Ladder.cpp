#include "Ladder.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Shooter/ShooterCharacter.h"

void FLadder::Check(const AActor* Actor, const FVector& At, float& Nearest, FLadder& Found)
{
	// Measured on the meshes: side of the climber (Y), lowest rung, distance and last rung
	struct FLane { const TCHAR* Mesh; FVector Rung; float Side; float Step; float Top; float Edge; };
	static const FLane Lanes[] = {
		{ TEXT("SM_Prop_Ladder_01"), FVector(0.6f, 0.7f, 10.6f), 1.f, 49.86f, 709.f, 20.f },
		{ TEXT("SM_Bld_ControlTower_01"), FVector(8.7f, -381.7f, 8.f), -1.f, 42.f, 1870.f, 135.f },
		{ TEXT("SM_Bld_ControlTower_01"), FVector(-267.8f, 93.f, 1939.f), -1.f, 41.5f, 2230.f, 20.f } };
	TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
	for (const UStaticMeshComponent* Part : Parts)
	{
		const FString Name = GetNameSafe(Part->GetStaticMesh());
		for (const FLane& Lane : Lanes)
		{
			if (!Name.StartsWith(Lane.Mesh)) continue;
			const FTransform& T = Part->GetComponentTransform();
			if (T.GetUnitAxis(EAxis::Z).Z < 0.95f) continue;   // lies somewhere as scenery
			const FVector Rung = T.TransformPosition(Lane.Rung);
			const float Scale = T.GetScale3D().Z, Top = T.TransformPosition(FVector(0.f, 0.f, Lane.Top)).Z;
			const float Far = FVector::Dist2D(Rung, At) + (At.Z < Rung.Z - 60.f ? 200.f : 0.f) + (At.Z > Top + 260.f ? 200.f : 0.f);
			if (Far > Nearest) continue;
			Nearest = Far;
			Found.bValid = true;
			Found.bWay = false;
			Found.Rung = Rung;
			Found.Out = T.TransformVectorNoScale(FVector(0.f, Lane.Side, 0.f)).GetSafeNormal2D();
			Found.Step = Lane.Step * Scale;
			Found.Top = Top;
			Found.Edge = Lane.Edge;
		}
	}
}

void FLadder::FindWay(const AShooterCharacter* Who)
{
	bWay = false;
	const UWorld* World = Who ? Who->GetWorld() : nullptr;
	const AShooterCharacter* Usual = Who ? Who->GetClass()->GetDefaultObject<AShooterCharacter>() : nullptr;
	if (!bValid || World == nullptr || Usual == nullptr || Usual->GetCapsuleComponent() == nullptr || Who->GetCapsuleComponent() == nullptr) return;
	// Standing up, whatever the climber does now, and a finger wider: what fits here fits when it counts
	const float Half = Usual->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Usual->GetCapsuleComponent()->GetUnscaledCapsuleRadius() + 1.f, Half);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(LadderWay), false, Who);
	FCollisionResponseParams Answers;
	Answers.CollisionResponse = Who->GetCapsuleComponent()->GetCollisionResponseToChannels();
	Answers.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);   // people move on, and the way over goes through them
	const ECollisionChannel Channel = Who->GetCapsuleComponent()->GetCollisionObjectType();
	const FVector Foot = Stand();
	auto At = [&](float Far, float Feet) { return FVector(Foot.X - Out.X * Far, Foot.Y - Out.Y * Far, Feet + Half); };
	FHitResult Hit;
	auto Free = [&](const FVector& From, const FVector& To) { return !World->SweepSingleByChannel(Hit, From, To, FQuat::Identity, Channel, Body, Params, Answers); };

	// Whether crossing at this height leads onto a floor
	auto Lands = [&](float Height)
	{
		if (!Free(At(0.f, FMath::Min(Top - 40.f, Height)), At(0.f, Height)) && !Hit.bStartPenetrating) return false;
		// What the feet would come down on, further and further in. The top of a railing is level as well, but only for a step
		TArray<float, TInlineAllocator<32>> Floors;
		constexpr float First = 30.f, Stride = 10.f;
		for (float Far = First; Far <= 270.f; Far += Stride)
		{
			if (!Free(At(FMath::Max(Far - Stride, 0.f), Height), At(Far, Height))) break;   // a wall
			const bool bGround = !Free(At(Far, Height), At(Far, Height - 230.f)) && !Hit.bStartPenetrating;
			Floors.Add(bGround ? float(Hit.Location.Z) - Half : -UE_BIG_NUMBER);
		}
		for (int32 i = 0; i + 3 < Floors.Num(); ++i)
		{
			const int32 Last = FMath::Min(i + 5, Floors.Num() - 1);
			bool bLevel = Floors[i] > Top - 160.f;   // a floor far below the last rung is that of another storey
			for (int32 k = i + 1; k <= Last && bLevel; ++k) bLevel = FMath::Abs(Floors[k] - Floors[i]) < 7.f;
			if (!bLevel) continue;
			// Falling already on the way there: as soon as nothing is left that the feet could catch on
			int32 From = i;
			while (From > 0 && Floors[From - 1] > -UE_BIG_NUMBER && (Floors[From - 1] <= Floors[i] + 12.f || Floors[From - 1] <= Height - 55.f)) --From;
			Over = Height;
			Floor = Floors[i];
			Reach = FMath::Max(First + From * Stride, 45.f);
			return true;
		}
		return false;
	};

	// The lowest height at which the body gets across, with the room above it. On the watch tower there are only 20 cm between
	// the railing and the beam of the roof: a jump over the railing hit the beam with the head and fell all the way down
	float Low = 0.f, High = 0.f;
	bool bFits = false;
	for (float Feet = Top - 120.f; Feet <= Top + 280.f; Feet += 4.f)
	{
		const bool bFree = Free(At(0.f, Feet), At(75.f, Feet));
		if (bFree)
		{
			if (!bFits) Low = Feet;
			High = Feet;
			bFits = true;
		}
		if (!bFits || (bFree && High - Low < 40.f)) continue;
		// A gap that leads nowhere (a window under the roof): on, further up
		bWay = High - Low >= 8.f && Lands(Low + FMath::Min((High - Low) * 0.5f, 12.f));
		if (bWay) return;
		bFits = false;
	}
}

bool FLadder::Find(const AShooterCharacter* Who, FLadder& Found)
{
	Found.bValid = false;
	if (Who == nullptr) return false;
	TArray<AActor*> Touched;
	Who->GetOverlappingActors(Touched);
	float Nearest = 160.f;
	for (const AActor* Actor : Touched) if (Actor && !Actor->IsA<APawn>()) Check(Actor, Who->GetActorLocation(), Nearest, Found);
	return Found.bValid;
}

bool FLadder::FindNear(const UWorld* World, const FVector& At, FLadder& Found)
{
	Found.bValid = false;
	float Nearest = 220.f;
	for (TActorIterator<AActor> It(World); It; ++It) if (!It->IsA<APawn>() && FVector::Dist2D(It->GetActorLocation(), At) < 900.f) Check(*It, At, Nearest, Found);
	return Found.bValid;
}
