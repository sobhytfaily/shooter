// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Shooter/ShooterHud.h"
#include "Shooter/Weapon/WeaponTypes.h"
#include "Shooter/CombatState.h"
#include "CombatComponent.generated.h"


UCLASS( ClassGroup=(Custom), meta=(BlueprintSpawnableComponent) )
class SHOOTER_API UCombatComponent : public UActorComponent
{
	GENERATED_BODY()

public:	

	UCombatComponent();
	friend struct FPhotoHands;   // Dev/PhotoSet.cpp
	friend class UPlaytestSubsystem;
	friend class AShooterCharacter;
	friend class AMenuActor;
	friend class UKnifeComponent;
	friend struct FSearchHands;

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreNetReceive() override;
	virtual void PostNetReceive() override;
	void EquipWeapon(class AWeapon* Weapon);
	void SwapWeapon();
	void ReloadEmptyWeapon();
	void PlayEquipedWeaponSound(AWeapon* WeaponToEquip);
	void UpdateCarriedAmmo();
	void AttachActorToRightHand(AActor* ActorToAttach);
	void AttachActorToLeftHand(AActor* ActorToAttach);
	void AttachActorToBackPack(AActor* ActorToAttach);
	/** Pistols and submachine guns sit on the right thigh, everything longer on the back */
	static bool GoesOnThigh(const AWeapon* Weapon);
	/** The empty case on the thigh, same measures */
	UPROPERTY(EditAnywhere, Category = "Holster")
	FVector HolsterCase = FVector(6.f, 1.f, -6.f);
	UPROPERTY()
	TObjectPtr<class UStaticMeshComponent> Holster;
	UPROPERTY()
	TObjectPtr<class UStaticMesh> HolsterMesh;
	void UpdateHolster();
	/** A place on the standing figure, as it lies on the right thigh bone */
	bool OnThigh(const FQuat& Turn, const FVector& Place, FTransform& Out, bool bLeft = false) const;
	/** With the knife out two long guns hang on the back: the second one the other way round and further out, so they cross instead of lying in each other */
	void CrossOnBack(AActor* Gun) const;
	UPROPERTY(EditAnywhere, Category = "Holster")
	float SecondGunOut = 7.f;
	/** Muzzle down, grip to the rear: from the thigh bone, out to the side / forward / up, in cm and the standing pose */
	UPROPERTY(EditAnywhere, Category = "Holster")
	FVector HolsterPistol = FVector(10.f, -8.f, -8.f);
	UPROPERTY(EditAnywhere, Category = "Holster")
	FVector HolsterSmg = FVector(9.5f, -2.f, -8.f);
	/** Muzzle a little to the back, and the gun following the thigh outwards */
	UPROPERTY(EditAnywhere, Category = "Holster")
	FVector2D HolsterTilt = FVector2D(10.f, -3.f);
	void AttachFlagToLeftHand(AWeapon* Flag);

