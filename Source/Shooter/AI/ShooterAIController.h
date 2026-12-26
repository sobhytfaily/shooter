// Bot controller: perception, target memory and smooth look (T-0021).

#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "Perception/AIPerceptionTypes.h"
#include "Shooter/Interfaces/BotAimInterface.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "ShooterAIController.generated.h"

// How a remembered enemy was last perceived
UENUM(BlueprintType)
enum class EBotSenseSource : uint8
{
	Sight,
	Hearing,
	Damage
};

// What a bot knows about one enemy. Only perception writes this (no wall-hacks).
USTRUCT(BlueprintType)
struct FBotTargetMemory
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Bot")
	TWeakObjectPtr<AActor> Actor;

	// Where the enemy was when last perceived (a noise position for hearing)
	UPROPERTY(BlueprintReadOnly, Category = "Bot")
	FVector LastKnownLocation = FVector::ZeroVector;

	// World time of the last perception update
	UPROPERTY(BlueprintReadOnly, Category = "Bot")
	float LastPerceivedTime = 0.f;

	// Sight is currently active on this enemy
	UPROPERTY(BlueprintReadOnly, Category = "Bot")
	bool bCurrentlyVisible = false;

	// Smoke in between: the senses only look again now and then, this is looked at all the time
	bool bInSmoke = false;
	bool IsSeen() const { return bCurrentlyVisible && !bInSmoke; }

	UPROPERTY(BlueprintReadOnly, Category = "Bot")
	EBotSenseSource LastSense = EBotSenseSource::Sight;
};

/** What a bot looks at */
enum class EBotLook : uint8 { Ahead, Order, Throw, Enemy, Noise, Hit, Memory };
namespace BotLooks { bool IsCalm(); }

/**
 * AI controller for bots. Server only. Owns a player state (name, score, team), perceives enemies (sight, hearing,
 * damage), remembers them for a while and turns toward what it perceives at a capped turn rate.
 * The brain (T-0023, State Tree) reads GetBestTarget / GetTargetMemory and may override the look target; the aim
 * model and difficulty (T-0022) replace GetBotAimPoint and the turn rate.
 */
UCLASS()
class SHOOTER_API AShooterAIController : public AAIController, public IBotAimInterface
{
	GENERATED_BODY()
public:
	/** The next match brings its own bots */
	virtual bool ShouldParticipateInSeamlessTravel() const override { return false; }
	AShooterAIController();

	// IBotAimInterface. Placeholder (T-0022 adds aim error): the current focus point, or far along the view direction.
	virtual FVector GetBotAimPoint() const override;

	virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn = true) override;

	// Applies the difficulty preset: aim model, turn rate, perception ranges (T-0022)
	void SetBotDifficulty(EBotDifficulty NewDifficulty);
	class UBotAimComponent* GetBotAim() const { return BotAim; }
	/** A flashbang went off in sight: sees nobody for a while */
	void Dazzle(float Power);
	bool IsDazzled() const { return GetWorld() && GetWorld()->GetTimeSeconds() < DazzledUntil; }
	float DazzledUntil = 0.f;
	bool bCarriesFlash = false;
	UFUNCTION(BlueprintPure, Category = "Bot")
	EBotDifficulty GetBotDifficulty() const { return Difficulty; }

	// ---- Perception / target memory (read by the brain) ----

	// Remembered enemies, newest data first not guaranteed
	UFUNCTION(BlueprintPure, Category = "Bot")
	TArray<FBotTargetMemory> GetTargetMemory() const;

	// The enemy to deal with: a currently visible one (nearest), else the most recently perceived remembered one.
	UFUNCTION(BlueprintPure, Category = "Bot")
	bool GetBestTarget(FBotTargetMemory& OutTarget) const;

	// True if Other is a living enemy of this bot (team aware; everyone is an enemy in Free For All)
	UFUNCTION(BlueprintPure, Category = "Bot")
	bool IsEnemy(const AActor* Other) const;

	// Where the last noise was heard / the last hit came from, and when (world seconds). Time < 0 = never.
	UFUNCTION(BlueprintPure, Category = "Bot")
	FVector GetLastNoiseLocation() const { return LastNoiseLocation; }
	UFUNCTION(BlueprintPure, Category = "Bot")
	float GetLastNoiseTime() const { return LastNoiseTime; }
	UFUNCTION(BlueprintPure, Category = "Bot")
	FVector GetLastDamageLocation() const { return LastDamageLocation; }
	UFUNCTION(BlueprintPure, Category = "Bot")
	float GetLastDamageTime() const { return LastDamageTime; }

	class UBotBrainComponent* GetBotBrain() const { return BotBrain; }
	EBotLook GetLookKind() const { return LookKind; }
	FVector GetLookPoint() const { return CachedFocusPoint; }

	// ---- Look control (extension points for T-0022 / T-0023) ----

	// Brain override: look at this point until ClearLookOverride. Takes priority over perception focus.
	// Exact: the aim itself, for a throw. Everything else is a look round, which stays level and gives way to the running feet.
	UFUNCTION(BlueprintCallable, Category = "Bot")
	void SetLookOverride(const FVector& Point, bool bExact = false);
	UFUNCTION(BlueprintCallable, Category = "Bot")
	void ClearLookOverride();

	// Max turn speed in degrees per second (T-0022 sets this from the difficulty asset)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Look", meta = (ClampMin = "10.0"))
	float TurnRate = 360.f;

	// Look at a noise / hit for this long before giving up
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Look")
	float StimulusFocusTime = 3.f;

	// ---- Perception tuning ----
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot|Perception")
	float SightRadius = 6000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot|Perception")
	float LoseSightRadius = 6500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot|Perception")
	float SightHalfAngle = 75.f;
	// Hearing range for loudness 1 (gunshots are reported at 2, sprint steps 0.5, reloads 0.2)
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bot|Perception")
	float HearingRange = 3000.f;
	// Seconds an enemy is remembered after the last perception
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Perception")
	float MemoryTimeout = 8.f;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;

	UFUNCTION()
	void HandlePerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
	UFUNCTION()
	void HandlePawnDamaged(AActor* DamagedActor, float Damage, const class UDamageType* DamageType, class AController* InstigatedBy, AActor* DamageCauser);

private:
	UPROPERTY(VisibleAnywhere, Category = "Bot")
	class UAIPerceptionComponent* BotPerception;

	// The state machine that drives roam / engage / chase / search (T-0023)
	UPROPERTY(VisibleAnywhere, Category = "Bot")
	class UBotBrainComponent* BotBrain;

	UPROPERTY(VisibleAnywhere, Category = "Bot")
	class UBotAimComponent* BotAim;

	EBotDifficulty Difficulty = EBotDifficulty::Regular;

	TMap<TWeakObjectPtr<AActor>, FBotTargetMemory> Memory;
	FTimerHandle MemoryTimer;
	void PruneMemory();
	void LookThroughSmoke();
	void RememberTarget(AActor* Actor, const FVector& Location, EBotSenseSource Sense, bool bVisible);

	FVector LastNoiseLocation = FVector::ZeroVector;
	float LastNoiseTime = -1000.f;
	FVector LastDamageLocation = FVector::ZeroVector;
	float LastDamageTime = -1000.f;

	bool bHasLookOverride = false;
	FVector LookOverridePoint = FVector::ZeroVector;

	// Picks the point to turn toward; false = nothing to look at
	bool ChooseFocusPoint(FVector& OutPoint, EBotLook& OutKind) const;
	/** Without an enemy in view: where a person would look instead of staring at that point */
	FRotator CalmLook(const FVector& Focus, const FRotator& AtFocus, float DeltaTime);
	EBotLook LookKind = EBotLook::Ahead;
	bool bExactLook = false;
	bool bLooksAhead = false;
	bool bFocusHidden = false;
	float NextHiddenCheck = 0.f;
	FVector HiddenCheckedAt = FVector::ZeroVector;
	FVector CachedFocusPoint = FVector::ZeroVector;
	bool bHasFocus = false;
};
