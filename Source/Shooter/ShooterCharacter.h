// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "TurningInPlace.h"
#include "Shooter/interfaces/InteractWithCrosshairInterface.h"
#include "Components/TimelineComponent.h"
#include "Shooter/CombatState.h"
#include "Shooter/Team.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Shooter/Input/AimAssist.h"
#include "Perception/AISightTargetInterface.h"
#include "Shooter/ShooterComponent/Ladder.h"
#include "Shooter/HUD/HitDirection.h"
#include "ShooterCharacter.generated.h"
enum class EKnifeThen : uint8;


DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLeftGame);


/** One member of a team: body, what is on the head, first-person sleeves and the clothes' material */
USTRUCT(BlueprintType)
struct FTeamLook
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TObjectPtr<class USkeletalMesh> Body;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TObjectPtr<class UStaticMesh> Headwear;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TObjectPtr<class USkeletalMesh> Arms;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TObjectPtr<class UMaterialInterface> Clothes;
	/** For clothes with a picture of their own; empty: the usual one */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look")
	TObjectPtr<class UStaticMesh> Holster;
};

UCLASS()
class SHOOTER_API AShooterCharacter : public ACharacter, public	IInteractWithCrosshairInterface, public IAISightTargetInterface
{
	GENERATED_BODY()

public:
	AShooterCharacter(const FObjectInitializer& ObjectInitializer);
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	/** The clothes of somebody who kneels or gets up */
	void HearKneel(FName Set);
	double KneelHeard = 0.;
	virtual void OnRep_PlayerState() override;
	virtual void OnRep_Controller() override;
	/** Also before the player state has arrived, when the base class still says no */
	virtual bool IsPlayerControlled() const override;
	/** Bots see any part of the body, not only its middle: indoors that is nearly always behind a window sill, a table or a door frame */
	virtual UAISense_Sight::EVisibilityResult CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation, int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength, int32* UserData = nullptr, const FOnPendingVisibilityQueryProcessedDelegate* Delegate = nullptr) override;
	/** First part of the body (chest, head, hips, knees) with nothing between it and that point. False when all of it is hidden. ClearNeeded: how thin smoke has to be, 1 = none */
	bool GetVisibleSpot(const FVector& From, const AActor* Observer, FVector& OutSpot, bool bHeadFirst = false, float ClearNeeded = 0.07f) const;

	// Fall damage tunables
	UPROPERTY(EditDefaultsOnly, Category = "FallDamage")
	float FallDamageMinHeight = 350.f;   // Falls shorter than this deal no damage

	UPROPERTY(EditDefaultsOnly, Category = "FallDamage")
	float FallDamageLethalHeight = 1000.f; // Falls of this height (or more) are lethal
	void PlayFireMontage(bool bAiming);
	void PlayReloadMontage();
	/** The part of the reload montage that belongs to this gun */
	static FName ReloadSectionOf(const class AWeapon& Gun);
	void PlayHitReactMontage();
	void PlayElimMontage();
	void PlaySwapMontage();
	void AccelerateGrenadeMontage(float PlayRate);
	void PauseGrenadeMontage();
	bool ResumeGrenadeMontage(float PlayRate); // returns false if the montage isn't active
	bool StopGrenadeMontage(float BlendOutTime = 0.15f); // returns true if the montage was playing
	void Elim(bool bPlayerLeftGame);

	void SetTeamColor(ETeam Team);
	/** In the fight behind the main menu: comes on without the drone */
	bool bOnStage = false;
	int32 StageLook = 0;
	/** Worn instead of the team's clothes when it has a body. Set before the soldier comes on; only for places without other players, it is not sent to anyone */
	UPROPERTY(Transient)
	FTeamLook OwnLook;
	/** The sleeves seen in first person, matching the body */
	USkeletalMesh* GetFirstPersonArms() const;
	/** What the sleeves are painted with */
	class UMaterialInterface* GetFirstPersonClothes() const;
	/** The own body on a ladder or over the bomb, and its clothes: the serious soldier once his sleeves are there, or the upper arm would not go with the forearm */
	USkeletalMesh* GetFirstPersonBody() const;
	class UMaterialInterface* GetFirstPersonBodyClothes() const;
	/** The serious soldier worn now, if he has sleeves of his own (Game/SoldierWardrobe.h) */
	const FTeamLook* GetNewSleeves() const;
	/** The sleeves while the drone prints the soldier */
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInterface> ArrivingSleeves;
	/** New soldiers for old ones */
	UPROPERTY()
	TObjectPtr<class USoldierWardrobe> Wardrobe;
	virtual void Destroyed() override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;

	/** Arms-only version of the character mesh (same skeleton), shown in first person. Empty = show the whole body like before. */
	UPROPERTY(EditAnywhere, Category = "First Person")
	TObjectPtr<class USkeletalMesh> FirstPersonArmsMesh;
	UPROPERTY(VisibleAnywhere, Category = "First Person")
	TObjectPtr<class UFirstPersonRigComponent> FirstPersonRig;
	/** Always carried, takes no gun slot (Knife/KnifeComponent.h) */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UKnifeComponent> Knife;
	friend class UKnifeComponent;
	/** The soldier worn now, with his hands */
	class USkeletalMesh* GetWholeBody() const;
	/** Bare: the same one without them, for other gloves; null: with them */
	void WearBody(class USkeletalMesh* Bare);
	class UKnifeComponent* GetKnife() const { return Knife; }
	/** The feet: for the owner and the server the word that comes with every move, so both walk the same way */
	bool RunsWithKnife() const;
	/** In first person and not on the way back to third person */
	bool IsInFirstPersonView() const { return (inFirst && !Changefov) || bEyeAtSight; }
	/** The third-person view, also while the eye is at a scope from there */
	bool IsOverShoulder() const { return !inFirst; }
	/** Reloading or throwing: no sight and no zoom meanwhile, however long aim is held */
	bool AreHandsOffSights() const;
	/** Search and Destroy is played in first person, no looking round corners from behind */
	bool IsFirstPersonOnly() const;
	UStaticMeshComponent* GetHeadwear() const { return MaskMesh; }
	ETeam GetLookTeam() const { return LookTeam; }
	/** As set in the blueprint, the map or the range */
	const FTeamLook* GetTeamLook(ETeam Team) const;
	/** The same soldier out of the wardrobe, if it has him */
	const FTeamLook* GetWornLook(ETeam Team, bool* bOutNew = nullptr) const;
	bool IsScoped() const;
	/** Reload, grenade throw, weapon swap or elimination is playing on the arms */
	bool IsPlayingHandsAction() const;
	bool IsPlayingSwap() const;
	// The clip of a swap, a reload or a throw is running (or held): its end is what sets the hands free again
	bool HasHandsClip() const;
	float GetLeanAlpha() const { return LeanAlpha; }
	/** The controller was touched last, not the mouse */
	bool IsUsingGamepad() const { return bUsingGamepad; }
	const FAimAssist& GetAimAssist() const { return AimAssist; }
	float GetLeanSpeed() const { return LeanSpeed; }
	/** Cloth rustle when a lean starts */
	UPROPERTY(EditDefaultsOnly, Category = "Sound")
	TObjectPtr<class USoundBase> LeanSound;
	/** Speed of the weapon swap: the montage alone takes 1.7 s */
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float SwapPlayRate = 1.5f;
	UFUNCTION(Netmulticast, Reliable)
	void MulticaseElim(bool bPlayerLeftGame, FVector_NetQuantize Push, bool bHead);
	/** Lets the body fall by physics */
	UPROPERTY(VisibleAnywhere, Category = "Death")
	TObjectPtr<class UDeathFallComponent> DeathFall;
	/** Server: what the last hit does to the body if it was the deadly one, cm/s */
	FVector LastPush = FVector::ZeroVector;
	UPROPERTY()
	class AShooterPlayerState* ShooterPlayerState;
	UPROPERTY(Replicated)
	bool bDisableGameplay = false;
	UFUNCTION(BlueprintImplementableEvent)
	void ShowSnipeScopeWidget(bool bShowScope);

	// Only way C++ should show/hide the scope: calls the Blueprint event only when the state really changes.
	// Telling the Blueprint to hide a scope that was never shown played its zoom animation in reverse, which flashed
	// the sniper scope when aiming after death with any weapon.
	void SetSniperScopeVisible(bool bVisible);
	bool bSniperScopeShown = false;

	UFUNCTION(BlueprintImplementableEvent)
		void ShowHitMarker();

	UFUNCTION(BlueprintImplementableEvent)
		void ShowHeadShotHitMarker();
	/** The local player's shot landed: marker, and the crack of a headshot */
	void NotifyHit(bool bHeadShot, AActor* Victim);
	/** Server: how the last damage was dealt, for the kill feed. Weapon type, or one of the two below */
	static constexpr uint8 CauseGrenade = 200;
	static constexpr uint8 CauseKnife = 201;
	static constexpr uint8 CauseNone = 255;
	bool bLastHitHead = false;
	uint8 LastDamageCause = CauseNone;
	/** The very gun, for the levels: two of them can be of one type (LevelGuns.h) */
	uint8 LastDamageGun = 255;
	/** A foot touched the ground in the animation */
	void PlayFootstep();
	/** A bullet flew close past this player's head (on the player's own machine): the view tightens for a moment.
	 *  Strength 0..1 by how close; Passed = where it went by, in the world */
	void NoteNearMiss(float Strength, const FVector& Passed);
	float GetNearMiss() const { return NearMiss; }
	FVector2D GetNearMissSide() const { return NearMissSide; }
	/** World time of the last shot seen on this machine (minimap) */
	float LastShotTime = -100.f;
	float GetLastShotTime() const { return LastShotTime; }

	UFUNCTION(BlueprintImplementableEvent)
		void ShowKillMarker();
	UFUNCTION(BlueprintImplementableEvent)
		void ShowHitIndicator();   // the old mark, no longer called: HitsFrom is drawn by HUD/HitDirection.cpp
	/** On the machine of the one who was hit */
	TArray<FHitFrom> HitsFrom;

	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
		float Angle;
	bool inFirst = false;


		void ServerShowDamageIndicator(const AController* By, const AActor* DamageCauser, float Damage);


	// NET-005: owner-only, unreliable (only the victim shows the indicator)
	UFUNCTION(Client, Unreliable)
		void ClientShowDamageIndicator(FVector_NetQuantize From, uint8 Damage, bool bBlast);

	UPROPERTY()
		TMap<FName, class UBoxComponent*> HitCollisionBoxies;


	bool bFinishedSwaping = true;

	// Ladder Climbing
	UPROPERTY(BlueprintReadWrite, Category = "Movement")
	bool bIsOnLadder = false;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float LadderClimbSpeed = 220.f;

	// Sprint System
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Sprint")
	float SprintSpeed = 750.f;  // 1.25x walk speed

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Sprint")
	float WalkSpeed = 600.f;

	// Replicated to everyone except the owner (the owner sets it locally in UpdateSprint; the server derives it from the
	// validated sprint move flag).
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Movement|Sprint")
	bool bIsSprinting = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Movement|Sprint")
	float SprintAnimationPlayRate = 2.0f;  // Animation plays 2x faster!

	bool bSprintButtonHeld = false;

	UFUNCTION(BlueprintCallable)
	void SetIsOnLadder(bool bOnLadder);
	/** A bot on the ladder of its path, until the link lets it go */
	bool bLinkClimb = false;
	bool bLinkOver = false;   // stepping over the edge, away from the rungs

	// Sprint functions
	void SprintButtonPressed();
	void SprintButtonReleased();
	void SprintToggleButtonPressed();
	void UpdateSprint();

	// Server only: called by UShooterMovementComponent for each client move. Validates the sprint flag (T-0007),
	// mirrors it into bIsSprinting and returns the value the server should simulate with.
	// bMoveAiming = the aim flag carried by the same move (arrives in order with the sprint flag).
	bool ServerValidateSprintMove(bool bRequested, bool bMoveAiming);

	// Speed source of truth for UShooterMovementComponent::GetMaxSpeed (WalkSpeed / SprintSpeed / Combat AimWalkSpeed)
	float GetGroundMoveSpeed(bool bAim, bool bSprint) const;
	bool IsAimingConst() const;
	// Called by UCombatComponent::SetAiming (local player) to feed the predicted aim move flag
	void SetAimMoveFlag(bool bAim);
	class UShooterMovementComponent* GetShooterMovement() const;
	float GetFallGravityMultiplier() const { return FallGravityMultiplier; }
	float GetFallGravityFullSpeed() const { return FallGravityFullSpeed; }
	bool IsOnLadderState() const { return bIsOnLadder; }
	/** On the rungs, on every machine (other players' soldiers as well) */
	bool IsClimbing() const { return bClimbs; }
	const FLadder& GetLadder() const { return Ladder; }

	// ---- The top of a ladder, players only: up past the edge, in, and down onto the floor. It runs by itself once begun and is part
	// of the predicted move, so the server and the own machine do the same ----
	bool IsClimbingOver() const { return bClimbOver; }
	void BeforeClimbMove(float Push, float DeltaTime);
	void AfterClimbMove();
	/** Where the body goes now. False when it is not on its way over the top */
	bool GetClimbOverVelocity(float DeltaTime, FVector& Wanted) const;
	/** Got onto the ladder from above: up counts again once the key is let go, or whoever ran over the edge to climb down is put straight back */
	bool IsLadderHeldBack() const { return bLadderFromAbove && ClimbAge < 1.2f; }
	/** A jump with the platform within reach. False lower down: there it lets go of the ladder */
	bool JumpOffLadderTop();

	/** Seconds in which nobody can hurt this soldier: from the moment its player is in control, until it shoots or throws. 0 = none.
	 *  Right on every machine */
	float GetSpawnProtectionLeft() const;

	// Sliding (UShooterMovementComponent::CMOVE_Slide). True on every machine (the mode replicates to other clients).
	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSliding() const;

	// ---- Looking the gun over (the pick-up key with nothing to pick up). Only for show: anything else the hands do ends it ----
	/** Where the gun is taken: cm forward, right, up and degrees of pitch, yaw, roll, as the holder sees it. False when nobody is looking at it */
	bool GetInspect(FVector& Move, FVector& Turn, bool bFromOutside = false) const;
	/** The look that is shown (InspectMoves.inl). nullptr: none, or one of the older moves */
	const struct FInspectLook* GetInspectLook() const;
	float GetInspectTime() const { return InspectTime; }
	bool IsInspecting() const { return InspectTime >= 0.f; }
	void StopInspect();
	virtual void OnMovementModeChanged(EMovementMode PrevMovementMode, uint8 PreviousCustomMode = 0) override;

	// Server rejected a sprint request: stop locally (bIsSprinting may not replicate if the server value didn't change)
	UFUNCTION(Client, Reliable)
	void ClientSprintRejected();

	UFUNCTION(BlueprintPure, Category = "Movement|Sprint")
	bool CanSprint() const;
	// CanSprint without the movement-speed check (server-side validation; server speed lags the client's).
	// bCheckCrouch=false on the server: the client's uncrouch (CMC move) can arrive after the reliable sprint RPC.
	// bCheckCombat=false skips aim/reload/grenade (the server judges those with a grace window, see ServerValidateSprintMove).
	bool CanSprintState(bool bCheckCrouch = true, bool bCheckCombat = true) const;
	// Aiming / reloading / throwing: states the server learns by RPC, out of order with the moves.
	bool HasSprintCombatBlock() const;

	UFUNCTION(BlueprintPure, Category = "Movement|Sprint")
	FORCEINLINE bool IsSprinting() const { return bIsSprinting; }

	// Properly play sounds with spatial audio. From, For: only this part of it, seconds (0: to its end)
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PlayCharacterSound(USoundBase* Sound, float VolumeMultiplier = 1.0f, bool bWithMovement = false, float From = 0.f, float For = 0.f, float Pitch = 1.f);

	UFUNCTION(Server, Reliable)
		void ServerLeaveGame();

	// Pause menu RESPAWN: kill yourself (counts as a death, no kill credit) and respawn normally
	UFUNCTION(Server, Reliable)
		void ServerSelfRespawn();
	/** Server: down without a death, a kill or a word about it; the next soldier comes as always. For a change of teams */
	void FallQuietly();

	FOnLeftGame OnLeftGame;


protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

	void UpdateHudHealth();

	void MoveForward(float Value);
	void MoveRight(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	void EquipButtonPressed();
	void EquipButtonReleased();
	/** Plants or defuses if that is possible here and now, also straight out of a run */
	bool TryUseBomb();
	bool bUseHeld = false;
	float NextUseTry = 0.f;
	/** Search and Destroy: planting or defusing while the use key is held */
	UFUNCTION(Server, Reliable)
	void ServerUseBomb(bool bUse);
public:
	bool IsUsingBomb() const { return bUsingBomb; }
	/** On the bomb, or the gun is only just coming back up */
	bool AreHandsBusy() const;
	bool IsUsingGamepadLook() const { return bLookFromPad; }
	/** Recoil: pushes the view (X right, Y up, degrees from the hip). Return: the share that comes back once the shooting stops */
	void KickView(const FVector2D& Kick, float Return, float FireDelay);
	/** How far the recoil alone has turned the view so far (X right, Y up, degrees), without the player's own hand */
	FVector2D GetRecoilMoved() const { return RecoilMoved; }
	/** Server, and the own player ahead of it. Kneels down for it */
	void SetUsingBomb(bool bUse);
	/** The body stands behind the middle of its capsule: with a wall at its back it comes forward instead of going in. After every move, on every machine */
	void KeepBackOffWall(float DeltaTime);
	/** Stairs: the body glides up and down them instead of jumping from step to step */
	void SmoothStairs(float DeltaTime);
	void ShiftBody(float Off);
	/** The eyes for a shot: they go along when leaning */
	FVector GetShotEye() const;
	/** How far forward the body is because of a wall behind it, in cm */
	float GetWallShift() const { return WallShift; }
protected:
	/** From the root of the body to its back and heels, in cm */
	UPROPERTY(EditAnywhere, Category = "Movement") float BackDepth = 30.f;
	/** Crouched it sits further back */
	UPROPERTY(EditAnywhere, Category = "Movement") float CrouchedBackDepth = 40.f;
	float WallShift = 0.f;
	float WallShiftYaw = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_UsingBomb)
	bool bUsingBomb = false;
	bool bKneltForBomb = false;
	float BombEye = 0.f;
	/** Stairs: how far the eyes are still behind the body after a step, and where the body stood last picture */
	float StepEye = 0.f;
	/** How fast the eyes catch up after a stair step: higher is snappier */
	UPROPERTY(EditAnywhere, Category = "Camera") float StepEyeSpeed = 13.f;