	void DropEquippedWeapon();
	/** The player lets go of the gun in the hand: it falls and lies there for anybody. The other one comes up, or the knife if there is none */
	void DropWeapon();
	/** The gun on the back and the one that was in the hand change places while both hang there */
	void TurnGuns();
	bool KnifeOut() const;
	void Reload();
	void FireButtonPressed(bool bPressed);
	/** Auto, burst, single, auto: rifles only */
	void NextFireMode();
	void ToggleLaser();
	bool IsLaserOn() const { return bLaserOn; }
	double LaserChanged = -100.0;   // for the HUD
	/** Sniper scope: how far it is zoomed. Way 1 = closer, -1 = further out, 0 = the next step round */
	void StepScope(int32 Way);
	static constexpr float ScopeFovs[3] = { 28.f, 15.f, 8.2f };
	static constexpr int32 ScopeTimes[3] = { 4, 8, 14 };
	/** The scope in hand: how many magnifications it has, and the one it is set to. One that was put on the gun brings its own */
	int32 GetScopeSteps() const;
	/** While aiming, through everything the gun offers: closer (1), wider (-1) or the next one round (0). First the zoom steps of the scope, then past
	 *  the magnifier, then the second sight on the side. False: there is nothing to change */
	bool StepSight(int32 Way);
	bool CanStepSight() const;
	/** How many times closer the picture in the sight in hand is; 1 = not at all */
	int32 GetMagnification() const;
	int32 GetScopeTimes() const;
	float GetScopeFov() const;
	inline static int32 ScopeStep = 1;              // this player's, kept over lives and rounds
	double ScopeSteppedAt = -100.0;   // FPlatformTime
	inline static bool bKnowsSights = false;        // has looked past the magnifier or over to the second sight
	inline static bool bKnowsScopeZoom = false;     // has used it: no more hint
	UFUNCTION(BlueprintCallable)
	void ShotgunShellReload();
	void LoopShellReload();
	void JumpToShotgunEnd();
	/** Server: adds carried ammo. Returns false (nothing added) for an untracked type or when already at MaxCarriedAmmo. */
	bool PickUpAmmo(EWeaponType weaponType, int32 AmmoAmount);
	/** Owner on a client: counts the rounds in before the server's word has made its trip. False: rather wait for it */
	bool PredictAmmo(const AActor* From, EWeaponType Type, int32 Amount);
	/** The server did not give them: out again */
	void ForgetAmmo(const AActor* From);
	/** Which gun the rounds are for */
	EWeaponType AmmoGoesTo(EWeaponType Type) const;
	/** Server: add frags / smokes up to the carry limit. False when already full. */
	bool PickUpGrenades(bool bSmoke, int32 Amount);

	/** Server: the rifle a round starts with goes into the hands, the pistol moves to the back */
	void TakeStartRifle(class AWeapon* Rifle);
	/** Server: the other side's starting pistol in place of this one, in the hand or on the back */
	void ReplaceStartPistol(class AWeapon* Old, class AWeapon* New);

	bool bLocallyReloading = false;

	UPROPERTY()
		class AShooterHud* HUD;

	FHUDPackage HUDPackage;

	// Grenade aiming
	void GrenadeButtonPressed();
	void GrenadeButtonReleased();
	void SmokeGrenadeButtonPressed();
	void SmokeGrenadeButtonReleased();
protected:

	virtual void BeginPlay() override;
	void SetAiming(bool bisAiming);
	UFUNCTION(Server, Reliable)
	void SeverSetAiming(bool bisAiming);
	UFUNCTION(Server, Reliable)
	void ServerSetAimView(AWeapon* Gun, uint8 View);

	UFUNCTION(Server, Reliable)
	void ServerSwapWeapon();

	UFUNCTION(Server, Reliable)
	void ServerFinishSwap();

	UFUNCTION(Server, Reliable)
	void ServerDropWeapon(AWeapon* Gun);
	bool CanDropWeapon() const;
	void LetGo();
	/** Owner on a client: asked to drop this one. No more shots from it on its way down */
	TWeakObjectPtr<AWeapon> LettingGo;
	double LetGoUntil = 0.0;
	bool IsLettingGo() const;

	UFUNCTION()void OnRep_EuippedWeapon();
	UFUNCTION()void OnRep_SecondaryWeapon();

	void Fire();
	void FireProjectileWeapon();
	void FireHitScanWeapon();
	void FireShotgun();

	void LocalFire(const FVector_NetQuantize& TraceHitTarget);
	void LocalShotgunFire(const TArray<FVector_NetQuantize>& TraceHitTargets);

	UFUNCTION(Server, Reliable)
		void ServerFire(const FVector_NetQuantize& TraceHitTarget, float FireDelay );

	UFUNCTION(NetMulticast, Unreliable)
		void MulticastFire(const FVector_NetQuantize& TraceHitTarget);
	UFUNCTION(Server, Reliable)
		void ServerShotgunFire(const TArray<FVector_NetQuantize>& TraceHitTargets, float FireDelay);

	UFUNCTION(NetMulticast, Unreliable)
		void MulticastShotgunFire(const TArray<FVector_NetQuantize>& TraceHitTargets);

