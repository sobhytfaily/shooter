#include "Ladder.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
			Found.Rung = Rung;
			Found.Out = T.TransformVectorNoScale(FVector(0.f, Lane.Side, 0.f)).GetSafeNormal2D();
			Found.Step = Lane.Step * Scale;
			Found.Top = Top;
			Found.Edge = Lane.Edge;
		}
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
