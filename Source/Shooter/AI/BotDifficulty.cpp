#include "BotDifficulty.h"

FBotDifficultyPreset FBotDifficultyPreset::ForDifficulty(EBotDifficulty Difficulty)
{
	FBotDifficultyPreset P;
	switch (Difficulty)
	{
	case EBotDifficulty::Recruit:
		P.ReactionTimeMin = 0.5f;  P.ReactionTimeMax = 0.9f;
		P.InitialAimErrorDeg = 12.f; P.ErrorDecayPerSecond = 3.f; P.MinAimErrorDeg = 4.f;
		P.BotMoveErrorDeg = 3.f; P.TargetSpeedErrorDeg = 4.f; P.AirborneErrorDeg = 6.f; P.HitFlinchErrorDeg = 6.f;
		P.HeadshotChance = 0.f;
		P.TurnRate = 140.f;
		P.SightRadius = 3500.f; P.SightHalfAngle = 60.f; P.HearingMultiplier = 0.6f;
		P.BurstMin = 0.4f; P.BurstMax = 0.8f; P.PauseMin = 0.5f; P.PauseMax = 1.0f;
		P.ItemSeekRadius = 1500.f; P.RespawnAwareness = 0.f;
		P.GrenadeChance = 0.08f; P.GrenadeCooldown = 25.f; P.GrenadeAimErrorUU = 350.f; P.SmokeChance = 0.15f;
		P.RetreatHealthFraction = 0.15f; P.CoverChance = 0.15f; P.FlankChance = 0.05f;
		P.SightsChance = 0.65f; P.SightsDelay = 0.5f; P.ScopeSettle = 1.05f; P.ScopeErrorDeg = 1.9f; P.ScopeFirstShot = 1.6f; P.BlastMiss = 960.f;
		break;
	case EBotDifficulty::Veteran:
		// Buffed after the first playtest (2026-12-18): bots felt too weak
		P.ReactionTimeMin = 0.16f; P.ReactionTimeMax = 0.3f;
		P.InitialAimErrorDeg = 3.5f; P.ErrorDecayPerSecond = 7.f; P.MinAimErrorDeg = 0.7f;
		P.BotMoveErrorDeg = 0.8f; P.TargetSpeedErrorDeg = 1.3f; P.AirborneErrorDeg = 2.5f; P.HitFlinchErrorDeg = 2.5f;
		P.HeadshotChance = 0.18f;
		P.TurnRate = 420.f;
		P.SightRadius = 6500.f; P.SightHalfAngle = 80.f; P.HearingMultiplier = 1.1f;
		P.BurstMin = 1.0f; P.BurstMax = 1.6f; P.PauseMin = 0.15f; P.PauseMax = 0.35f;
		P.ItemSeekRadius = 3500.f; P.RespawnAwareness = 0.8f;
		P.GrenadeChance = 0.35f; P.GrenadeCooldown = 11.f; P.GrenadeAimErrorUU = 100.f; P.SmokeChance = 0.6f;
		P.RetreatHealthFraction = 0.3f; P.CoverChance = 0.45f; P.FlankChance = 0.25f;
		P.SightsChance = 0.95f; P.SightsDelay = 0.2f; P.ScopeSettle = 0.75f; P.ScopeErrorDeg = 2.f; P.ScopeFirstShot = 1.f; P.BlastMiss = 800.f;
		break;
	case EBotDifficulty::Elite:
		// Kept above the buffed Veteran
		P.ReactionTimeMin = 0.1f; P.ReactionTimeMax = 0.2f;
		P.InitialAimErrorDeg = 2.5f; P.ErrorDecayPerSecond = 9.f; P.MinAimErrorDeg = 0.35f;
		P.BotMoveErrorDeg = 0.5f; P.TargetSpeedErrorDeg = 0.9f; P.AirborneErrorDeg = 1.8f; P.HitFlinchErrorDeg = 1.8f;
		P.HeadshotChance = 0.3f;
		P.TurnRate = 540.f;
		P.SightRadius = 7000.f; P.SightHalfAngle = 85.f; P.HearingMultiplier = 1.3f;
		P.BurstMin = 1.0f; P.BurstMax = 1.8f; P.PauseMin = 0.12f; P.PauseMax = 0.3f;
		P.ItemSeekRadius = 4500.f; P.RespawnAwareness = 1.f;
		P.GrenadeChance = 0.5f; P.GrenadeCooldown = 8.f; P.GrenadeAimErrorUU = 50.f; P.SmokeChance = 0.8f;
		P.RetreatHealthFraction = 0.35f; P.CoverChance = 0.55f; P.FlankChance = 0.35f;
		P.SightsChance = 1.f; P.SightsDelay = 0.12f; P.ScopeSettle = 0.6f; P.ScopeErrorDeg = 2.5f; P.ScopeFirstShot = 0.8f; P.BlastMiss = 740.f;
		break;
	case EBotDifficulty::Regular:
	default:
		// Buffed after the first playtest (2026-12-18): bots felt too weak
		P.ReactionTimeMin = 0.25f; P.ReactionTimeMax = 0.45f;
		P.InitialAimErrorDeg = 5.f; P.ErrorDecayPerSecond = 6.f; P.MinAimErrorDeg = 1.2f;
		P.BotMoveErrorDeg = 1.2f; P.TargetSpeedErrorDeg = 1.8f; P.AirborneErrorDeg = 3.f; P.HitFlinchErrorDeg = 3.f;
		P.HeadshotChance = 0.08f;
		P.TurnRate = 300.f;
		P.SightRadius = 5500.f; P.SightHalfAngle = 75.f; P.HearingMultiplier = 0.9f;
		P.BurstMin = 0.8f; P.BurstMax = 1.4f; P.PauseMin = 0.2f; P.PauseMax = 0.5f;
		P.ItemSeekRadius = 2500.f; P.RespawnAwareness = 0.5f;
		P.GrenadeChance = 0.2f; P.GrenadeCooldown = 16.f; P.GrenadeAimErrorUU = 200.f; P.SmokeChance = 0.4f;
		P.RetreatHealthFraction = 0.25f; P.CoverChance = 0.3f; P.FlankChance = 0.15f;
		P.SightsChance = 0.9f; P.SightsDelay = 0.3f; P.ScopeSettle = 0.9f; P.ScopeErrorDeg = 2.7f; P.ScopeFirstShot = 1.25f; P.BlastMiss = 880.f;
		break;
	}
	return P;
}