	// Server-side fire validation (NET-001). Each accepted shot costs weapon FireDelay * this scale
	// (<1 tolerates jitter) of "fire time debt"; the debt drains in real time.
	UPROPERTY(EditAnywhere, Category = "Validation")
	float MinFireIntervalScale = 0.9f;
	// Extra debt (seconds) allowed so packets bunched by jitter are not rejected. A lost packet holds up all that follow it
	UPROPERTY(EditAnywhere, Category = "Validation")
	float FireJitterTolerance = 0.5f;
	// Extra shots allowed in a burst before the fire-rate budget rejects
	UPROPERTY(EditAnywhere, Category = "Validation")
	float BurstShots = 2.f;
	// Max pellets accepted in one ServerShotgunFire
	UPROPERTY(EditAnywhere, Category = "Validation")
	int32 MaxShotgunPellets = 32;
	// Returns true (and records the shot) if the server fire rate allows another shot
	bool ConsumeServerFireBudget();
public:
	// Server state gates shared by ServerFire and the SSR score requests (weapon, ammo, CombatState)
	bool CanServerAcceptShot(bool bShotgun) const;
	/** Server: a remote player does something that needs free hands, so on their side the reload is over. Due by now, give or take the network: it is
	 *  finished here as well. Far from due: they cut it short, and so is this one (only if bMayCut) */
	void SettleReload(bool bMayCut);
protected:


		void TraceUnderCrosshairs(FHitResult& TraceHitResult);

	// Marks on the HUD where the shot will land when cover in front of the gun blocks the crosshair target
	void UpdateShotBlocked();
	UPROPERTY(EditAnywhere, Category = "Combat")
	float ShotBlockedMinGap = 75.f;
	// A shot aims at least this far ahead of the eye (cm)
	UPROPERTY(EditAnywhere, Category = "Combat")
	float NearestAim = 60.f;
	// Only cover close to the gun counts (cm): further off, the mark only got in the way
	UPROPERTY(EditAnywhere, Category = "Combat")
	float ShotBlockedMaxRange = 800.f;
		// Bots (non-player controllers): refresh HitTarget from IBotAimInterface. Called on demand (fire, grenade
		// launch), never per frame. No-op for human players, whose HitTarget comes from the crosshair trace in Tick.
		void UpdateBotHitTarget();
		// True when the pawn is driven by a human with a screen (HUD, crosshair, camera FOV)
		bool IsHumanControlled() const;
public:
		/** Crosshair, aim point and zoom run only for the player's own pawn. Called whenever controller or player state arrive, in any order */
		void RefreshLocalControl();
		/** A shot of the player at this machine, just before it flies: the gun, where the crosshair points from its muzzle, where each bullet goes, the cone (degrees). Only the shooting range listens */
		DECLARE_MULTICAST_DELEGATE_FourParams(FOwnShot, class AWeapon&, const FVector&, const TArray<FVector>&, float);
		static FOwnShot OnOwnShot;
protected:
		void TellShot(const TArray<FVector_NetQuantize>& Targets) const;

		void SetHudCrosshairs(float DeltaTime);

		UFUNCTION(Server, Reliable)
			void ServerReload();
		void HandleReload();
		int32 AmountToReload();

		void ThrowGernade();
		UFUNCTION(Server, Reliable)
		void ServerThrowGernade();
		UPROPERTY(EditAnywhere)

		TSubclassOf<class AProjectile> GernadeClass;

