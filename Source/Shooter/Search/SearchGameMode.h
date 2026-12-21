// Search and Destroy: the soldiers (green) carry one bomb to site A or B, the locals (grey) stop them. One life a round.

#pragma once

#include "CoreMinimal.h"
#include "Shooter/TeamsGameMode.h"
#include "Shooter/GameState/ShooterGameState.h"
#include "SearchGameMode.generated.h"

enum class ESearchStyle : uint8 { Together, TwoSides, Rush };

/** What the bots of both teams agreed on for this round (server only) */
struct FSearchTactics
{
	int32 Round = -1;
	ESearchStyle Style = ESearchStyle::Together;
	FVector Stage[2] = { FVector::ZeroVector, FVector::ZeroVector };   // where the attackers gather
	FVector Entry[2] = { FVector::ZeroVector, FVector::ZeroVector };   // where they come into each site
	bool bGo = false;
	float LiveAt = 0.f;
	float GoAt = 0.f;
	bool bRetake = false;
	float RetakeAt = 0.f;
	int32 Thrown = 0;
	TMap<TWeakObjectPtr<const class AShooterCharacter>, TPair<int32, float>> Seen;   // attackers the defenders saw: near which site, when
	bool bBombSeen = false;
	float BombSeenAt = 0.f;
	// The last one who fell
	FVector FellAt = FVector::ZeroVector;
	float FellTime = -100.f;
	ETeam FellTeam = ETeam::ET_NoTeam;
};

/**
 * Rounds run inside one InProgress match: Prepare (everybody at their base, frozen) -> Live -> maybe Planted -> RoundOver.
 * After RoundsPerHalf rounds all players change sides and take their score along, so the soldiers always attack.
 * What everybody has to know lies in AShooterGameState::Search; the bomb looks after planting and defusing itself.
 */
UCLASS()
class SHOOTER_API ASearchGameMode : public ATeamsGameMode
{
	GENERATED_BODY()
public:
	ASearchGameMode() { FriendlyDamage = 1.f; }   // look before you shoot

	UPROPERTY(EditDefaultsOnly, Category = "Search")
	int32 RoundsToWin = 4;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	int32 RoundsPerHalf = 3;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float PrepareSeconds = 7.f;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float RoundSeconds = 120.f;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float BombSeconds = 45.f;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float RoundOverSeconds = 6.f;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float PlantSeconds = 4.f;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	float DefuseSeconds = 6.f;
	/** Everybody starts a round with the rifle of their side, besides the pistol */
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	TSubclassOf<class AWeapon> AttackerRifle;
	UPROPERTY(EditDefaultsOnly, Category = "Search")
	TSubclassOf<AWeapon> DefenderRifle;

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void Tick(float DeltaTime) override;
	virtual void PlayerEliminated(class AShooterCharacter* ElimedCharacter, AController* VictemController, AController* AttackerController) override;
	virtual void RequestRespawn(class ACharacter* ElimmedCharacter, AController* ElimmedController) override;
	virtual void RestartPlayerAtPlayerStart(AController* NewPlayer, AActor* StartSpot) override;
	/** Turns a fresh soldier, body and camera, into the town: towards the middle of the two sites */
	void FaceIntoTown(APawn* Pawn) const;
	/** The built-in sites lie at the airfield, so there the locals start at the airfield and the soldiers in the town */
	virtual ETeam GetBaseOf(ETeam Team) const override { return !bOwnSites ? Team : Team == ETeam::ET_GreenTeam ? ETeam::ET_GreyTeam : Team == ETeam::ET_GreyTeam ? ETeam::ET_GreenTeam : Team; }
	virtual float CalculateDamage(AController* Attacker, AController* Victim, float BaseDamage) override;

	// From the bomb
	void OnBombPlanted(AShooterCharacter* By, class ABombSite* Site);
	void OnBombDefused(AShooterCharacter* By);
	void OnBombExploded();
	void OnBombDropped();
	void OnBombTaken(AShooterCharacter* By);

	float GetPhaseEnd() const;
	FSearchTactics Tactics;
	/** The site the attacking bots go for this round */
	ABombSite* GetPlan() const { return Plan; }
	/** A defending bot sees attackers at a site: the others may come over */
	void RaiseAlarm(const ABombSite* Site) { Alarm = Site; AlarmUntil = GetWorld()->GetTimeSeconds() + 14.f; }
	const ABombSite* GetAlarm() const { return Alarm && GetWorld()->GetTimeSeconds() < AlarmUntil ? Alarm.Get() : nullptr; }

protected:
	virtual void BeginPlay() override;
	virtual void HandleMatchHasStarted() override;

private:
	AShooterGameState* State() const;
	void SetPhase(ESearchPhase Phase, float Seconds);
	/** bAgain: the same round once more, nobody scored */
	void StartRound(bool bAgain = false);
	bool HasPlayers(ETeam Team) const;
	void GoLive();
	void EndRound(ETeam Winner, ERoundEnd How);
	void FinishMatch();
	void SwitchSides();
	void ClearField();
	void PassOutBomb();
	void SetFrozen(bool bFrozen);
	void CountAlive();
	void ArmPlayer(AShooterCharacter* Who);
	void Tell(const FString& Line);

	UPROPERTY()
	TObjectPtr<class ABomb> Bomb;
	UPROPERTY()
	TObjectPtr<ABombSite> Plan;
	UPROPERTY()
	TObjectPtr<const ABombSite> Alarm;
	float AlarmUntil = 0.f;
	bool bHadAttackers = false;   // an empty side cannot lose a round by being dead
	bool bHadDefenders = false;
	bool bOpened = false;
	bool bOwnSites = false;       // the map brought none
};