public:
	/** Cm the first-person eye keeps from anything solid */
	static float EyeRoom;
protected:
	double StepEyeLastZ = 0.0;
	bool bStepEyeCrouched = false;
	float StairOff = 0.f, StairAim = 0.f, StairTime = 0.f;   // how much higher the body is shown, where that goes to, how long the last step counts
	double StairBase = 0.0, StairFeet = 0.0, StairSeen = 0.0;
	bool bStairGround = false;
	float LookAtBombUntil = 0.f;   // the view goes down to it at the start
	float HandsFreeAt = 0.f;
	FLadder Ladder;
	bool bClimbs = false;
	float ClimbEye = 0.f;
	UPROPERTY(EditAnywhere, Category = "Movement")
	float ClimbEyeBack = -4.f;
	UPROPERTY(EditAnywhere, Category = "Movement")
	float ClimbEyeUp = 14.f;
	FVector ClimbOut = FVector::ZeroVector;
	void UpdateClimb();
	bool bClimbOver = false;
	float ClimbOverTime = 0.f;
	float ClimbAge = 0.f;
	bool bLadderFromAbove = false;
	bool StartClimbOver();
	void EndClimbOver();
	float GetFeetZ() const;
	/** Both hands are needed: the gun goes on the back, a pistol out of sight */
	void StowWeapon(bool bStow);
	TWeakObjectPtr<class AWeapon> Stowed, StowedBack;
	float ElimedAt = 0.f;
	UFUNCTION()
	void OnRep_UsingBomb();
	void StopUsingBomb();
	void CrouchButtonPressed();
	void CrouchHoldPressed();
	void CrouchHoldReleased();
	void AimButtonPressed();
	void AimButtonReleased();
	void FireButtonPressed();
	void FireButtonReleased();
	// Sprint-to-fire: fire pressed while sprinting cancels the sprint and shoots once the weapon is raised
	void SprintOutFire();
	FTimerHandle SprintOutFireTimer;
	bool bFireHeld = false;
	UPROPERTY(EditAnywhere, Category = "Movement")
	float SprintOutFireDelay = 0.15f;
	void ReloadButtonPressed();
	void KnifeButtonPressed();
	/** True if the knife was out: then this press was about it, and the gun is on its way */
	bool PutKnifeAway(EKnifeThen Then);
	void SwapToPrimaryWeapon();
	void SwapToSecondaryWeapon();
	void CalculateYO_Ptich();
	void AimOffset(float DeltaTime);
	void ChangeFOV();
	void FireModeButtonPressed();
	void LaserButtonPressed();

	// First-person body visibility
	void SetFirstPersonBodyVisibility(bool bFirstPerson);
	/** The rocket in the left hand while the launcher is loaded, as everybody else sees it */
	void UpdateReloadRound();
