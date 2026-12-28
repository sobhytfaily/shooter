// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Shooter/Team.h"
#include "Shooter/Search/SearchMvp.h"
#include "ShooterGameState.generated.h"

UENUM()
enum class ESearchPhase : uint8 { None, Prepare, Live, Planted, RoundOver, Done };

UENUM()
enum class ERoundEnd : uint8 { None, Eliminated, Exploded, Defused, TimeUp };

/** Search and Destroy: where the match stands. Phase None in every other mode */
USTRUCT()
struct FSearchRound
{
	GENERATED_BODY()

	UPROPERTY() ESearchPhase Phase = ESearchPhase::None;
	UPROPERTY() ERoundEnd How = ERoundEnd::None;
	UPROPERTY() ETeam Winner = ETeam::ET_NoTeam;
	UPROPERTY() uint8 Round = 0;          // counts from 1
	UPROPERTY() uint8 RoundsToWin = 12;
	UPROPERTY() uint8 AliveGreen = 0;
	UPROPERTY() uint8 AliveGrey = 0;
	UPROPERTY() bool bSwitched = false;   // the sides have just been switched
	UPROPERTY() float PhaseEnd = 0.f;     // server clock

	int32 AliveOf(ETeam Team) const { return Team == ETeam::ET_GreenTeam ? AliveGreen : AliveGrey; }
};

/**
 * 
 */
UCLASS()
class SHOOTER_API AShooterGameState : public AGameState
{
	GENERATED_BODY()
public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** On a client: the rules are known now, so what belongs to other modes goes */
	virtual void ReceivedGameModeClass() override;
	void UpdateTopScore(class AShooterPlayerState* ScoringPlayer);
	// Server only: rebuilds TopScore/TopScoringPlayers from PlayerArray, skipping ExcludedPlayer (a leaving player)
	void RecomputeTopScore(class AShooterPlayerState* ExcludedPlayer = nullptr);
	// ---- Search and Destroy ----
	static constexpr ETeam Attackers = ETeam::ET_GreenTeam;   // the soldiers come for the oil
	static constexpr ETeam Defenders = ETeam::ET_GreyTeam;    // the locals keep it
	UPROPERTY(ReplicatedUsing = OnRep_Search)
	FSearchRound Search;
	UPROPERTY(Replicated)
	TObjectPtr<class ABomb> Bomb;
	/** The best of the winners: of the last round while it is over, of the match at its end */
	UPROPERTY(Replicated)
	FSearchMvp RoundMvp;
	UPROPERTY(Replicated)
	FSearchMvp MatchMvp;
	bool IsSearch() const { return Search.Phase != ESearchPhase::None; }
	/** On screen green stands left and grey right. In Search and Destroy your own team is always left: at half time everybody
	 *  changes sides with their points, and the number a player was watching would jump to the other end */
	bool ShowsGreyFirst(ETeam Mine) const { return IsSearch() && Mine == ETeam::ET_GreyTeam; }
	/** Server: changes it and tells the player on this machine */
	void SetSearch(const FSearchRound& New);
	UFUNCTION()
	void OnRep_Search(FSearchRound Old);

	UPROPERTY(Replicated)
		TArray<AShooterPlayerState*> TopScoringPlayers;
	
	//Teams

	void GreenTeamScores();
	void GreyTeamScores();


	TArray<AShooterPlayerState*> RedTeam;
	TArray<AShooterPlayerState*> BlueTeam;

	UPROPERTY(ReplicatedUsing = OnRep_GreenTeamScore)
	float GreenTeamScore = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_GreyTeamScore)
	float GreyTeamScore = 0.f;

	UFUNCTION()
		void OnRep_GreenTeamScore();
	UFUNCTION()
		void OnRep_GreyTeamScore();
private:
	float TopScore = 0.f;
	
};
