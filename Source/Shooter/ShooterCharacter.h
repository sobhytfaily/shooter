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
#include "ShooterCharacter.generated.h"


DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnLeftGame);


UCLASS()
class SHOOTER_API AShooterCharacter : public ACharacter, public	IInteractWithCrosshairInterface
{
	GENERATED_BODY()

public:
	AShooterCharacter(const FObjectInitializer& ObjectInitializer);
	virtual void Tick(float DeltaTime) override;
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PostInitializeComponents() override;
	virtual void Landed(const FHitResult& Hit) override;

	// Fall damage tunables
	UPROPERTY(EditDefaultsOnly, Category = "FallDamage")
	float FallDamageMinHeight = 350.f;   // Falls shorter than this deal no damage

	UPROPERTY(EditDefaultsOnly, Category = "FallDamage")
	float FallDamageLethalHeight = 1000.f; // Falls of this height (or more) are lethal
	void PlayFireMontage(bool bAiming);
	void PlayReloadMontage();
	void PlayHitReactMontage();
	void PlayElimMontage();
	void PlaySwapMontage();
	void AccelerateGrenadeMontage(float PlayRate);
	void PauseGrenadeMontage();
	bool ResumeGrenadeMontage(float PlayRate); // returns false if the montage isn't active
	bool StopGrenadeMontage(float BlendOutTime = 0.15f); // returns true if the montage was playing
	void Elim(bool bPlayerLeftGame);

	void SetTeamColor(ETeam Team);
	virtual void Destroyed() override;
	virtual void CalcCamera(float DeltaTime, struct FMinimalViewInfo& OutResult) override;

	/** Arms-only version of the character mesh (same skeleton), shown in first person. Empty = show the whole body like before. */
	UPROPERTY(EditAnywhere, Category = "First Person")
	TObjectPtr<class USkeletalMesh> FirstPersonArmsMesh;
	UPROPERTY(VisibleAnywhere, Category = "First Person")
	TObjectPtr<class UFirstPersonRigComponent> FirstPersonRig;
	/** In first person and not on the way back to third person */
	bool IsInFirstPersonView() const { return inFirst && !Changefov; }
	bool IsScoped() const;
	/** Reload, grenade throw, weapon swap or elimination is playing on the arms */
	bool IsPlayingHandsAction() const;
	bool IsPlayingSwap() const;
	/** Speed of the weapon swap: the montage alone takes 1.7 s */
	UPROPERTY(EditDefaultsOnly, Category = "Combat")
	float SwapPlayRate = 1.5f;
	UFUNCTION(Netmulticast, Reliable)
	void MulticaseElim(bool bPlayerLeftGame);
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

	UFUNCTION(BlueprintImplementableEvent)
		void ShowKillMarker();
	UFUNCTION(BlueprintImplementableEvent)
		void ShowHitIndicator();