public:
	/** How far the launcher is loaded, 0..1; below 0 when it is not being loaded */
	float GetRocketLoad() const;
	/** Where the rocket is on its way in, in the gun's axes (X left, Y barrel, Z up): from the hand to the tip of the tube, then down the tube */
	static FTransform GetRocketWay(float Load, const FTransform& InHand);
	/** The rocket as the hand brings it from the pouch, from where the fist is (gun's axes) */
	static FTransform GetRocketInFist(const FVector& Fist);
	/** And where the fist goes with it (gun's axes); Share: how much of that the hand follows */
	static FVector GetRocketFist(float Load, const FTransform& InHand, float& Share);
	/** Seen from outside: where the left fist goes while loading the launcher (gun's axes). False when the clip moves it alone */
	bool GetLoadingFist(FVector& Fist, float& Share) const;
	/** Where the player looks, also while the picture comes from another camera (respawn dive) */
	virtual FRotator GetBaseAimRotation() const override;
private:

	/** Leaning round a corner: -1 left, 0, 1 right. Held by the player */
	UPROPERTY(Replicated)
	int8 LeanWish = 0;
	/** How far the body is leaned now, -1 to 1 */
	float LeanAlpha = 0.f;
	float LeanSpeed = 0.f;   // per second
	bool bLeanLeftHeld = false;
	bool bLeanRightHeld = false;
	UFUNCTION(Server, Reliable)
	void ServerSetLean(int8 NewLean);
	void SetLean(int8 NewLean);
	float InspectTime = -1.f;
	float InspectSize = 1.f;
	bool bInspectOver = false;   // rolled over with the muzzle forward, not turned to the left
	TWeakObjectPtr<class AWeapon> InspectGun;
	bool CanInspect() const;
	void UpdateInspect(float DeltaTime);
	/** The left hand goes where a folded magnifier hangs: it pushes it up on its way and back when it is done */
	void UpdateMagnifier();
	TWeakObjectPtr<class AWeapon> MagnifierGun;
	void StartInspect(bool bOver);
	UFUNCTION(Server, Reliable)
	void ServerInspect(bool bOver);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastInspect(bool bOver);
	void LeanPressed(int8 Side);
	void LeanReleased(int8 Side);
	void LeanLeftPressed() { LeanPressed(-1); }
	void LeanLeftReleased() { LeanReleased(-1); }
	void LeanRightPressed() { LeanPressed(1); }
	void LeanRightReleased() { LeanReleased(1); }
	bool bLeanClicked = false;
	/** The side the lean sound last played for; it plays only when a lean really starts */
	int8 LeanHeard = 0;
	void UpdateLean(float DeltaTime);
	void UpdateRecoil(float DeltaTime);
	FVector2D RecoilWaiting = FVector2D::ZeroVector;   // still to come
	FVector2D RecoilToReturn = FVector2D::ZeroVector;  // what the view gives back
	FVector2D RecoilMoved = FVector2D::ZeroVector;     // the sum of all of it
	float RecoilRestAt = 0.f;
	FRotator ViewAfterRecoil = FRotator::ZeroRotator;
	float CachedAimSensitivity = 1.f;      // mouse
	float CachedPadAimSensitivity = 1.f;
	float CachedPadSensitivity = 1.f;
	/** On top of the aiming sensitivity while looking through 2x to 4x, 5x to 8x, more */
	float CachedScopeSensitivity[3] = { 1.f, 1.f, 1.f };
	float CachedPadScopeSensitivity[3] = { 1.f, 1.f, 1.f };
