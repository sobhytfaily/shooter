// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/Team.h"
#include "ShooterPlayerController.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHighPingDelegate, bool, bPingTooHigh);	

/**
 * 
 */
UCLASS()
class SHOOTER_API AShooterPlayerController : public APlayerController
{
	GENERATED_BODY()
	
public:


	void SetHudHealth(float Health, float MaxHealth);
	void SetHudDamageOverlay(float Health, float MaxHealth);  // New function for damage overlay only
	virtual void OnPossess(APawn* InPawn) override;
	// The host sends clients back to the menu when it quits: start host migration on the way out
	virtual void ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason) override;
	void SetHudDeaths(int32 Deaths);
	void SetHudScore(float Score);
	void SetHudWeaponAmmo(int32 Ammo);
	void SetHudCarriedAmmo(int32 Ammo);
	void SetHudMatchCountDown(float CountDownTime);
	void SetHudAnnouncementCountDown(float CountDownTime);
	void SetHudGernades(int32 Gernades);
	void SetHudSmokeGernades(int32 SmokeGernades);
	void OnMatchStateSet(FName State, bool bTeamsMatch = false);
	void HideTeamScores();
	void InitTeamScores();
	void SetHudGreenTeamScore(int32 GreenScore);
	void SetHudGreyTeamScore(int32 GreyScore);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	void HandleCooldown();
	float SingleTripTime = 0.f;
	virtual float GetServerTime(); // Synced with server world Clock
	FHighPingDelegate HighPingDelegate;

	void BroadcastElim(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause);
	void SetHudDamageIndicator(float Angle);
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** The war beyond the map: now and then one faint shot or boom, with long silences between. Plain stereo, not placed in the level. */
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	TArray<TObjectPtr<class USoundBase>> FarWarSounds;
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	float FarWarVolume = 0.16f;
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarSilence = FVector2D(22.f, 60.f);   // seconds
	float FarWarWait = 12.f;
	int32 LastFarWar = INDEX_NONE;
	void UpdateFarWar(float DeltaTime);
	virtual void SetupInputComponent() override;
	void SetHudTime();
	void PollInit();
	//Sync Time Between Server and Client
	// Unreliable: a resent packet would report far too long a trip
	UFUNCTION(Server, Unreliable)
	void ServerRequestServerTime(float TimeOfClientRequest);
	UFUNCTION(Client, Unreliable)
	void ClientReportServerTime(float TimeOfClientRequest, float TimeServerRecieveClientRequest);
	//Deference Between client and server time
	float ServerClientDelta = 0;
	/** Last answers as (round trip, clock difference): the quickest one tells the clock best. */
	TArray<FVector2D> ClockSamples;
	UPROPERTY(EditAnywhere, Category = "Time")
	float TimeSyncFreq = 2.f;
	float TimeSyncRunningTime = 0.f;
	virtual void ReceivedPlayer() override; // Synced with server world Clock as soon as possible
	void HandleMatchHasStarted(bool bTeamMatch = false);
	UFUNCTION(Server, Reliable)
	void ServerCheckMatchState();
	UFUNCTION(Client, Reliable)
	void ClientJoinMidGame(FName StateOfMatch, float WarmUp, float Match, float StartingTime, float cooldown);

	void HighPingWarning();
	void StopHighPingWarning();
	void CheckPing(float DeltaTime);
	void ServerCheckHighPing(); // server-side timer: measures this connection's ping itself
	FTimerHandle ServerPingTimerHandle;
	bool bTeamScoresHidden = false;

	void ShowReturnToMainMenu();

	UFUNCTION(Client, Reliable)
		void ClientElimAnnoucement(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause);
