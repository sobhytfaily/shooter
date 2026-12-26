// Bot brain v1: roam / engage / chase / search state machine (T-0023).

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BotBrainComponent.generated.h"

UENUM(BlueprintType)
enum class EBotBrainState : uint8
{
	Roam,
	Engage,
	Chase,
	Search,
	// Walking to a weapon / ammo pickup (T-0025). Appended last: the enum is BlueprintType.
	Fetch,
	// Hiding behind cover to reload or recover (T-0024)
	Cover
};

/**
 * Pure C++ state machine owned by AShooterAIController (server only). Ticks every BrainTickInterval seconds (no
 * per-frame work) and reads the controller's perception memory:
 *   Roam   - walk / sprint between hint points (patrol, overlook, cover...) or random nav points, dwell and look around.
 *   Engage - a visible enemy: stop sprinting, strafe on the navmesh, fire when the aim is lined up, reload / swap.
 *   Chase  - walk to where an enemy was last perceived (lost sight, a hit, a heard gunshot).
 *   Search - visit 3 to 5 points around the last known spot, sweeping the view, then back to Roam.
 * Interrupts: a fresh hit sends Roam / Search to Chase toward the attacker; a fresh gunshot sends Roam to Chase.
 * Firing, reloading and swapping use the same CombatComponent / character paths a player uses.
 */