public:
	static constexpr const TCHAR* ScopeSensitivityKeys[3] = { TEXT("ScopeSensitivityLow"), TEXT("ScopeSensitivityMid"), TEXT("ScopeSensitivityHigh") };
private:
	bool bInvertMouseY = false;
	bool bInvertPadY = false;
	bool bSwapSticks = false;
	bool bLookFromPad = false;
	bool bUsingGamepad = false;
	FAimAssist AimAssist;
	float ScaleLook(float Value, const struct FKey& Stick, const struct FKey& SwappedStick);
	bool bScopePulledIn = false;
	/** Over the shoulder with a magnifying sight on a rifle made for a scope: the eye goes to it, as it does to the scope. True once the camera is there */
	bool bEyeAtSight = false;
	bool WantsEyeAtSight() const;
	UPROPERTY(Transient)
	TObjectPtr<class UStaticMeshComponent> ReloadRound;
	FTransform RocketInHand = FTransform::Identity;

	void SimProxiesTurn(float DeltaTime);
	void UpdateSeenAim(float DeltaTime);
public:
	/** Where this character aims: the exact view for its own player, a smoothed one for everybody who watches it. */
	FRotator GetSeenAimRotation() const;
	/** The line it aims along, as everybody else sees it: from the eye, or from the camera over the shoulder */
	void GetSeenAimLine(FVector& Start, FVector& Way) const;
	/** Aims from over the shoulder. Its player tells the others: taken from the eye, that line passes a metre beside what he aims at */
	UPROPERTY(Replicated)
	bool bShoulderView = false;
	UFUNCTION(Server, Reliable)
	void ServerSetShoulderView(bool bNew);
	void ShareView();
protected:
	void GernadeButtonPressed();
	void GernadeButtonReleased();
	void SmokeGernadeButtonPressed();
	void SmokeGernadeButtonReleased();
	void SwapTacticalPressed();
	void DropOrDestroyWeapon(AWeapon* Weapon);
public:
	void DropOrDestroyWeapons();
protected:


	UFUNCTION()
	void RecieveDamage(AActor*  DamagedActor, float Damage, const UDamageType* DamageType, class AController* InstigatorController, AActor* DamageCauser);
	virtual void Jump() override;
	/** Jumping is allowed while climbing: it lets go of the ladder (movement mode change drops the ladder state) */
	virtual bool CanJumpInternal_Implementation() const override;
	virtual void CheckJumpInput(float DeltaTime) override;
	UPROPERTY(EditAnywhere, Category = "Combat")
	class UAnimMontage* FireMontage;
	UPROPERTY(EditAnywhere, Category = "Combat")
		UAnimMontage* ReloadMontage;
	UPROPERTY(EditAnywhere, Category = "Combat")
		UAnimMontage* HitReactMontage;
	UPROPERTY(EditAnywhere, Category = "Combat")
		UAnimMontage* ElimMontage;

	// Full-body pose looped while sliding, played on the AnimBP slot below (every client plays it locally)
	UPROPERTY(EditAnywhere, Category = "Movement")
		class UAnimSequenceBase* SlideAnimation;
	UPROPERTY(EditAnywhere, Category = "Movement")
		FName SlideSlotName = FName(TEXT("DefaultSlot"));

	// Movement sounds for clips that have no sound notifies (the sprint run and the slide).
	// Sprint footsteps are distance based, so faster running gives faster steps.
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		class USoundBase* SprintFootstepSound;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		float SprintStepDistance = 175.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		float SprintFootstepVolume = 0.3f;   // the jog footstep cues play at 0.2-0.3
	// Gear moving on the body, one hit per step: soft while walking, fuller while sprinting. Empty = silent.
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		TArray<TObjectPtr<USoundBase>> GearWalkSounds;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		TArray<TObjectPtr<USoundBase>> GearRunSounds;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		float GearVolume = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		USoundBase* SlideStartSound;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		USoundBase* SlideEndSound;
	// Gravel scrape played for the length of the slide. It follows the slide's speed and is
	// faded out the moment the slide ends early (jump, crouch released, hitting a wall).
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		USoundBase* SlideScrapeSound;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		float SlideScrapeVolume = 1.f;
	UPROPERTY(EditAnywhere, Category = "Movement|Sound")
		float SlideScrapeFadeOut = 0.12f;
	UPROPERTY(Transient)
		class UAudioComponent* SlideScrapeAudio;
	float SlideLevel = 1.f;   // its volume at full speed
	float SprintStepAccum = 0.f;

	// Slide effects (animation + sounds) run once per slide on every machine. Remote copies get them from the
	// replicated movement mode and, as a backup, from this flag the server keeps in sync.
	UPROPERTY(ReplicatedUsing = OnRep_SlideFx)
		bool bSlideFx = false;
	UFUNCTION()
		void OnRep_SlideFx();
	bool bSlideFxActive = false;
	void StartSlideEffects();
	void StopSlideEffects();

	// Falling gets heavier the longer you drop (extra gravity while moving down), like real free fall
	UPROPERTY(EditAnywhere, Category = "Movement")
		float FallGravityMultiplier = 1.6f;
	UPROPERTY(EditAnywhere, Category = "Movement")
		float FallGravityRampTime = 0.5f;   // seconds of falling to reach the full multiplier
	// Downward speed at which the full multiplier applies (UShooterMovementComponent::GetGravityZ)
	UPROPERTY(EditAnywhere, Category = "Movement")
		float FallGravityFullSpeed = 700.f;

	// Ladder state is set by overlap events on the server and on the owning client separately. If either misses
	// the exit, the player kept zero gravity and W flew them upward: drop the state when no ladder is overlapped.
	void ValidateLadderState(float DeltaTime);
	float LadderLostTime = 0.f;
	float LadderCheckAccum = 0.f;
	static constexpr float SpawnProtection = 3.f;
	static constexpr float SpawnDiveMost = 4.5f;    // the server waits no longer than this for a player still diving down
	/** Server time. 0: none, or used up */
	UPROPERTY(Replicated)
	float ProtectedUntil = 0.f;
	bool bTookControl = false;
	bool bCameFromAbove = false;
	/** The dive is over: the player sees and steers the soldier */
	UFUNCTION(Server, Reliable)
	void ServerTookControl();
	void UpdateSpawnProtection();
	bool HasSpentProtection() const;
	float SpawnedAtTime = 0.f;   // world time this pawn began play (self-respawn cooldown)
	// Actors overlapping us when the climb started (a ladder or the watchtower's ladder volume). Empty when a bot's
	// nav link started it, which skips the check.
	TArray<TWeakObjectPtr<AActor>> LadderSources;
	// Where the climb started: drifting away sideways (onto the tower platform, strafing off) ends the climb
	FVector LadderEnterLocation = FVector::ZeroVector;
	// Playtest diagnostics for the ladder float bug (LogLadder lines in the game log)
	float LadderLogAccum = 0.f;
	float LadderReentryBlockedUntil = 0.f;
	float RisingTime = 0.f;
	/** Off the ladder, movement must use the class defaults again (gravity, flying values); logs and repairs if not */
	void CheckMovementSanity(float DeltaTime);
	void TryStepOverSmallLip(float DeltaTime);
	void UpdateLyraGrip(float DeltaTime);
	float LyraGripAlpha = 0.f;
	FTransform GripNow = FTransform::Identity;   // of the gun on RightHandSocket
