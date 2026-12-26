// Search and Destroy: the best player of the winning team after each round, and of the whole match. Decided on the server.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/Team.h"
#include "SearchMvp.generated.h"

class AShooterGameState;
class AShooterPlayerState;

/** What counts in a round, in points. A kill with all of its damage is 100 */
namespace MvpWorth
{
	constexpr float Kill = 50.f;
	constexpr float Damage = 0.5f;       // for each point of health
	constexpr float Assist = 20.f;       // besides the damage
	constexpr float Plant = 50.f;
	constexpr float Blast = 125.f;       // on top for whoever planted it
	constexpr float Defuse = 350.f;      // more than three whole kills
	constexpr float MateKill = -100.f;
	constexpr float MateDamage = -0.5f;
}

UENUM()
enum class EMvpReason : uint8 { Fight, Planted, Defused };

/** What everybody gets to know. The name goes along: whoever leaves stays the MVP */
USTRUCT()
struct FSearchMvp
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AShooterPlayerState> Who;
	UPROPERTY() FString Name;             // empty: nobody
	UPROPERTY() EMvpReason Reason = EMvpReason::Fight;
	UPROPERTY() uint8 Kills = 0;
	UPROPERTY() uint8 Assists = 0;
	UPROPERTY() uint8 Stars = 0;
	UPROPERTY() uint8 Plants = 0;
	UPROPERTY() uint8 Defuses = 0;
	UPROPERTY() uint16 Damage = 0;

	bool IsSet() const { return !Name.IsEmpty(); }
	/** "defused the bomb", "3 kills, 240 damage" */
	FString Words() const;
};

/** Server: what one player did */
struct FMvpTally
{
	// This round
	int32 Kills = 0;
	int32 Assists = 0;
	int32 MateKills = 0;
	float Damage = 0.f;
	float MateDamage = 0.f;
	bool bPlanted = false;
	bool bDefused = false;
	double FirstAct = 0.0;
	TMap<TWeakObjectPtr<const AShooterPlayerState>, float> Taken;   // from whom how much: nobody has more than their health, healed or not
	// The rounds before
	float Match = 0.f;

	float Points(bool bBlast) const;
	void NewRound() { const float Kept = Match; *this = FMvpTally(); Match = Kept; }
};

/** All of it does nothing outside a running round of Search and Destroy */
namespace SearchMvp
{
	/** The end screen has the best player to itself for so long, and stays longer by that */
	constexpr float MomentSeconds = 5.f;

	/** Health taken, without what was too much */
	void Hurt(AShooterPlayerState* By, const AShooterPlayerState* Whom, float Health);
	void Kill(AShooterPlayerState* By, const AShooterPlayerState* Whom);
	void Assist(AShooterPlayerState* By);
	void Planted(AShooterPlayerState* By);
	void Defused(AShooterPlayerState* By);

	void StartRound(AShooterGameState& GS, bool bFirst);
	void EndRound(AShooterGameState& GS, ETeam Winner, bool bBlast);
	void EndMatch(AShooterGameState& GS);
}