UCLASS(ClassGroup = (Custom))
class SHOOTER_API UBotBrainComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UBotBrainComponent();

	UFUNCTION(BlueprintPure, Category = "Bot")
	EBotBrainState GetBrainState() const { return State; }
	/** Has taken a place and waits for somebody to come */
	bool IsGuarding() const { return bGuarding; }
	/** Search and Destroy: one of the defenders, who know the ground */
	bool IsAtHome() const;
	/** For the log */
	FString Describe() const;
	bool IsRunningToCover() const { return State == EBotBrainState::Cover && !bCoverArrived; }

	// Seconds between brain updates
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Brain", meta = (ClampMin = "0.05"))
	float BrainTickInterval = 0.1f;

	// Engage: keep roughly this far from the enemy
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Brain")
	float PreferredMinRange = 500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Brain")
	float PreferredMaxRange = 2200.f;
	// Never shoot beyond this distance
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bot|Brain")
	float MaxFireRange = 6000.f;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	EBotBrainState State = EBotBrainState::Roam;
	float StateEnterTime = 0.f;

	TWeakObjectPtr<class AShooterCharacter> CachedPawn;

	// Movement bookkeeping
	FVector MoveGoal = FVector::ZeroVector;
	bool bHasMoveGoal = false;
	float LastMovingTime = 0.f;
	FVector StuckSamplePos = FVector::ZeroVector;
	float NextStuckSampleTime = 0.f;
	int32 StuckCount = 0;

	// Roam
	bool bRoamDwelling = false;
	float RoamDwellEnd = 0.f;
	FVector RoamLookDir = FVector::ForwardVector;

	// Engage
	float LastVisibleTime = -1000.f;
	FVector LastTargetLocation = FVector::ZeroVector;
	float NextStrafeTime = 0.f;
	float StrafeSign = 1.f;
	bool bHoldingFire = false;
	float BurstEndTime = 0.f;
	float PauseEndTime = 0.f;

	// Chase
	FVector ChaseGoal = FVector::ZeroVector;
	float ChaseStartTime = 0.f;

	// Search
	TArray<FVector> SearchPoints;
	int32 SearchIndex = 0;
	bool bSearchDwelling = false;
	float SearchDwellStart = 0.f;
	float SearchDwellEnd = 0.f;
	float SearchBaseYaw = 0.f;

	// Interrupt bookkeeping
	float HandledNoiseTime = -1000.f;
	float HandledDamageTime = -1000.f;
	float NoiseCooldownEnd = 0.f;
	float NextWeaponActionTime = 0.f;

	// ---- Items and grenades (T-0025), implemented in BotBrainItems.cpp ----
	// Fetch
	TWeakObjectPtr<AActor> FetchTarget;
	FVector FetchLocation = FVector::ZeroVector;
	float FetchArriveTime = -1.f;
	float FetchWaitUntil = 0.f; // > 0: waiting at an empty weapon rack for its respawn
	float NextItemScanTime = 0.f;
	float LastEngageRange = -1.f;
	float NextSwapCheckTime = 0.f;
	TMap<TWeakObjectPtr<AActor>, float> FetchBlacklist;

	// Grenades
	enum class EGrenadePhase : uint8 { None, Aiming, Holding, Releasing };
	EGrenadePhase GrenadePhase = EGrenadePhase::None;
	bool bGrenadeSmoke = false;
	FVector GrenadeAimPoint = FVector::ZeroVector;
	FVector GrenadeAimDir = FVector::ForwardVector;
	float GrenadePhaseStart = 0.f;
	float GrenadeCooldownEnd = 0.f;
	float NextGrenadeCheckTime = 0.f;
	TWeakObjectPtr<AActor> CamperTarget;
	FVector CamperAnchor = FVector::ZeroVector;
	float CamperSince = 0.f;
	float RetreatUntil = 0.f;

	// ---- Combat tactics (T-0024), implemented in BotBrainTactics.cpp ----
	bool bCoverRetreat = false;
	bool bCoverArrived = false;
	FVector CoverPos = FVector::ZeroVector;
	FVector CoverThreat = FVector::ZeroVector;
	float CoverArriveTime = 0.f;
	float CoverHoldTime = 0.f;
	float NextCoverTime = 0.f;
	float NextRetreatTime = 0.f;
	float NextFlankCheck = 0.f;
	float FlankUntil = 0.f;
	float CrouchUntil = 0.f;
	bool bBotCrouching = false;

	// ---- Aiming down sights, implemented in BotBrainAiming.cpp ----
	/** Raises and lowers the sights as a player would. Whether they are up is the pawn's own state (IsAimingConst) */
	void UpdateSights(class AShooterCharacter* Pawn, class AShooterAIController* AI, bool bHaveTarget, const struct FBotTargetMemory& Target, float Now);
	void LowerSights(class AShooterCharacter* Pawn, float Now);
	/** Nobody starts to shoot while the sights are still coming up, and a scoped rifle never fires far from the hip */
	bool AreSightsReady(class AShooterCharacter* Pawn, float Distance, float Now) const;
	/** Stands in the scope: does not walk until the shot is out */
	bool IsHoldingScope(class AShooterCharacter* Pawn, float Now) const;
	TWeakObjectPtr<class AWeapon> SightsGun;
	uint8 SightsFor = 0;                 // what they were thought about for: nothing, a fight, a place to watch
	bool bWantsSights = false;
	float SightsWantedAt = 0.f;          // from then on they come up
	float SightsChangedAt = -1000.f;
	float SightsSettledAt = 0.f;
	float NextSightsThink = 0.f;
	float SightsShotAt = -1000.f;        // the last shot of a bolt gun, and until when the bolt keeps the hand busy
	float SightsRestUntil = 0.f;

	// ---- Who goes where, implemented in BotBrainRoutes.cpp ----
	static const UBotBrainComponent* BrainOf(const class AShooterCharacter* Who);
	/** The side of the map for this life: -0.67 left, 0 the middle, 0.67 right (FBotArea::Aside). Few of the team have it, and it is another one than before */
	void DrawSide(class AShooterCharacter* Pawn, float Now);
	void NoteGround(class AShooterCharacter* Pawn, float Now);
	/** Standing on something no way leads from (the rail of a ladder, a roof edge): straight down onto the nearest ground. True: on it */
	bool LeaveLedge(class AShooterCharacter* Pawn, class AShooterAIController* AI, bool bVisible, const struct FBotTargetMemory& Target, float Now);
	float NextLedgeLook = 0.f, LedgeUntil = 0.f;
	int32 LedgeCount = 0;
	/** The next stretch of ground to look at: on the own side, not seen for a while, nobody of the team there */
	bool PickArea(class AShooterCharacter* Pawn, FVector& OutGoal, FVector& OutLookDir);
	/** Something is going on there. False: enough of them are there already or on the way */
	bool IsWorthGoing(class AShooterCharacter* Pawn, const FVector& Place, int32 Enough, bool bAlsoNear = false) const;
	/** The next point on the way to a far goal, round the own side */
	FVector NextOnWay(class AShooterCharacter* Pawn, const FVector& Goal);
	float Side = 0.f;
	bool bHasSide = false;
	float SideUntil = 0.f;
	float NextGroundLook = 0.f;
	FVector HeardAt = FVector::ZeroVector;         // a fight the others went to: looked for from another side
	float HeardTime = -100.f;
	TMap<int32, float> BeenAt;                     // areas, and when
	bool bLongWay = false;                         // the team goal may be reached round a side
	bool bWayRound = false;
	FVector WayTo = FVector::ZeroVector, WayVia = FVector::ZeroVector;
	bool bChaseRound = false;
	int32 SearchGroup = INDEX_NONE;                // attackers go in two groups, each by its own way (FSearchTactics::Via)
	bool bPassedVia = false;
	FVector FollowSpot = FVector::ZeroVector;      // near the player

	// ---- Team play (T-0027 team deathmatch, T-0028 capture the flag), implemented in BotBrainTeam.cpp ----
	bool bTeamsMatch = false;
	bool bHurtsMates = false;   // this mode has friendly damage
	bool bCtfMatch = false;
	// Search and Destroy
	bool bSearchMatch = false;
	float SearchHoldUntil = 0.f;
	/** Going for a dropped bomb: where and since when the bot has not got any closer, and until when it gives it up */
	FVector BombWaitAt = FVector::ZeroVector;
	float BombWaitSince = 0.f, BombLastLook = 0.f, BombGiveUpUntil = 0.f;
	float BombWaitNearest = 0.f;
	/** Everybody for himself: easy bots */
	bool EvaluateSearch(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	// As a team, implemented in BotBrainSearch.cpp
	bool EvaluateSearchTeam(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	void PrepareTactics(class ASearchGameMode* Mode, const FVector& AttackersAt, float Now) const;
	/** The top of a ladder nobody of the team stands on, within Reach of a place, and where to look from there */
	bool PickLookout(class AShooterCharacter* Pawn, const FVector& Around, float Reach, FVector& OutSpot, FVector& OutLook) const;
	bool bOnLookout = false;
	bool GuardSpot(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& Around, float Reach, const FVector& Watch, FVector& Out) const;
	static const TArray<TWeakObjectPtr<class AShooterCharacter>>& GetSoldiers(UWorld* World, double Now);
	FVector SearchHoldAt = FVector::ZeroVector;
	bool bGuarding = false;                         // has taken a place: fights from there instead of running after everybody
	FVector SearchNoticed = FVector::ZeroVector;    // a shot, or where somebody was last seen
	float SearchNoticedUntil = 0.f;
	void StayOnGuard(const FVector& LookAt, float Now);
	FVector SearchWatch = FVector::ZeroVector;      // what to keep an eye on while standing
	bool bSearchCareful = false;                   // close to a guarded bomb: walk, gun up
	FVector SearchThrowAt = FVector::ZeroVector;    // smoke or flash, agreed with the team
	float SearchThrowUntil = 0.f;
	/** The bomb cannot wait: carrying it, fetching it, or a planted one to defuse. No wandering off after noises */
	bool IsBombUrgent(const class AShooterCharacter* Pawn) const;
	float NextTeamEvalTime = 0.f;
	float NextCalloutTime = 0.f;
	FVector TeamGoal = FVector::ZeroVector;
	bool bHasTeamGoal = false;
	TWeakObjectPtr<class AFlag> CtfGrabFlag;
	bool bTeamDwelling = false;
	float TeamDwellEnd = 0.f;

	// Roam hook: team objective (CTF roles, follow the human, callouts). True = handled this tick.
	bool UpdateTeamObjective(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	bool EvaluateCtf(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	bool EvaluateFollowHuman(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	bool PursueTeamGoal(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	// True if a friendly pawn stands in the line from the bot's eye to TargetLocation (no friendly fire)
	bool IsAllyInLineOfFire(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& TargetLocation) const;
	bool IsAllyNear(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& Location, float Radius) const;

	bool FindCoverPoint(class AShooterCharacter* Pawn, const FVector& ThreatLocation, float MinDist, float MaxDist, bool bMustBeFartherFromThreat, FVector& OutPos) const;
	void EnterCover(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& Pos, bool bRetreat, const FVector& Threat, float Now);
	void UpdateCover(class AShooterCharacter* Pawn, class AShooterAIController* AI, bool bHaveTarget, const struct FBotTargetMemory& Target, float Now);
	// Called while engaging: retreat / duck into cover / start a flank. True if the state changed.
	bool TacticalEngageCheck(class AShooterCharacter* Pawn, class AShooterAIController* AI, const struct FBotTargetMemory& Target, float Now);
	void GetPreferredRange(class AShooterCharacter* Pawn, float& OutMin, float& OutMax) const;

	void EnterFetch(AActor* Item, const FVector& Location, float WaitUntil, float Now);
	void UpdateFetch(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	bool TryStartFetch(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now, float MaxRadius = -1.f);
	/** Close enough to the fetched item that seeing or hearing an enemy should not abort the grab */
	bool IsFetchCommitted(const class AShooterCharacter* Pawn) const;
	/** Only a pistol, or no usable ammo: worth grabbing a nearby gun even mid-fight */
	bool IsUnderArmed(class AShooterCharacter* Pawn) const;
	/** Item scan used outside Roam (chase / search), rate-limited and skipped right after taking damage */
	bool TryOpportunisticFetch(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	float NextCombatItemScanTime = 0.f;
	bool bFetchPreSwapDone = false;
	bool ChooseWeaponForRange(class AShooterCharacter* Pawn, bool bEngaging, float Now);
	void UpdateGrenades(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	void CancelGrenadeThrow(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	bool PlanGrenade(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& TargetPoint, bool bSmoke, float Now);

	void ResetForPawn(class AShooterCharacter* NewPawn, class AShooterAIController* AI);

	void EnterState(EBotBrainState NewState, float Now);
	void EnterRoam(float Now);
	void EnterEngage(float Now);
	/** bRound: not straight there but round the own side, others are on the straight way already */
	void EnterChase(const FVector& Goal, float Now, bool bRound = false);
	void EnterSearch(const FVector& Center, float Now);

	void UpdateRoam(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	void UpdateEngage(class AShooterCharacter* Pawn, class AShooterAIController* AI, const struct FBotTargetMemory& Target, float Now);
	void UpdateChase(class AShooterCharacter* Pawn, class AShooterAIController* AI, bool bHaveTarget, const struct FBotTargetMemory& Target, float Now);
	void UpdateSearch(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);

	void UpdateWeapon(class AShooterCharacter* Pawn, bool bEngaging, float Now);
	void UpdateFiring(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& TargetLocation, float Now);
	void StopFiring(class AShooterCharacter* Pawn);
	void CheckStuck(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);
	void OnStuck(class AShooterCharacter* Pawn, class AShooterAIController* AI, float Now);

	// Movement helpers
	bool MoveTo(class AShooterAIController* AI, const FVector& Dest, float Acceptance);
	bool HasArrived(const class AShooterCharacter* Pawn, const class AShooterAIController* AI, float Radius) const;
	void StopMoving(class AShooterAIController* AI);
	bool RandomNavPoint(const FVector& Origin, float Radius, FVector& Out) const;
	bool ProjectToNav(const FVector& Point, FVector& Out) const;
	bool PickRoamGoal(class AShooterCharacter* Pawn, FVector& OutGoal, FVector& OutLookDir);
	void PickStrafeDestination(class AShooterCharacter* Pawn, class AShooterAIController* AI, const FVector& TargetLocation, float Now);
};