public:
	/** Puts the gun in the right hand, or where that hand would carry it while it works the bolt */
	void SeatGun();
	/** The carried gun in the space of hand_r. False when it is not in the right hand */
	bool GetGunOnHand(const AWeapon* Gun, FTransform& OnHand) const;
	// Lyra animation set: the rifle grip in Lyra poses is rotated vs the old anims, so the weapon gets this extra
	// offset on top of RightHandSocket while a Lyra pose is playing (faded out during the old montages)
	UPROPERTY(EditAnywhere, Category = "Animation|Lyra")
	bool bUseLyraGrip = false;
	UPROPERTY(EditAnywhere, Category = "Animation|Lyra")
	FTransform LyraGripCorrection = FTransform(FRotator(-6.2f, -7.2f, 15.6f));
	bool UsesLyraGrip() const { return bUseLyraGrip; }
	float GetLyraGripAlpha() const { return bUseLyraGrip ? LyraGripAlpha : 0.f; }
private:
	float LipStuckTime = 0.f;

	// Mouse wheel cycles weapons
	void WheelSwapWeapon();
	float LastWheelSwapTime = -10.f;

	// Set on the server just before Health changes from environmental damage (falls), so no hurt feedback plays
	UPROPERTY(Replicated)
		bool bLastDamageEnvironmental = false;
	void UpdateSprintFootsteps(float DeltaTime);
	double LastStepTime = -10.0;
	/** Clothes, webbing and a little metal, one hit per step */
	/** Straps, pouches and the gun, with each foot */
	void PlayGear();
	/** Whoever stands still makes no running sounds: what is left of the last step fades at once */
	void UpdateGearSounds();
	bool IsStandingStill() const;
	TArray<TWeakObjectPtr<class UAudioComponent>> MoveSounds;
	int32 LastRattle = -1;
	int32 LastGearSound = -1;
	/** A short cry when hit, another at death */
	void CryOut(bool bDying);
	double CriedAt = -10.;
	UPROPERTY(EditAnywhere, Category = "Combat")
		UAnimMontage* ThrowGrenadeMontage;
	UPROPERTY(EditAnywhere, Category = "Combat")
		UAnimMontage* SwapMontage;
	//Poll Fore any Relavent classes and intialize the hud
	void PollInit();
	void RotateInPlace(float DeltaTime);
	float DeltaTimeFov = 0.f;

	void UpdateHudAmmo();

	//HitBoxes used for server side rewind
	UPROPERTY(EditAnywhere)
		class UBoxComponent* head;
	UPROPERTY(EditAnywhere)
		UBoxComponent* pelvis;
	UPROPERTY(EditAnywhere)
		UBoxComponent* spine_02;
	UPROPERTY(EditAnywhere)
		UBoxComponent* spine_03;
	UPROPERTY(EditAnywhere)
		UBoxComponent* upperarm_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* upperarm_r;
	UPROPERTY(EditAnywhere)
		UBoxComponent* lowerarm_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* lowerarm_r;
	UPROPERTY(EditAnywhere)
		UBoxComponent* hand_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* hand_r;
	UPROPERTY(EditAnywhere)
		UBoxComponent* thigh_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* thigh_r;
	UPROPERTY(EditAnywhere)
		UBoxComponent* calf_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* calf_r;
	UPROPERTY(EditAnywhere)
		UBoxComponent* foot_l;
	UPROPERTY(EditAnywhere)
		UBoxComponent* foot_r;
