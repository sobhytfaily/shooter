// Spawns and maintains the bots of an offline Play-vs-Bots match (T-0021).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shooter/Game/BotMatchSubsystem.h"
#include "Shooter/AI/ShooterAIController.h"
#include "BotManagerComponent.generated.h"

/**
 * Lives on AShooterGameMode (server only). When the match goes InProgress in an offline bot match it spawns the
 * number of bots from FBotMatchSettings (one per timer tick), gives them names and teams, starts them through the
 * game mode and keeps the count topped up. Respawn after death is the normal elim timer + RequestRespawn.
 * An online match gets bots only when its host switched them on: they fill the empty places, and one leaves for every real player who joins. No tick.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class SHOOTER_API UBotManagerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UBotManagerComponent();

	// Called by the game mode after its match state changed
	void OnMatchStateChanged(FName NewState);

	// Names bots pick from (unique per match while the list lasts)
	UPROPERTY(EditDefaultsOnly, Category = "Bots")
	TArray<FString> BotNames;

	// Seconds between spawn / top-up checks
	UPROPERTY(EditDefaultsOnly, Category = "Bots", meta = (ClampMin = "0.1"))
	float SpawnInterval = 0.25f;

	// Controller class used for bots (defaults to AShooterAIController)
	UPROPERTY(EditDefaultsOnly, Category = "Bots")
	TSubclassOf<class AShooterAIController> BotControllerClass;

	int32 GetNumBots() const { return Bots.Num(); }
	/** A real player arrived: a bot makes room at once */
	void OnPlayerJoined();

private:
	TArray<TWeakObjectPtr<AShooterAIController>> Bots;
	FTimerHandle TopUpTimer;
	bool bBotMatch = false;
	bool bOnlineFill = false;
	bool bTeamsApplied = false;

	void StartBots();
	void StopBots();
	void TopUpBots();
	int32 GetTargetBotCount() const;
	bool SpawnBot();
	void RemoveBot();
	bool bEvenLater = false;   // the teams wait for the end of the round
	/** The bot nobody misses: dead, or as far as possible from every player. From that team, if it has one */
	AShooterAIController* FindLeastMissed(ETeam From) const;
	FString PickBotName() const;
	/** Mixed skill: the level this bot's side has least of, so that both teams get the same mix */
	EBotDifficulty PickMixedSkill(const AShooterAIController* For) const;
	void ApplyPlayerTeamPreference();
public:
	/** A player changed sides: one bot of the bigger team leaves, the next one comes to the other */
	void EvenOut();
	/** Players went over to the other team: bots go the other way until the green team is as large as it was before */
	void SendAcross(int32 Green);
private:
};
