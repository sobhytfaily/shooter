// Human-like bot aim model (T-0022). Server only, driven by the controller's per-frame look update (no own tick).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shooter/AI/BotDifficulty.h"
#include "BotAimComponent.generated.h"

/**
 * Produces the point a bot aims at. Error starts at the difficulty's initial value when a target is acquired, shrinks
 * while it stays visible and is inflated by bot / target speed, jumping and being hit. A reaction delay blocks the
 * first shot on a new target. The aim point feeds the controller's focus (so the look follows it) and
 * GetBotAimPoint (so bullets go there).
 */
UCLASS(ClassGroup = (Custom))
class SHOOTER_API UBotAimComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UBotAimComponent();

	void SetPreset(const FBotDifficultyPreset& NewPreset) { Preset = NewPreset; }
	const FBotDifficultyPreset& GetPreset() const { return Preset; }

	// Call once per frame. VisibleTarget = the enemy currently in sight, or null.
	void UpdateAim(float DeltaTime, AActor* VisibleTarget);

	// True while a visible target is being aimed at
	bool HasAimPoint() const { return bActive; }
	FVector GetAimPoint() const { return AimPoint; }
	// Reaction delay on the current target has elapsed
	bool IsReadyToFire() const;
	// Through a scope the first shot takes longer: whoever has just come into view gets a moment
	bool IsReadyForScope() const;
	// Current effective error in degrees (0 when no target)
	float GetErrorDegrees() const { return bActive ? EffectiveErrorDeg + StrayDeg : 0.f; }

private:
	FBotDifficultyPreset Preset;

	bool bActive = false;
	TWeakObjectPtr<AActor> Target;
	float LastSeenTime = -1000.f;
	float ReactionEndTime = 0.f;
	float ScopeReadyTime = 0.f;
	bool bInScope = false;
	float ScopeSway = 0.f;   // 0..1: how much of ScopeErrorDeg is in the aim
	float BaseErrorDeg = 0.f;
	float EffectiveErrorDeg = 0.f;
	bool bAimHead = false;
	FVector2D OffsetCurrent = FVector2D::ZeroVector;
	FVector2D OffsetGoal = FVector2D::ZeroVector;
	float NextOffsetTime = 0.f;
	float HandledDamageTime = -1000.f;
	/** Part of the body that can be hit from here, relative to the target */
	FVector SpotOffset = FVector(0.f, 0.f, 40.f);
	float NextSpotTime = 0.f;
	FVector AimPoint = FVector::ZeroVector;

	// Rockets and grenades land well beside: another way each shot
	FVector2D Stray = FVector2D::ZeroVector;
	float StrayDeg = 0.f;
	float StrayShot = -1.f;

	void AcquireTarget(AActor* NewTarget, float Now);
	void RerollStray();
	void RerollOffset(float Now);
};