private:

	bool IntializedHud = false;

	UPROPERTY(VisibleAnywhere, Category = Camera)
		class USpringArmComponent* CameraBoom;

	UPROPERTY(VisibleAnywhere, Category = Camera)
		class UCameraComponent* FollowCamera;

	UPROPERTY(EditAnywhere,  BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	class UWidgetComponent* OverheadWidget;

	UPROPERTY(ReplicatedUsing = OnRep_OverlappingWeapon)
		class AWeapon* OverlappingWeapon;
	UFUNCTION()
	void OnRep_OverlappingWeapon(AWeapon* LastWeapon);

	//Shooter Components
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	class UCombatComponent* Combat;

	UPROPERTY(VisibleAnywhere) class UBuffComponent* Buff;
	UPROPERTY(VisibleAnywhere) class ULagCompensationComponent* LagCompensation;
	UFUNCTION(Server, Reliable)
	void ServerEquipButtonPressed();

	float AO_Yaw;
	float AO_Pitch;
	float InterpAO_Yaw;
	FRotator StartingAimRotation;
	ETurningInPlace TurningInPlace;
	void TurnInPlace(float DeltaTime);
	void HideCameraWhenCharacterClose();

	// Change-driven visibility cache (PERF-002)
	uint8 LastCameraVisibilityMode = 255;
	UPROPERTY()
	TObjectPtr<AWeapon> LastVisibilityEquippedWeapon;
	UPROPERTY()
	TObjectPtr<AWeapon> LastVisibilitySecondaryWeapon;
	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> ExtraSkelComps;
	bool bExtraSkelCompsCached = false;
	// Snapshot of the visibility flags this function last applied; other code (e.g. weapon swap) may overwrite them,
	// in which case we re-apply even though mode/weapons are unchanged.
	uint8 LastAppliedVisBits = 0;
	uint8 ComputeVisibilityBits() const;

	float SprintRetryBlockedUntil = 0.f;
	float LastSprintRejectNotifyTime = -100.f;
	// Server: when the current aim/reload/grenade block on sprint started (-1 = not blocked)
	float SprintCombatBlockStart = -1.f;

	// Ladder: movement values cached on enter, restored on exit (BUG-048)
	bool bLadderValuesCached = false;
	float CachedMaxAcceleration = 0.f;
	float CachedBrakingDecelerationFlying = 0.f;
	float CachedMaxFlySpeed = 0.f;
	float CachedGravityScale = 1.f;

	// Gamepad look rate per second at full stick before the axis scale (BUG-081); mouse input is unscaled
	UPROPERTY(EditAnywhere, Category = "Input")
	// Multiplied by the axis scale (2.5 with bEnableLegacyInputScales) → 36 ≈ 90 deg/s at full stick
	float GamepadLookRate = 36.f;

	// Cached mouse sensitivity (PERF-001)
	float CachedMouseSensitivity = 1.f;

	UPROPERTY(EditAnywhere)
	float CameraThreshold = 150.f;
	bool bRotateRootBone;
	/** Degrees per second from which another player standing still plays the turning steps. */
	UPROPERTY(EditAnywhere, Category = "Movement")
	float ProxyTurnThreshold = 35.f;
	float ProxyYaw = 0.f;
	float ProxyTurnRate = 0.f;
	float ProxyTurnHold = 0.f;
	FRotator SeenAim = FRotator::ZeroRotator;
	bool bSeenAimValid = false;

	float CalculateSpeed() const;


	//Player Health
	UPROPERTY(EditAnywhere, Category  = "PlayerStats")
	float MaxHealth = 100.f;

	UPROPERTY(ReplicatedUsing = OnRep_Health,VisibleAnywhere, Category = "PlayerStats")	
	float Health = 100.f;

	UFUNCTION()
	void OnRep_Health(float LastHealth);

	// Health Regeneration
	UPROPERTY(EditAnywhere, Category = "PlayerStats")
	float HealthRegenRate = 25.f; // HP per second — ~4s for full heal (Apex/Titanfall standard)

	UPROPERTY(EditAnywhere, Category = "PlayerStats")
	float HealthRegenDelay = 1.5f; // Seconds after last damage before regen begins

	float TimeSinceLastDamage = 0.f;
	bool bIsRegeneratingHealth = false;

	// PERF-012: regen runs in fixed steps on a timer (started on damage, stops at full health)
	void RegenerateHealth();
	FTimerHandle HealthRegenTimer;
	static constexpr float HealthRegenStep = 0.2f;

	UPROPERTY()
	class AShooterPlayerController* PlayerController;

	bool bElimed = false;

	FTimerHandle ElimTimer;

	UPROPERTY(EditDefaultsOnly)
	float ElimDelay = 3.f;

	void ElimTimerFinished();

	bool bLeftGame = false;

	bool Changefov = false;
	/** The own player's view, for as long as the game runs: whoever plays in first person comes back in first person */
	static bool bPrefersFirstPerson;
	bool bViewGiven = false;


	//Desolve Effect
	UPROPERTY(VisibleAnywhere)
	UTimelineComponent* DesolveTimeline;
	FOnTimelineFloat DisolveTrack;
	UPROPERTY(EditAnywhere)
	UCurveFloat* DesolveCurve;
	UFUNCTION()
	void UpdateDesolveMaterial(float DesolveValue);
	void StartDesolve();

	UPROPERTY(VisibleAnywhere, Category = "Elim") //Dynamic instance that we can change at runtime
	UMaterialInstanceDynamic* DynamicDesolveMaterialInstance;
	UPROPERTY(VisibleAnywhere, Category = "Elim")// Material instance set on the blueprint	used with the dynamic material instance
	UMaterialInstance* DesolveMaterialInstance;

	//Team Colors
	UPROPERTY(EditAnywhere, Category = "Elim")
		UMaterialInstance* GreenMaterial;

	UPROPERTY(EditAnywhere, Category = "Elim")
		UMaterialInstance* GreyMaterial;

	UPROPERTY(EditAnywhere, Category = "Elim")
		UMaterialInstance* TeamDesolveMaterialInstance;

	// Each team's own people (same skeleton); every player gets one of them, the same on all screens. Empty: the normal
	// body in the team's color, which is also what a match without teams uses
	UPROPERTY(EditDefaultsOnly, Category = "Team Skins")
	TArray<FTeamLook> GreenTeamLooks;
	UPROPERTY(EditDefaultsOnly, Category = "Team Skins")
	TArray<FTeamLook> GreyTeamLooks;
	ETeam LookTeam = ETeam::ET_MAX;

	//ElimBot
	UPROPERTY(EditAnywhere, Category = "Elim")
	UParticleSystem* ElimBotEffect;

	UPROPERTY(VisibleAnywhere, Category = "Elim")
	UParticleSystemComponent* ElimBotComponent;

	UPROPERTY(EditAnywhere, Category = "Elim")
		class USoundCue* ElimBotSoundSpawn;

	UPROPERTY(VisibleAnywhere)
		UStaticMeshComponent* MaskMesh;

	//Gernade
	UPROPERTY(VisibleAnywhere)
	UStaticMeshComponent* AttachedGernade;

	//Default Weapon
	UPROPERTY(EditAnywhere)
		TSubclassOf<AWeapon> DefaultWeaponClass;
	/** The pistol of the attacking side, and of everybody when there are no sides */
	UPROPERTY(EditAnywhere)
		TSubclassOf<AWeapon> AttackerWeaponClass;

	UPROPERTY()
		class AShooterGameMode* GameMode;

	void SetSpawnPoint();
	void OnPlayerStateIntialized();


public:
	/** Re-reads MouseSensitivity from GameUserSettings.ini into the cached value. */
	void RefreshMouseSensitivity();
	/** Look speed while aiming, against the hip */
	float GetAimLookScale() const;
	void SpawnDefaultWeapon();
	TSubclassOf<AWeapon> GetSidePistol();
	/** Server: gives the pistol of the side the player is on, once that is known or has changed */
	void CheckSidePistol();
	virtual void PossessedBy(AController* NewController) override;
	void SetOverlappingWeapon(AWeapon* Weapon);
	FORCEINLINE AWeapon* GetOverlappingWeapon() const { return OverlappingWeapon; }
	bool IsWeaponEquipped();
	bool IsAiming();
	void PlayGernadeMontage();
	FORCEINLINE AShooterCharacter* GetCharacter() { return this; }
	FORCEINLINE float GetAO_Yaw() { return AO_Yaw; }
	FORCEINLINE float GetAO_Pitch() { return AO_Pitch; }
	AWeapon* GetEqiuppedWeapon();
	FORCEINLINE ETurningInPlace GetTurningInPlace() const { return TurningInPlace; }
	FORCEINLINE UCameraComponent* GetFollowCamera() const { return FollowCamera; }
	FVector GetHitTarget() const;
	FORCEINLINE bool ShouldRotateRootBone() const { return bRotateRootBone; }
	FORCEINLINE bool IsElimed() const { return bElimed; }
	FORCEINLINE class UCombatComponent* GetCombat() const { return Combat; }
	FORCEINLINE float getHealth() const { return Health; }
	FORCEINLINE float getMaxHealth() const { return MaxHealth; }
	ECombatState GetCombatState() const;

	// Blueprint-safe Combat component getter
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Combat")
	FORCEINLINE UCombatComponent* GetCombatComponent() const { return Combat; }

	// Legacy C++ getter (kept for compatibility)
	FORCEINLINE UCombatComponent* getCombatComponent() const { return Combat; }

	FORCEINLINE bool getDisabledGameplay() const { return bDisableGameplay; }
	/** Nothing goes in the hands. Held in place before a round of Search and Destroy they are free: another gun, the knife, a look at it, or laying the gun down. Only no shot, no cut, no grenade */
	bool AreHandsLocked() const;
	FORCEINLINE UAnimMontage* GetReloadMontage() const { return ReloadMontage; }
	FORCEINLINE UAnimMontage* GetSwapMontage() const { return SwapMontage; }
	/** How far the machine gun's reload is, 0..1; below 0 when there is none */
	float GetOwnReload() const;
	/** Seconds into the shared reload clip of the gun in hand, -1 while it is not playing */
	float GetReloadTime() const;
#if !UE_BUILD_SHIPPING
	static float HeldLoad;   // holds a gun's own reload, or the rocket's, at this share: for looking at it
	static float HeldInspect;   // the same with a look over the gun, in seconds
#endif
	FORCEINLINE UStaticMeshComponent* GetAttachedGernade() const { return AttachedGernade; }
	FORCEINLINE ULagCompensationComponent* GetLagCompansationComponent() const { return LagCompensation; }
	void SetHoldingTheFlag(bool bHolding);
	bool IsHoldingTheFlag() const;
	ETeam GetTeam();
	bool IsLocallyReloading();

	// ---- Bot brain hooks (T-0023). Server only, bots only; players use the input handlers. ----
	// Holds / releases the sprint button (UpdateSprint still applies the normal rules)
	void SetBotSprint(bool bSprint);
	// Raises / lowers the sights through the normal aim path (speed, spread and pose follow)
	void SetBotAiming(bool bAim);
	// Equipped weapon state for decisions. False when no weapon is equipped.
	bool GetBotWeaponStatus(int32& OutMagAmmo, int32& OutMagCapacity, int32& OutCarried, bool& bOutAutomatic, bool& bOutSecondaryUsable) const;
	// Swaps primary and secondary through the normal swap path (no-op when not allowed)
	void BotSwapWeapon();
	// Picks up the weapon the bot's pickup sphere overlaps through the same CombatComponent::EquipWeapon path players use.
	// Expected (optional) must be that weapon. Server only, bots only. False when nothing was equipped.
	bool BotEquipOverlappingWeapon(const class AWeapon* Expected);
	// Loadout summary for pickup / weapon-choice decisions (T-0025)
	bool GetBotLoadout(EWeaponType& OutPrimary, bool& bOutHasSecondary, EWeaponType& OutSecondary, int32& OutSecondaryRounds, int32& OutFrags, int32& OutSmokes) const;
private:
	float NearMiss = 0.f;            // eased back to 0
	FVector2D NearMissSide = FVector2D::ZeroVector;   // screen direction it went by (x right, y down)
	UPROPERTY(Transient)
	TObjectPtr<class UPostProcessComponent> NearMissLook;
	void UpdateNearMiss(float DeltaTime);
};