		// Smoke grenade support
		void ThrowSmokeGernade();
		UFUNCTION(Server, Reliable)
		void ServerThrowSmokeGernade();
		UPROPERTY(EditAnywhere)
		TSubclassOf<class AProjectile> SmokeGernadeClass;
		UPROPERTY(EditAnywhere)
		TSubclassOf<class AProjectile> FlashClass;
		/** What the second grenade slot holds: smoke, or flashbangs instead */
		UPROPERTY(Replicated)
		bool bFlash = false;
		UFUNCTION(Server, Reliable)
		void ServerSetFlash(bool bNew);
		/** Search and Destroy counts smokes and flashes apart (FSearchHands): how many there are of the kind that is not chosen */
		UPROPERTY(Replicated)
		int32 OtherTactical = 0;
		/** The laser of whatever gun has one: one switch for the player, remembered like the choice above */
		UPROPERTY(Replicated)
		bool bLaserOn = true;
		UFUNCTION(Server, Reliable)
		void ServerSetLaser(bool bNew);
		void SetLaser(bool bNew);
		/** The player's choice of the last time, sent to the server once per life */
		bool bFlashKnown = false;
public:
		TSubclassOf<class AProjectile> GetSlotClass(bool bSlot) const;
		/** What is thrown: the frag, or the smoke or the flash */
		TSubclassOf<class AProjectile> GetThrown(bool bSmoke, bool bFlashbang) const { return bFlashbang ? FlashClass : bSmoke ? SmokeGernadeClass : GernadeClass; }
protected:

			// Track which grenade type is being thrown
				bool bThrowingSmokeGernade = false;

				// Hold-to-aim grenades: the throw montage pauses at the LunchGernade notify while the
				// button is held; releasing launches immediately. Set on the owning client and the server.
				bool bGrenadeHeld = false;
				bool bGrenadeLaunched = false;
				bool bLiveGrenadeFell = false;
				// Seconds into ThrowGrenadeMontage where the wind-up freezes while the button is held (tune in BP)
				UPROPERTY(EditAnywhere, Category = "Grenade")
				float GrenadeHoldPoseTime = 0.35f;
				// A quick tap waits until the arm has wound up this long; holding longer changes nothing (tune in BP)
				UPROPERTY(EditAnywhere, Category = "Grenade")
				float MinGrenadeHoldTime = 0.42f;
				FTimerHandle GrenadeTapTimer;
				float GrenadePressedAt = -10.f;
				// Montage play rate for the throw after the button is released (tune in BP)
				UPROPERTY(EditAnywhere, Category = "Grenade")
				float GrenadeReleasePlayRate = 1.75f;
				FTimerHandle GrenadeHoldTimer;
				void StartGrenadeHoldTimer();
				void GrenadeHoldTimerFinished();
				void LaunchGrenadeNow();
				void ReleaseGrenade();
				UFUNCTION(Server, Reliable)
				void ServerReleaseGrenade(const FVector_NetQuantize& Target);
				void SpawnGrenade(const FVector_NetQuantize& Target, bool bSmoke);
				/** Cooking: the frag's fuse burns from the moment the pin is pulled. Seconds it has left, or a full fuse when none is held */
				float FragPulledAt = 0.f;
				float GetFragFuse() const;
				float GetFragFuseLeft() const;
				/** Server: how long this grenade may be held. A frag goes off in the hand, a smoke is thrown */
				void StartMaxHoldTimer(bool bSmoke);
				FTimerHandle GrenadeLaunchTimer;
				// Server only: spawns the projectile actor. Returns false if nothing was spawned (caller refunds).
				bool SpawnGrenadeProjectile(const FVector_NetQuantize& Target, bool bSmoke);
				void FinishGrenadeThrow();

