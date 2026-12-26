// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Shooter/Team.h"
#include "ShooterGameMode.generated.h"

enum class EBotMatchMode : uint8;

namespace MatchState
{
	extern SHOOTER_API const FName Cooldown; //Match duration have been reached display winner

}
/**
 * 
 */
UCLASS()
class SHOOTER_API AShooterGameMode : public AGameMode
{
	GENERATED_BODY()
public:
	AShooterGameMode();
	virtual void Tick(float DeltaTime) override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	/** Which of the modes on offer this is */
	virtual EBotMatchMode GetMode() const;
	/** One map for several modes: an actor with a tag "Only.<mode>" (Only.FreeForAll, Only.Teams, Only.SearchAndDestroy) is there in that mode alone;
	 *  with several such tags in each of them. Runs before anything has begun, on the server and on every client */
	static void KeepOwnThings(UWorld* World, EBotMatchMode Mode);
	// Controllers may be player or AI controllers (bots); either may be null
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter,
		AController* VictemController,
		AController* AttackerController);

	virtual void RequestRespawn(class ACharacter* ElimmedCharacter, AController* ElimmedController);
	// Picks a start far from living enemies (random among the best few). Used for respawns and the first spawn.
	AActor* ChooseSafestStart(AController* Player);
	/** Whose player starts this team uses */
	virtual ETeam GetBaseOf(ETeam Team) const { return Team; }
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	void PlayerLeftGame(class AShooterPlayerState* PlayerLeaving);
	virtual void Logout(AController* Exiting) override;
	virtual void GenericPlayerInitialization(AController* Player) override;
	// The next match: players stay connected and come along, bots do not (the new match brings its own)
	virtual void HandleSeamlessTravelPlayer(AController*& C) override;
	virtual void GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList) override;
	// Private matches: only with the right code
	/** Through Steam the address is the Steam number of whoever knocks: they cannot come in under somebody else's */
	static bool IsThemselves(const FString& Address, const FUniqueNetIdRepl& UniqueId);
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	// Sends a kill-feed line to every player except Skip
	void BroadcastFeedMessage(const FString& Message, AController* Skip = nullptr);
	UPROPERTY(EditDefaultsOnly)
	float WarmUpTime = 10.f;

	UPROPERTY(EditDefaultsOnly)
		float CooldownTime = 10.f;

	UPROPERTY(EditDefaultsOnly)
		float MatchTime = 120.f;
	float LevelStartingTime = 0.f;

	virtual float CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage);
	/** May a bot make room for a player right now? Not in the middle of a round */
	virtual bool MayBotsLeave() const { return true; }

	bool bTeamMatch = false;

	// Spawns bots in offline Play-vs-Bots matches (T-0021); inert in online matches
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Bots")
	class UBotManagerComponent* BotManager;
protected:
	float CountDownTime = 0.f;
	virtual void BeginPlay() override;
	virtual void OnMatchStateSet() override;
private:
	bool bRestartRequested = false;
	// Plays the same map, mode and bot settings again (RestartGame sent standalone matches to the main menu)
	void RestartSameMatch();
	/** Everybody who had hurt them enough just before gets one, except the killer. Every mode comes through PlayerEliminated above */
	/** KillHow of a kill that is about to happen */
	uint16 HowKilled(const AShooterCharacter* Victim, const AShooterPlayerState* Killer, const AShooterPlayerState* Killed) const;
	bool bSomebodyDied = false;
	void GiveAssists(class AShooterPlayerState* Victim, const AShooterPlayerState* Killer);
public:
	FORCEINLINE float GetCountdownTime() const { return CountDownTime; }
};
