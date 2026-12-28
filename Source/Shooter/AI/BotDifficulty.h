// Per-difficulty bot tuning presets (T-0022). Pure C++ defaults, no Content asset required.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "BotDifficulty.generated.h"

USTRUCT(BlueprintType)
struct FBotDifficultyPreset
{
	GENERATED_BODY()

	// Seconds between spotting a new target and the first shot (random in the range)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float ReactionTimeMin = 0.35f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float ReactionTimeMax = 0.6f;

	// Aim error (degrees) when a target is acquired, how fast it shrinks while tracking, and its floor
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float InitialAimErrorDeg = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float ErrorDecayPerSecond = 4.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float MinAimErrorDeg = 2.5f;

	// Extra error (degrees) at 600 uu/s of bot speed / target speed, and while the bot is airborne
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float BotMoveErrorDeg = 2.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float TargetSpeedErrorDeg = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float AirborneErrorDeg = 4.f;
	// Error the aim jumps back to (at least) when the bot is hit
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float HitFlinchErrorDeg = 4.f;

	// Chance per acquired target to aim at the head instead of the chest
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float HeadshotChance = 0.f;

	// Max look speed, degrees per second
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float TurnRate = 220.f;

	// Perception
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float SightRadius = 5000.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float SightHalfAngle = 70.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float HearingMultiplier = 0.8f;

	// Automatic fire discipline: burst length and the pause after it (seconds)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float BurstMin = 0.6f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float BurstMax = 1.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float PauseMin = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty")
	float PauseMax = 0.7f;

	// ---- Aiming down sights ----
	// How often they aim where it makes sense (a scoped rifle always does), how long they take to think of it (seconds),
	// and how long they hold still in the scope before the shot
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Sights", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SightsChance = 0.9f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Sights")
	float SightsDelay = 0.3f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Sights")
	float ScopeSettle = 0.9f;
	// Through a scope the gun has no spread at all: this is how far they sway off in it (degrees, on top of the aim error), and the
	// least time from seeing somebody to the first scoped shot at him (seconds). Fitted together: docs/systems/combat.md
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Sights")
	float ScopeErrorDeg = 2.7f;
	/** Rockets and grenades: so far beside somebody they land at most (cm). A rocket still kills almost five metres off, so an error in degrees was no error */
	float BlastMiss = 880.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Sights")
	float ScopeFirstShot = 1.25f;

	// ---- Items and grenades (T-0025) ----
	// How far (path-free distance, uu) a bot will go out of its way for a weapon or ammo pickup
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Items")
	float ItemSeekRadius = 2500.f;
	// 0..1: how well the bot times its return to a map weapon rack (rack respawn is ~60 s)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Items", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RespawnAwareness = 0.5f;
	// Chance per eligibility check (about once a second) that a bot actually throws a frag
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Grenades", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float GrenadeChance = 0.2f;
	// Minimum seconds between two grenades (frag or smoke) of one bot
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Grenades")
	float GrenadeCooldown = 16.f;
	// Horizontal throw error at the target, uu
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Grenades")
	float GrenadeAimErrorUU = 200.f;
	// Chance per check to throw a smoke when hurt and under fire
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Grenades", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SmokeChance = 0.4f;

	// ---- Combat tactics (T-0024) ----
	// Health fraction below which a bot breaks off a fight and hides to recover
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Tactics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RetreatHealthFraction = 0.25f;
	// Chance per trigger (taking a hit, nearly empty magazine) that a bot ducks into cover
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Tactics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CoverChance = 0.3f;
	// Chance per check (about every 8 s of a fight) that a bot circles around a distant enemy
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Difficulty|Tactics", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FlankChance = 0.15f;

	// Built-in defaults for each difficulty
	static FBotDifficultyPreset ForDifficulty(EBotDifficulty Difficulty);
};
