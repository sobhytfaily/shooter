#include "BotAimComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "DrawDebugHelpers.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarBotDebugAim(
	TEXT("bot.DebugAim"), 0,
	TEXT("1 = draw bot aim point and error cone."),
	ECVF_Cheat);

UBotAimComponent::UBotAimComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UBotAimComponent::IsReadyToFire() const
{
	return bActive && GetWorld() && GetWorld()->GetTimeSeconds() >= ReactionEndTime;
}

void UBotAimComponent::RerollOffset(float Now)
{
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const float Radius = FMath::FRandRange(0.4f, 1.f);
	OffsetGoal = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
	NextOffsetTime = Now + FMath::FRandRange(0.25f, 0.5f);
}

void UBotAimComponent::AcquireTarget(AActor* NewTarget, float Now)
{
	Target = NewTarget;
	BaseErrorDeg = Preset.InitialAimErrorDeg;
	ReactionEndTime = Now + FMath::FRandRange(Preset.ReactionTimeMin, FMath::Max(Preset.ReactionTimeMin, Preset.ReactionTimeMax));
	bAimHead = FMath::FRand() < Preset.HeadshotChance;
	RerollOffset(Now);
	OffsetCurrent = OffsetGoal;
}

void UBotAimComponent::UpdateAim(float DeltaTime, AActor* VisibleTarget)
{
	UWorld* World = GetWorld();
	AShooterAIController* AI = Cast<AShooterAIController>(GetOwner());
	APawn* MyPawn = AI ? AI->GetPawn() : nullptr;
	if (World == nullptr || MyPawn == nullptr || VisibleTarget == nullptr)
	{
		bActive = false;
		return;
	}
	const float Now = World->GetTimeSeconds();

	// New target, or the same one re-seen after a real gap: start wide again and react again
	if (Target.Get() != VisibleTarget || (!bActive && Now - LastSeenTime > 0.75f))
	{
		AcquireTarget(VisibleTarget, Now);
	}
	bActive = true;
	LastSeenTime = Now;

	// Being hit throws the aim off
	if (AI->GetLastDamageTime() > HandledDamageTime)
	{
		HandledDamageTime = AI->GetLastDamageTime();
		BaseErrorDeg = FMath::Max(BaseErrorDeg, Preset.HitFlinchErrorDeg);
	}

	// Converge while tracking
	BaseErrorDeg = FMath::Max(Preset.MinAimErrorDeg, BaseErrorDeg - Preset.ErrorDecayPerSecond * DeltaTime);

	float Effective = BaseErrorDeg;
	Effective += Preset.BotMoveErrorDeg * FMath::Clamp(MyPawn->GetVelocity().Size2D() / 600.f, 0.f, 1.5f);
	Effective += Preset.TargetSpeedErrorDeg * FMath::Clamp(VisibleTarget->GetVelocity().Size2D() / 600.f, 0.f, 1.5f);
	if (const ACharacter* MyChar = Cast<ACharacter>(MyPawn))
	{
		if (const UCharacterMovementComponent* Move = MyChar->GetCharacterMovement())
		{
			if (Move->IsFalling()) Effective += Preset.AirborneErrorDeg;
			if (Move->IsCrouching()) Effective *= 0.8f;
		}
	}
	EffectiveErrorDeg = FMath::Min(Effective, 30.f);

	// Slowly wandering offset direction so the error is not a fixed bias
	if (Now >= NextOffsetTime)
	{
		RerollOffset(Now);
	}
	OffsetCurrent = FMath::Vector2DInterpTo(OffsetCurrent, OffsetGoal, DeltaTime, 6.f);

	// Chest, or head for the lucky ones
	float AimHeight = 40.f;
	if (bAimHead)
	{
		if (const ACharacter* TargetChar = Cast<ACharacter>(VisibleTarget))
		{
			if (const UCapsuleComponent* Capsule = TargetChar->GetCapsuleComponent())
			{
				AimHeight = Capsule->GetScaledCapsuleHalfHeight() * 0.8f;
			}
		}
		else
		{
			AimHeight = 70.f;
		}
	}
	const FVector BasePoint = VisibleTarget->GetActorLocation() + FVector(0.f, 0.f, AimHeight);
	const FVector Eye = MyPawn->GetPawnViewLocation();
	const FVector ToBase = BasePoint - Eye;
	const float Distance = ToBase.Size();
	if (Distance < 1.f)
	{
		AimPoint = BasePoint;
		return;
	}
	const FVector Dir = ToBase / Distance;
	FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
	if (!Right.Normalize())
	{
		Right = FVector::RightVector;
	}
	const FVector Up = FVector::CrossProduct(Dir, Right);
	const float Radius = Distance * FMath::Tan(FMath::DegreesToRadians(EffectiveErrorDeg));
	AimPoint = BasePoint + (Right * OffsetCurrent.X + Up * OffsetCurrent.Y) * Radius;

#if ENABLE_DRAW_DEBUG
	if (CVarBotDebugAim.GetValueOnGameThread() > 0)
	{
		DrawDebugSphere(World, AimPoint, 12.f, 8, FColor::Red, false, 0.f);
		DrawDebugCircle(World, BasePoint, Radius, 24, FColor::Yellow, false, 0.f, 0, 1.f, Right, Up, false);
		DrawDebugLine(World, Eye, BasePoint, FColor::Green, false, 0.f);
	}
#endif
}
