// Bot brain: aiming down sights. Part of UBotBrainComponent.

#include "BotBrainComponent.h"
#include "Shooter/AI/ShooterAIController.h"
#include "Shooter/AI/BotAimComponent.h"
#include "Shooter/ShooterCharacter.h"
#include "Shooter/Weapon.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace BotSights
{
	enum EReason : uint8 { Nothing, Fight, Watch };

	struct FUse
	{
		float From;    // nearer than this they shoot from the hip
		float Sure;    // from here on they aim as often as they ever do
		float Most;    // how often that is, 0 to 1
		float Hold;    // while they hold an angle, wait behind a corner or creep up on one
	};

	FUse Of(EWeaponType Type)
	{
		switch (Type)
		{
		case EWeaponType::EWT_SniperRifle:    return { 350.f, 350.f, 1.f, 0.85f };
		case EWeaponType::EWT_Marksman:       return { 550.f, 900.f, 1.f, 0.8f };
		case EWeaponType::EWT_AssualtRifle:   return { 650.f, 1300.f, 1.f, 0.65f };
		case EWeaponType::EWT_LMG:            return { 650.f, 1200.f, 1.f, 0.75f };
		case EWeaponType::EWT_SMG:            return { 900.f, 1900.f, 0.85f, 0.4f };
		case EWeaponType::EWT_Pistol:         return { 800.f, 1700.f, 0.85f, 0.45f };
		case EWeaponType::EWT_ShotGun:        return { 900.f, 1700.f, 0.35f, 0.12f };
		case EWeaponType::EWT_RocketLuncher:
		case EWeaponType::EWT_GranadeLuncher: return { 1400.f, 2600.f, 0.55f, 0.15f };
		default:                              return { 100000.f, 100001.f, 0.f, 0.f };
		}
	}

	// Never up and down again in the same breath
	constexpr float MinUp = 0.7f, MinDown = 0.45f;
	// In the scope with nothing to shoot at for this long: another place is better
	constexpr float ScopePatience = 3.5f;

#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Switch(TEXT("bot.Sights"), 1, TEXT("Test: 0 = bots shoot everything from the hip, as they did before."));
	bool IsOff() { return Switch.GetValueOnGameThread() == 0; }
#else
	constexpr bool IsOff() { return false; }
#endif
}

void UBotBrainComponent::LowerSights(AShooterCharacter* Pawn, float Now)
{
	bWantsSights = false;
	SightsFor = BotSights::Nothing;
	NextSightsThink = 0.f;
	if (Pawn == nullptr || !Pawn->IsAimingConst()) return;
	Pawn->SetBotAiming(false);
	SightsChangedAt = Now;
	UE_LOG(LogTemp, Verbose, TEXT("[BotSights] %s down with %s, %s"), *Pawn->GetName(), *GetNameSafe(Pawn->GetEqiuppedWeapon()), *Describe());
}

bool UBotBrainComponent::IsHoldingScope(AShooterCharacter* Pawn, float Now) const
{
	const AWeapon* Gun = Pawn->GetEqiuppedWeapon();
	return Gun && Gun->HasBolt() && Pawn->IsAimingConst() && Now - SightsChangedAt < BotSights::ScopePatience;
}

bool UBotBrainComponent::AreSightsReady(AShooterCharacter* Pawn, float Distance, float Now) const
{
	if (BotSights::IsOff()) return true;
	const AWeapon* Gun = Pawn->GetEqiuppedWeapon();
	const bool bScoped = Gun && Gun->HasBolt();
	if (Pawn->IsAimingConst()) return Now >= SightsSettledAt && !(bScoped && Pawn->GetVelocity().SizeSquared2D() > FMath::Square(120.f));
	if (bScoped && Distance > BotSights::Of(EWeaponType::EWT_SniperRifle).From) return false;
	return !bWantsSights || Now > SightsWantedAt + 1.f;
}