				// Server-side max hold: auto-releases the grenade if the owner never sends a release (BUG-041)
				UPROPERTY(EditAnywhere, Category = "Grenade")
				float MaxGrenadeHoldTime = 5.f;
				FTimerHandle GrenadeMaxHoldTimer;
				void GrenadeMaxHoldTimerFinished();
				void RefundGrenade(bool bSmoke);
				// Server told the owning client its grenade request was rejected / force-finished: drop local hold state
				UFUNCTION(Client, Reliable)
				void ClientCancelGrenade();
				void ClearStaleLocalReloading();
				// Server: FinishSwapWeapons (attach/visibility) already ran for the current swap
				bool bSwapAttachDone = false;
				// A reload asked for while a gun is being drawn waits for it
				bool bReloadAfterSwap = false;
				float SwapWaitUntil = 0.f;
				float ReloadCutAt = -10.f;   // when a reload was last cut short
public:
				bool WasJustCut() const;
				bool IsSwapping() const;
protected:
				FTimerHandle SwapWaitTimer;
				void WaitForSwap();
	// Swaps, reloads and throws end with a mark in their clip. Should anything ever cut the clip short, this ends them instead: hands never stay locked
	void FreeStuckHands();
	// A swap ends by the clock: the marks in its clip are not told while a slide has the body, and the hands stayed locked until death
	void StartSwapClock(const class UAnimMontage& Clip, float Rate);
	void SwapIsDue(bool bEnd);
	FTimerHandle SwapAttachTimer, SwapEndTimer;
	FTimerHandle StuckTimer;
	float HandsWaitSince = -1.f;
				void ReloadAfterSwap();
				void StartReload();
	// A reload ends by the clock as well, for the same reason. Not a shotgun's: that one goes on until the tube is full
	void StartReloadClock();
public:
	// Seconds until the rounds are in, at the gun's own speed. The shotgun: its whole tube, shell by shell
	static float ReloadTime(const class UAnimMontage& Clip, AWeapon& Gun, bool bEmpty = false);
	/** The clip's mark comes before the bolt is pulled: only the clock ends this reload */
	bool bReloadHeld = false;
private:
	void StopReloadClock();
	void ReloadIsDue();
	FTimerHandle ReloadTimer;
	double ReloadDueAt = 0.0;   // 0 = no clock is running
	double ReloadBegan = 0.;
	/** How much earlier than the server's own clip a remote player's reload may be over */
	static constexpr double ReloadGrace = 0.3;
	TWeakObjectPtr<AWeapon> ReloadingGun;
	/** Owning client: the server cut the reload short, the rounds are still in the pockets */
	UFUNCTION(Client, Reliable)
	void ClientReloadCut(int32 Carried);

				UFUNCTION()
				void OnPawnControllerChanged(class APawn* Pawn, class AController* OldController, class AController* NewController);

				void EquipPrimaryWeapon(AWeapon* WeaponToEquip);
				void EquipSecondayWeapon(AWeapon* WeaponToEquip);

				// Grenade trajectory prediction
				void UpdateGrenadeTrajectory();
				/** Where a grenade leaves and which way; the drawn line and the real throw both use it */
				void GetThrowStart(const FVector& Target, FVector& OutStart, FVector& OutDirection) const;
				void ShowGrenadeTrajectory(bool bShow);

		private:
			UPROPERTY()
			class AShooterCharacter* Character;
			UPROPERTY()
			class AShooterPlayerController* Controller;

			// Grenade aiming state
			bool bIsAimingGrenade = false;
			bool bIsAimingSmokeGrenade = false;

			// Trajectory visualization
			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			class USplineComponent* TrajectorySpline;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			TArray<class USplineMeshComponent*> TrajectoryMeshes;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			class UStaticMesh* TrajectoryMesh;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			class UMaterialInterface* TrajectoryMaterial;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			class UDecalComponent* LandingDecal;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			class UMaterialInterface* LandingDecalMaterial;

			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			int32 TrajectorySegments = 30;
			/** Thickness on a 1920 wide picture */
			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			float ThrowLinePixels = 1.2f;
			UPROPERTY(EditAnywhere, Category = "Grenade|Trajectory")
			float ThrowRingPixels = 1.1f;



	UPROPERTY(ReplicatedUsing = OnRep_EuippedWeapon)
	AWeapon* EquippedWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_SecondaryWeapon)
		AWeapon* SecondaryWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_Aiming)
	bool bAiming = false;


	bool bAimButtonPressed = false;

	UFUNCTION()
	void OnRep_Aiming();
	UPROPERTY(EditAnywhere)
	float BaseWalkSpeed;
	UPROPERTY(EditAnywhere)
	float AimWalkSpeed;

	bool bFireButtonPressed;
	int32 BurstLeft = 0;                  // shots the running burst still has to fire
	TWeakObjectPtr<AWeapon> BurstGun;
	EFireMode GetFireMode() const;

	// HUD and Crosshairs




	float CrosshairVelocityFactor;
	float CrosshairInAirFactor;

	FVector HitTarget;
	float CrosshairAimFactor;
	float CrosshairShootingFactor;
	// Smoothed spread shown by the crosshair (degrees)
	float DisplayedSpreadDeg = 0.f;
	// 1 in a jump, going back to 0 after the landing
	float AirShare = 0.f;
	float AirTime = 0.f;
	void UpdateAirShare(float DeltaTime);
	float ShotSpreadDeg = 0.f;   // cone for the shot being fired (set in Fire)
	float AimUp = 0.f;           // the player's own sights coming up, see GetAimedShare
	double AimPressedAt = 0.;
