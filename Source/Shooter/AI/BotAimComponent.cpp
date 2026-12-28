#include "BotAimComponent.h"
#include "Shooter/Weapon/GunLight.h"
#include "Shooter/AI/BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Shooter/Weapon/SmokeCloud.h"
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

static TAutoConsoleVariable<int32> CVarBotStray(
	TEXT("bot.Stray"), 1,
	TEXT("Test: 0 = bots aim rockets and grenades as well as bullets, as they did before."),
	ECVF_Cheat);

UBotAimComponent::UBotAimComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UBotAimComponent::IsReadyToFire() const
{
	return bActive && GetWorld() && GetWorld()->GetTimeSeconds() >= ReactionEndTime;
}

bool UBotAimComponent::IsReadyForScope() const
{
	return bActive && GetWorld() && GetWorld()->GetTimeSeconds() >= ScopeReadyTime;
}

void UBotAimComponent::RerollOffset(float Now)
{
	const float Angle = FMath::FRandRange(0.f, 2.f * PI);
	const float Radius = FMath::FRandRange(0.4f, 1.f);
	OffsetGoal = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
	NextOffsetTime = Now + (bInScope ? FMath::FRandRange(0.5f, 0.9f) : FMath::FRandRange(0.25f, 0.5f));
}

void UBotAimComponent::RerollStray()
{
	// To the side more than up and down, never close: 60 to 100 % of BlastMiss
	const float Side = FMath::RandBool() ? 1.f : -1.f;
	const float Tilt = FMath::FRandRange(-0.5f, 0.7f);
	Stray = FVector2D(Side * FMath::Cos(Tilt), FMath::Sin(Tilt)) * FMath::FRandRange(0.6f, 1.f);
}

void UBotAimComponent::AcquireTarget(AActor* NewTarget, float Now)
{
	Target = NewTarget;
	// Whoever waits with the gun up is quicker than whoever walks in
	const AShooterAIController* Owner = Cast<AShooterAIController>(GetOwner());
	const bool bWaiting = Owner && Owner->GetBotBrain() && Owner->GetBotBrain()->IsGuarding() && Owner->GetBotBrain()->IsAtHome() && Owner->GetPawn() && Owner->GetPawn()->GetVelocity().SizeSquared2D() < 60.f * 60.f;
	BaseErrorDeg = Preset.InitialAimErrorDeg * (bWaiting ? 0.75f : 1.f);
	ReactionEndTime = Now + FMath::FRandRange(Preset.ReactionTimeMin, FMath::Max(Preset.ReactionTimeMin, Preset.ReactionTimeMax)) * (bWaiting ? 0.65f : 1.f);
	ScopeReadyTime = Now + Preset.ScopeFirstShot * FMath::FRandRange(1.f, 1.25f);   // also for one who waits with the scope up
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

	const AShooterCharacter* Holder = Cast<AShooterCharacter>(MyPawn);
	bInScope = Holder && Holder->IsScoped();
	ScopeSway = bActive ? FMath::FInterpTo(ScopeSway, bInScope ? 1.f : 0.f, DeltaTime, 5.f) : bInScope ? 1.f : 0.f;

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
	// A rifle that kicks harder is harder to hold for them too (a player feels it in the view)
	if (AShooterCharacter* Me = Cast<AShooterCharacter>(MyPawn))
	{
		const AWeapon* Gun = Me->GetEqiuppedWeapon();
		if (Gun && Gun->bAutomatic) Effective *= 1.f + 0.2f * FMath::Clamp(Gun->FirstPersonRecoil - 1.f, 0.f, 1.5f);
	}
	Effective += Preset.ScopeErrorDeg * ScopeSway;
	// A flashlight in the face: a player sees little else, so they shoot worse too
	if (const AShooterCharacter* Them = Cast<AShooterCharacter>(VisibleTarget)) Effective += 3.f * AGunLight::Blinds(*Them, *MyPawn);
	EffectiveErrorDeg = FMath::Min(Effective, 30.f);

	// Slowly wandering offset direction so the error is not a fixed bias
	if (Now >= NextOffsetTime)
	{
		RerollOffset(Now);
	}
	OffsetCurrent = FMath::Vector2DInterpTo(OffsetCurrent, OffsetGoal, DeltaTime, bInScope ? 2.5f : 6.f);   // in the scope a slow sway, no twitching

	// Chest, or head for the lucky ones; behind cover, whatever still sticks out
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
	const FVector Eye = MyPawn->GetPawnViewLocation();
	const AShooterCharacter* Shooter = Cast<AShooterCharacter>(VisibleTarget);
	if (Now >= NextSpotTime)
	{
		NextSpotTime = Now + 0.15f;
		FVector Spot;
		const float Head = AimHeight;
		SpotOffset = FVector(0.f, 0.f, Head);
		if (Shooter && Shooter->GetVisibleSpot(Eye, MyPawn, Spot, bAimHead, ASmokeCloud::BotsNeed)) SpotOffset.Z = Spot.Z - Shooter->GetActorLocation().Z;
	}
	const FVector BasePoint = VisibleTarget->GetActorLocation() + SpotOffset;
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

	const AWeapon* Held = Holder ? const_cast<AShooterCharacter*>(Holder)->GetEqiuppedWeapon() : nullptr;
	const EWeaponType Kind = Held ? Held->GetWeaponTypeConst() : EWeaponType::EWT_AssualtRifle;
	StrayDeg = 0.f;
	if ((Kind == EWeaponType::EWT_RocketLuncher || Kind == EWeaponType::EWT_GranadeLuncher) && CVarBotStray.GetValueOnGameThread() != 0)
	{
		if (Held->FiredAt != StrayShot) { StrayShot = Held->FiredAt; RerollStray(); }
		// A grenade reaches less far than a rocket but rolls on towards them. Near by nobody aims more than this many degrees beside
		const double Miss = FMath::Min(Preset.BlastMiss * (Kind == EWeaponType::EWT_GranadeLuncher ? 1.05 : 1.), Distance * FMath::Tan(FMath::DegreesToRadians(24.)));
		AimPoint += (Right * Stray.X + Up * Stray.Y) * Miss;
		StrayDeg = FMath::RadiansToDegrees(FMath::Atan(Miss / Distance));
	}

#if ENABLE_DRAW_DEBUG
	if (CVarBotDebugAim.GetValueOnGameThread() > 0)
	{
		DrawDebugSphere(World, AimPoint, 12.f, 8, FColor::Red, false, 0.f);
		DrawDebugCircle(World, BasePoint, Radius, 24, FColor::Yellow, false, 0.f, 0, 1.f, Right, Up, false);
		DrawDebugLine(World, Eye, BasePoint, FColor::Green, false, 0.f);
	}
#endif
}
