// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Shooter/Team.h"
#include "Shooter/PlayerController/TeamPing.h"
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
	AShooterPlayerController();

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

	void BroadcastElim(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause, uint16 How);
	void SetHudDamageIndicator(float Angle);
protected:
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	/** The war beyond the map, for this player's ears only: a long quiet bed of wind and rumble, and over it scenes far away.
	 *  They come in waves: mostly single hits with long silences, then a while in which the front is busy.
	 *  Every wave has its own side of the sky; all of it steps back while this player fights and in the last seconds.
	 *  The files are made by SourceAudio/WarBed/mix.py and set by docs/sound/make_warfare.py. */
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	TObjectPtr<class USoundBase> FarWarBed;
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	TArray<TObjectPtr<class USoundBase>> FarWarSounds;   // single hits: the quiet times
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	TArray<TObjectPtr<class USoundBase>> FarWarScenes;   // salvoes and firefights: the busy times
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	TArray<TObjectPtr<class USoundBase>> FarWarRare;     // a helicopter, a siren: minutes apart
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	float FarWarBedVolume = 0.3f;
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	float FarWarVolume = 0.2f;
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarSilence = FVector2D(22.f, 55.f);     // seconds between two of them in quiet times
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarBusySilence = FVector2D(8.f, 20.f);
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarQuietTime = FVector2D(70.f, 150.f);  // how long each lasts
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarBusyTime = FVector2D(50.f, 100.f);
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	FVector2D FarWarRareSilence = FVector2D(130.f, 300.f);
	/** What is left of it while this player fights */
	UPROPERTY(EditDefaultsOnly, Category = "Sound|Far War")
	float FarWarInFight = 0.4f;
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> FarWarBedPlaying;
	UPROPERTY(Transient)
	TObjectPtr<class USoundAttenuation> FarWarAir;
	struct FFarWarScene { TWeakObjectPtr<class UAudioComponent> Sound; float Volume = 1.f; };
	TArray<FFarWarScene> FarWarPlaying;
	TWeakObjectPtr<class USoundBase> LastFarWar;
	float FarWarWait = 9.f;
	float FarWarTurn = 45.f;       // until the wave changes
	float FarWarRareWait = 100.f;
	float FarWarFront = -1.f;      // compass direction of the fighting, degrees; below 0: not chosen yet
	float FarWarLevel = 1.f;       // 1, less in a fight
	float FarWarHealth = 0.f;
	float FarWarFoughtAt = -100.f;
	bool bFarWarBusy = false;
	void UpdateFarWar(float DeltaTime);
	void PlayFarWar(const TArray<TObjectPtr<class USoundBase>>& From, float Spread);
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
		void ClientElimAnnoucement(AShooterPlayerState* Attacker, AShooterPlayerState* Victim, bool bHeadShot, uint8 Cause, uint8 Gun, uint8 Worth, uint16 How, uint8 Streak);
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
	virtual void PlayerTick(float DeltaTime) override;
	/** Clients stay on black until the opening has the picture, instead of seeing an empty corner of the map */
	void FadeFromBlack();
	/** Before a team match: which side */
	UFUNCTION(Server, Reliable)
	void ServerPickSide(ETeam Side);
	UFUNCTION(Client, Reliable)
	void ClientWarmUpChanged(float WarmUp);
	/** From the pause menu: over to the other team (ATeamsGameMode::ChangeSide) */
	UFUNCTION(Server, Reliable)
	void ServerChangeSide();
	UFUNCTION(Client, Reliable)
	void ClientSideChanged(ETeam Side);
	/** Just now: the view from above says so instead of naming a killer */
	bool HasJustChangedSide() const { return GetWorld() && GetWorld()->GetTimeSeconds() - SideChangedAt < 9.f; }
	float SideChangedAt = -100.f;

	// ---- Away from the keys: IdleWatch.cpp ----
	/** Why the last match was left without the player asking for it, for the main menu. Said once */
	static FString TakeLeaveReason();
	/** A quiet line on the upper left: a change of teams, or that nobody seems to be there */
	class UQuietNote* GetNote();

	UPROPERTY()
	TObjectPtr<class UTeamSelectWidget> SideChoice;
	bool bSideChoiceDone = false;
	bool bOnBlack = false;
	FTimerHandle BlackTimer;
	bool IsTeamMatch() const { return bShowTeamScores; }
	/** The leaderboard is on the screen, held open or with the result */
	bool IsBoardOpen() const;

	// ---- Pings: TeamPing.cpp ----
	/** On this player's screen now, at most one of each player */
	UPROPERTY(Transient)
	TArray<FTeamPing> Pings;
	/** Alive and free to act; also while held in place before a round */
	bool CanPing() const;
	void PingPressed();
	void ShowPing(const FTeamPing& Ping);
	UFUNCTION(Server, Reliable)
	void ServerPing(const FTeamPing& Ping);
	UFUNCTION(Client, Reliable)
	void ClientPing(const FTeamPing& Ping);
	TArray<float> PingsSent;    // when, for the limit
	TArray<float> PingsTaken;   // the same on the server
	uint8 PingCount = 0;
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
	// The server counts how long a player has done nothing. Clients only say, rarely, that there was input
	void WatchIdle();                  // server, once a second
	bool CountsAsIdle() const;         // server: nothing to hold them up, and still no move
	void UpdateIdle();                 // own machine
	void LeaveIdle();
	UFUNCTION(Server, Reliable)
	void ServerStillHere();
	/** Seconds until the player is taken out; 0 = never mind */
	UFUNCTION(Client, Reliable)
	void ClientIdleWarning(float SecondsLeft);
	UFUNCTION(Client, Reliable)
	void ClientIdleLeave();
	FTimerHandle IdleTimer;
	float IdleFor = 0.f;
	bool bIdleWarned = false;
	bool bIdleOut = false;
	double LastInputAt = 0.0;
	double ToldInputAt = 0.0;
	bool bIdleWarning = false;
	UPROPERTY()
	TObjectPtr<UQuietNote> QuietNote;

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
public:
	/** A page with its own stage takes the view: whatever the match wants to show meanwhile waits until the view is let go */
	void HoldView(AActor* At);
	void LetViewGo();
	bool IsViewHeld() const { return HeldView.IsValid(); }
	virtual void SetViewTarget(AActor* NewViewTarget, FViewTargetTransitionParams Transition = FViewTargetTransitionParams()) override;
private:
	TWeakObjectPtr<AActor> HeldView, WaitingView;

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