public:
	// Current shot cone half-angle in degrees: weapon base (hip/aim) + movement + air + spray bloom
	float GetCurrentSpreadDeg() const;
	// The same from the hip or with the sights up; on the way up it is between the two
	float GetSpreadDeg(bool bAimed) const;
	/** 1 in a jump, back to 0 a moment after the landing */
	float GetAirShare() const;
	// 0 = from the hip, 1 = the sights are up. As fast as the gun comes up on the screen, so aim speed counts
	float GetAimedShare() const;
#if !UE_BUILD_SHIPPING
	// For a moment another gun counts as the one in hand (gun.Truth). Gives back the real one
	AWeapon* TakeForTest(AWeapon* Gun) { AWeapon* const Was = EquippedWeapon; EquippedWeapon = Gun; return Was; }
#endif
	// Crouching on the ground tightens the whole spread (base + bloom + movement)
	UPROPERTY(EditAnywhere, Category = "Combat|Spread")
		float CrouchSpreadScale = 0.78f;
protected:



	//Aiming And FOV
	float DefualtFov;  //no aiming
public:
	// Re-reads the Field of View setting (Settings > Mouse & View); default 120
	void RefreshFovSetting();
	static float GetSavedFov();
protected:
	UPROPERTY(EditAnywhere, Category ="Combat")
		float ZoomedFov = 30.f;
	UPROPERTY(EditAnywhere, Category = "Combat")
		float ZoomInterpSpeed = 20.f;

	void InterpFov(float DeltaTime);
	void RaiseSights(float DeltaTime);

	float CurrentFov;

	//Automatic Firing
	FTimerHandle FireTimer;
	void FireTimerFinished();
	void StartFireTimer();
	double NextShotAt = -100.0;
	/** The pause after a shot belongs to the gun that fired it: called when another one comes into the hands. No shot for at least so many seconds */
	void ReadyTrigger(float AtLeast = 0.f);
	/** The trigger was pulled while the hands were busy, or held through it: the shot comes as soon as they are free */
	void TryWaitingShot();
	double PressedAt = -100.0;
	bool bPressSpent = true;   // this pull of the trigger has had its shot


	bool bCanFire = true;
	bool CanFire();

	//Ammo for currently Equipped Weapon 
	UPROPERTY(ReplicatedUsing = OnRep_CarriedAmmo)
		int32	CarriedAmmo;

	UPROPERTY(EditAnywhere)
	int32 MaxCarriedAmmo = 300.f;
	TMap<EWeaponType, int32> CarriedAmmoMap;
	struct FEarlyAmmo { TWeakObjectPtr<const AActor> From; EWeaponType Type; int32 Added = 0, Before = 0; };
	TArray<FEarlyAmmo> EarlyAmmo;   // counted in by the owner, not confirmed yet
	TMap<EWeaponType, int32> LastCarried;   // the server's last word on each kind
	UPROPERTY(EditAnywhere)
	int32 StartingAmmo = 30;
	UPROPERTY(EditAnywhere)
	int32 StartingLMGAmmo = 100;
	UPROPERTY(EditAnywhere)
	int32 StartingRocketAmmo = 4;
	UPROPERTY(EditAnywhere)
		int32 StartingPistolAmmo = 15;
	UPROPERTY(EditAnywhere)
		int32 StartingSMGAmmo = 40;
	UPROPERTY(EditAnywhere)
		int32 StartingShotGunAmmo = 10;
	UPROPERTY(EditAnywhere)
		int32 StartingSniperRifleAmmo = 5;
	UPROPERTY(EditAnywhere)
		int32 StartingMarksmanAmmo = 20;
	UPROPERTY(EditAnywhere)
		int32 StartingGranadeLuncherAmmo = 5;
	void IntializeCarriedAmmo();
	UFUNCTION()
	void OnRep_CarriedAmmo();

	UPROPERTY(ReplicatedUsing = OnRep_CombatState)
	ECombatState CombatState  = ECombatState::ECS_Unoccupied;

	UFUNCTION()
	void OnRep_CombatState(ECombatState Before);
	ECombatState OwnState = ECombatState::ECS_Unoccupied;   // the hands of the player here, kept over a packet from the server

	void UpdateAmmoValues();
	void UpdateShotgunAmmoValues();
	void ShowAttachedGernade(bool bShowGerande);

	// Regular grenades
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_Gernades)
	int32 Gerandes = 4;
	UPROPERTY(EditAnywhere)
	int32 MaxGerandes = 5;

	// Smoke grenades (separate count)
	UPROPERTY(EditAnywhere, ReplicatedUsing = OnRep_SmokeGernades)
	int32 SmokeGerandes = 2;
	UPROPERTY(EditAnywhere)
	int32 MaxSmokeGerandes = 3;

	UFUNCTION()
	void OnRep_SmokeGernades();
	void UpdateHudSmokeGerandes();
	UFUNCTION()
	void OnRep_Gernades();
	void UpdateHudGerandes();