void UBotBrainComponent::UpdateSights(AShooterCharacter* Pawn, AShooterAIController* AI, bool bHaveTarget, const FBotTargetMemory& Target, float Now)
{
	using namespace BotSights;
	const UBotAimComponent* Aim = AI->GetBotAim();
	const AWeapon* Gun = Pawn->GetEqiuppedWeapon();
	if (Aim == nullptr) return;

	// The hands have something else to do, or the feet are in a hurry
	if (IsOff() || Gun == nullptr || Gun->IsEmpty() || Pawn->GetCombatState() != ECombatState::ECS_Unoccupied || GrenadePhase != EGrenadePhase::None
		|| State == EBotBrainState::Fetch || (State == EBotBrainState::Cover && !bCoverArrived) || Pawn->bSprintButtonHeld || Pawn->IsSprinting()
		|| Pawn->IsHoldingTheFlag() || Pawn->IsUsingBomb() || AI->IsDazzled())
	{
		LowerSights(Pawn, Now);
		return;
	}
	if (SightsGun.Get() != Gun)
	{
		SightsGun = Pawn->GetEqiuppedWeapon();
		SightsFor = Nothing;
		SightsShotAt = Gun->FiredAt;
		SightsRestUntil = 0.f;
	}

	const FBotDifficultyPreset& Preset = Aim->GetPreset();
	const FUse Use = Of(Gun->GetWeaponType());
	const bool bBolt = Gun->HasBolt();
	const bool bUp = Pawn->IsAimingConst();

	// One shot, then off the scope: the bolt wants the right hand, and nobody stays where he has just fired from
	if (bBolt && Gun->FiredAt > SightsShotAt)
	{
		SightsShotAt = Gun->FiredAt;
		SightsRestUntil = SightsShotAt + FMath::FRandRange(1.2f, 1.8f);
		NextStrafeTime = 0.f;
	}
	if (Now < SightsRestUntil)
	{
		if (Now - SightsShotAt > 0.15f) LowerSights(Pawn, Now);
		return;
	}

	// What for: somebody in view (or just gone behind a corner), or a place worth keeping an eye on
	const bool bVisible = bHaveTarget && Target.bCurrentlyVisible && Target.Actor.IsValid();
	uint8 Reason = Nothing;
	float Often = 0.f;
	if (bVisible || State == EBotBrainState::Engage)
	{
		Reason = Fight;
		const float Distance = FVector::Dist(Pawn->GetActorLocation(), bVisible ? Target.Actor->GetActorLocation() : LastTargetLocation);
		const float Near = Use.From * (bUp ? 0.8f : 1.f);   // once up they stay up a little nearer
		if (Distance > Near) Often = bBolt ? 1.f : Preset.SightsChance * FMath::Lerp(0.35f * Use.Most, Use.Most, FMath::Clamp((Distance - Near) / FMath::Max(Use.Sure - Near, 1.f), 0.f, 1.f));
	}
	else
	{
		// Settled in for a while: a guard, somebody on a lookout or behind cover. Or only passing: a look round, the last steps to where the enemy was
		const bool bPost = State == EBotBrainState::Cover || (State == EBotBrainState::Roam && (bTeamDwelling ? bGuarding : bRoamDwelling && bOnLookout));
		const bool bPassing = State == EBotBrainState::Roam ? bRoamDwelling || bTeamDwelling || (bSearchMatch && bSearchCareful)
			: State == EBotBrainState::Search ? bSearchDwelling : State == EBotBrainState::Chase && bHasMoveGoal;
		if (bPost || (bPassing && !bBolt))
		{
			Reason = Watch;
			Often = Preset.SightsChance * Use.Hold * (bPost ? 1.f : 0.6f);
		}
	}

	const bool bNew = Reason != SightsFor;
	SightsFor = Reason;
	if (Often <= 0.f)
	{
		bWantsSights = false;
		NextSightsThink = 0.f;
	}
	else if (bNew || Now >= NextSightsThink)
	{
		const bool bWants = (bNew && bUp) || FMath::FRand() < Often;
		if (bWants && !bWantsSights) SightsWantedAt = Now + Preset.SightsDelay * FMath::FRandRange(0.7f, 1.3f) * (Reason == Watch ? 2.f : 1.f);
		bWantsSights = bWants;
		NextSightsThink = Now + (Reason == Fight ? FMath::FRandRange(1.6f, 3.2f) : FMath::FRandRange(2.5f, 5.f));
	}

	const float Settle = (bBolt ? Preset.ScopeSettle : 0.12f + 0.4f * Preset.SightsDelay) * FMath::FRandRange(0.85f, 1.2f);
	if (bUp && bNew && Reason == Fight)
	{
		// Somebody walks into the sights of one who waits: only the eye has to find him
		SightsChangedAt = Now;
		SightsSettledAt = FMath::Max(SightsSettledAt, Now + 0.4f * Settle);
	}
	if (bUp && bBolt && Reason == Fight && Now - SightsChangedAt > ScopePatience)
	{
		LowerSights(Pawn, Now);
		SightsRestUntil = Now + FMath::FRandRange(0.6f, 1.2f);
		NextStrafeTime = 0.f;
		return;
	}
	if (bWantsSights == bUp) return;
	if (bWantsSights)
	{
		if (Now < SightsWantedAt || Now - SightsChangedAt < MinDown) return;
		Pawn->SetBotAiming(true);
		if (!Pawn->IsAimingConst()) return;
		SightsChangedAt = Now;
		SightsSettledAt = Now + Settle;
		UE_LOG(LogTemp, Verbose, TEXT("[BotSights] %s up with %s, settled in %.2f, %s"), *Pawn->GetName(), *GetNameSafe(Gun), Settle, *Describe());
	}
	else if (Now - SightsChangedAt >= MinUp && !bHoldingFire)
	{
		// The own decision, so it holds until the next thought. Forgotten, they came straight back up
		const float NextThink = NextSightsThink;
		LowerSights(Pawn, Now);
		SightsFor = Reason;
		NextSightsThink = NextThink;
	}
}
