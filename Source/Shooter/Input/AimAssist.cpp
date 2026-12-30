#include "Shooter/Input/AimAssist.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/ShooterComponent/CombatComponent.h"
#include "Shooter/Weapon.h"

namespace AimAssist
{
	constexpr float BodyHalfWidth = 30.f;    // cm: on the enemy
	constexpr float Around = 75.f;           // cm: the soft edge around the body
	constexpr float AroundMinDeg = 1.1f;     // and never thinner than this on the hip picture, for far enemies
	constexpr float SlowHip = 0.38f;         // share of the stick speed taken away
	constexpr float SlowAimed = 0.45f;
	constexpr float FollowHip = 0.35f;       // share of the enemy's movement the view goes along with
	constexpr float FollowAimed = 0.5f;
	constexpr float PullSeconds = 0.2f;
	constexpr float PullRate = 3.f;          // takes away a little under half of the distance in that time
	constexpr float MinTilt = 0.12f;

	static float Smooth(float From, float To, float X) { return FMath::SmoothStep(From, To, X); }

	/** Range and share per weapon. No entry = no assist (launchers, the flag). */
	static bool GetTuning(EWeaponType Type, float& Range, float& Share, bool& bPull)
	{
		bPull = true;
		Share = 1.f;
		switch (Type)
		{
		case EWeaponType::EWT_AssualtRifle:
		case EWeaponType::EWT_LMG:          Range = 6000.f; return true;
		case EWeaponType::EWT_SMG:          Range = 3500.f; return true;
		case EWeaponType::EWT_Pistol:       Range = 4000.f; return true;
		case EWeaponType::EWT_ShotGun:      Range = 1800.f; return true;
		case EWeaponType::EWT_Marksman:     Range = 8000.f; Share = 0.7f; bPull = false; return true;
		case EWeaponType::EWT_SniperRifle:  Range = 9000.f; Share = 0.6f; bPull = false; return true;
		default: return false;
		}
	}
}

void FAimAssist::Reset()
{
	Target = nullptr;
	Weight = 0.f;
	PullLeft = 0.f;
}