	UPROPERTY(BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
		float Angle;
	bool inFirst = false;


		void ServerShowDamageIndicator(AActor* DamagedActor, AActor* DamageCauser);


	// NET-005: owner-only, unreliable (only the victim shows the indicator)
	UFUNCTION(Client, Unreliable)
		void ClientShowDamageIndicator(FVector_NetQuantize CauserLocation);

	UPROPERTY()
		TMap<FName, class UBoxComponent*> HitCollisionBoxies;


	bool bFinishedSwaping = true;

	// Ladder Climbing
	UPROPERTY(BlueprintReadWrite, Category = "Movement")
	bool bIsOnLadder = false;

	UPROPERTY(EditAnywhere, Category = "Movement")
	float LadderClimbSpeed = 300.f;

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

	// Sliding (UShooterMovementComponent::CMOVE_Slide). True on every machine (the mode replicates to other clients).
	UFUNCTION(BlueprintPure, Category = "Movement")
	bool IsSliding() const;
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

	// Properly play sounds with spatial audio
	UFUNCTION(BlueprintCallable, Category = "Audio")
	void PlayCharacterSound(USoundBase* Sound, float VolumeMultiplier = 1.0f);

	UFUNCTION(Server, Reliable)
		void ServerLeaveGame();

	// Pause menu RESPAWN: kill yourself (counts as a death, no kill credit) and respawn normally
	UFUNCTION(Server, Reliable)
		void ServerSelfRespawn();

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
	void SwapToPrimaryWeapon();
	void SwapToSecondaryWeapon();
	void CalculateYO_Ptich();
	void AimOffset(float DeltaTime);
	void ChangeFOV();

	// First-person body visibility
	void SetFirstPersonBodyVisibility(bool bFirstPerson);

	void SimProxiesTurn(float DeltaTime);
	void UpdateSeenAim(float DeltaTime);
public:
	/** Where this character aims: the exact view for its own player, a smoothed one for everybody who watches it. */
	FRotator GetSeenAimRotation() const;
protected:
	void GernadeButtonPressed();
	void GernadeButtonReleased();
	void SmokeGernadeButtonPressed();
	void SmokeGernadeButtonReleased();
	void DropOrDestroyWeapon(AWeapon* Weapon);
	void DropOrDestroyWeapons();


	UFUNCTION()
	void RecieveDamage(AActor*  DamagedActor, float Damage, const UDamageType* DamageType, class AController* InstigatorController, AActor* DamageCauser);
	virtual void Jump() override;
	/** Jumping is allowed while climbing: it lets go of the ladder (movement mode change drops the ladder state) */
	virtual bool CanJumpInternal_Implementation() const override;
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
		USoundBase* SlideImpactSound;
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
public:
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
	/** Clothes, webbing and a little metal, one hit per step */
	void UpdateGearSounds(float DeltaTime);
	float GearStepAccum = 0.f;
	int32 LastGearSound = -1;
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

	//ElimBot
	UPROPERTY(EditAnywhere, Category = "Elim")
	UParticleSystem* ElimBotEffect;

	UPROPERTY(VisibleAnywhere, Category = "Elim")
	UParticleSystemComponent* ElimBotComponent;

	UPROPERTY(EditAnywhere, Category = "Elim")
	class USoundCue* ElimBotSound;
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

	UPROPERTY()
		class AShooterGameMode* GameMode;

	void SetSpawnPoint();
	void OnPlayerStateIntialized();


public:
	/** Re-reads MouseSensitivity from GameUserSettings.ini into the cached value. */
	void RefreshMouseSensitivity();
	void SpawnDefaultWeapon();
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
	FORCEINLINE UAnimMontage* GetReloadMontage() const { return ReloadMontage; }
	FORCEINLINE UStaticMeshComponent* GetAttachedGernade() const { return AttachedGernade; }
	FORCEINLINE ULagCompensationComponent* GetLagCompansationComponent() const { return LagCompensation; }
	void SetHoldingTheFlag(bool bHolding);
	bool IsHoldingTheFlag() const;
	ETeam GetTeam();
	bool IsLocallyReloading();

	// ---- Bot brain hooks (T-0023). Server only, bots only; players use the input handlers. ----
	// Holds / releases the sprint button (UpdateSprint still applies the normal rules)
	void SetBotSprint(bool bSprint);
	// Equipped weapon state for decisions. False when no weapon is equipped.
	bool GetBotWeaponStatus(int32& OutMagAmmo, int32& OutMagCapacity, int32& OutCarried, bool& bOutAutomatic, bool& bOutSecondaryUsable) const;
	// Swaps primary and secondary through the normal swap path (no-op when not allowed)
	void BotSwapWeapon();
	// Picks up the weapon the bot's pickup sphere overlaps through the same CombatComponent::EquipWeapon path players use.
	// Expected (optional) must be that weapon. Server only, bots only. False when nothing was equipped.
	bool BotEquipOverlappingWeapon(const class AWeapon* Expected);
	// Loadout summary for pickup / weapon-choice decisions (T-0025)
	bool GetBotLoadout(EWeaponType& OutPrimary, bool& bOutHasSecondary, EWeaponType& OutSecondary, int32& OutSecondaryRounds, int32& OutFrags, int32& OutSmokes) const;
};