public:	
	UFUNCTION(BlueprintCallable )
	void FinishReloading();

	UFUNCTION(BlueprintCallable)
		void FinishSwap();

	UFUNCTION(BlueprintCallable)
		void FinishSwapWeapons();

	UFUNCTION(BlueprintCallable)
		void ThrowGernadeFinish();
	UFUNCTION(BlueprintCallable)
		void LunchGernade();

	// Cancels any held/in-flight grenade throw (elimination). Safe to call on any machine.
	void CancelGrenade();
	/** Server, at the moment of death: a frag with its pin out falls from the hand and still goes off */
	void DropLiveGrenade();

	UPROPERTY(ReplicatedUsing = OnRep_HoldingTheFlag)
	bool bHoldingTheFlag = false;

	UFUNCTION()
	void OnRep_HoldingTheFlag();
public:
	/** Local player: the throw is wound up and waiting for the button to be released */
	FORCEINLINE bool IsHoldingGrenade() const { return bGrenadeHeld; }
	/** Held frag, for the HUD: seconds until it goes off and the length of a whole fuse. False when none is cooking */
	bool GetCooking(float& OutLeft, float& OutFuse) const;
	FORCEINLINE int32 GetGernades() const { return Gerandes; }
	FORCEINLINE int32 GetSmokeGernades() const { return SmokeGerandes; }
	bool HasFlash() const { return bFlash; }
	int32 GetOtherTactical() const { return OtherTactical; }
	/** Smoke or flash. Not while one is in the hand */
	void SetFlash(bool bNew);
	void SwitchTactical();
	double TacticalChanged = -10.0;   // for the HUD
	// Read-only access for the match HUD (UMatchHudWidget)
	FORCEINLINE AWeapon* GetHudEquippedWeapon() const { return EquippedWeapon; }
	FORCEINLINE AWeapon* GetHudSecondaryWeapon() const { return SecondaryWeapon; }
	FORCEINLINE int32 GetHudCarriedAmmo() const { return CarriedAmmo; }
	FORCEINLINE int32 GetMaxGernades() const { return MaxGerandes; }
	FORCEINLINE int32 GetMaxSmokeGernades() const { return MaxSmokeGerandes; }
	FORCEINLINE bool IsHoldingFlagForHud() const { return bHoldingTheFlag; }
	bool ShouldSwapWeapons();
	/** A shot by someone else, as seen on this machine: did it fly close past the head of the player here? */
	void CheckNearMiss(const FVector& Target) const;
	/** A swap cuts a reload short: nothing is added to the magazine (shells already in stay) */
	void CancelReload();

};