public:
	// "X joined / left the match" line in the kill feed
	UFUNCTION(Client, Reliable)
		void ClientFeedMessage(const FString& Message);
	/** Seconds left of the warmup, the match or the pause after it */
	float GetPhaseTimeLeft() const { return PhaseTimeLeft; }
	/** Who took this player out last (empty: nobody else did), and whether it was a headshot */
	const FString& GetLastKiller() const { return LastKiller; }
	bool WasLastHeadShot() const { return bLastHeadShot; }
	/** The view from above: the opening of the match, or between a death and the respawn */
	UPROPERTY()
	TObjectPtr<class AMatchIntroCamera> Intro;
	/** Search and Destroy: out for the round, watching a teammate */
	UPROPERTY()
	TObjectPtr<class ASpectateCamera> Spectator;
	float DazzlePower = 0.f;
	float DazzleAt = -100.f;
	float DazzleNow = 0.f;
	class AShooterCharacter* GetWatched() const;
	/** A flashbang went off in sight: 0 to 1 */
	void Dazzle(float Power);
	float GetDazzle() const { return DazzleNow; }
	/** The state of the rounds changed (every machine, its own player) */
	void OnSearchChanged(const struct FSearchRound& Old, const struct FSearchRound& New);
	/** When the running phase was first seen here, for the banners */
	double SearchPhaseSince = -100.0;
	void FeelBlast(const FVector& At);
	float GetBlastShake() const { return BlastShake; }
	virtual void PlayerTick(float DeltaTime) override;
	float BlastShake = 0.f;
	/** Clients stay on black until the opening has the picture, instead of seeing an empty corner of the map */
	void FadeFromBlack();
	/** Before a team match: which side */
	UFUNCTION(Server, Reliable)
	void ServerPickSide(ETeam Side);
	UFUNCTION(Client, Reliable)
	void ClientWarmUpChanged(float WarmUp);
	UPROPERTY()
	TObjectPtr<class UTeamSelectWidget> SideChoice;
	bool bSideChoiceDone = false;
	bool bOnBlack = false;
	FTimerHandle BlackTimer;
	bool IsTeamMatch() const { return bShowTeamScores; }
protected:

	UFUNCTION(Client, Reliable)
	void ClientShowResult(uint8 Outcome, const FString& Winner);   // EMatchOutcome

	UPROPERTY(ReplicatedUsing = OnRep_ShowTeamScores)
	bool bShowTeamScores = false;

	UFUNCTION()
	void OnRep_ShowTeamScores();

	/** Server: how the match went for this player, and the line that says who won */
	uint8 GetResult(const class AShooterGameState* State, bool bTeams, FString& OutWinner) const;

private:


	//Return To MainMenu
	UPROPERTY(EditAnywhere, Category = HUD)
	TSubclassOf<class UUserWidget> ReturnToMainMenuWidget;

	UPROPERTY()
	class UReturnToMainMenu* ReturnToMainMenu;

	// Leaderboard: while its key is held, and with the result after the match
	UPROPERTY()
	TObjectPtr<class UMatchBoardWidget> Board;
	class UMatchBoardWidget* GetBoard();
	float PhaseTimeLeft = 0.f;
	FString LastKiller;
	bool bLastHeadShot = false;
	virtual void AutoManageActiveCameraTarget(AActor* SuggestedTarget) override;

	void ShowScoreboard();
	void HideScoreboard();
	void ToggleMap();

	UPROPERTY()
	class AShooterHud* ShooterHUD;
	UPROPERTY()
	class AShooterGameMode* ShooterGameMode;
	float MatchTime = 0.f;
	float WarmUpTime = 0.f;
	float CooldownTime = 0.f;
	float LevelStartingTime = 0.f;
	uint32 CountDownInt = 0;
	UPROPERTY(ReplicatedUsing = OnRep_MatchState)
	FName MatchState;	
	UFUNCTION()
	void OnRep_MatchState();

	UPROPERTY()
		class UCharacterOverlay* CharacterOverlay;

	bool bIntializeCharacterOverlay = false;
	bool bCachedHealth = false;
	bool bCachedScore = false;
	bool bCachedDeaths = false;
	float HudCarriedAmmo;
	bool bIntializeCarriedAmmo;
	float HudWeaponAmmo;
	bool bIntializeWeaponAmmo;
	float HudHealth = 100.f;
	float HudMaxHealth = 100.f;
	float HudScore;
	int32 HudDeaths;
	int32 HudGernades;
	int32 HudSmokeGernades;

	float HighPingRunningTime = 0.f;
	UPROPERTY(EditAnywhere)
		float HighPingDuration = 5.f;
	UPROPERTY(EditAnywhere)
		float HighPingAnimationTime = 0.f;
	UPROPERTY(EditAnywhere)
		float CheckPingFrequency = 20.f;

	UFUNCTION(Server, Reliable)
	void ServerReportPingStatus(bool bHighPing);
	
	UPROPERTY(EditAnywhere)
		float HighPingThreshold = 120.f;
};