FRotator FAimAssist::Bearing(const AShooterCharacter& Me, const AShooterCharacter& Enemy)
{
	// Between the two soldiers, not from the camera: that one swings around when the player turns. The mesh is the smoothed
	// position online, the capsule jumps with every update.
	const FVector From = Me.GetActorLocation();
	const FVector To = Enemy.GetMesh()->GetComponentLocation() + FVector(0.f, 0.f, Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	return (To - From).Rotation();
}

FAimAssist::FSeen FAimAssist::Look(const AShooterCharacter& Enemy, const FView& View, float Range)
{
	FSeen Seen;
	const float Half = Enemy.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Feet = Enemy.GetMesh()->GetComponentLocation();
	const FVector Middle = Feet + FVector(0.f, 0.f, Half);
	const float Distance = FVector::Dist(View.At, Middle);
	if (Distance > Range || Distance < 50.f) return Seen;

	// Anywhere between the thighs and the head counts as on the body, so a headshot is never dragged down
	const float Low = (Feet + FVector(0.f, 0.f, Half * 0.6f) - View.At).Rotation().Pitch;
	const float High = (Feet + FVector(0.f, 0.f, Half * 1.85f) - View.At).Rotation().Pitch;
	const float AimPitch = FRotator::NormalizeAxis(View.Aim.Pitch);
	Seen.Yaw = FMath::FindDeltaAngleDegrees(View.Aim.Yaw, (Middle - View.At).Rotation().Yaw);
	Seen.Pitch = FMath::Clamp(AimPitch, FMath::Min(Low, High), FMath::Max(Low, High)) - AimPitch;
	if (FMath::Abs(Seen.Yaw) > 60.f) return FSeen();

	const float Off = FMath::Sqrt(FMath::Square(Seen.Yaw * FMath::Cos(FMath::DegreesToRadians(AimPitch))) + FMath::Square(Seen.Pitch));
	const float Inner = FMath::RadiansToDegrees(FMath::Atan(AimAssist::BodyHalfWidth / Distance));
	const float Edge = FMath::Max(FMath::RadiansToDegrees(FMath::Atan(AimAssist::Around / Distance)), AimAssist::AroundMinDeg * View.Zoom);
	Seen.Weight = (1.f - AimAssist::Smooth(Inner, Inner + Edge, Off)) * (1.f - AimAssist::Smooth(Range * 0.8f, Range, Distance));
	return Seen;
}

void FAimAssist::Update(AShooterCharacter& Me, APlayerController& PC, bool bPadLooks, float DeltaTime)
{
	const UCombatComponent* Combat = Me.GetCombat();
	const AWeapon* Gun = Me.GetEqiuppedWeapon();
	const bool bAiming = Me.IsAiming();
	const bool bStartedAiming = bAiming && !bWasAiming;
	bWasAiming = bAiming;

	float Range = 0.f, Share = 1.f;
	bool bPull = false;
	const bool bOn = Strength > 0.f && bPadLooks && DeltaTime > 0.f && Gun && Combat && !Combat->IsHoldingGrenade() && !Me.IsElimed() && !Me.getDisabledGameplay() && !Me.IsSprinting()
		&& PC.PlayerCameraManager && PC.GetViewTarget() == &Me && AimAssist::GetTuning(Gun->GetWeaponTypeConst(), Range, Share, bPull);
	if (!bOn)
	{
		Reset();
		Slowdown = 1.f;
		return;
	}

	FView View;
	View.At = PC.PlayerCameraManager->GetCameraLocation();
	View.Aim = PC.GetControlRotation();
	const float HipFov = FMath::Tan(FMath::DegreesToRadians(UCombatComponent::GetSavedFov() * 0.5f));
	View.Zoom = FMath::Clamp(FMath::Tan(FMath::DegreesToRadians(PC.PlayerCameraManager->GetFOVAngle() * 0.5f)) / FMath::Max(HipFov, 0.1f), 0.1f, 1.f);

	// The enemy closest to the middle; the one already followed keeps a small advantage
	const ETeam MyTeam = Me.GetTeam();
	const AShooterCharacter* Best = nullptr;
	FSeen BestSeen;
	float BestScore = 0.f;
	FVector Spot;
	for (TActorIterator<AShooterCharacter> It(Me.GetWorld()); It; ++It)
	{
		AShooterCharacter* Enemy = *It;
		if (Enemy == &Me || Enemy->IsElimed() || Enemy->IsHidden() || (MyTeam != ETeam::ET_NoTeam && Enemy->GetTeam() == MyTeam)) continue;
		const FSeen Seen = Look(*Enemy, View, Range);
		const float Score = Seen.Weight * (Enemy == Target.Get() ? 1.25f : 1.f);
		// In third person the camera stands behind the player: nobody between the two
		if (Score <= BestScore || FVector::DotProduct(Enemy->GetActorLocation() - Me.GetActorLocation(), View.Aim.Vector()) < 0.f || !Enemy->GetVisibleSpot(View.At, &Me, Spot)) continue;
		Best = Enemy;
		BestSeen = Seen;
		BestScore = Score;
	}

	const FRotator NewBearing = Best ? Bearing(Me, *Best) : FRotator::ZeroRotator;
	const bool bSame = Best && Best == Target.Get();
	Target = Best;
	Weight = BestSeen.Weight;

	const FVector2D Move(PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftX), PC.GetInputAnalogKeyState(EKeys::Gamepad_LeftY));
	const FVector2D Stick(PC.GetInputAnalogKeyState(EKeys::Gamepad_RightX), PC.GetInputAnalogKeyState(EKeys::Gamepad_RightY));
	const float Tilt = FMath::Min(FMath::Max(Move.Size(), Stick.Size()), 1.f);

	// 1. Slower over an enemy. A full flick keeps more of its speed, so it is always possible to turn to somebody else.
	const float Flick = AimAssist::Smooth(0.85f, 1.f, Stick.Size());
	const float Wanted = 1.f - (bAiming ? AimAssist::SlowAimed : AimAssist::SlowHip) * Weight * Share * Strength * (1.f - 0.5f * Flick);
	Slowdown = FMath::FInterpTo(Slowdown, Wanted, DeltaTime, 18.f);

	FRotator Turn = FRotator::ZeroRotator;
	// 2. Along with the enemy, or against the player's own strafing
	if (bSame && Tilt > AimAssist::MinTilt)
	{
		const FRotator Moved = (NewBearing - LastBearing).GetNormalized();
		const float Near = AimAssist::Smooth(120.f, 350.f, Me.GetDistanceTo(Best));   // face to face the angles go wild
		if (FMath::Abs(Moved.Yaw) < 10.f && FMath::Abs(Moved.Pitch) < 10.f)           // more than that is a respawn
		{
			Turn += Moved * ((bAiming ? AimAssist::FollowAimed : AimAssist::FollowHip) * Weight * Share * Strength * Near * AimAssist::Smooth(AimAssist::MinTilt, 0.4f, Tilt));
		}
	}
	LastBearing = NewBearing;

	// 3. A soft pull while the gun comes up
	if (bStartedAiming && bPull && Best) PullLeft = AimAssist::PullSeconds;
	if (!bAiming || Best == nullptr) PullLeft = 0.f;
	if (PullLeft > 0.f)
	{
		PullLeft -= DeltaTime;
		const float Part = (1.f - FMath::Exp(-AimAssist::PullRate * DeltaTime)) * Strength;
		Turn += FRotator(BestSeen.Pitch * Part, BestSeen.Yaw * Part, 0.f);
	}

	Turn.Roll = 0.f;
	if (!Turn.IsNearlyZero(1.e-5f)) PC.SetControlRotation(PC.GetControlRotation() + Turn);
}
